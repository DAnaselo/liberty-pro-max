#!/bin/bash
# Profile-guided build of the lifted + native code (RECOMP_PGO):
# 1. Configures and builds an isolated instrumented tree (out/build/pgo-gen)
#    without mutating out/build/release.
# 2. Runs a deterministic training session (fails if no profile data or zero
#    counters are flushed).
# 3. Merges counts into out/pgo/gtaiv.profdata with compiler + manifest metadata
#    so stale profiles are detected.
# 4. Configures and builds an isolated PGO-optimized tree (out/build/pgo-use).
set -euo pipefail
P=$(cd "$(dirname "$0")/.." && pwd)
[ -f "$P/tools/local.env" ] && . "$P/tools/local.env"
GAME_DIR="${GTAIV_GAME_DIR:-$P/run/game}"
[ -f "$GAME_DIR/GTAIV.exe" ] || { echo "pgo: GTAIV.exe not found in $GAME_DIR (set GTAIV_GAME_DIR)"; exit 1; }

WORK="${GTAIV_PGO_WORK:-$P/out/pgo}"
GEN_DIR="$P/out/build/pgo-gen"
USE_DIR="$P/out/build/pgo-use"
DATA_DIR="${GTAIV_PGO_DATA:-$P/run/mac/data}"
INPUT_FILE="${GTAIV_PGO_INPUT:-$P/run/mac/input-walk-slow.txt}"
TRAIN_SECS="${GTAIV_PGO_SECS:-180}"

mkdir -p "$WORK/raw" "$WORK/logs"
rm -f "$WORK"/raw/*.profraw

cd "$P"
echo "pgo: configuring instrumented build in $GEN_DIR"
cmake -G Ninja -B "$GEN_DIR" -DCMAKE_BUILD_TYPE=RelWithDebInfo \
  -DRECOMP_LTO=ON -DRECOMP_SSE_HOST=ON -DRECOMP_PGO=generate > "$WORK/logs/cfg-gen.log"
nice -n 10 cmake --build "$GEN_DIR" --target gtaiv > "$WORK/logs/build-gen.log"

echo "pgo: running training session (${TRAIN_SECS}s)"
train_args=(--no-launcher --game-dir "$GAME_DIR")
train_env=(
  LLVM_PROFILE_FILE="$WORK/raw/gtaiv-%p.profraw"
  SDL_AUDIODRIVER=dummy
  GTAIV_BACKGROUND=1
  GTAIV_VSYNC=0
  GTAIV_GFX=metal
  GTAIV_SKIP_INTRO=1
  GTAIV_CONTINUE=1
  XDG_DATA_HOME="$DATA_DIR"
)
if [ -f "$INPUT_FILE" ]; then
  train_env+=(GTAIV_TEST_INPUT="$INPUT_FILE")
fi

set +e
env "${train_env[@]}" timeout -k 30 "$TRAIN_SECS" "$GEN_DIR/gtaiv" "${train_args[@]}" > "$WORK/logs/train.log" 2>&1
rc=$?
set -e
# timeout exits 124 when the bounded training window finishes; other non-zero
# codes indicate a crash or startup failure.
if [ "$rc" -ne 0 ] && [ "$rc" -ne 124 ]; then
  echo "pgo: training run failed with exit code $rc (see $WORK/logs/train.log)" >&2
  exit 1
fi

shopt -s nullglob
raws=("$WORK"/raw/*.profraw)
[ "${#raws[@]}" -gt 0 ] || { echo "pgo: no .profraw files produced (profile failed to flush)" >&2; exit 1; }

xcrun llvm-profdata merge -o "$WORK/gtaiv.profdata" "${raws[@]}"
summary=$(xcrun llvm-profdata show --topn=1 "$WORK/gtaiv.profdata")
echo "$summary" > "$WORK/profile-summary.txt"
max_count=$(printf '%s\n' "$summary" | awk '/Maximum function count:/ {print $4}')
if [ -z "$max_count" ] || [ "$max_count" = "0" ]; then
  echo "pgo: merged profile has zero counts — refusing to build with empty profile" >&2
  exit 1
fi

{
  printf 'compiler=%s\n' "$(xcrun clang++ --version | head -n 1)"
  printf 'manifest_sha256=%s\n' "$(shasum -a 256 "$P/manifest/gtaiv.manifest" "$P/manifest/native.list" | shasum -a 256 | awk '{print $1}')"
  printf 'git_head=%s\n' "$(git -C "$P" rev-parse --short HEAD 2>/dev/null || echo unknown)"
  printf 'max_count=%s\n' "$max_count"
} > "$WORK/gtaiv.profdata.meta"

echo "pgo: configuring PGO-optimized build in $USE_DIR (max_count=$max_count)"
cmake -G Ninja -B "$USE_DIR" -DCMAKE_BUILD_TYPE=RelWithDebInfo \
  -DRECOMP_LTO=ON -DRECOMP_SSE_HOST=ON -DRECOMP_PGO="$WORK/gtaiv.profdata" > "$WORK/logs/cfg-use.log"
nice -n 10 cmake --build "$USE_DIR" --target gtaiv gtaiv_bundle > "$WORK/logs/build-use.log"
echo "pgo: built $USE_DIR/Liberty Pro Max.app with $WORK/gtaiv.profdata"
