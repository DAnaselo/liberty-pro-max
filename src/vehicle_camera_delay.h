#pragma once

#include <algorithm>
#include <cstdint>

#include "option.h"

namespace gtaiv {

inline bool CustomVehicleCameraDelay() {
  static const bool on = OptionOn("GTAIV_CUSTOM_VEHICLE_CAMERA_DELAY", false);
  return on;
}

// Input and clock behavior based on GTA IV FusionFix 5.1.2 by ThirteenAG
// and contributors (GPL-3.0), adapted for the 1.0.8.0 vehicle camera.
class VehicleCameraDelay {
 public:
  bool Hold(uint32_t clock_ms, bool using_pad, bool moved, int steps) {
    steps = std::clamp(steps, 0, 9);
    if (clock_ms < last_clock_ms_) pending_ = false;
    last_clock_ms_ = clock_ms;

    // FusionFix clears the shared hold when the pad delay is disabled.
    if (using_pad && steps == 0) {
      pending_ = false;
      return false;
    }

    if (moved) {
      pending_ = true;
      input_clock_ms_ = clock_ms;
      duration_ms_ = uint32_t(steps) * 500;
    }
    if (pending_ && clock_ms - input_clock_ms_ > duration_ms_) pending_ = false;
    return pending_;
  }

 private:
  uint32_t last_clock_ms_ = 0;
  uint32_t input_clock_ms_ = 0;
  uint32_t duration_ms_ = 0;
  bool pending_ = false;
};

}  // namespace gtaiv
