#!/bin/bash
# install.sh: build Liberty Pro Max from your own copy of GTA IV (PC 1.0.8.0)
# and put "Liberty Pro Max.app" in /Applications.
#   ./install.sh "/path/to/Grand Theft Auto IV"
# The game folder is remembered (tools/local.env); later runs, after a
# `git pull`, need no argument.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)

say() { printf '\n\033[1m==> %s\033[0m\n' "$*"; }
die() { printf '\n\033[31merror:\033[0m %s\n' "$*" >&2; exit 1; }

# Use the self-contained Builder kit for an offline terminal installation.
if [ "${1:-}" = --offline ]; then
  [ "$#" -ge 3 ] || die 'usage: ./install.sh --offline BUILDER.app GAME_FOLDER [--patch FILE] [--radio FILE] [--fusionfix ZIP]'
  builder="$2/Contents/MacOS/Builder"
  [ -x "$builder" ] || die "no Builder executable at $builder"
  shift 2
  exec "$builder" --build "$@"
fi

cd "$here"

[ "$(uname -s)" = Darwin ] || die "Liberty Pro Max builds on macOS."
[ "$(uname -m)" = arm64 ] || die "Liberty Pro Max needs a Mac with Apple silicon."
major=$(sw_vers -productVersion | cut -d. -f1)
[ "$major" -ge 15 ] || die "macOS 15 or newer is needed."

[ -f tools/local.env ] && . tools/local.env
if [ $# -ge 1 ]; then GTAIV_GAME_DIR=$(cd "$1" && pwd); fi
[ -n "${GTAIV_GAME_DIR:-}" ] || die "give the game folder (the one with GTAIV.exe): ./install.sh \"/path/to/Grand Theft Auto IV\""
[ -f "$GTAIV_GAME_DIR/GTAIV.exe" ] || die "no GTAIV.exe in $GTAIV_GAME_DIR"
[ "$(shasum -a 256 "$GTAIV_GAME_DIR/GTAIV.exe" | cut -d' ' -f1)" = 3d90e7c516fa450ca002e5031e62c0f66b404590f33e6cc9793b0da4fffbfd0f ] ||
  die "$GTAIV_GAME_DIR/GTAIV.exe is not Rockstar's GTAIV.exe 1.0.8.0, the only version supported"
printf 'GTAIV_GAME_DIR=%q\n' "$GTAIV_GAME_DIR" > tools/local.env
export GTAIV_GAME_DIR

say "Build tools"
xcode-select -p >/dev/null 2>&1 || die "install the Xcode Command Line Tools first: xcode-select --install"
command -v brew >/dev/null 2>&1 || die "install Homebrew first: https://brew.sh"
brew install cmake ninja sdl3 ffmpeg llvm@22 glslang spirv-cross python

say "x86recomp"
read -r pin_ref pin_sha pin_repo < X86RECOMP || true
pin_ref="${X86RECOMP_REF:-${pin_ref:-liberty}}"
pin_repo="${X86RECOMP_REPO:-${pin_repo:-https://github.com/Awis13/x86recomp}}"
if [ "${X86RECOMP_SKIP_FETCH:-0}" != 1 ]; then
  if [ ! -d vendor/x86recomp/.git ]; then
    git clone --branch "$pin_ref" "$pin_repo" vendor/x86recomp
  fi
  git -C vendor/x86recomp fetch --quiet "$pin_repo" "$pin_ref"
  git -C vendor/x86recomp cat-file -e "${pin_sha}^{commit}" 2>/dev/null ||
    die "x86recomp commit $pin_sha not found on $pin_repo ($pin_ref)"
  git -C vendor/x86recomp checkout --quiet "$pin_sha"
fi

say "Lifter (first build)"
cmake --preset release >/dev/null
cmake --build --preset release --target recomp_lift

say "The game's code, from your GTAIV.exe"
tools/lift.sh

say "The app's icon, from the game's own logo"
icon=out/icons/AppIcon.icns
if ! { python3 -m venv out/venv && out/venv/bin/pip -q install pillow &&
       out/venv/bin/python -I tools/make_ios_icon.py "$GTAIV_GAME_DIR" out/icons --mac; }; then
  echo "No icon could be made from the game's files: the app has the standard one."
fi

say "The game"
cmake --preset release >/dev/null
cmake --build --preset release

say "Installing to /Applications"
app="out/build/release/Liberty Pro Max.app"
[ -d "$app" ] || die "the build made no app: $app"
codesign --verify --strict "$app" || die "built app bundle failed signature verification: $app"
staged="/Applications/.Liberty Pro Max.app.staging.$$"
trap 'rm -rf "$staged"' EXIT
rm -rf "$staged"
ditto "$app" "$staged"
if [ -f "$icon" ]; then
  mkdir -p "$staged/Contents/Resources"
  if [ ! -f "$staged/Contents/Resources/AppIcon.icns" ] || ! cmp -s "$icon" "$staged/Contents/Resources/AppIcon.icns"; then
    cp -f "$icon" "$staged/Contents/Resources/AppIcon.icns"
    codesign --force --sign - "$staged" >/dev/null 2>&1
  fi
fi
codesign --verify --strict "$staged" || die "staged app bundle failed signature verification"
rm -rf "/Applications/Liberty Pro Max.app"
mv "$staged" "/Applications/Liberty Pro Max.app"
trap - EXIT

say "Done"
cat <<EOF
Open "Liberty Pro Max" from Applications (or Launchpad), pick the game
folder in the launcher if asked, and press Play.

Game folder: $GTAIV_GAME_DIR
Saves and settings: ~/Library/Application Support/gtaiv
Log: ~/Library/Logs/gtaiv.log
EOF
