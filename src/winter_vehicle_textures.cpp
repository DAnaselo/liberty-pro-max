// During a winter event, render the shared vehicle textures with their
// snow variants from FusionFix's fx_rain.wtd.
#include <array>
#include <atomic>
#include <string_view>

#include "hook_util.h"
#include "option.h"
#include "seasonal_events.h"
#include "runtime/log.h"

namespace recomp::gen {
namespace {

struct VehicleTexture {
  std::string_view name;
  uint32_t snow_key;  // the texture's key in FusionFix's dictionary
  bool allow_suffix = false;
};

constexpr VehicleTexture kTextures[] = {
    {"vehicle_generic_glasswindows2", 0xBA60373A},
    {"vehicle_generic_tyrewallblack", 0xD90D52BE, true},
    {"vehicle_generic_glassdirt", 0x90643CE2},
    {"vehicle_genericmud_car", 0x05F9F85F},
    {"vehicle_genericmud_truck", 0x75AD8A97},
};
std::array<std::atomic<uint32_t>, std::size(kTextures)> g_snow;

bool SnowOnVehicles() {
  static const bool on = OptionOn("GTAIV_WINTER_VEHICLE_TEXTURES", true);
  return on;
}

bool LogTextures() {
  static const bool log = OptionOn("GTAIV_LOAD_LOG", false);
  return log;
}

}  // namespace

// FXRain has set its pinned texture dictionary as current. The texture
// dictionary's key lookup takes the dictionary in ecx and the key on
// the stack. Keep using the game's dictionary, texture and device lifetime.
void hook_00A65194(Ctx& c) {
  if (SnowOnVehicles()) {
    const uint32_t dict = Rd32(0x019CE510);
    hook::KeepRegs keep(c);
    unsigned found = 0;
    for (size_t i = 0; i < std::size(kTextures); ++i) {
      c.ecx = dict;
      const uint32_t snow = dict ? uint32_t(CallGuest(c, 0x0043A490, {kTextures[i].snow_key})) : 0;
      g_snow[i].store(snow, std::memory_order_release);
      found += snow != 0;
    }
    if (LogTextures()) WarnF("gtaiv: vehicle snow: %u of 5 variants loaded\n", found);
  }
  c.ecx = Rd32(0x018CAD4C);  // resume the texture factory lookup
}

// Forget the variants before FXRain releases the dictionary.
void hook_00A654F3(Ctx& c) {
  for (auto& texture : g_snow) texture.store(0, std::memory_order_release);
  hook::Push(c, 0x00DB2278);  // "fx_rain"
}

// A grc texture reference's forwarder loads the resolved object in ecx
// and calls its virtual accessor. Swap that object for this call only.
void hook_0041A876(Ctx& c) {
  const uint32_t ref = c.ecx;
  c.ecx = Rd32(ref + 0x18);
  if (!SnowOnVehicles() || GtaivSeasonalEvent() != SeasonalEvent::Winter) return;
  const uint32_t name_address = Rd32(ref + 0x14);
  if (!name_address) return;
  const std::string_view name(reinterpret_cast<const char*>(GPtr(name_address)));
  if (!name.starts_with("vehicle_generic")) return;

  for (size_t i = 0; i < std::size(kTextures); ++i) {
    const auto& texture = kTextures[i];
    if (name != texture.name && !(texture.allow_suffix && name.starts_with(texture.name))) continue;
    if (const uint32_t snow = g_snow[i].load(std::memory_order_acquire)) {
      c.ecx = snow;
      if (LogTextures()) {
        static std::atomic<unsigned> reported{0};
        const unsigned bit = 1u << i;
        if (!(reported.load(std::memory_order_relaxed) & bit) &&
            !(reported.fetch_or(bit, std::memory_order_relaxed) & bit))
          WarnF("gtaiv: vehicle snow: selected %s\n", texture.name.data());
      }
    }
    return;
  }
}

}  // namespace recomp::gen
