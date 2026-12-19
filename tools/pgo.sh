#!/bin/bash
# Profile-guided build of the lifted + native code (RECOMP_PGO):
# 1. Configures and builds an isolated instrumented tree (out/build/pgo-gen)
#    without mutating out/build/release.
# 2. Runs a verified training session (requires placement/scene completion and
#    an orderly WM_CLOSE / ExitProcess(0) exit so PGO counters flush cleanly;
#    does not treat a hard timeout as success).
# 3. Merges counts into a content-addressed filename (gtaiv.<sha12>.profdata)
#    so Ninja/CMake recompile both native and lifted objects whenever training
#    data changes and reuse objects when data is unchanged.
# 4. Configures and builds an isolated PGO-optimized tree (out/build/pgo-use)
#    with stale-profile warnings enabled.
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
BENCH_SCENE="${GTAIV_PGO_BENCH:--421.9,1494,18.9,90,13,1}"
TRAIN_SECS="${GTAIV_PGO_SECS:-180}"
START_TIMEOUT="${GTAIV_PGO_START_TIMEOUT:-300}"

mkdir -p "$WORK/raw" "$WORK/logs"
rm -f "$WORK"/raw/*.profraw

compiler_ver=$(xcrun clang++ --version | head -n 1)
manifest_sha=$(shasum -a 256 "$P/manifest/gtaiv.manifest" "$P/manifest/native.list" | shasum -a 256 | awk '{print $1}')
if [ -f "$WORK/latest.profdata.meta" ]; then
  prev_compiler=$(awk -F= '$1=="compiler"{print substr($0,10)}' "$WORK/latest.profdata.meta" || true)
  prev_manifest=$(awk -F= '$1=="manifest_sha256"{print $2}' "$WORK/latest.profdata.meta" || true)
  if [ "$prev_compiler" != "$compiler_ver" ] || [ "$prev_manifest" != "$manifest_sha" ]; then
    echo "pgo: notice: prior profile metadata differs (compiler or manifest changed); retraining fresh profile"
  fi
fi

cd "$P"
echo "pgo: configuring instrumented build in $GEN_DIR"
cmake -G Ninja -B "$GEN_DIR" -DCMAKE_BUILD_TYPE=RelWithDebInfo \
  -DRECOMP_LTO=ON -DRECOMP_SSE_HOST=ON -DRECOMP_PGO=generate > "$WORK/logs/cfg-gen.log"
nice -n 10 cmake --build "$GEN_DIR" --target gtaiv > "$WORK/logs/build-gen.log"

echo "pgo: running training session (${TRAIN_SECS}s after scene/placement)"
train_args=(--no-launcher --game-dir "$GAME_DIR")
train_env=(
  LLVM_PROFILE_FILE="$WORK/raw/gtaiv-%p.profraw"
  SDL_AUDIODRIVER=dummy
  GTAIV_HIDDEN=1
  GTAIV_BACKGROUND=1
  RECOMP_AUDIO_MUTE=1
  GTAIV_SAVE_SYNC=0
  GTAIV_VSYNC=0
  GTAIV_GFX=metal
  GTAIV_SKIP_INTRO=1
  GTAIV_CONTINUE=1
  GTAIV_LOAD_LOG=1
  XDG_DATA_HOME="$DATA_DIR"
)
if [ -f "$INPUT_FILE" ]; then
  train_env+=(GTAIV_TEST_INPUT="$INPUT_FILE")
  echo "pgo: using input route $INPUT_FILE"
else
  train_env+=(GTAIV_BENCH="$BENCH_SCENE")
  echo "pgo: input route absent; using fixed street benchmark ($BENCH_SCENE)"
fi

train_log="$WORK/logs/train.log"
: > "$train_log"
env "${train_env[@]}" "$GEN_DIR/gtaiv" "${train_args[@]}" > "$train_log" 2>&1 &
train_pid=$!

launch_t=$(date +%s)
scene_t=
timed_out=0
while kill -0 "$train_pid" 2>/dev/null; do
  sleep 1
  now=$(date +%s)
  if [ -z "$scene_t" ]; then
    if grep -qE "gtaiv: bench: player placed|gfx: first scene" "$train_log"; then
      scene_t=$now
      echo "pgo: scene active after $((now - launch_t))s; recording for ${TRAIN_SECS}s"
    elif [ $((now - launch_t)) -ge "$START_TIMEOUT" ]; then
      echo "pgo: training never reached placement/first scene in ${START_TIMEOUT}s" >&2
      timed_out=1
      break
    fi
  elif [ $((now - scene_t)) -ge "$TRAIN_SECS" ]; then
    echo "pgo: training window complete; requesting orderly exit (SIGTERM -> WM_CLOSE)"
    kill -TERM "$train_pid" 2>/dev/null || true
    for _ in $(seq 1 60); do
      kill -0 "$train_pid" 2>/dev/null || break
      sleep 0.5
    done
    if kill -0 "$train_pid" 2>/dev/null; then
      echo "pgo: training process ignored SIGTERM and failed to flush cleanly; killing" >&2
      kill -KILL "$train_pid" 2>/dev/null || true
      timed_out=1
    fi
    break
  fi
done

set +e
wait "$train_pid"
rc=$?
set -e

if [ "$timed_out" -ne 0 ]; then
  echo "pgo: aborting due to incomplete/unclean training run (see $train_log)" >&2
  exit 1
fi
if [ -z "$scene_t" ]; then
  echo "pgo: training exited (code $rc) before reaching placement or first scene (see $train_log)" >&2
  exit 1
fi
if [ "$rc" -ne 0 ]; then
  echo "pgo: training run exited with non-zero status $rc (see $train_log)" >&2
  exit 1
fi

shopt -s nullglob
raws=("$WORK"/raw/*.profraw)
[ "${#raws[@]}" -gt 0 ] || { echo "pgo: no .profraw files produced (profile failed to flush)" >&2; exit 1; }

tmp_prof="$WORK/gtaiv.merged.profdata.tmp"
xcrun llvm-profdata merge -o "$tmp_prof" "${raws[@]}"
summary=$(xcrun llvm-profdata show --topn=1 "$tmp_prof")
echo "$summary" > "$WORK/profile-summary.txt"
max_count=$(printf '%s\n' "$summary" | awk '/Maximum function count:/ {print $4}')
if [ -z "$max_count" ] || [ "$max_count" = "0" ]; then
  rm -f "$tmp_prof"
  echo "pgo: merged profile has zero counts — refusing to build with empty profile" >&2
  exit 1
fi

# Content-addressed profile filename forces Ninja/CMake to recompile native and
# lifted objects whenever training data changes, while reusing objects if the
# merged profile is byte-for-byte identical.
prof_sha=$(shasum -a 256 "$tmp_prof" | awk '{print $1}')
prof_short=${prof_sha:0:12}
prof_path="$WORK/gtaiv.${prof_short}.profdata"
mv -f "$tmp_prof" "$prof_path"

{
  printf 'profile=%s\n' "$prof_path"
  printf 'profile_sha256=%s\n' "$prof_sha"
  printf 'compiler=%s\n' "$compiler_ver"
  printf 'manifest_sha256=%s\n' "$manifest_sha"
  printf 'git_head=%s\n' "$(git -C "$P" rev-parse --short HEAD 2>/dev/null || echo unknown)"
  printf 'max_count=%s\n' "$max_count"
} > "$WORK/latest.profdata.meta"

echo "pgo: configuring PGO-optimized build in $USE_DIR ($prof_path, max_count=$max_count)"
cmake -G Ninja -B "$USE_DIR" -DCMAKE_BUILD_TYPE=RelWithDebInfo \
  -DRECOMP_LTO=ON -DRECOMP_SSE_HOST=ON -DRECOMP_PGO="$prof_path" > "$WORK/logs/cfg-use.log"
nice -n 10 cmake --build "$USE_DIR" --target gtaiv gtaiv_bundle > "$WORK/logs/build-use.log"
echo "pgo: built $USE_DIR/Liberty Pro Max.app with $prof_path"
