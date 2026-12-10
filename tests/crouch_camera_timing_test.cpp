// Unit tests for crouch camera Z smoothing rate scaling
// (src/crouch_camera_timing.h).

#include "crouch_camera_timing.h"

#include <cmath>
#include <cstdio>
#include <initializer_list>

namespace {

int g_failures = 0;

void Expect(bool ok, const char* what, int line) {
  if (ok) return;
  std::fprintf(stderr, "crouch_camera_timing_test.cpp:%d: FAILED: %s\n", line, what);
  g_failures++;
}
#define EXPECT(x) Expect((x), #x, __LINE__)
#define EXPECT_NEAR(a, b, eps) EXPECT(std::fabs((a) - (b)) <= (eps))

float StepLerp(float start, float target, float rate, int steps) {
  float v = start;
  for (int i = 0; i < steps; ++i) v += (target - v) * rate;
  return v;
}

void TestRateScaling() {
  // Endpoints (0 or >= 1 snap) are preserved verbatim.
  EXPECT_NEAR(gtaiv::ScaleCrouchZRate(0.0f, 1.0f / 60.0f), 0.0f, 1e-7f);
  EXPECT_NEAR(gtaiv::ScaleCrouchZRate(1.0f, 1.0f / 120.0f), 1.0f, 1e-7f);
  EXPECT_NEAR(gtaiv::ScaleCrouchZRate(-0.5f, 1.0f / 60.0f), -0.5f, 1e-7f);
  EXPECT_NEAR(gtaiv::ScaleCrouchZRate(1.5f, 1.0f / 60.0f), 1.5f, 1e-7f);

  // Zero or negative timestep freezes the smoothing safely.
  EXPECT_NEAR(gtaiv::ScaleCrouchZRate(0.2f, 0.0f), 0.0f, 1e-7f);
  EXPECT_NEAR(gtaiv::ScaleCrouchZRate(0.2f, -0.1f), 0.0f, 1e-7f);

  // At 30 FPS (1/30 s), scaling is an exact identity.
  for (float rate : {0.05f, 0.1f, 0.2f, 0.35f, 0.5f}) {
    EXPECT_NEAR(gtaiv::ScaleCrouchZRate(rate, 1.0f / 30.0f), rate, 1e-6f);

    // Multi-frame convergence at 60/120/240 FPS matches 1 frame at 30 FPS.
    const float at30 = StepLerp(0.0f, -0.6f, rate, 1);
    const float at60 = StepLerp(0.0f, -0.6f, gtaiv::ScaleCrouchZRate(rate, 1.0f / 60.0f), 2);
    const float at120 = StepLerp(0.0f, -0.6f, gtaiv::ScaleCrouchZRate(rate, 1.0f / 120.0f), 4);
    const float at240 = StepLerp(0.0f, -0.6f, gtaiv::ScaleCrouchZRate(rate, 1.0f / 240.0f), 8);
    EXPECT_NEAR(at60, at30, 1e-5f);
    EXPECT_NEAR(at120, at30, 1e-5f);
    EXPECT_NEAR(at240, at30, 1e-5f);
  }
}

}  // namespace

int main() {
  TestRateScaling();
  if (g_failures) return 1;
  std::puts("crouch_camera_timing_test: ok");
  return 0;
}
