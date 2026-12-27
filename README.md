# PrinterRevived

**Scan with your old USB HP scanner on today's Macs and Windows PCs.** No Wi-Fi, no account, no upload.

[**Website**](https://ilhamfadheel.github.io/printerrevived/) · [**Download for Mac**](https://github.com/ilhamfadheel/printerrevived/releases/latest/download/PrinterRevived-macOS.pkg) · [**Download for Windows**](https://github.com/ilhamfadheel/printerrevived/releases/latest/download/PrinterRevived-Setup-x64.exe)

![PrinterRevived with two scanned pages](docs/printerrevived.png)

## Why this exists

I have an HP Deskjet F2410. The glass is fine, the lamp is fine, the motor is fine. The only thing that died was the
software, because HP moved on and left its old scanners behind. Throwing away a working machine over a missing app is a
waste, so I built the app.

PrinterRevived is for scanners that only have a USB cable: no Wi-Fi, no network, no phone app.

## What it does

- The page appears in the window while the lamp is still moving. Nothing is saved until you say so.
- Rotate pages, whiten the paper, put pages in order.
- Save everything as one PDF, or as JPEG, PNG or TIFF.
- Color, gray, or black and white, from 75 to 600 dpi.
- Let an AI agent scan and print for you, through MCP.

## Will mine work?

| System | Needs | Scans with | Tried on real hardware |
|---|---|---|---|
| Mac | Apple Silicon, macOS 15 or later | the open-source HP drivers that come with PrinterRevived | HP Deskjet F2400 series |
| Windows | Windows 10 or 11, 64-bit Intel or AMD | the scanner's own Windows (WIA) driver, which must be installed | nothing yet, only a pretend scanner |

On a Mac, the driver covers [about 1,000 scanner models](https://ilhamfadheel.github.io/printerrevived/scanners/), mostly DeskJet,
OfficeJet, Photosmart and PSC. They should work, but almost none have been tried yet.
**[Tell us how yours went](https://github.com/ilhamfadheel/printerrevived/issues/new?template=scanner-report.yml)**, good or bad.

Not supported: scanners that only connect over a network, and models that need HP's closed plugin. Intel Macs and
macOS 14 or earlier get the older, simpler HP Scan app from the same package.

## Opening it the first time

PrinterRevived is not signed, so your computer will warn you.

- **Mac:** open the file and click **Done**. Then go to System Settings → Privacy & Security and click **Open Anyway**.
- **Windows:** click **More info**, then **Run anyway**.

To remove it on a Mac, run `sudo /Library/Printers/HPLIP/uninstall.sh`. On Windows, use Settings → Apps.

## Use it from an AI agent

PrinterRevived has an MCP server built in. In Claude Code on a Mac:

```bash
claude mcp add --scope user printerrevived -- /Applications/PrinterRevived.app/Contents/MacOS/PrinterRevived --mcp
```

[docs/agents.md](docs/agents.md) covers other apps, Windows, and what an agent can and cannot do.

## Contributing

Reports about real scanners, bug fixes and translations are all welcome. You don't need a scanner to work on the app: it
has a pretend one built in. Start with [CONTRIBUTING.md](CONTRIBUTING.md).

- [`app/`](app) is the app, written in [Blood](https://blood-lang.org) 0.0.23
- [`src/hpscan.c`](src/hpscan.c) and [`app/native/wia.c`](app/native/wia.c) talk to the scanner on macOS and Windows
- [`docs/mac-drivers.md`](docs/mac-drivers.md) explains the Mac drivers, printing, and signing
- [`site/`](site) is the website

## Credits and license

The Mac drivers come from HP's open-source [HPLIP](https://developers.hp.com/hp-linux-imaging-and-printing) project,
brought to macOS by [Nibble Smart Home](https://github.com/Nibble-Smart-Home-d-o-o/hp-legacy-printers-macos). PrinterRevived
started from their work and keeps its history.

PrinterRevived is free software under the [GNU GPL 2.0](LICENSE). It is an independent project, not made, endorsed or supported by
HP Inc. HP, DeskJet, OfficeJet, Photosmart, ENVY and LaserJet are trademarks of HP Inc. or its affiliates.
