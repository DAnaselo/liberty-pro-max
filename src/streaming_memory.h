#pragma once

#include <cstdint>

#include "runtime/runtime.h"

namespace recomp::gen {

struct StreamingMemory {
  uint32_t streaming_used, streaming_limit, virtual_used, virtual_limit;
};

// CStreamingInfoManager in GTA IV 1.0.8.0. The physical counter reports
// available space, while the virtual counter stores its total limit.
inline StreamingMemory ReadStreamingMemory() {
  constexpr gaddr kInfo = 0x00F493F0;
  constexpr uint64_t kMb = 1024 * 1024;
  auto mb = [](uint32_t bytes) { return uint32_t((uint64_t(bytes) + kMb / 2) / kMb); };
  const uint32_t streaming_used = mb(Rd32(kInfo + 0x30));
  return {streaming_used, streaming_used + mb(Rd32(kInfo + 0x2C)),
          mb(Rd32(kInfo + 0x24)), mb(Rd32(kInfo + 0x20))};
}

}  // namespace recomp::gen
