"""Draws the PrinterRevived icon: a sheet on the scanner glass with the lamp passing over it.

    uv run --no-project --with pillow tools/make-icon.py

Writes packaging/icon/printerrevived.icns (macOS, needs iconutil) and printerrevived.ico (Windows).
"""
import pathlib
import subprocess
import tempfile

from PIL import Image, ImageChops, ImageDraw, ImageFilter

OUT = pathlib.Path(__file__).resolve().parent.parent / "packaging" / "icon"
S = 2048  # drawn large, then reduced


def rounded(box, radius):
    m = Image.new("L", (S, S), 0)
    ImageDraw.Draw(m).rounded_rectangle([v * S for v in box], radius * S, fill=255)
    return m


def vertical(top, bottom):
    g = Image.new("RGB", (1, S))
    for y in range(S):
        t = y / (S - 1)
        g.putpixel((0, y), tuple(round(a + (b - a) * t) for a, b in zip(top, bottom)))
    return g.resize((S, S))


def draw():
    img = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    body = rounded((0.098, 0.098, 0.902, 0.902), 0.18)
    img.paste(vertical((18, 122, 114), (6, 68, 64)), (0, 0), body)

    sheet_box = (0.285, 0.215, 0.715, 0.785)
    sheet = rounded(sheet_box, 0.018)
    shadow = Image.new("RGBA", (S, S), (0, 30, 28, 0))
    shadow.putalpha(ImageChops.offset(sheet, 0, int(0.014 * S)).filter(ImageFilter.GaussianBlur(0.02 * S)).point(lambda v: v * 0.5))
    img.alpha_composite(shadow)

    lamp = 0.555
    page = Image.new("RGBA", (S, S), (255, 255, 255, 255))
    d = ImageDraw.Draw(page)
    ink = (38, 60, 57, 255)
    for i, right in enumerate((0.56, 0.655, 0.655, 0.60)):
        y = 0.285 + i * 0.062
        d.rounded_rectangle([0.345 * S, y * S, right * S, (y + 0.026) * S], 0.013 * S, fill=ink)
    # Below the lamp the sheet has not been read yet.
    d.rectangle([0, lamp * S, S, S], fill=(205, 222, 219, 255))
    glow = Image.new("L", (1, S), 0)
    for y in range(int(lamp * S), S):
        glow.putpixel((0, y), max(0, round(200 * (1 - (y / S - lamp) / 0.11))))
    page.paste((47, 224, 200, 255), (0, 0), glow.resize((S, S)))
    img.paste(page, (0, 0), sheet)

    bar = rounded((0.205, lamp - 0.016, 0.795, lamp + 0.016), 0.016)
    halo = Image.new("RGBA", (S, S), (47, 224, 200, 0))
    halo.putalpha(bar.filter(ImageFilter.GaussianBlur(0.018 * S)))
    img.alpha_composite(halo)
    img.paste((150, 255, 238, 255), (0, 0), bar)
    return img


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    big = draw()
    sizes = {n: big.resize((n, n), Image.LANCZOS) for n in (16, 32, 48, 64, 128, 256, 512, 1024)}
    sizes[512].save(OUT / "printerrevived.png")
    sizes[256].save(OUT / "printerrevived.ico", sizes=[(n, n) for n in (16, 32, 48, 64, 128, 256)],
                    append_images=[sizes[n] for n in (16, 32, 48, 64, 128)])
    with tempfile.TemporaryDirectory() as tmp:
        iconset = pathlib.Path(tmp) / "printerrevived.iconset"
        iconset.mkdir()
        for n in (16, 32, 128, 256, 512):
            sizes[n].save(iconset / f"icon_{n}x{n}.png")
            sizes[n * 2].save(iconset / f"icon_{n}x{n}@2x.png")
        subprocess.run(["iconutil", "-c", "icns", iconset, "-o", OUT / "printerrevived.icns"], check=True)


main()
