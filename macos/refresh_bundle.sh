#!/bin/sh
# Refresh Liberty Pro Max.app without relinking gtaiv (§2): stages changed
# executable, runtime dylibs, Info.plist and optional icon, re-signing only
# updated dylibs and the bundle.
set -eu
app="$1"
exe="$2"
plist="$3"
icon="$4"
shift 4

mkdir -p "$app/Contents/MacOS" "$app/Contents/Frameworks"
if [ ! -f "$app/Contents/Info.plist" ] || ! cmp -s "$plist" "$app/Contents/Info.plist"; then
  cp -f "$plist" "$app/Contents/Info.plist"
fi
if [ ! -f "$app/Contents/MacOS/gtaiv" ] || ! cmp -s "$exe" "$app/Contents/MacOS/gtaiv"; then
  rm -f "$app/Contents/MacOS/gtaiv"
  cp "$exe" "$app/Contents/MacOS/gtaiv"
fi
for lib in "$@"; do
  base=$(basename "$lib")
  dst="$app/Contents/Frameworks/$base"
  if [ ! -f "$dst" ] || ! cmp -s "$lib" "$dst"; then
    rm -f "$dst"
    cp "$lib" "$dst"
    codesign --force --sign - "$dst"
  fi
done
if [ -f "$icon" ]; then
  mkdir -p "$app/Contents/Resources"
  if [ ! -f "$app/Contents/Resources/AppIcon.icns" ] || ! cmp -s "$icon" "$app/Contents/Resources/AppIcon.icns"; then
    cp -f "$icon" "$app/Contents/Resources/AppIcon.icns"
  fi
fi
codesign --force --sign - "$app"
