#include <cmath>
#include <cstdio>

#include "camera_sensitivity.h"

namespace {

int g_failures = 0;

void Expect(bool cond, const char* expr, int line) {
  if (!cond) {
    std::fprintf(stderr, "camera_sensitivity_test:%d: failed: %s\n", line, expr);
    g_failures++;
  }
}

#define EXPECT(x) Expect((x), #x, __LINE__)

bool Near(float a, float b, float eps = 1e-6f) { return std::fabs(a - b) <= eps; }

}  // namespace

int main() {
  EXPECT(gtaiv::ParseSensitivityStep(nullptr) == 10);
  EXPECT(gtaiv::ParseSensitivityStep("") == 10);
  EXPECT(gtaiv::ParseSensitivityStep("abc") == 10);
  EXPECT(gtaiv::ParseSensitivityStep("12abc") == 10);
  EXPECT(gtaiv::ParseSensitivityStep("-5") == 0);
  EXPECT(gtaiv::ParseSensitivityStep("0") == 0);
  EXPECT(gtaiv::ParseSensitivityStep("10") == 10);
  EXPECT(gtaiv::ParseSensitivityStep("20") == 20);
  EXPECT(gtaiv::ParseSensitivityStep("99") == 20);

  // Matches FusionFix 5.1.2 rawinput.ixx: std::lerp(0.1f, 2.0f, step / 21.0f).
  EXPECT(Near(gtaiv::SensitivityScale(0), 0.1f));
  EXPECT(Near(gtaiv::SensitivityScale(10), std::lerp(0.1f, 2.0f, 10.0f / 21.0f)));
  EXPECT(Near(gtaiv::SensitivityScale(20), std::lerp(0.1f, 2.0f, 20.0f / 21.0f)));
  EXPECT(Near(gtaiv::SensitivityScale(-3), 0.1f));
  EXPECT(Near(gtaiv::SensitivityScale(50), std::lerp(0.1f, 2.0f, 20.0f / 21.0f)));

  if (g_failures) return 1;
  std::puts("camera_sensitivity_test: ok");
  return 0;
}
