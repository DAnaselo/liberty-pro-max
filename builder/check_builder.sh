#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/.."

checks=$(mktemp -d)
trap 'rm -rf "$checks"' EXIT

compile_check() {
  local name=$1 source
  local output=${2:-$checks/$name}
  local extra=("${@:3}")
  local sources=()
  for source in builder/Sources/*.swift; do
    [[ $source == builder/Sources/App.swift ]] || sources+=("$source")
  done
  xcrun swiftc -warnings-as-errors -swift-version 5 -parse-as-library \
    ${extra[@]+"${extra[@]}"} "${sources[@]}" "builder/Checks/$name.swift" -o "$output"
}

case "${1:-}" in
  "")
    # §16: Compile all Builder checks in parallel across available cores.
    all_checks=(GameInputCheck RadioRestorationCheck ToolsAdviceCheck IconCheck BuildCacheCheck SteamLibraryCheck)
    pids=()
    for c in "${all_checks[@]}"; do
      compile_check "$c" &
      pids+=($!)
    done
    for pid in "${pids[@]}"; do
      wait "$pid"
    done
    for c in "${all_checks[@]}"; do
      "$checks/$c"
    done
    ;;
  game)
    shift
    if [[ $# == 0 ]]; then
      compile_check GameInputCheck
      "$checks/GameInputCheck"
    else
      app="$checks/GameInputCheck.app"
      mkdir -p "$app/Contents/MacOS" "$app/Contents/Resources"
      cp builder/Info.plist "$app/Contents/Info.plist"
      builder/bundle_7zz.sh "$app/Contents/Resources"
      compile_check GameInputCheck "$app/Contents/MacOS/Builder"
      "$app/Contents/MacOS/Builder" "$@"
    fi
    ;;
  radio)
    shift
    if [[ $# == 0 ]]; then
      compile_check RadioRestorationCheck
      "$checks/RadioRestorationCheck"
    else
      app="$checks/RadioRestorationCheck.app"
      mkdir -p "$app/Contents/MacOS" "$app/Contents/Resources"
      cp builder/Info.plist "$app/Contents/Info.plist"
      builder/bundle_7zz.sh "$app/Contents/Resources"
      compile_check RadioRestorationCheck "$app/Contents/MacOS/Builder"
      "$app/Contents/MacOS/Builder" "$@"
    fi
    ;;
  icon)
    shift
    compile_check IconCheck "$checks/IconCheck" -O
    "$checks/IconCheck" "$@"
    ;;
  tools)
    compile_check ToolsAdviceCheck
    "$checks/ToolsAdviceCheck"
    ;;
  cache)
    compile_check BuildCacheCheck
    "$checks/BuildCacheCheck"
    ;;
  *)
    echo "Usage: builder/check_builder.sh [game PATCH_8 [GAME_FOLDER] | radio RADIO_RESTORATION_RAR | icon GAME_FOLDER REFERENCE_ICONS | tools | cache]" >&2
    exit 2
    ;;
esac
