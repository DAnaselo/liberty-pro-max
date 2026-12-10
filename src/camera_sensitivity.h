#pragma once

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>

#include "option.h"

namespace gtaiv {

constexpr int kSensitivityStepMin = 0;
constexpr int kSensitivityStepMax = 20;
constexpr int kSensitivityStepDefault = 10;
constexpr float kSensitivityDivisor = 21.0f;
constexpr float kSensitivityRangeMin = 0.1f;
constexpr float kSensitivityRangeMax = 2.0f;

inline int ParseSensitivityStep(const char* raw, int def = kSensitivityStepDefault) {
  if (!raw || !*raw) return def;
  char* end = nullptr;
  const long v = std::strtol(raw, &end, 10);
  if (end == raw || *end != '\0') return def;
  return std::clamp<int>(int(v), kSensitivityStepMin, kSensitivityStepMax);
}

inline float SensitivityScale(int step) {
  const float t = float(std::clamp(step, kSensitivityStepMin, kSensitivityStepMax)) / kSensitivityDivisor;
  return std::lerp(kSensitivityRangeMin, kSensitivityRangeMax, t);
}

inline bool CustomCameraSensitivity() {
  static const bool on = OptionOn("GTAIV_CUSTOM_CAMERA_SENSITIVITY", false);
  return on;
}

inline float PadLookSensitivity() {
  static const float value = SensitivityScale(ParseSensitivityStep(std::getenv("GTAIV_PAD_LOOK_SENSITIVITY")));
  return value;
}

inline float PadAimSensitivity() {
  static const float value = SensitivityScale(ParseSensitivityStep(std::getenv("GTAIV_PAD_AIM_SENSITIVITY")));
  return value;
}

inline float MouseAimSensitivity() {
  static const float value =
      SensitivityScale(ParseSensitivityStep(std::getenv("GTAIV_MOUSE_AIM_SENSITIVITY"))) * 0.1f;
  return value;
}

}  // namespace gtaiv
