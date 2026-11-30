// Count completed guest swap-chain Presents in GTA IV 1.0.8.0. The Apple
// renderer draws the episode-colored overlay outside the game's scene.
#include "fps_counter.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <mutex>

#include "hook_util.h"
#include "option.h"

namespace recomp::gen {

namespace {
using Clock = std::chrono::steady_clock;
using namespace std::chrono_literals;

std::mutex g_frame_mutex;
FpsCounterFrame g_frame;

void PublishFpsSample(uint32_t fps, uint32_t episode = 0, bool memory = false) {
  const StreamingMemory streaming = memory ? ReadStreamingMemory() : StreamingMemory{};
  std::lock_guard lock(g_frame_mutex);
  g_frame = {fps, episode, memory, streaming, g_frame.sample + 1};
}

// Only the render queue writes samples. Publish at most four times a second
// so the counter has time to be read and its text texture can be reused.
void SamplePresent() {
  struct History {
    std::array<Clock::time_point, 50> times{};
    size_t next = 0, count = 0;
    Clock::time_point last_frame, last_sample;
    bool published = false;
  };
  static History history;
  if (!GtaivFpsCounterVisible()) {
    if (history.published) PublishFpsSample(0);
    history.count = history.next = 0;
    history.published = false;
    return;
  }

  const auto now = Clock::now();
  if (!history.count || now - history.last_frame > 1s) {
    history.count = history.next = 0;
    history.last_sample = now;
    if (history.published) PublishFpsSample(0);
    history.published = false;
  }
  history.last_frame = now;
  history.times[history.next] = now;
  history.next = (history.next + 1) % history.times.size();
  history.count = std::min(history.count + 1, history.times.size());
  if (history.count < 2 || now - history.last_sample < 250ms) return;

  const size_t first = (history.next + history.times.size() - history.count) % history.times.size();
  const double elapsed = std::chrono::duration<double>(now - history.times[first]).count();
  if (elapsed <= 0) return;
  const auto fps = uint32_t(double(history.count - 1) / elapsed + 0.5);
  constexpr gaddr kCurrentEpisode = 0x0112D754;
  static const bool memory = OptionOn("GTAIV_FPS_COUNTER_MEMORY", false);
  PublishFpsSample(fps, Rd32(kCurrentEpisode), memory);
  history.last_sample = now;
  history.published = true;
}
}  // namespace

FpsCounterFrame GetFpsCounterFrame() {
  std::lock_guard lock(g_frame_mutex);
  return g_frame;
}

void GtaivSampleFpsCounter() { SamplePresent(); }

void hook_00407F35(Ctx& c) {
  if (c.eax == 0) GtaivSampleFpsCounter();
  Flags flags;
  UnpackEFlags(flags, c.eflags);
  lift::Logic<4>(flags, c.eax);  // test eax, eax
  c.eflags = PackEFlags(flags);
}
}  // namespace recomp::gen
