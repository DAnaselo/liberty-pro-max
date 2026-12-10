#include "vehicle_camera_delay.h"

#include <cstdint>
#include <cstdio>
#include <limits>

namespace {
int failures = 0;

void Expect(bool ok, const char* expression, int line) {
  if (ok) return;
  std::fprintf(stderr, "vehicle_camera_delay_test.cpp:%d: %s\n", line, expression);
  ++failures;
}
#define EXPECT(x) Expect((x), #x, __LINE__)
}

int main() {
  gtaiv::VehicleCameraDelay delay;
  EXPECT(!delay.Hold(0, false, false, 4));
  EXPECT(delay.Hold(100, false, true, 4));
  EXPECT(delay.Hold(2100, true, false, 9));
  EXPECT(!delay.Hold(2101, true, false, 9));

  EXPECT(delay.Hold(3000, true, true, 9));
  EXPECT(delay.Hold(7500, true, false, 9));
  EXPECT(!delay.Hold(7501, true, false, 9));
  EXPECT(delay.Hold(8000, false, true, 4));
  EXPECT(!delay.Hold(8001, true, true, 0));
  EXPECT(!delay.Hold(8002, false, false, 4));

  EXPECT(delay.Hold(9000, false, true, 4));
  EXPECT(delay.Hold(9100, false, true, 0));
  EXPECT(delay.Hold(9100, false, false, 4));
  EXPECT(!delay.Hold(9101, false, false, 4));
  EXPECT(delay.Hold(9200, true, true, 9));
  EXPECT(!delay.Hold(10, true, false, 9));

  // The two native camera axes can be processed at the same game tick.
  gtaiv::VehicleCameraDelay axes;
  EXPECT(axes.Hold(20, false, true, 0));
  EXPECT(axes.Hold(20, false, false, 0));
  EXPECT(!axes.Hold(21, false, false, 0));
  EXPECT(!axes.Hold(21, false, false, 0));
  EXPECT(axes.Hold(100, false, true, 9));
  EXPECT(axes.Hold(4600, false, false, 9));
  EXPECT(axes.Hold(4600, false, false, 9));
  EXPECT(!axes.Hold(4601, false, false, 9));
  EXPECT(!axes.Hold(4601, false, false, 9));

  const auto last = std::numeric_limits<uint32_t>::max();
  EXPECT(delay.Hold(last - 100, false, true, 9));
  EXPECT(delay.Hold(last, false, false, 9));
  EXPECT(!delay.Hold(0, false, false, 9));
  return failures ? 1 : 0;
}
