// The button icons of the pad in use: Xbox 360 (the game's own), Xbox One and
// Series, PS3, PS4, PS5, Switch, Steam Deck and Steam Controller, when the
// update folder's button texture dictionary (update/pc/textures/buttons_360.wtd)
// has those sets beside the game's own, with a prefix on their names.
// GTAIV_PAD_ICONS turns it on (off by default); GTAIV_PAD_ICONS_STYLE picks a
// layout ("auto" detects the first connected gamepad, or an explicit set key).
//
// Art set prefixes, Controller Configuration diagram substitution, and script
// native hooks (GET_CONTROL_VALUE / GET_TEXTURE) follow FusionFix 5.1.2
// (GPL-3.0, ThirteenAG and contributors, source/buttons.ixx).

#include <SDL3/SDL.h>

#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>

#include "hook_util.h"
#include "option.h"
#include "pad_icons_style.h"
#include "runtime/hle/kernel32_state.h"
#include "runtime/lifted.h"
#include "runtime/log.h"
#include "runtime/runtime.h"

namespace recomp::gen {

using namespace hook;

void f_00887E80_lifted(Ctx& c);
void f_00B4DB30_lifted(Ctx& c);
void f_00B09D60_lifted(Ctx& c);

namespace {

constexpr gaddr kLoadTexture = 0x0085DF40;     // thiscall: where to put it; its name
constexpr gaddr kReleaseTexture = 0x0085CE80;  // thiscall: the slot (empty ones too)
constexpr gaddr kDrawTexture = 0x0085CF20;     // thiscall: the slot to bind/draw
constexpr gaddr kGetTexture = 0x00B09B90;      // cdecl: (TextureDict, const char*)
constexpr gaddr kControllerDiagram = 0x010FC6F0;

// The slots the game fills with its button textures, in its order.
struct Slot {
  const char* name;
  gaddr at;
};
constexpr Slot kSlots[] = {
    {"UP_ARROW", 0x011EFB64},
    {"DOWN_ARROW", 0x011EFB68},
    {"LEFT_ARROW", 0x011EFB6C},
    {"RIGHT_ARROW", 0x011EFB70},
    {"DPAD_UP", 0x011EFB74},
    {"DPAD_DOWN", 0x011EFB78},
    {"DPAD_LEFT", 0x011EFB7C},
    {"DPAD_RIGHT", 0x011EFB80},
    {"DPAD_NONE", 0x011EFB84},
    {"DPAD_ALL", 0x011EFB88},
    {"DPAD_LEFTRIGHT", 0x011EFB90},
    {"DPAD_UPDOWN", 0x011EFB8C},
    {"LSTICK_UP", 0x011EFB94},
    {"LSTICK_DOWN", 0x011EFB98},
    {"LSTICK_LEFT", 0x011EFB9C},
    {"LSTICK_RIGHT", 0x011EFBA0},
    {"LSTICK_NONE", 0x011EFBA4},
    {"LSTICK_ALL", 0x011EFBA8},
    {"LSTICK_LEFTRIGHT", 0x011EFBB0},
    {"LSTICK_UPDOWN", 0x011EFBAC},
    {"RSTICK_UP", 0x011EFBB4},
    {"RSTICK_DOWN", 0x011EFBB8},
    {"RSTICK_LEFT", 0x011EFBBC},
    {"RSTICK_RIGHT", 0x011EFBC0},
    {"RSTICK_NONE", 0x011EFBC4},
    {"RSTICK_ALL", 0x011EFBC8},
    {"RSTICK_LEFTRIGHT", 0x011EFBD0},
    {"RSTICK_UPDOWN", 0x011EFBCC},
    {"A_BUTT", 0x011EFBD4},
    {"B_BUTT", 0x011EFBD8},
    {"Y_BUTT", 0x011EFBE0},
    {"X_BUTT", 0x011EFBDC},
    {"LB_BUTT", 0x011EFBE4},
    {"LT_BUTT", 0x011EFBE8},
    {"RB_BUTT", 0x011EFBEC},
    {"RT_BUTT", 0x011EFBF0},
    {"START_BUTT", 0x011EFBF4},
    {"BACK_BUTT", 0x011EFBF8},
    {"A_BUTT", 0x011EFBFC},
    {"B_BUTT", 0x011EFC00},
};

constexpr size_t kPrefixCount = gtaiv::kPadIconSetCount;
constexpr size_t kSlotCount = sizeof kSlots / sizeof kSlots[0];
constexpr size_t kSetSize = kSlotCount + 1;  // the controller diagram follows the button icons

gaddr g_slots = 0;
uint32_t SlotOf(size_t prefix, size_t slot) { return g_slots + uint32_t(prefix * kSetSize + slot) * 4; }
bool Complete(size_t prefix) {
  if (!g_slots || prefix >= kPrefixCount) return false;
  for (size_t s = 0; s < kSlotCount; s++)
    if (!Rd32(SlotOf(prefix, s))) return false;
  return true;
}
bool g_loaded = false;
int g_shown = 0;

bool On() {
  static const bool on = OptionOn("GTAIV_PAD_ICONS", false);
  return on;
}

int ConfiguredStyle() {
  static const int style = gtaiv::ParsePadIconStyle(std::getenv("GTAIV_PAD_ICONS_STYLE"));
  return style;
}

int PrefixFor(SDL_GamepadType type) {
  switch (type) {
    case SDL_GAMEPAD_TYPE_XBOXONE: return 1;
    case SDL_GAMEPAD_TYPE_PS3: return 2;
    case SDL_GAMEPAD_TYPE_PS4: return 3;
    case SDL_GAMEPAD_TYPE_PS5: return 4;
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_PRO:
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_LEFT:
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_RIGHT:
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_PAIR: return 5;
    default: return 0;
  }
}

int DetectedPrefix() {
  int count = 0;
  SDL_JoystickID* ids = SDL_GetGamepads(&count);
  const int prefix = ids && count ? PrefixFor(SDL_GetGamepadTypeForID(ids[0])) : 0;
  SDL_free(ids);
  return prefix;
}

void ApplyShown(int wanted) {
  if (!g_loaded || wanted == g_shown) return;
  for (size_t s = 0; s < kSlotCount; s++) Wr32(kSlots[s].at, Rd32(SlotOf(size_t(wanted), s)));
  g_shown = wanted;
  WarnF("gtaiv: pad icons: %s\n", gtaiv::kPadIconSets[size_t(wanted)].label);
}

}  // namespace

// After the game has loaded its own button textures (push ebp, replaced): the others.
void hook_0088798D(Ctx& c) {
  Push(c, c.ebp);
  if (!On()) return;
  KeepRegs keep(c);
  const uint32_t esp = c.esp;  // (KeepRegs leaves it)
  const uint32_t base = (esp - 0x200) & ~0xFu;
  c.esp = base;
  const uint32_t name = base + 0x110;
  // In lasting memory: the game keeps where a texture's pointer is, to clear it
  // later. Made once: a reload fills the same slots again.
  if (!g_slots) g_slots = HeapAllocProcess(kPrefixCount * kSetSize * 4, true);
  if (!g_slots) {
    c.esp = esp;
    return;
  }
  for (size_t s = 0; s < kSlotCount; ++s) Wr32(SlotOf(0, s), Rd32(kSlots[s].at));
  int complete = Complete(0) ? 1 : 0;
  int diagrams = 0;
  for (size_t p = 1; p < kPrefixCount; p++) {
    for (size_t s = 0; s < kSetSize; s++) {
      const uint32_t slot = SlotOf(p, s);
      const std::string text =
          std::string(gtaiv::kPadIconSets[p].prefix) + (s == kSlotCount ? "CONTROLLER" : kSlots[s].name);
      std::strncpy(reinterpret_cast<char*>(GPtr(name)), text.c_str(), 47);
      reinterpret_cast<char*>(GPtr(name))[47] = '\0';
      c.esp = base;  // (the callee takes its argument off, and CallGuest again)
      c.ecx = slot;
      CallGuest(c, kLoadTexture, {name});
    }
    complete += Complete(p);
    diagrams += Rd32(SlotOf(p, kSlotCount)) != 0;
  }
  c.esp = esp;
  g_loaded = true;
  g_shown = 0;
  WarnF("gtaiv: pad icons: %d sets, %d diagrams\n", complete, diagrams);
  const int style = ConfiguredStyle();
  const int initial = gtaiv::ResolvePadIconSet(style, style == gtaiv::kPadIconsAuto ? DetectedPrefix() : 0, Complete);
  ApplyShown(initial);
}

// Controller Configuration loads its stock diagram after the button archive.
// Keep that load: the diagram's draw call uses its slot, while the alternate
// diagrams above are loaded from FusionFix's button archive.
void hook_007C5B03(Ctx& c) {
  CallGuest(c, kLoadTexture, {Rd32(c.esp)});
  c.esp += 4;  // the original thiscall consumed its pushed texture name
  if (!On()) return;
  int diagrams = 0;
  if (g_slots)
    for (size_t p = 1; p < kPrefixCount; ++p) diagrams += Rd32(SlotOf(p, kSlotCount)) != 0;
  WarnF("gtaiv: controller diagrams: %d alternate sets (stock %s)\n", diagrams,
        Rd32(kControllerDiagram) ? "loaded" : "missing");
}

// The game releasing its button textures (CMenuManager's, before a reload or
// at the end): its slots get back the textures it loaded, which it releases
// itself, and the other sets loaded above are released here. Otherwise a set
// shown in its slots would be released in place of the game's own, which
// would never be, and the rest of the sets never at all.
void f_00887E80(Ctx& c) {
  if (g_loaded) {
    KeepRegs keep(c);
    for (size_t s = 0; s < kSlotCount; s++) Wr32(kSlots[s].at, Rd32(SlotOf(0, s)));
    for (size_t p = 1; p < kPrefixCount; p++) {
      for (size_t s = 0; s < kSetSize; s++) {
        c.ecx = SlotOf(p, s);
        CallGuest(c, kReleaseTexture, {});
        Wr32(SlotOf(p, s), 0);
      }
    }
    g_loaded = false;
    g_shown = 0;
  }
  f_00887E80_lifted(c);
}

// The controller options draw the diagram from a separate stock slot.
// Substitute the selected texture only for the draw, preserving ownership.
void hook_007C2465(Ctx& c) {
  const uint32_t selected = On() && g_loaded && g_shown ? Rd32(SlotOf(size_t(g_shown), kSlotCount)) : 0;
  const uint32_t stock = selected ? Rd32(kControllerDiagram) : 0;
  if (selected) Wr32(kControllerDiagram, selected);
  CallGuest(c, kDrawTexture, {});
  if (selected) Wr32(kControllerDiagram, stock);
}

// Once a frame: the set of the pad in use (or the explicitly chosen layout).
void GtaivPadIconsFrame() {
  if (!On() || !g_loaded) return;
  const int style = ConfiguredStyle();
  if (style != gtaiv::kPadIconsAuto) {
    ApplyShown(gtaiv::ResolvePadIconSet(style, 0, Complete));
    return;
  }
  static uint32_t frames = 0;
  if (++frames % 30 != 1) return;
  ApplyShown(gtaiv::ResolvePadIconSet(gtaiv::kPadIconsAuto, DetectedPrefix(), Complete));
}

// FusionFix's scripts ask GET_CONTROL_VALUE(99, 99) for the active art set
// and (99, 98) whether that query is available. An Automatic selection uses
// the detected set currently shown in the frontend.
void f_00B4DB30(Ctx& c) {
  if (!On()) return f_00B4DB30_lifted(c);
  const uint32_t script_ctx = Rd32(c.esp + 4);
  const uint32_t args = Rd32(script_ctx + 8);
  if (Rd32(args) != 99) return f_00B4DB30_lifted(c);
  const uint32_t control = Rd32(args + 4);
  if (control != 98 && control != 99) return f_00B4DB30_lifted(c);
  Wr32(Rd32(script_ctx), control == 98 ? 1u : uint32_t(g_shown));
  c.esp += 4;
}

// Scripts requesting button sprites via GET_TEXTURE get the active set's
// prefixed texture when present, falling back to the game's Xbox 360 sprite.
void f_00B09D60(Ctx& c) {
  if (!On() || g_shown <= 0) return f_00B09D60_lifted(c);
  const uint32_t script_ctx = Rd32(c.esp + 4);
  const uint32_t args = Rd32(script_ctx + 8);
  const uint32_t dict = Rd32(args);
  const uint32_t name_ptr = Rd32(args + 4);
  if (!name_ptr) return f_00B09D60_lifted(c);
  const char* raw = reinterpret_cast<const char*>(GPtr(name_ptr));
  if (!gtaiv::IsScriptButtonTexture(raw)) return f_00B09D60_lifted(c);
  uint32_t tex = 0;
  {
    KeepRegs keep(c);
    const uint32_t esp = c.esp;
    const uint32_t base = (esp - 0x100) & ~0xFu;
    const uint32_t name_buf = base + 0x40;
    const std::string prefixed = std::string(gtaiv::kPadIconSets[size_t(g_shown)].prefix) + raw;
    std::strncpy(reinterpret_cast<char*>(GPtr(name_buf)), prefixed.c_str(), 63);
    reinterpret_cast<char*>(GPtr(name_buf))[63] = '\0';
    c.esp = base;
    tex = uint32_t(CallGuest(c, kGetTexture, {dict, name_buf}));
    c.esp = esp;
  }
  if (tex) {
    Wr32(Rd32(script_ctx), tex);
    c.esp += 4;
    return;
  }
  f_00B09D60_lifted(c);
}

}  // namespace recomp::gen
