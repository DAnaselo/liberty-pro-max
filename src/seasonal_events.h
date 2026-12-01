#pragma once

#include <string>

namespace recomp {
struct Ctx;
}

namespace recomp::gen {

enum class SeasonalEvent { None, Halloween, Winter };

constexpr SeasonalEvent SeasonalEventForDate(int month, int day) {
  if (day < 1 || day > 31) return SeasonalEvent::None;
  if ((month == 10 && day >= 30) || (month == 11 && day == 1))
    return SeasonalEvent::Halloween;
  if ((month == 12 && day >= 30) || (month == 1 && day <= 2))
    return SeasonalEvent::Winter;
  return SeasonalEvent::None;
}

const char* SeasonalEventName(SeasonalEvent event);
SeasonalEvent GtaivSeasonalEvent();
struct SeasonalChange {
  bool changed = false;
  const char* notice = nullptr;
};

bool GtaivSeasonalCheatsEnabled();
void GtaivToggleSeasonalEvent(SeasonalEvent event);
void GtaivSeasonalKeyboard(bool playing);
SeasonalChange GtaivSelectSeasonalTimecycle(bool enabled);
void GtaivShowSeasonalNotice(Ctx& c, const char* label);
std::string GtaivSeasonalTimecyclePath(const std::string& guest_path);

}  // namespace recomp::gen
