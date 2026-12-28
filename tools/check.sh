#!/bin/bash
# Run this before every push: bash tools/check.sh
#
# It checks the workflows, then builds and tests the Mac installer from nothing on this Mac, with the
# same steps as the macOS job in .github/workflows/app.yml. GitHub sometimes has no Mac to spare, so this
# finds mistakes sooner. Needs the Blood compiler, uv and Xcode's tools.
# Nothing is installed, scanned or printed. The Windows installer can only be built by GitHub.
set -euo pipefail
cd "$(dirname "$0")/.."
APP=build/PrinterRevived.app
BIN=$APP/Contents/MacOS/PrinterRevived
PKG=build/PrinterRevived-macOS.pkg
step() { printf '\n== %s\n' "$*"; }
stop() { echo "FAILED: $*"; exit 1; }

step "Workflows"
uvx --from actionlint-py actionlint
for f in tools/*.sh packaging/*.sh packaging/scripts/*; do sh -n "$f" || bash -n "$f"; done

step "Version"
bash tools/next-release.sh

step "Unit tests"
(cd app && blood pkg fetch && blood check && blood test)

step "Installer, built from nothing"
mkdir -p build && rm -rf build
make pkg -j8 >"${TMPDIR:-/tmp}/printerrevived-make.log" 2>&1 || { tail -30 "${TMPDIR:-/tmp}/printerrevived-make.log"; stop "make pkg"; }

step "A whole session with the pretend scanner"
export SCANAPP_SIM_IMAGE="$PWD/docs/color-scan-after-fix.jpg"
"$BIN" --self-test "$PWD/build/session"
"$BIN" --self-test "$PWD/build/session-small" small
[ "$(stat -f %Lp build/session/scan.pdf)" = 644 ] || stop "saved files are not readable by others"
unset SCANAPP_SIM_IMAGE

step "As an AI agent would"
python3 tools/check-mcp.py "$BIN" --cups

step "What is inside the installer"
IN=$(mktemp -d)/pkg
pkgutil --expand-full "$PKG" "$IN"
ROOT=$(dirname "$(find "$IN" -type d -name Applications | head -1)")
IAPP=$ROOT/Applications/PrinterRevived.app
codesign --verify --strict "$IAPP"
sh tools/check-icon.sh "$IAPP" build/session
cmp "$BIN" "$IAPP/Contents/MacOS/PrinterRevived" || stop "the installer holds another build of the app"
for f in Library/Printers/HPLIP/bin/hpscan Library/Printers/HPLIP/filter/hpcups Library/Printers/HPLIP/lib/libsane-hpaio.so Library/Printers/HPLIP/uninstall.sh "Applications/HP Scan.app"; do
    [ -e "$ROOT/$f" ] || stop "missing from the installer: $f"
done
MIN=$(otool -l "$IAPP/Contents/MacOS/PrinterRevived" | awk '/minos/ {print $2; exit}')
[ "${MIN%%.*}" -le 15 ] || stop "the app needs macOS $MIN, but the website promises 15"
if otool -L "$IAPP/Contents/MacOS/PrinterRevived" "$ROOT/Library/Printers/HPLIP/bin/hpscan" "$ROOT/Library/Printers/HPLIP/lib/libsane-hpaio.so" | grep "^	" | grep -v "^	/usr/lib/\|^	/System/\|libsane-hpaio.so"; then
    stop "it needs a library that other Macs do not have"
fi
echo "ok: needs macOS $MIN, nothing else"

printf '\nAll good. Safe to push. Installer: %s\n' "$PKG"
