#!/bin/sh
# Checks that an installed Mac app really has its icon, and saves the picture the app carries.
#   sh tools/check-icon.sh /Applications/PrinterRevived.app OUTDIR
set -eu
app=$1; out=$2; mkdir -p "$out"
name=$(/usr/libexec/PlistBuddy -c "Print CFBundleIconFile" "$app/Contents/Info.plist")
icon="$app/Contents/Resources/${name%.icns}.icns"
test -s "$icon" || { echo "the app names an icon that is not there: $icon"; exit 1; }
set_dir=$(mktemp -d)/app.iconset
iconutil -c iconset "$icon" -o "$set_dir"
for f in icon_16x16.png icon_32x32.png icon_128x128.png icon_256x256.png icon_512x512.png icon_512x512@2x.png; do
    test -s "$set_dir/$f" || { echo "size missing: $f"; exit 1; }
done
cp "$set_dir/icon_256x256.png" "$out/icon-mac.png"
echo "icon ok: $icon"
