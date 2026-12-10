// FusionFix's winter settings for the two driving-related shocking events.
#include <array>
#include <cstring>

#include "hook_util.h"
#include "option.h"
#include "seasonal_events.h"

namespace recomp::gen {
namespace {

// The 1.0.8.0 ShockingEvents.dat loader (00909E50) resolves the names
// through 00909CB0, then parses each 52-byte row at this address.
constexpr uint32_t kShockingEvents = 0x01253180;
constexpr uint32_t kRowSize = 0x34;
constexpr uint32_t kIndexSize = 4;
constexpr std::array kDrivingEvents{22u, 23u};  // DrivingOnPavement, MadDriver

std::array<std::array<uint8_t, kRowSize - kIndexSize>, kDrivingEvents.size()> g_original;
bool g_suppressed = false;

void SetWinterPedestrianReactions(bool suppress) {
  if (g_suppressed == suppress) return;
  for (size_t i = 0; i < kDrivingEvents.size(); ++i) {
    auto* settings = GPtr(kShockingEvents + kDrivingEvents[i] * kRowSize + kIndexSize);
    auto& original = g_original[i];
    if (suppress) {
      std::memcpy(original.data(), settings, original.size());
      std::memset(settings, 0, original.size());
    } else {
      std::memcpy(settings, original.data(), original.size());
    }
  }
  g_suppressed = suppress;
}

}  // namespace

void GtaivWinterPedestrianFrame() {
  static const bool enabled = OptionOn("GTAIV_WINTER_PEDESTRIAN_REACTIONS", true);
  if (enabled) SetWinterPedestrianReactions(GtaivSeasonalEvent() == SeasonalEvent::Winter);
}

void f_00909E50_lifted(Ctx& c);
void f_00909E50(Ctx& c) {
  // Let the loader update the original settings before applying winter again.
  const bool suppressed = g_suppressed;
  SetWinterPedestrianReactions(false);
  f_00909E50_lifted(c);
  SetWinterPedestrianReactions(suppressed);
}

}  // namespace recomp::gen
