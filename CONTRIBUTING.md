# Contributing to PrinterRevived

Thank you for helping keep old scanners out of the bin.

## The most useful thing: try your scanner

Install PrinterRevived, scan a page, and fill in the
[scanner report](https://github.com/ilhamfadheel/printerrevived/issues/new?template=scanner-report.yml). "It works" is as useful as
"it doesn't". Please don't attach scans of anything private.

## Working on the code

You need an Apple Silicon Mac with macOS 15, or Windows x64, and the [Blood](https://blood-lang.org) compiler **0.0.23**
exactly. On a Mac you also need the Xcode command-line tools and Python 3. No scanner is needed.

```bash
cd app
blood pkg fetch      # once
blood test
blood check
```

On a Mac:

```bash
make printerrevived                                          # build/PrinterRevived.app
build/PrinterRevived.app/Contents/MacOS/PrinterRevived --demo        # the real window with a pretend scanner
build/PrinterRevived.app/Contents/MacOS/PrinterRevived --self-test out   # a whole session; pictures and files land in out/
make pkg                                             # the installer, build/PrinterRevived-macOS.pkg
```

Before you push, run `bash tools/check.sh` (it also needs [uv](https://docs.astral.sh/uv/)). It builds the Mac installer from
nothing and runs every check that needs no scanner.

On Windows, follow the steps in [`.github/workflows/app.yml`](.github/workflows/app.yml).

## How the code is laid out

- `app/state.blood` holds what the window shows and how it reacts. It touches no files and no scanner, so test here first.
- `app/view.blood` draws it. `app/main.blood` carries out what the state asks for.
- `app/mcp.blood` offers the same scanner to AI agents, and `app/print.blood` prints for them. Check both with
  `python3 tools/check-mcp.py build/PrinterRevived.app/Contents/MacOS/PrinterRevived --cups`; it needs no scanner or printer.
- `app/job.blood` runs a helper program and follows the file it writes. macOS uses `src/hpscan.c`, Windows
  `app/native/wia.c`, the demo `app/sim.blood`. All three take the same arguments and return the same exit codes.

## Pull requests

- One change per pull request, with a test when behaviour changes.
- If the window looks different, add a picture; `--self-test` makes them.
- Say what you tested on: a real scanner (which one), or the pretend one.
- For anything large, open an issue first so nobody wastes a weekend.

## Releasing

GitHub builds and tests both installers for every pull request that touches the app, and again when it is merged. To
publish them as a new version, let the pull request also:

1. change `VERSION` in `app/main.blood`, for example to `1.0.1`;
2. add `packaging/release-notes/1.0.1.md`, which becomes the text of the release.

Merging it publishes the release once both installers have passed, and the download links on the website then give the new
version. Without a new `VERSION`, nothing is published.

GitHub sometimes has no free Mac and cancels that job after 15 minutes. It is asked again up to three times by
[`retry-mac.yml`](.github/workflows/retry-mac.yml); after that, open the run and choose **Re-run failed jobs**.

Contributions are accepted under the project's license, GPL 2.0. Be kind; see the [code of conduct](CODE_OF_CONDUCT.md).
