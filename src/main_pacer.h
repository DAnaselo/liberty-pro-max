#pragma once
// Adaptive just-in-time start pacer for GTA IV's main thread (008A1860).
//
// GTA IV runs a two-thread pipeline: the main thread samples input and builds
// frame N, then enters 008A1860 to wait for the render thread to finish
// presenting frame N-1 before handing off frame N. When the main thread's
// simulation is much faster than the display/GPU cadence, returning
// immediately from 008A1860 makes the main thread sample input for frame N+1
// a full frame early and then sit blocked inside the next 008A1860 holding
// stale input.
//
// After 008A1860 hands off frame N (so the render thread is never delayed),
// MainThreadPacer computes how long the main thread can safely sleep before
// starting frame N+1 while still arriving ahead of the next render handoff
// with a safety margin. Only its wait for the render thread is time to spare:
// what 008A1860 does after it (the particle and audio joins) holds the
// handoff up, so it counts as work; as spare time, each sleep would lengthen
// the frame, which would make room for a longer one. When CPU-bound,
// single-threaded, loading, or during a simulation spike, the computed sleep
// drops to 0 automatically.

#include <algorithm>
#include <cstdint>

namespace gtaiv {

// When 008A1860 last had the render thread (hook_008A187C), main thread only.
inline uint64_t g_render_ready_ns = 0;

struct MainThreadPacer {
  static constexpr int kWindow = 16;
  static constexpr uint64_t kMinPeriodNs = 4'000'000ull;   // 250 Hz ceiling
  static constexpr uint64_t kMaxPeriodNs = 40'000'000ull;  // 25 Hz floor (skip loading/hitches)
  static constexpr uint64_t kMinSleepNs = 500'000ull;      // 0.5 ms minimum worthwhile sleep
  static constexpr uint64_t kMinWaitNs = 500'000ull;       // if main barely waited, do not sleep

  uint64_t work_ring[kWindow] = {};
  uint64_t period_ring[kWindow] = {};
  int work_idx = 0, work_count = 0;
  int period_idx = 0, period_count = 0;
  uint64_t last_wake_ns = 0;
  uint64_t last_exit_ns = 0;

  void Reset() {
    work_idx = 0;
    work_count = 0;
    period_idx = 0;
    period_count = 0;
    last_wake_ns = 0;
    last_exit_ns = 0;
  }

  // Called right after 008A1860 finishes handing off frame N.
  // - t_enter_ns: monotonic ns before 008A1860 waited for the render thread.
  // - t_ready_ns: monotonic ns when that wait was over.
  // - t_exit_ns: monotonic ns after 008A1860 finished handoff & frame hooks.
  // - single_threaded: true if the game ran single-threaded rendering this frame.
  // Returns the recommended sleep duration in ns (0 if no sleep).
  // Caller MUST call NoteWake(now_ns) after sleeping (or immediately with
  // t_exit_ns if returning 0).
  uint64_t ComputeSleepNs(uint64_t t_enter_ns, uint64_t t_ready_ns, uint64_t t_exit_ns, bool single_threaded) {
    const uint64_t wait_ns = t_ready_ns >= t_enter_ns && t_ready_ns <= t_exit_ns ? t_ready_ns - t_enter_ns : 0;
    if (single_threaded) {
      Reset();
      last_exit_ns = t_exit_ns;
      return 0;
    }

    // §3: Reject long handoffs / stalls (> kMaxPeriodNs, e.g. 50 ms or 120 ms)
    // and reset history BEFORE consulting the ring so a warm pacer never adds
    // another ~10 ms of sleep right after a hitch or loading pause.
    bool have_period = false;
    uint64_t period = 0;
    if (last_exit_ns > 0) {
      if (t_exit_ns <= last_exit_ns) {
        Reset();
        last_exit_ns = t_exit_ns;
        return 0;
      }
      period = t_exit_ns - last_exit_ns;
      if (period > kMaxPeriodNs) {
        Reset();
        last_exit_ns = t_exit_ns;
        return 0;
      }
      have_period = true;
    }

    if (last_wake_ns > 0 && t_enter_ns >= last_wake_ns) {
      const uint64_t work = t_exit_ns - last_wake_ns - wait_ns;
      if (work > kMaxPeriodNs) {
        Reset();
        last_exit_ns = t_exit_ns;
        return 0;
      }
      work_ring[work_idx] = work;
      work_idx = (work_idx + 1) % kWindow;
      if (work_count < kWindow) work_count++;
    }
    if (have_period) {
      period_ring[period_idx] = period;
      period_idx = (period_idx + 1) % kWindow;
      if (period_count < kWindow) period_count++;
    }
    last_exit_ns = t_exit_ns;

    if (work_count < 4 || period_count < 4) return 0;
    if (wait_ns < kMinWaitNs) return 0;

    uint64_t max_work = 0;
    for (int i = 0; i < work_count; i++) max_work = std::max(max_work, work_ring[i]);
    uint64_t min_period = period_ring[0];
    for (int i = 1; i < period_count; i++) min_period = std::min(min_period, period_ring[i]);

    if (min_period < kMinPeriodNs || min_period > kMaxPeriodNs) return 0;

    // Adaptive safety margin: 4.0 ms at 60 Hz, scaling down to 2.5 ms at 120 Hz.
    const uint64_t safety = std::clamp<uint64_t>(min_period / 4, 2'500'000ull, 4'000'000ull);
    const uint64_t needed = max_work + safety;
    if (needed >= min_period) return 0;

    uint64_t sleep_ns = min_period - needed;
    const uint64_t max_sleep = (min_period * 3) / 4;
    if (sleep_ns > max_sleep) sleep_ns = max_sleep;
    return sleep_ns >= kMinSleepNs ? sleep_ns : 0;
  }

  void NoteWake(uint64_t now_ns) { last_wake_ns = now_ns; }
};

}  // namespace gtaiv
