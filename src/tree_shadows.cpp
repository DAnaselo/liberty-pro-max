// Tree shadows and extra dynamic shadows, options (the launcher's Advanced tab
// sets them):
//   GTAIV_TREE_SHADOWS: trees and bushes cast real moving shadows. Which
//     models are trees is decided by the game's own map data: every model the IDE files mark
//     as an "instance" model (the vegetation of props/vegetation/ext_veg.ide).
//     Drawn as ordinary map models they lose the wind sway the instanced
//     drawing gives them; the extended tree shaders sway them again (VS
//     c233, ff_shaders.cpp), so it does anything only with them
//     (GTAIV_FF_SHADERS).
//   GTAIV_EXTRA_DYNAMIC_SHADOWS=0-3 (default 2 with GTAIV_FF_SHADERS): clears
//     the IDE no_shadow / static_shadow flags on selected vegetation, bridges,
//     fire escapes, fences, rail tracks, and props so they cast real shadows.

#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string_view>

#include "extra_dynamic_shadows.h"
#include "hook_util.h"
#include "option.h"
#include "runtime/lifted.h"
#include "runtime/runtime.h"

namespace recomp::gen {

bool FfShadersOn();  // update_folder.cpp

using namespace hook;

// Tree shadows. The IDE "objs" reader (00AC6700) makes a model an
// instance model when its flags have bit 3 or its fifth column is 31 (all
// the trees and bushes of ext_veg.ide, nothing else in the game's data):
// it is taken from the instance model store (008DD4C0, cdecl: name) instead
// of the base model store (008DD450, same arguments), and bit 3 is set in
// its flags. Instance models do not cast the moving shadows the other map
// models cast. Here every such model is taken from the base model store
// (28000 entries, about 25000 used): drawn and shadowed like any other map
// model. Bit 3 stays set as the game sets it (the flag setter 00AC5060 does
// not look at it, nor does 00AC5190 after it). The 9 of them
// whose flags have bit 13 (no shadow) still cast none. The vanilla tree
// shaders take the sway from the instanced drawing (colorize.w), so only
// with the extended shaders, which take it from c233. Read once at load:
// the choice holds until restart. The base store does not check its size
// ([00F3E8B8] its capacity, [00F3E8BC] the count): a model moved there
// only while 2000 entries stay free for the rest of the map data, so a
// mod pack with more vegetation gets instance models (no moving shadows)
// rather than an overrun.
void hook_00AC68D2(Ctx& c) {
  static const bool on = OptionOn("GTAIV_TREE_SHADOWS", true) && FfShadersOn();
  constexpr uint32_t kCapacity = 0x00F3E8B8, kCount = 0x00F3E8BC, kKeepFree = 2000;
  const uint32_t capacity = Rd32(kCapacity), count = Rd32(kCount);
  const bool room = capacity > count && capacity - count > kKeepFree;
  c.eax = uint32_t(CallGuest(c, on && room ? 0x008DD450 : 0x008DD4C0, {}));  // name already pushed
}

// Extra dynamic shadows. In the IDE "objs" reader (00AC6700), at 00AC6920 the
// game calls CBaseModelInfo::SetFlags (00AC51A0, cdecl: pModel, dwFlags, a3)
// with the 3 arguments already pushed and the model's name buffer still on
// the stack at esp+0x60 (frame esp+0x54 + 0x0C pushed bytes). With FusionFix's
// extended shaders enabled, clear no_shadow and static_shadow_1/2 on the
// FusionFix 5.1.2 model list for the selected level (0..3).
void hook_00AC6920(Ctx& c) {
  static const int mode = FfShadersOn() ? ParseExtraDynamicShadowsMode(std::getenv("GTAIV_EXTRA_DYNAMIC_SHADOWS")) : 0;
  if (mode > 0) {
    const uint32_t flags = Rd32(c.esp + 4);
    if ((flags & kModelFlagNoShadow) != 0) {
      const char* raw = reinterpret_cast<const char*>(GPtr(c.esp + 0x60));
      const size_t len = raw ? ::strnlen(raw, 64) : 0;
      const uint32_t updated = ApplyExtraDynamicShadowFlags(flags, std::string_view(raw, len), mode);
      if (updated != flags) Wr32(c.esp + 4, updated);
    }
  }
  CallGuest(c, 0x00AC51A0, {});  // pModel, dwFlags, a3 already pushed
}

}  // namespace recomp::gen
