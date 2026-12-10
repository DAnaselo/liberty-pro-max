#include "extra_dynamic_shadows.h"

#include <cstdio>

namespace {

int g_failures = 0;

void Expect(bool ok, const char* what, int line) {
  if (ok) return;
  std::fprintf(stderr, "extra_dynamic_shadows_test.cpp:%d: FAILED: %s\n", line, what);
  ++g_failures;
}
#define EXPECT(x) Expect((x), #x, __LINE__)

}  // namespace

int main() {
  using namespace recomp::gen;

  EXPECT(ParseExtraDynamicShadowsMode(nullptr) == 2);
  EXPECT(ParseExtraDynamicShadowsMode("") == 2);
  EXPECT(ParseExtraDynamicShadowsMode("0") == 0);
  EXPECT(ParseExtraDynamicShadowsMode("off") == 0);
  EXPECT(ParseExtraDynamicShadowsMode("1") == 1);
  EXPECT(ParseExtraDynamicShadowsMode("vegetation") == 1);
  EXPECT(ParseExtraDynamicShadowsMode("2") == 2);
  EXPECT(ParseExtraDynamicShadowsMode("props") == 2);
  EXPECT(ParseExtraDynamicShadowsMode("3") == 3);
  EXPECT(ParseExtraDynamicShadowsMode("all") == 3);
  EXPECT(ParseExtraDynamicShadowsMode("unknown") == 2);

  const uint32_t keep = 0x10000005u;
  const uint32_t shadowed = keep | kModelFlagNoShadow | kModelFlagStaticShadow1 | kModelFlagStaticShadow2;

  // Mode 0 never modifies flags.
  EXPECT(ApplyExtraDynamicShadowFlags(shadowed, "ag_bigandbushy", 0) == shadowed);
  EXPECT(ApplyExtraDynamicShadowFlags(shadowed, "bx_firescape", 0) == shadowed);

  // Mode 1 clears vegetation only (case-insensitive substring match).
  EXPECT(ApplyExtraDynamicShadowFlags(shadowed, "AG_BigAndBushy", 1) == keep);
  EXPECT(ApplyExtraDynamicShadowFlags(shadowed, "prefix_azalea_md_ingame_2", 1) == keep);
  EXPECT(ApplyExtraDynamicShadowFlags(shadowed, "bx_firescape", 1) == shadowed);
  EXPECT(ApplyExtraDynamicShadowFlags(shadowed, "some_road_piece", 1) == shadowed);

  // Mode 2 clears vegetation + props/bridges/fences/tracks, not generic roads.
  EXPECT(ApplyExtraDynamicShadowFlags(shadowed, "bx_firescape", 2) == keep);
  EXPECT(ApplyExtraDynamicShadowFlags(shadowed, "metal_fence_01", 2) == keep);
  EXPECT(ApplyExtraDynamicShadowFlags(shadowed, "pedbridge2d_mh8", 2) == keep);
  EXPECT(ApplyExtraDynamicShadowFlags(shadowed, "some_road_piece", 2) == shadowed);

  // Mode 3 also clears generic road/coast/det meshes.
  EXPECT(ApplyExtraDynamicShadowFlags(shadowed, "some_road_piece", 3) == keep);
  EXPECT(ApplyExtraDynamicShadowFlags(shadowed, "city_coast_01", 3) == keep);
  EXPECT(ApplyExtraDynamicShadowFlags(shadowed, "roof_det_01", 3) == keep);

  // Models without bit 13 (no_shadow) keep static_shadow flags untouched.
  const uint32_t already_casts = keep | kModelFlagStaticShadow1 | kModelFlagStaticShadow2;
  EXPECT(ApplyExtraDynamicShadowFlags(already_casts, "bx_firescape", 3) == already_casts);

  if (g_failures == 0) std::printf("extra_dynamic_shadows_test: ok\n");
  return g_failures ? 1 : 0;
}
