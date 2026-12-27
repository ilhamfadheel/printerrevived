"""Drives `PrinterRevived --mcp` the way an AI agent does, with the pretend scanner and printer.

    python3 tools/check-mcp.py path/to/PrinterRevived [--cups] [--queue NAME]

With --cups (macOS) it also checks the calls to the real lp commands against stand-ins that only
write down what they were asked. --queue sends jobs to a real print queue, which must be paused;
CI makes one that leads nowhere. Nothing here scans.
"""
import base64
import json
import os
import pathlib
import queue
import subprocess
import sys
import tempfile
import threading
import time

APP = str(pathlib.Path(sys.argv[1]).resolve())
WINDOWS = os.name == "nt"


class Agent:
    def __init__(self, *flags, **env):
        self.p = subprocess.Popen([APP, "--mcp", *flags], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                  cwd=tempfile.gettempdir(),
                                  env={**os.environ, **env})
        self.inbox, self.n = queue.Queue(), 0
        threading.Thread(target=self._read, daemon=True).start()

    def _read(self):
        for line in self.p.stdout:
            self.inbox.put(json.loads(line))   # anything that is not protocol fails here
        self.inbox.put(None)

    def send(self, method, params=None, wants_answer=True):
        m = {"jsonrpc": "2.0", "method": method, "params": params or {}}
        if wants_answer:
            self.n += 1
            m["id"] = self.n
        self.p.stdin.write((json.dumps(m) + "\n").encode())
        self.p.stdin.flush()
        return self.n

    def wait(self, want, seconds=60):
        notes = []
        until = time.time() + seconds
        while True:
            m = self.inbox.get(timeout=max(0.1, until - time.time()))
            assert m is not None, "the server went away"
            if m.get("id") == want:
                return m, notes
            notes.append(m)

    def ask(self, method, params=None):
        return self.wait(self.send(method, params))[0]

    def hello(self):
        r = self.ask("initialize", {"protocolVersion": "2025-06-18", "capabilities": {},
                                    "clientInfo": {"name": "check", "version": "1"}})["result"]
        self.send("notifications/initialized", wants_answer=False)
        return r

    def call(self, name, **args):
        r = self.ask("tools/call", {"name": name, "arguments": args})
        assert "result" in r, r
        return r["result"]

    def leave(self, seconds=20):
        self.p.stdin.close()
        return self.p.wait(seconds)


def text(r):
    return r["content"][0]["text"]


def good(r):
    assert not r.get("isError"), text(r)
    return text(r)


def bad(r, words):
    assert r.get("isError"), f"should fail: {text(r)}"
    assert words in text(r), text(r)


def ok(what):
    print("ok   ", what, flush=True)


def leftovers():
    return set(pathlib.Path(tempfile.gettempdir()).glob("printerrevived-mcp-*"))


def session(tmp):
    before = leftovers()
    home = tmp / "home"
    (home / "Documents").mkdir(parents=True)
    a = Agent("--demo", SCANAPP_SIM_MS="10", HOME=str(home), USERPROFILE=str(home))
    info = a.hello()
    assert info["serverInfo"]["name"] == "printerrevived" and "glass" in info["instructions"]
    tools = {t["name"]: t for t in a.ask("tools/list")["result"]["tools"]}
    assert len(tools) == 7
    assert tools["print_file"]["annotations"]["destructiveHint"] is True
    assert tools["list_scanners"]["annotations"]["readOnlyHint"] is True
    ok("says hello and lists its tools")

    assert "Demo scanner" in good(a.call("list_scanners"))
    bad(a.call("save_scan"), "nothing to save")
    bad(a.call("scan_page", dpi=123), "dpi must be")
    bad(a.call("scan_page", colour="gray"), "arguments")
    bad(a.call("scan_page", scanner="Canon"), "no scanner called")
    ok("refuses wrong arguments in words")

    r = a.call("scan_page", dpi=75)
    assert "page 1" in good(r) and len(r["content"]) == 1, "the picture must not be sent unasked"
    n = a.send("tools/call", {"name": "scan_page", "arguments": {"dpi": 75, "color": "gray", "show_page": True},
                              "_meta": {"progressToken": "t"}})
    m, notes = a.wait(n)
    r = m["result"]
    assert "page 2" in good(r)
    jpg = base64.b64decode(r["content"][1]["data"])
    assert jpg[:3] == b"\xff\xd8\xff" and r["content"][1]["mimeType"] == "image/jpeg"
    steps = [x["params"]["progress"] for x in notes if x["method"] == "notifications/progress"]
    assert steps and steps == sorted(set(steps)), steps
    ok("scans; shows the page only when asked; reports progress")

    out = tmp / "two.pdf"
    assert str(out) in good(a.call("save_scan", path=str(out), rotate=90, whiten=True))
    pdf = out.read_bytes()
    assert pdf.startswith(b"%PDF") and b"/Count 2" in pdf
    if not WINDOWS:
        assert out.stat().st_mode & 0o777 == 0o644
    bad(a.call("save_scan"), "nothing to save")
    bad(a.call("save_scan", pages=[1], path=str(out)), "already exists")
    assert out.read_bytes() == pdf
    bad(a.call("save_scan", pages=[9]), "no page 9")
    bad(a.call("save_scan", pages=[1], path="here.pdf"), "full path")
    bad(a.call("save_scan", pages=[1], path=str(tmp / "nowhere" / "a.pdf")), "does not exist")
    # The ending is always a picture or PDF one, so no other kind of file can be written.
    good(a.call("save_scan", pages=[1], path=str(tmp / ".profile")))
    assert not (tmp / ".profile").exists() and (tmp / ".profile.pdf").exists()
    good(a.call("save_scan", pages=[2, 1], path=str(tmp / "both.png"), format="png"))
    assert (tmp / "both-1.png").exists() and (tmp / "both-2.png").exists()
    good(a.call("save_scan", pages=[1]))
    good(a.call("save_scan", pages=[1]))
    good(a.call("save_scan", pages=[1], path="~"))
    assert len(list((home / "Documents" / "PrinterRevived").glob("Scan *.pdf"))) == 2 and len(list(home.glob("Scan *.pdf"))) == 1
    ok("saves in one file or many, never over an existing one")

    good(a.call("scan_page", dpi=75))
    bad(a.call("save_scan", pages=[1]), "no page 1")
    ok("forgets saved pages at the next scan")

    assert "Demo_printer" in good(a.call("list_printers"))
    assert "Demo_printer-1" in good(a.call("print_file", path=str(tmp / "both-1.png"), copies=2))
    bad(a.call("print_file", path=str(tmp / "missing.pdf")), "no file")
    bad(a.call("print_file", path=str(tmp)), "no file")
    bad(a.call("print_file", path=str(tmp / "both-1.png"), copies=21), "copies")
    bad(a.call("print_file", path=str(tmp / "both-1.png"), pages="1 -o raw"), "pages")
    bad(a.call("print_file", path=APP), "cannot be printed")
    bad(a.call("cancel_print_job", job="-a"), "not a job number")
    good(a.call("cancel_print_job", job="Demo_printer-1"))
    good(a.call("list_print_jobs"))
    ok("prints, and refuses what it should not print")

    assert a.ask("tools/call", {"name": "format_disk", "arguments": {}}).get("error")
    a.p.stdin.write(b"this is not json\n")
    a.p.stdin.flush()
    assert "Demo scanner" in good(a.call("list_scanners"))
    ok("survives nonsense")

    assert a.leave() == 0
    assert leftovers() <= before, "scans were left behind"
    ok("leaves no scans behind")


def cancelling():
    before = leftovers()
    a = Agent("--demo", SCANAPP_SIM_MS="250")   # ten seconds a page
    a.hello()
    good(a.call("list_scanners"))
    n = a.send("tools/call", {"name": "scan_page", "arguments": {"dpi": 75}})
    time.sleep(1.5)
    a.send("notifications/cancelled", {"requestId": n, "reason": "user"}, wants_answer=False)
    t = time.time()
    good(a.call("list_scanners"))
    assert time.time() - t < 5, "cancelling took too long"
    bad(a.call("save_scan"), "nothing to save")
    ok("stops the scanner when the agent cancels")

    a.send("tools/call", {"name": "scan_page", "arguments": {"dpi": 75}})
    time.sleep(1.5)
    t = time.time()
    a.leave()
    assert time.time() - t < 5, "kept scanning for nobody"
    assert leftovers() <= before
    ok("stops the scanner when the agent leaves")

    a = Agent("--demo", SCANAPP_SIM_FAIL="4")
    a.hello()
    bad(a.call("scan_page"), "busy")
    a.leave()
    ok("passes on what the scanner says")


FAKE = """#!/bin/sh
printf '%s' "$(basename "$0")" >> "$LOG"; for a in "$@"; do printf '|%s' "$a" >> "$LOG"; done; echo >> "$LOG"
case "$(basename "$0") $1" in
"lpstat -e") printf 'HP_2130\\nOffice\\n' ;;
"lpstat -d") echo 'system default destination: HP_2130' ;;
"lpstat -p") echo "printer $2 is idle." ;;
"lpstat -o") echo 'HP_2130-12 me 1024 today' ;;
"lp -d") [ "$2" = Office ] && { echo 'lp: out of order' >&2; exit 1; }; echo "request id is $2-12 (1 file(s))" ;;
esac
"""


def cups(tmp):
    fake, log = tmp / "cups", tmp / "log"
    fake.mkdir()
    for name in ("lp", "lpstat", "cancel"):
        (fake / name).write_text(FAKE)
        (fake / name).chmod(0o755)
    doc = tmp / "a b; rm.pdf"
    doc.write_bytes(b"%PDF-1.4\n")
    a = Agent(SCANAPP_CUPS_DIR=str(fake), SCANAPP_HELPER="/usr/bin/false", LOG=str(log))
    a.hello()
    t = good(a.call("list_printers"))
    assert "HP_2130 (default)" in t and "Office: printer Office is idle." in t
    log.write_text("")
    assert "HP_2130-12" in good(a.call("print_file", path=str(doc), copies=2, gray=True, pages="1-2"))
    assert log.read_text().splitlines()[-1] == \
        f"lp|-d|HP_2130|-n|2|-t|a b; rm.pdf|-o|print-color-mode=monochrome|-o|page-ranges=1-2|{doc}"
    bad(a.call("print_file", path=str(doc), printer="Office"), "out of order")
    bad(a.call("print_file", path=str(doc), printer="-h evil"), "no printer called")
    assert "HP_2130-12" in good(a.call("list_print_jobs"))
    good(a.call("cancel_print_job", job="HP_2130-12"))
    assert log.read_text().splitlines()[-1] == "cancel|HP_2130-12"
    a.leave()
    ok("calls lp, lpstat and cancel correctly")


def real_queue(tmp, name):
    """Prints into a paused queue of the system's own printing service, then cancels."""
    a = Agent()
    a.hello()
    assert name in good(a.call("list_printers"))
    good(a.call("list_scanners"))
    doc = tmp / "page \u00e9.png"
    demo = Agent("--demo", SCANAPP_SIM_MS="1")
    demo.hello()
    good(demo.call("scan_page", dpi=75))
    good(demo.call("save_scan", path=str(doc), format="png"))
    demo.leave()
    said = good(a.call("print_file", path=str(doc), printer=name, copies=2, gray=True))
    job = said.split("as job ")[1].split(".")[0]
    assert job.startswith(name + "-"), said
    assert job in good(a.call("list_print_jobs"))
    good(a.call("cancel_print_job", job=job))
    for _ in range(20):
        if job not in good(a.call("list_print_jobs")):
            break
        time.sleep(0.5)
    else:
        raise AssertionError("the job is still there")
    a.leave()
    ok(f"prints to and cancels in the real queue {name}")


with tempfile.TemporaryDirectory() as t:
    tmp = pathlib.Path(t).resolve()
    session(tmp)
    cancelling()
    if "--cups" in sys.argv:
        cups(tmp)
    if "--queue" in sys.argv:
        real_queue(tmp, sys.argv[sys.argv.index("--queue") + 1])
print("all good")
