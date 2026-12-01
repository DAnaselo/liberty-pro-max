// Seasonal timecycles from FusionFix 5.1.2, using the game's local calendar.
#include "seasonal_events.h"

#include <atomic>
#include <ctime>
#include <fstream>
#include <sstream>
#include <strings.h>

#include "runtime/lifted.h"
#include "runtime/hle/kernel32_state.h"
#include "runtime/log.h"
#include "runtime/runtime.h"

namespace recomp::gen {
namespace {

std::atomic<SeasonalEvent> g_event{SeasonalEvent::None};

const char* BaseTimecycle(SeasonalEvent event) {
  return event == SeasonalEvent::Halloween ? "halloween.dat" : "snow.dat";
}

std::string SeasonalDataPath(const char* filename) {
  return Game().guest_dir + "\\pc\\data\\" + filename;
}

bool ValidTimecycle(const char* name, int columns) {
  std::ifstream file(HostPath(SeasonalDataPath(name)));
  int rows = 0;
  std::string line;
  while (std::getline(file, line)) {
    const auto start = line.find_first_not_of(" \t\r");
    if (start == std::string::npos || line[start] == '/' || line[start] == '#') continue;
    std::istringstream data(line);
    double field;
    for (int i = 0; i < columns; ++i)
      if (!(data >> field)) return false;
    // The stock table has eleven rows for each of nine weather types.
    if (!(data >> std::ws).eof() || ++rows > 99) return false;
  }
  return file.eof() && rows == 99;
}

SeasonalEvent LocalSeasonalEvent() {
  static std::time_t last = -1;
  static auto event = SeasonalEvent::None;
  const std::time_t now = std::time(nullptr);
  if (now != last) {
    last = now;
    std::tm date{};
    event = localtime_r(&now, &date) ? SeasonalEventForDate(date.tm_mon + 1, date.tm_mday)
                                    : SeasonalEvent::None;
  }
  return event;
}

}  // namespace

const char* SeasonalEventName(SeasonalEvent event) {
  if (event == SeasonalEvent::Halloween) return "Halloween";
  if (event == SeasonalEvent::Winter) return "Winter";
  return "Off";
}

SeasonalEvent GtaivSeasonalEvent() {
  return g_event.load(std::memory_order_relaxed);
}

// Called after the main loop has waited for the render thread. Keep the
// normal timecycle if either half of the seasonal data is unavailable.
bool GtaivSelectSeasonalTimecycle(bool enabled) {
  static auto checked = SeasonalEvent::None;
  const auto wanted = enabled ? LocalSeasonalEvent() : SeasonalEvent::None;
  if (wanted == checked) return false;
  checked = wanted;

  auto selected = wanted;
  if (wanted != SeasonalEvent::None) {
    const auto* extended = wanted == SeasonalEvent::Halloween ? "halloweenext.dat" : "snowext.dat";
    if (!ValidTimecycle(BaseTimecycle(wanted), 134) || !ValidTimecycle(extended, 6)) {
      selected = SeasonalEvent::None;
      WarnF("gtaiv: Seasonal Events: %s timecycle files are missing or invalid\n", SeasonalEventName(wanted));
    }
  }
  return g_event.exchange(selected, std::memory_order_relaxed) != selected;
}

std::string GtaivSeasonalTimecyclePath(const std::string& guest_path) {
  const auto event = GtaivSeasonalEvent();
  if (event == SeasonalEvent::None) return {};
  const auto& install = Game().guest_dir;
  if (guest_path.size() <= install.size() || guest_path[install.size()] != '\\' ||
      strncasecmp(guest_path.c_str(), install.c_str(), install.size()) != 0)
    return {};

  // All three episodes use the same seasonal tables, as in FusionFix.
  const char* file = guest_path.c_str() + install.size() + 1;
  if (strncasecmp(file, "TLAD\\", 5) == 0) file += 5;
  else if (strncasecmp(file, "TBoGT\\", 6) == 0) file += 6;
  if (strcasecmp(file, "pc\\data\\timecyc.dat") != 0) return {};
  return SeasonalDataPath(BaseTimecycle(event));
}

}  // namespace recomp::gen
