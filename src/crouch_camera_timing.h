// Frame-rate-independent crouch camera Z smoothing (src/high_fps_fixes.cpp).
//
// Stock GTA IV 1.0.8.0 updates CCamFollowPed and CCamAimWeapon crouch Z
// offsets with a fixed per-frame exponential lerp factor tuned for 30 fps
// (leaving rate == 1.0 to snap immediately). Scaling the rate by
// 1 - (1 - rate)^(cam_dt * 30) keeps the same transition duration at any
// frame rate.
//
// Based on GTAIV.EFLC.FusionFix 5.1.2 (GPL-3.0, ThirteenAG and contributors,
// source/frameratevigilante.ixx).
#pragma once

#include <cmath>

namespace gtaiv {

inline float ScaleCrouchZRate(float rate, float cam_dt) {
  if (!(rate > 0.0f && rate < 1.0f)) return rate;
  if (!(cam_dt > 0.0f)) return 0.0f;
  return 1.0f - std::pow(1.0f - rate, cam_dt * 30.0f);
}

}  // namespace gtaiv
