// Unit tests for raw mouse input math helpers (src/raw_input.h).

#include "raw_input.h"

#include <cmath>
#include <cstdio>

namespace {

int g_failures = 0;

void Expect(bool ok, const char* what, int line) {
  if (ok) return;
  std::fprintf(stderr, "raw_input_test.cpp:%d: FAILED: %s\n", line, what);
  g_failures++;
}
#define EXPECT(x) Expect((x), #x, __LINE__)
#define EXPECT_NEAR(a, b, eps) EXPECT(std::fabs((a) - (b)) <= (eps))

void TestRawAxes() {
  // Single-mickey movements (1/-1) must survive without stock 8-bit deadzone.
  EXPECT_NEAR(gtaiv::RawMouseAxis(1, -1, 0), 1.0 / 255.0, 1e-12);
  EXPECT_NEAR(gtaiv::RawMouseAxis(1, -1, 1), -1.0 / 255.0, 1e-12);
  EXPECT_NEAR(gtaiv::RawMouseAxis(10, 20, 2), 0.0, 1e-12);

  // Large deltas exceed stock 127.5 clamp cleanly.
  EXPECT_NEAR(gtaiv::RawMouseAxis(510, -255, 0), 2.0, 1e-12);
  EXPECT_NEAR(gtaiv::RawMouseAxis(510, -255, 1), -1.0, 1e-12);

  // GetMouseAxisData2 doubles the axis and inverts Y only when invert_mouse is on.
  EXPECT_NEAR(gtaiv::RawMouseAxis2(15, 30, 0, false), 30.0 / 255.0, 1e-12);
  EXPECT_NEAR(gtaiv::RawMouseAxis2(15, 30, 0, true), 30.0 / 255.0, 1e-12);
  EXPECT_NEAR(gtaiv::RawMouseAxis2(15, 30, 1, false), 60.0 / 255.0, 1e-12);
  EXPECT_NEAR(gtaiv::RawMouseAxis2(15, 30, 1, true), -60.0 / 255.0, 1e-12);

  // GetMouseAxisValue preserves exact integer deltas and suppresses when blocked.
  EXPECT(gtaiv::RawMouseAxisValue(1, -3, 0, false) == 1);
  EXPECT(gtaiv::RawMouseAxisValue(1, -3, 1, false) == -3);
  EXPECT(gtaiv::RawMouseAxisValue(255, -255, 0, true) == 0);
  EXPECT(gtaiv::RawMouseAxisValue(255, -255, 1, true) == 0);
}

void TestSensitivityAndCameras() {
  EXPECT_NEAR(gtaiv::RawMouseSensitivity(-5), 0.01f, 1e-6f);
  EXPECT_NEAR(gtaiv::RawMouseSensitivity(0), 0.01f, 1e-6f);
  EXPECT_NEAR(gtaiv::RawMouseSensitivity(21), 0.2f, 1e-6f);
  EXPECT_NEAR(gtaiv::RawMouseSensitivity(40), 0.2f, 1e-6f);
  EXPECT(gtaiv::RawMouseSensitivity(10) > gtaiv::RawMouseSensitivity(0));
  EXPECT(gtaiv::RawMouseSensitivity(20) > gtaiv::RawMouseSensitivity(10));

  // Sniper zoom scaling tracks max unzoomed FOV and guards zero/negative FOV.
  float fov_default = 0.0f;
  EXPECT_NEAR(gtaiv::RawSniperZoomFactor(0.0f, fov_default), 1.0f, 1e-6f);
  EXPECT_NEAR(gtaiv::RawSniperZoomFactor(45.0f, fov_default), 1.0f, 1e-6f);
  EXPECT_NEAR(fov_default, 45.0f, 1e-6f);
  EXPECT_NEAR(gtaiv::RawSniperZoomFactor(15.0f, fov_default), 3.0f, 1e-6f);

  float yaw = 0.0f, pitch = 0.0f;
  const float sens = 0.1f;
  gtaiv::ApplyRawSniperDelta(yaw, pitch, 255, 255, 15.0f, fov_default, sens, false);
  EXPECT_NEAR(yaw, -0.1f / 3.0f, 1e-6f);
  EXPECT_NEAR(pitch, -0.1f / 3.0f, 1e-6f);

  float yaw_inv = 0.0f, pitch_inv = 0.0f;
  gtaiv::ApplyRawSniperDelta(yaw_inv, pitch_inv, 255, 255, 15.0f, fov_default, sens, true);
  EXPECT_NEAR(yaw_inv, -0.1f / 3.0f, 1e-6f);
  EXPECT_NEAR(pitch_inv, +0.1f / 3.0f, 1e-6f);

  // Vehicle first-person camera delta.
  float vyaw = 1.0f, vpitch = 0.5f;
  gtaiv::ApplyRawVehicleFpvDelta(vyaw, vpitch, 255, -255, 0.05f, false);
  EXPECT_NEAR(vyaw, 0.95f, 1e-6f);
  EXPECT_NEAR(vpitch, 0.55f, 1e-6f);
  gtaiv::ApplyRawVehicleFpvDelta(vyaw, vpitch, 0, -255, 0.05f, true);
  EXPECT_NEAR(vpitch, 0.50f, 1e-6f);
}

}  // namespace

int main() {
  TestRawAxes();
  TestSensitivityAndCameras();
  if (g_failures) return 1;
  std::puts("raw_input_test: ok");
  return 0;
}
