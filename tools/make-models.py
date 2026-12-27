"""Writes the website's list of scanners the Mac driver can talk to.

    python3 tools/make-models.py third_party/hplip-3.26.6/data/models/models.dat

Reads HPLIP's own model data and keeps scanners that need neither a network nor HP's closed plugin.
Writes site/models.json (for the search box) and site/scanners/index.html (the readable list).
"""
import html
import json
import pathlib
import re
import sys

SITE = pathlib.Path(__file__).resolve().parent.parent / "site"
# scan-type values from io/hpmud/hpmud.h whose code is part of our build. The others (Marvell, SOAP,
# SOAPHT, ESCL, ORBLITE) load HP's closed plugin at run time.
OPEN_TYPES = {"1": "SCL", "2": "PML", "6": "SCL duplex", "7": "LEDM"}
TESTED = {"deskjet_f2400_series": "printerrevived", "deskjet_2130_series": "driver"}


def sections(path):
    name, data = None, {}
    for line in open(path, encoding="latin-1"):
        line = line.strip()
        if m := re.fullmatch(r"\[(.+)\]", line):
            if name:
                yield name, data
            name, data = m.group(1), {}
        elif "=" in line and not line.startswith("#"):
            key, value = line.split("=", 1)
            data[key.strip()] = value.strip()
    if name:
        yield name, data


def tidy(model):
    model = model.replace("_", " ").replace("Photsmart", "Photosmart")     # sic, in HPLIP
    model = re.sub(r"\b(e-)?all[- ]in[- ]one\b.*$", "", model, flags=re.I)
    model = re.sub(r"\b(color |mono )?(multifunction |mfp )?(printer|series|scanner|copier|fax)\b.*$", "", model, flags=re.I)
    return re.sub(r"\s+", " ", model).strip(" -,")


found = {}
for name, d in sections(sys.argv[1]):
    if d.get("scan-type") not in OPEN_TYPES or d.get("plugin", "0") != "0":
        continue
    for key, value in d.items():
        if re.fullmatch(r"model\d+", key) and any(c.isdigit() for c in tidy(value)):
            found.setdefault(tidy(value), TESTED.get(name.lower(), ""))

natural = lambda s: [int(p) if p.isdigit() else p for p in re.split(r"(\d+)", s.lower())]
models = sorted(found, key=natural)
(SITE / "scanners").mkdir(parents=True, exist_ok=True)
(SITE / "models.json").write_text(json.dumps([[m, found[m]] for m in models], separators=(",", ":")) + "\n")

families = {}
for m in models:
    words = m.split()
    family = " ".join(words[:2]) if len(words) > 1 and not any(c.isdigit() for c in words[1]) else words[0]
    families.setdefault(family.title().replace("Hp ", "HP ").replace("Psc", "PSC").replace("Envy", "ENVY").replace("Hp", "HP"), []).append(m)
body = "\n".join(
    f"<h2>{html.escape(f)}</h2>\n<ul class=\"models\">" + "".join(f"<li>{html.escape(m)}</li>" for m in ms) + "</ul>"
    for f, ms in sorted(families.items()))
page = (pathlib.Path(__file__).parent / "scanners-template.html").read_text()
(SITE / "scanners" / "index.html").write_text(page.replace("<!--MODELS-->", body).replace("<!--COUNT-->", str(len(models))))
print(len(models), "models,", len(families), "families:", ", ".join(f"{k} {len(v)}" for k, v in sorted(families.items())))
print("F2410:", found.get("HP Deskjet F2410"), "| 2130:", [(m, found[m]) for m in models if "2130" in m])
