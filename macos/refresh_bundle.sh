#!/bin/sh
# Refresh Liberty Pro Max.app without relinking gtaiv (§2): compares source
# build-artifact SHA-256 digests against a manifest and verifies staged bundle
# members so only changed/missing/corrupted members are copied and re-signed,
# followed by strict bundle verification.
set -eu
app="$1"
exe="$2"
plist="$3"
icon="$4"
manifest="$5"
shift 5

mkdir -p "$app/Contents/MacOS" "$app/Contents/Frameworks"

prev_hash() {
  if [ -f "$manifest" ]; then
    awk -F= -v k="$1" '$1 == k { print $2; exit }' "$manifest"
  fi
}

file_hash() {
  shasum -a 256 "$1" | awk '{print $1}'
}

tmp_manifest="${manifest}.tmp.$$"
: > "$tmp_manifest"
trap 'rm -f "$tmp_manifest"' EXIT
changed=0

# Info.plist
h=$(file_hash "$plist")
dst="$app/Contents/Info.plist"
if [ ! -s "$dst" ] || [ "$(prev_hash Info.plist)" != "$h" ] || ! cmp -s "$plist" "$dst"; then
  cp -f "$plist" "$dst"
  changed=1
fi
printf 'Info.plist=%s\n' "$h" >> "$tmp_manifest"

# Main executable (compared by source digest so signing the staged copy does
# not force needless recopies on later refreshes).
h=$(file_hash "$exe")
dst="$app/Contents/MacOS/gtaiv"
if [ ! -s "$dst" ] || [ "$(prev_hash gtaiv)" != "$h" ]; then
  rm -f "$dst"
  cp "$exe" "$dst"
  changed=1
fi
printf 'gtaiv=%s\n' "$h" >> "$tmp_manifest"

# Runtime shared libraries: re-copy and re-sign ONLY changed, missing, or
# corrupted libraries.
for lib in "$@"; do
  base=$(basename "$lib")
  dst="$app/Contents/Frameworks/$base"
  h=$(file_hash "$lib")
  if [ ! -s "$dst" ] || [ "$(prev_hash "$base")" != "$h" ] || ! codesign --verify "$dst" 2>/dev/null; then
    rm -f "$dst"
    cp "$lib" "$dst"
    codesign --force --sign - "$dst" 2>/dev/null
    changed=1
  fi
  printf '%s=%s\n' "$base" "$h" >> "$tmp_manifest"
done

# Optional app icon
if [ -f "$icon" ]; then
  mkdir -p "$app/Contents/Resources"
  h=$(file_hash "$icon")
  dst="$app/Contents/Resources/AppIcon.icns"
  if [ ! -s "$dst" ] || [ "$(prev_hash AppIcon.icns)" != "$h" ] || ! cmp -s "$icon" "$dst"; then
    cp -f "$icon" "$dst"
    changed=1
  fi
  printf 'AppIcon.icns=%s\n' "$h" >> "$tmp_manifest"
fi

# Re-sign the outer bundle only when a member changed or the signature is
# missing/invalid, then verify strictly.
if [ "$changed" = 1 ] || [ ! -f "$app/Contents/_CodeSignature/CodeResources" ] ||
   ! codesign --verify --strict "$app" 2>/dev/null; then
  codesign --force --sign - "$app" 2>/dev/null
  codesign --verify --strict "$app"
fi

mv -f "$tmp_manifest" "$manifest"
trap - EXIT
