#pragma once

#include <algorithm>

namespace gtaiv {

// Based on the return-speed settings in GTA IV FusionFix 5.1.2 by
// ThirteenAG and contributors (GPL-3.0).
struct VehicleCameraReturnSpeeds {
  int mouse = 3;
  int controller = 0;
};

constexpr float VehicleCameraReturnSpeed(
    float delta, float time, bool using_controller, VehicleCameraReturnSpeeds speeds) {
  const int step = std::clamp(using_controller ? speeds.controller : speeds.mouse, 0, 7);
  return delta / (time * (1.0f - float(step) * 0.1f));
}

}  // namespace gtaiv
