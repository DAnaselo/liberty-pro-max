// Pure C++ helpers for FusionFix 5.1.2's raw mouse input bypass
// (src/raw_input.cpp). Kept header-only so unit tests can exercise axis
// scaling, inversion, camera blocking, and sniper/FPV vehicle deltas without
// the lifted game image.
//
// Formulas follow GTAIV.EFLC.FusionFix 5.1.2 (GPL-3.0, ThirteenAG and
// contributors, source/rawinput.ixx).
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace gtaiv {

constexpr float kRawMouseSensitivityMin = 0.1f;
constexpr float kRawMouseSensitivityMax = 2.0f;
constexpr float kRawMouseSensitivitySteps = 21.0f;

// DirectInput delta scaled to the normalized [-1, 1] axis range without GTA IV's
// stock 8-bit XOR ioValue quantization or 1/255 deadzone.
inline double RawMouseAxis(int32_t dx, int32_t dy, int32_t requested_axis) {
  if (requested_axis == 0) return double(dx) * (1.0 / 255.0);
  if (requested_axis == 1) return double(dy) * (1.0 / 255.0);
  return 0.0;
}

// Doubled axis used by CCamAimWeapon (matches GetMouseAxisData2 in rawinput.ixx).
inline double RawMouseAxis2(int32_t dx, int32_t dy, int32_t requested_axis, bool invert_mouse) {
  const double scale = (invert_mouse && requested_axis == 1) ? -2.0 : 2.0;
  return RawMouseAxis(dx, dy, requested_axis) * scale;
}

// Integer axis value returned by GetMouseAxisValue / GetMouseAxisValue_PlayerCam.
inline int32_t RawMouseAxisValue(int32_t dx, int32_t dy, int32_t requested_axis, bool camera_blocked = false) {
  if (camera_blocked) return 0;
  return int32_t(RawMouseAxis(dx, dy, requested_axis) * 255.0);
}

// Linear mapping matching FusionFix's GetMouseLookSensitivity() on the stock
// 0..20 PREF_MOUSE_SENSITIVITY slider.
inline float RawMouseSensitivity(int32_t slider_value) {
  const float t = std::clamp(float(slider_value) / kRawMouseSensitivitySteps, 0.0f, 1.0f);
  return std::lerp(kRawMouseSensitivityMin, kRawMouseSensitivityMax, t) * 0.1f;
}

// Track peak (unzoomed) sniper FOV and return zoom scale fFOVDefault / fFOVZoomed.
inline float RawSniperZoomFactor(float fov_zoomed, float& fov_default) {
  if (!(fov_zoomed > 0.01f)) return 1.0f;
  if (fov_default < fov_zoomed) fov_default = fov_zoomed;
  return fov_default / fov_zoomed;
}

inline void ApplyRawSniperDelta(float& yaw, float& pitch, int32_t dx, int32_t dy, float fov_zoomed, float& fov_default,
                                float sens, bool invert_mouse) {
  const float zoom = RawSniperZoomFactor(fov_zoomed, fov_default);
  const float rx = float(RawMouseAxis(dx, dy, 0));
  const float ry = float(RawMouseAxis(dx, dy, 1));
  yaw += (-rx * sens) / zoom;
  pitch += (-ry * (invert_mouse ? -sens : sens)) / zoom;
}

inline void ApplyRawVehicleFpvDelta(float& yaw, float& pitch, int32_t dx, int32_t dy, float sens, bool invert_mouse) {
  const float rx = float(RawMouseAxis(dx, dy, 0));
  const float ry = float(RawMouseAxis(dx, dy, 1));
  yaw += -rx * sens;
  pitch += -ry * (invert_mouse ? -sens : sens);
}

}  // namespace gtaiv
