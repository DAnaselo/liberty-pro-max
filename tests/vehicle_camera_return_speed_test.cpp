#include "vehicle_camera_return_speed.h"

#include <array>
#include <cmath>
#include <cstdio>

namespace {
int failures = 0;

void ExpectNear(float actual, float expected, int line) {
  if (std::abs(actual - expected) <= 0.00001f) return;
  std::fprintf(stderr, "vehicle_camera_return_speed_test.cpp:%d: got %.8f, expected %.8f\n",
               line, actual, expected);
  ++failures;
}
#define EXPECT_NEAR(actual, expected) ExpectNear((actual), (expected), __LINE__)
}

int main() {
  const std::array<float, 8> factors{1.0f, 1.111111f, 1.25f, 1.428571f,
                                     1.666667f, 2.0f, 2.5f, 3.333333f};
  using gtaiv::VehicleCameraReturnSpeed;
  for (int mouse = 0; mouse <= 7; ++mouse) {
    for (int controller = 0; controller <= 7; ++controller) {
      EXPECT_NEAR(VehicleCameraReturnSpeed(5.0f, 2.0f, false, {mouse, controller}), 2.5f * factors[mouse]);
      EXPECT_NEAR(VehicleCameraReturnSpeed(-3.0f, 2.0f, true, {mouse, controller}), -1.5f * factors[controller]);
      EXPECT_NEAR(VehicleCameraReturnSpeed(0.0f, 2.0f, true, {mouse, controller}), 0.0f);
    }
  }
  EXPECT_NEAR(VehicleCameraReturnSpeed(5.0f, 2.0f, false, {}), 5.0f / (2.0f * 0.7f));
  EXPECT_NEAR(VehicleCameraReturnSpeed(5.0f, 2.0f, true, {}), 2.5f);
  EXPECT_NEAR(VehicleCameraReturnSpeed(5.0f, 2.0f, false, {-1, 9}), 2.5f);
  EXPECT_NEAR(VehicleCameraReturnSpeed(5.0f, 2.0f, true, {-1, 9}), 2.5f * factors[7]);
  return failures ? 1 : 0;
}
