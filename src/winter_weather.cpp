// FusionFix's winter precipitation, using the rain and storm effects
// already in GTA IV 1.0.8.0.
#include "hook_util.h"
#include "option.h"
#include "seasonal_events.h"

namespace recomp::gen {
namespace {

bool WinterWeather() {
  static const bool on = OptionOn("GTAIV_WINTER_WEATHER", true);
  return on && GtaivSeasonalEvent() == SeasonalEvent::Winter;
}

}  // namespace

void f_00A64E50_lifted(Ctx& c);
void f_00A64D90_lifted(Ctx& c);

// The render and emitter builders take their output as the only argument.
// They copy the rain or storm XML settings in steady weather, and blend
// them in transitions. FusionFix gives these fields the same snow value
// at both ends. Apply it to the output and leave the XML settings alone.
void f_00A64E50(Ctx& c) {
  const gaddr out = Rd32(c.esp + 4);
  f_00A64E50_lifted(c);
  if (!WinterWeather()) return;
  hook::WrF32(out + 0x04, 0.01f);   // motion blur
  hook::WrF32(out + 0x08, 0.042f);  // radius
  hook::WrF32(out + 0x10, 0.0f);    // secondary radius
  hook::WrF32(out + 0x30, 10.0f);   // tint R
  hook::WrF32(out + 0x34, 10.0f);   // tint G
  hook::WrF32(out + 0x38, 10.0f);   // tint B
  hook::WrF32(out + 0x3C, 0.15f);   // tint A
  for (gaddr at = 0x40; at <= 0x4C; at += 4)
    hook::WrF32(out + at, 1.0f);    // secondary phase tint RGBA
}

void f_00A64D90(Ctx& c) {
  const gaddr out = Rd32(c.esp + 4);
  f_00A64D90_lifted(c);
  if (!WinterWeather()) return;
  hook::WrF32(out + 0x40, -10.0f);  // velocity X
  hook::WrF32(out + 0x44, -10.0f);  // velocity Y
  hook::WrF32(out + 0x48, -5.0f);   // velocity Z
  hook::WrF32(out + 0x50, 4.0f);    // velocity range X
  hook::WrF32(out + 0x54, 4.0f);    // velocity range Y
  hook::WrF32(out + 0x58, -2.2f);   // velocity range Z
  hook::WrF32(out + 0xB8, 0.1f);    // probability of secondary phase
}

// 0081FDA0 loads the rain intensity and passes it to the surface audio
// calculation. Keep the shared weather intensity for particle emission.
void hook_0081FDCC(Ctx& c) {
  x87::LoadF32(c.fpu, WinterWeather() ? 0 : Rd32(0x01311D48));
}

// 009A0BD0 sets wetness for clear, rainy, and transitional weather before
// this common fld1. Clear wetness after the stock calculation in winter.
void hook_009A0F49(Ctx& c) {
  if (WinterWeather()) Wr32(0x01311D90, 0);
  x87::LoadConst(c.fpu, x87::Const::One);
}

}  // namespace recomp::gen
