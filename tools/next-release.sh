#!/bin/bash
# Prints the app's version, and whether merging it into main would publish a new release:
#   version=1.0.1
#   new=true
# Fails when a new version has no release notes.
set -euo pipefail
cd "$(dirname "$0")/.."
version=$(sed -n 's/^pub const VERSION: str = "\([0-9][0-9.]*\)"$/\1/p' app/main.blood)
[ -n "$version" ] || { echo "No VERSION found in app/main.blood" >&2; exit 1; }
found=0
git ls-remote --exit-code --tags https://github.com/ilhamfadheel/printerrevived "refs/tags/v$version" >/dev/null || found=$?
case $found in
    0) new=false ;;
    2) new=true ;;
    *) echo "Could not ask GitHub which versions are released" >&2; exit 1 ;;
esac
if [ $new = true ] && [ ! -s "packaging/release-notes/$version.md" ]; then
    echo "Version $version is new. Write packaging/release-notes/$version.md first." >&2
    exit 1
fi
echo "version=$version"
echo "new=$new"
