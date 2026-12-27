#!/bin/sh
# Uses the installed Mac app like a person would: real window, real clicks, pictures of the
# desktop. Needs permission to control the screen; CI has it.
#   sh tools/click-through.sh /Applications/PrinterRevived.app OUTDIR
set -eu
app=$1; out=$2; mkdir -p "$out"
open -n "$app" --args --demo
sleep 6
pid=$(pgrep -f "PrinterRevived --demo" | head -1)
ui() { osascript -e "tell application \"System Events\" to tell (first process whose unix id is $pid) to $1"; }
ui "set frontmost to true"
ui "set position of window 1 to {20, 40}"
set -- $(ui "get size of window 1" | tr -d ,)
w=$1; bar=$(($2 - 800 + 28))   # PrinterRevived leaves 28 points for the title bar
click() { osascript -e "tell application \"System Events\" to click at {$((20 + w - $1)), $((40 + bar + $2))}" >/dev/null; sleep 1; }
echo "window ${w} wide, title bar $bar"
screencapture -x "$out/desktop-1-ready.png"
click 142 325; screencapture -x "$out/desktop-2-scanning.png"   # Scan
sleep 12; screencapture -x "$out/desktop-3-page.png"
ui 'click button 1 of window 1' >/dev/null; sleep 2; screencapture -x "$out/desktop-4-closing.png"
kill -0 "$pid" || { echo "closed without asking about the unsaved page"; exit 1; }
echo "asks before closing with an unsaved page"
click 85 477                                                    # Close
sleep 3
if kill -0 "$pid" 2>/dev/null; then screencapture -x "$out/desktop-5-stuck.png"; echo "did not close"; exit 1; fi
echo "closed"
