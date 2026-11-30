#pragma once

#include <cstdint>

#include "streaming_memory.h"

namespace recomp::gen {

struct FpsCounterFrame {
  uint32_t fps = 0;
  uint32_t episode = 0;
  bool memory = false;
  StreamingMemory streaming{};
  uint64_t sample = 0;
};

// The last completed sample from the guest render thread. FPS 0 hides it.
FpsCounterFrame GetFpsCounterFrame();
void GtaivSampleFpsCounter();

}  // namespace recomp::gen
