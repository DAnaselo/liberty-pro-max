// Surface effect groups and particle rules used by the winter event.
#include <array>
#include <atomic>
#include <vector>
#include <strings.h>

#include "hook_util.h"
#include "option.h"
#include "seasonal_events.h"

namespace recomp::gen {
namespace {

constexpr uint32_t kManager = 0x018CB290;
constexpr uint32_t kMaterialSize = 0x3C;
constexpr uint32_t kEffectGroups = 0x20;  // two words at +20h and +22h
constexpr uint32_t kWinterGroups = 23 | (2u << 16);  // GRASS and DIRT

constexpr std::array kWinterSurfaces{
    "concrete", "concrete_freeway", "painted_road", "plaster_board",
    "rumble_strip", "tarmac", "brick_cobble", "paving_slabs",
    "rooftile", "gravel", "railway_gravel", "dirt_dry", "twigs",
    "mud_soft", "bushes", "flowers", "leaves_pile",
};

struct MaterialEffects {
  uint32_t index;
  uint32_t groups;
};

std::atomic<uint32_t> g_material_loads;

bool WinterSurfaceEffects() {
  static const bool on = OptionOn("GTAIV_WINTER_SURFACE_EFFECTS", true);
  return on;
}

bool SuppressedParticle(uint32_t hash) {
  switch (hash) {
    case 0x9EA7160A:  // imp_bullet_sand
    case 0x107FAE47:  // imp_bullet_mud_soft
    case 0xC0D41722:  // ped_foot_sand
    case 0xA73931FF:  // wheel_friction_sand
    case 0x52901658:  // wheel_disp_grass
    case 0x0F94D257:  // wheel_friction_grass
      return true;
    default:
      return false;
  }
}

}  // namespace

void f_00BE3F30_lifted(Ctx& c);
void f_00BE3F30(Ctx& c) {
  const uint32_t manager = c.ecx;
  f_00BE3F30_lifted(c);
  if (manager == Rd32(kManager))
    g_material_loads.fetch_add(1, std::memory_order_release);
}

// Called after the main loop waits for rendering. The material manager's
// indexed lookup (00BE3F00) reads the table and count at +14h and +18h.
// When it reloads materials, the parser (00CBED30) fills both effect IDs.
void GtaivWinterSurfaceFrame() {
  if (!WinterSurfaceEffects()) return;
  const bool winter = GtaivSeasonalEvent() == SeasonalEvent::Winter;
  static uint32_t previous_table = 0, previous_loads = 0;
  static std::vector<MaterialEffects> original;
  static bool applied = false;
  if (!winter && !applied) return;

  const uint32_t manager = Rd32(kManager);
  const uint32_t table = manager ? Rd32(manager + 0x14) : 0;
  const uint32_t loads = g_material_loads.load(std::memory_order_acquire);
  if (table != previous_table || loads != previous_loads) {
    previous_table = table;
    previous_loads = loads;
    original.clear();
    applied = false;
  }
  if (!table || applied == winter) return;
  const uint32_t count = Rd16(manager + 0x18);
  if (!winter) {
    for (const auto& row : original)
      if (row.index < count) Wr32(table + row.index * kMaterialSize + kEffectGroups, row.groups);
    original.clear();
    applied = false;
    return;
  }

  for (uint32_t i = 0; i < count; ++i) {
    const uint32_t material = table + i * kMaterialSize;
    const uint32_t name = Rd32(material + 0x08);
    if (!name) continue;
    const auto* text = reinterpret_cast<const char*>(GPtr(name));
    for (const char* surface : kWinterSurfaces) {
      if (strcasecmp(surface, text) != 0) continue;
      original.push_back({i, Rd32(material + kEffectGroups)});
      Wr32(material + kEffectGroups, kWinterGroups);
      break;
    }
  }
  applied = true;
}

void f_00964BA0_lifted(Ctx& c);
void f_00964BA0(Ctx& c) {
  if (WinterSurfaceEffects() && GtaivSeasonalEvent() == SeasonalEvent::Winter &&
      SuppressedParticle(Rd32(c.esp + 4))) {
    c.eax = 0;
    c.esp += 16;  // the native function's ret 0Ch
    return;
  }
  f_00964BA0_lifted(c);
}

}  // namespace recomp::gen
