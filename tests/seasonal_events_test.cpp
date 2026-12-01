#include <cstdio>

#include "runtime/hlsl/hlsl.h"
#include "seasonal_events.h"
#include "winter_ground_snow_shaders.h"

using recomp::gen::SeasonalEvent;
using recomp::gen::SeasonalEventForDate;

static_assert(SeasonalEventForDate(10, 29) == SeasonalEvent::None);
static_assert(SeasonalEventForDate(10, 30) == SeasonalEvent::Halloween);
static_assert(SeasonalEventForDate(10, 31) == SeasonalEvent::Halloween);
static_assert(SeasonalEventForDate(11, 1) == SeasonalEvent::Halloween);
static_assert(SeasonalEventForDate(11, 2) == SeasonalEvent::None);
static_assert(SeasonalEventForDate(12, 29) == SeasonalEvent::None);
static_assert(SeasonalEventForDate(12, 30) == SeasonalEvent::Winter);
static_assert(SeasonalEventForDate(12, 31) == SeasonalEvent::Winter);
static_assert(SeasonalEventForDate(1, 1) == SeasonalEvent::Winter);
static_assert(SeasonalEventForDate(1, 2) == SeasonalEvent::Winter);
static_assert(SeasonalEventForDate(1, 3) == SeasonalEvent::None);

int main() {
  using namespace recomp::gen::winter_shader;
  recomp::hlsl::Program shader;
  std::string error;
  if (!recomp::hlsl::Compile(kVertex, {}, "main", "vs_3_0", 0, &shader, &error) ||
      !recomp::hlsl::Compile(kPixel, {}, "main", "ps_3_0", 0, &shader, &error)) {
    std::fprintf(stderr, "%s\n", error.c_str());
    return 1;
  }
  // The pass reads five textures and writes diffuse, normal, and material.
  return shader.samplers.size() == 5 && shader.color_outputs == 0b111 ? 0 : 1;
}
