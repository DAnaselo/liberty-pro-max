#include <algorithm>
#include <cstdint>
#include <cstdio>

#include "main_pacer.h"

namespace {

int g_fail = 0;

#define CHECK(cond, msg)                                              \
  do {                                                                \
    if (!(cond)) {                                                    \
      std::fprintf(stderr, "FAIL (%s:%d): %s\n", __FILE__, __LINE__, msg); \
      g_fail++;                                                       \
    }                                                                 \
  } while (0)

constexpr uint64_t kMs = 1'000'000ull;

// 60 Hz (16.67 ms period), 2.5 ms main work -> should sleep ~10.17 ms leaving 4.0 ms margin.
void Test60HzSteady() {
  gtaiv::MainThreadPacer p;
  const uint64_t period = 16'667'000ull;
  const uint64_t work = 2'500'000ull;
  uint64_t t = 100 * kMs;
  uint64_t last_sleep = 0;
  for (int f = 0; f < 16; f++) {
    const uint64_t t_enter = t + work;
    const uint64_t t_exit = (f == 0) ? (t_enter + 14 * kMs) : (p.last_exit_ns + period);
    last_sleep = p.ComputeSleepNs(t_enter, t_exit, t_exit, false);
    t = t_exit + last_sleep;
    p.NoteWake(t);
  }
  // 16.667 - 2.5 - 4.0 = 10.167 ms
  CHECK(last_sleep >= 9'500'000ull && last_sleep <= 10'500'000ull,
        "60 Hz steady state sleep should be ~10.17 ms");
}

// 120 Hz (8.33 ms period), 2.0 ms main work -> safety 2.5 ms -> sleep ~3.83 ms.
void Test120HzSteady() {
  gtaiv::MainThreadPacer p;
  const uint64_t period = 8'333'000ull;
  const uint64_t work = 2'000'000ull;
  uint64_t t = 100 * kMs;
  uint64_t last_sleep = 0;
  for (int f = 0; f < 12; f++) {
    const uint64_t t_enter = t + work;
    const uint64_t t_exit = (f == 0) ? (t_enter + 6 * kMs) : (p.last_exit_ns + period);
    last_sleep = p.ComputeSleepNs(t_enter, t_exit, t_exit, false);
    t = t_exit + last_sleep;
    p.NoteWake(t);
  }
  CHECK(last_sleep >= 3'300'000ull && last_sleep <= 4'200'000ull,
        "120 Hz steady state sleep should be ~3.83 ms");
}

// CPU-bound (barely waiting in 008A1860) -> must return 0 sleep (no FPS loss).
void TestCpuBound() {
  gtaiv::MainThreadPacer p;
  const uint64_t work = 15'800'000ull;
  uint64_t t = 100 * kMs;
  for (int f = 0; f < 12; f++) {
    const uint64_t t_enter = t + work;
    const uint64_t t_exit = t_enter + 200'000ull;  // 0.2 ms wait < 0.5 ms
    const uint64_t s = p.ComputeSleepNs(t_enter, t_exit, t_exit, false);
    CHECK(s == 0, "CPU-bound frames must never sleep");
    t = t_exit;
    p.NoteWake(t);
  }
}

// Fast attack on sudden CPU spike -> sleep drops immediately.
void TestSpikeFastAttack() {
  gtaiv::MainThreadPacer p;
  const uint64_t period = 16'667'000ull;
  uint64_t t = 100 * kMs;
  for (int f = 0; f < 10; f++) {
    const uint64_t t_enter = t + 2'500'000ull;
    const uint64_t t_exit = (f == 0) ? (t_enter + 14 * kMs) : (p.last_exit_ns + period);
    const uint64_t s = p.ComputeSleepNs(t_enter, t_exit, t_exit, false);
    t = t_exit + s;
    p.NoteWake(t);
  }
  // Sudden 13 ms spike on main thread
  const uint64_t t_enter = t + 13'000'000ull;
  const uint64_t t_exit = t_enter + 1'000'000ull;
  const uint64_t s = p.ComputeSleepNs(t_enter, t_exit, t_exit, false);
  CHECK(s == 0, "Sudden main-thread CPU spike must immediately cancel JIT sleep");
}

// Single-threaded mode and loading screens (>40 ms period) -> 0 sleep.
void TestSingleThreadedAndLoading() {
  gtaiv::MainThreadPacer p;
  const uint64_t period = 16'667'000ull;
  uint64_t t = 100 * kMs;
  for (int f = 0; f < 8; f++) {
    const uint64_t t_enter = t + 2 * kMs;
    const uint64_t t_exit = (f == 0) ? (t_enter + 14 * kMs) : (p.last_exit_ns + period);
    const uint64_t s = p.ComputeSleepNs(t_enter, t_exit, t_exit, true);
    CHECK(s == 0, "Single-threaded frames must never sleep");
    t = t_exit;
    p.NoteWake(t);
  }

  gtaiv::MainThreadPacer loading;
  t = 100 * kMs;
  for (int f = 0; f < 8; f++) {
    const uint64_t t_enter = t + 2 * kMs;
    const uint64_t t_exit = t_enter + 50 * kMs;  // 52 ms period > 40 ms
    const uint64_t s = loading.ComputeSleepNs(t_enter, t_exit, t_exit, false);
    CHECK(s == 0, "Slow/loading frames (>40 ms) must never sleep");
    t = t_exit;
    loading.NoteWake(t);
  }
}

// §3: Warm pacer at 60 Hz must return 0 sleep after a 50 ms or 120 ms handoff
// stall, then cleanly recover once stable 60 Hz cadence resumes.
void TestPostHitchResetAndRecovery(uint64_t stall_ms) {
  gtaiv::MainThreadPacer p;
  const uint64_t period = 16'667'000ull;
  const uint64_t work = 2'500'000ull;
  uint64_t t = 100 * kMs;
  for (int f = 0; f < 24; f++) {
    const uint64_t t_enter = t + work;
    const uint64_t t_exit = (f == 0) ? (t_enter + 14 * kMs) : (p.last_exit_ns + period);
    const uint64_t s = p.ComputeSleepNs(t_enter, t_exit, t_exit, false);
    t = t_exit + s;
    p.NoteWake(t);
  }
  // Long handoff stall (50 ms or 120 ms).
  const uint64_t stall_enter = t + work;
  const uint64_t stall_exit = stall_enter + stall_ms * kMs;
  const uint64_t post_stall_sleep = p.ComputeSleepNs(stall_enter, stall_exit, stall_exit, false);
  CHECK(post_stall_sleep == 0, "Warm pacer must not sleep immediately after a long stall");
  t = stall_exit + post_stall_sleep;
  p.NoteWake(t);

  // Resume stable 60 Hz cadence and verify smooth recovery.
  uint64_t recovered_sleep = 0;
  for (int f = 0; f < 10; f++) {
    const uint64_t t_enter = t + work;
    const uint64_t t_exit = p.last_exit_ns + period;
    recovered_sleep = p.ComputeSleepNs(t_enter, t_exit, t_exit, false);
    t = t_exit + recovered_sleep;
    p.NoteWake(t);
  }
  CHECK(recovered_sleep >= 9'500'000ull && recovered_sleep <= 10'500'000ull,
        "Pacer should recover ~10.17 ms steady sleep after stable cadence resumes");
}

// Main and render thread, the render thread the slower one by 1 ms, and 3 ms
// of joins between main's wait for it and the handoff that starts its next
// frame: the sleeps must not lengthen the frame.
void TestJoinsAreWork() {
  gtaiv::MainThreadPacer p;
  constexpr uint64_t kWork = 5 * kMs, kRender = 7 * kMs, kJoins = 3 * kMs;
  uint64_t handoff = 100 * kMs, wake = handoff, half = 0;
  constexpr int kFrames = 400;
  for (int f = 0; f < kFrames; f++) {
    const uint64_t t_enter = wake + kWork;
    const uint64_t t_ready = std::max(t_enter, handoff + kRender);
    handoff = t_ready + kJoins;
    wake = handoff + p.ComputeSleepNs(t_enter, t_ready, handoff, false);
    p.NoteWake(wake);
    if (f == kFrames / 2 - 1) half = handoff;
  }
  const uint64_t frame = (handoff - half) / (kFrames / 2);
  CHECK(frame <= kRender + kJoins + 50'000ull, "The pacer must not make the frame longer than render thread and joins");
}

}  // namespace

int main() {
  Test60HzSteady();
  Test120HzSteady();
  TestCpuBound();
  TestSpikeFastAttack();
  TestSingleThreadedAndLoading();
  TestJoinsAreWork();
  TestPostHitchResetAndRecovery(50);
  TestPostHitchResetAndRecovery(120);
  if (g_fail) return 1;
  std::printf("ok\n");
  return 0;
}
