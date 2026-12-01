// Seasonal timecycles from FusionFix 5.1.2, using the game's local calendar.
#include "seasonal_events.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cstring>
#include <ctime>
#include <fstream>
#include <sstream>
#include <string_view>
#include <strings.h>

#include "hook_util.h"
#include "option.h"
#include "runtime/hle/input_state.h"
#include "runtime/lifted.h"
#include "runtime/hle/kernel32_state.h"
#include "runtime/log.h"
#include "runtime/runtime.h"

namespace recomp::gen {

gaddr GtaivUpdateText(uint32_t hash);  // update_folder.cpp

namespace {

std::atomic<SeasonalEvent> g_event{SeasonalEvent::None};
std::atomic<SeasonalEvent> g_request{SeasonalEvent::None};

constexpr const char* ActivationNotice(SeasonalEvent event, bool on) {
  if (event == SeasonalEvent::Halloween) return on ? "HalloweenEvent1" : "HalloweenEvent0";
  if (event == SeasonalEvent::Winter) return on ? "WinterEvent1" : "WinterEvent0";
  return nullptr;
}

SeasonalEvent ConfiguredEvent() {
  const auto install = Game().guest_dir + "\\";
  constexpr const char* kIniName = "GTAIV.EFLC.FusionFix.ini";
  std::ifstream ini(HostPath(install + "plugins\\" + kIniName));
  if (!ini) ini.open(HostPath(install + kIniName));
  bool cheats = false;
  int snow = 0, halloween = 0;
  std::string line;
  while (std::getline(ini, line)) {
    if (line.starts_with("\xef\xbb\xbf")) line.erase(0, 3);
    const auto start = line.find_first_not_of(" \t\r");
    if (start == std::string::npos) continue;
    if (line[start] == '[') {
      const auto end = line.find(']', start + 1);
      cheats = end != std::string::npos &&
               strcasecmp(line.substr(start + 1, end - start - 1).c_str(), "CHEATS") == 0;
      continue;
    }
    if (!cheats || line[start] == '#' || line[start] == ';' || line[start] == '/') continue;
    const auto equals = line.find('=', start);
    if (equals == std::string::npos || equals == start) continue;
    const auto end = line.find_last_not_of(" \t", equals - 1);
    const auto key = line.substr(start, end - start + 1);
    int value = 0;
    std::istringstream input(line.substr(equals + 1));
    if (!(input >> value)) continue;
    if (strcasecmp(key.c_str(), "SnowCheat") == 0) snow = value;
    if (strcasecmp(key.c_str(), "HalloweenCheat") == 0) halloween = value;
  }
  // FusionFix registers the Halloween startup handler after the winter one.
  if (halloween) return SeasonalEvent::Halloween;
  return snow ? SeasonalEvent::Winter : SeasonalEvent::None;
}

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

bool GtaivSeasonalCheatsEnabled() {
  static const bool on = OptionOn("GTAIV_SEASONAL_CHEATS", false);
  return on;
}

void GtaivToggleSeasonalEvent(SeasonalEvent event) {
  g_request.store(event, std::memory_order_relaxed);
}

void GtaivSeasonalKeyboard(bool playing) {
  if (!GtaivSeasonalCheatsEnabled()) return;
  constexpr std::string_view keys = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 ";
  static std::array<bool, keys.size()> held{};
  static std::array<char, 9> typed{};
  if (!playing) typed.fill(0);
  for (size_t i = 0; i < keys.size(); ++i) {
    const bool down = g_key_down[uint8_t(keys[i])].load(std::memory_order_relaxed);
    const bool pressed = down && !held[i];
    held[i] = down;
    if (!playing || !pressed) continue;
    std::move(typed.begin() + 1, typed.end(), typed.begin());
    typed.back() = i < 26 ? char('a' + i) : keys[i];
    const std::string_view code(typed.data(), typed.size());
    if (code == "scaryface" || code == "letitsnow") {
      GtaivToggleSeasonalEvent(code == "scaryface" ? SeasonalEvent::Halloween : SeasonalEvent::Winter);
      typed.fill(0);
    }
  }
}

// Apply a request after the main loop waits for the render thread. A manual
// choice holds for the session, including after the event is switched off.
SeasonalChange GtaivSelectSeasonalTimecycle(bool enabled) {
  static auto manual = ConfiguredEvent();
  static bool manual_override = manual != SeasonalEvent::None;
  static auto checked = SeasonalEvent::None;
  const auto active = GtaivSeasonalEvent();
  const auto request = g_request.exchange(SeasonalEvent::None, std::memory_order_relaxed);
  if (request != SeasonalEvent::None) {
    manual_override = true;
    manual = request == active ? SeasonalEvent::None : request;
  }
  const auto wanted = manual_override ? manual : enabled ? LocalSeasonalEvent() : SeasonalEvent::None;
  if (wanted == checked) return {};
  checked = wanted;

  auto selected = wanted;
  if (wanted != SeasonalEvent::None) {
    const auto* extended = wanted == SeasonalEvent::Halloween ? "halloweenext.dat" : "snowext.dat";
    if (!ValidTimecycle(BaseTimecycle(wanted), 134) || !ValidTimecycle(extended, 6)) {
      selected = SeasonalEvent::None;
      WarnF("gtaiv: Seasonal Events: %s timecycle files are missing or invalid\n", SeasonalEventName(wanted));
    }
  }
  if (g_event.exchange(selected, std::memory_order_relaxed) == selected) return {};
  const char* notice = nullptr;
  if (selected != SeasonalEvent::None) notice = ActivationNotice(selected, true);
  else if (selected == wanted && (enabled || manual_override)) notice = ActivationNotice(active, false);
  return {true, notice};
}

void GtaivShowSeasonalNotice(Ctx& c, const char* label) {
  hook::KeepRegs keep(c);
  // PRINT_HELP's 1.0.8.0 script wrapper needs an active script. Use the
  // same HUD call and label its wrapper passes at 00B54A58 and 00B54AAA.
  constexpr gaddr kHelp = 0x00F38668;
  constexpr uint32_t kLabelSize = 16;
  c.esp -= kLabelSize;
  const auto address = c.esp;
  std::memcpy(GPtr(address), label, std::strlen(label) + 1);
  const auto hash = uint32_t(CallGuest(c, 0x0045CF50, {address, 0}));
  if (const gaddr text = GtaivUpdateText(hash)) {
    c.ecx = kHelp;
    CallGuest(c, 0x008ABA20, {text, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 1, 0xFFFFFFFFu});
    c.ecx = kHelp;
    CallGuest(c, 0x008AAF00, {address});
  }
  c.esp += kLabelSize;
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
