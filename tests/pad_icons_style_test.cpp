// Unit tests for pad icon style parsing, fallback resolution, and script
// button sprite matching (src/pad_icons_style.h).

#include "pad_icons_style.h"

#include <cstdio>
#include <cstring>

namespace {

int g_failures = 0;

void Expect(bool ok, const char* what, int line) {
  if (ok) return;
  std::fprintf(stderr, "pad_icons_style_test.cpp:%d: FAILED: %s\n", line, what);
  g_failures++;
}
#define EXPECT(x) Expect((x), #x, __LINE__)

void TestParseStyle() {
  EXPECT(gtaiv::kPadIconSetCount == 8);
  EXPECT(gtaiv::ParsePadIconStyle(nullptr) == gtaiv::kPadIconsAuto);
  EXPECT(gtaiv::ParsePadIconStyle("") == gtaiv::kPadIconsAuto);
  EXPECT(gtaiv::ParsePadIconStyle("auto") == gtaiv::kPadIconsAuto);
  EXPECT(gtaiv::ParsePadIconStyle("Automatic") == gtaiv::kPadIconsAuto);
  EXPECT(gtaiv::ParsePadIconStyle("unknown") == gtaiv::kPadIconsAuto);
  EXPECT(gtaiv::ParsePadIconStyle("8") == gtaiv::kPadIconsAuto);
  EXPECT(gtaiv::ParsePadIconStyle("-1") == gtaiv::kPadIconsAuto);

  const char* keys[] = {"xbox360", "xbone", "ps3", "ps4", "ps5", "switch", "steamdeck", "steamcontroller"};
  const char* prefixes[] = {"", "XBONE_", "PS3_", "PS4_", "PS5_", "SWITCH_", "SD_", "SC_"};
  for (size_t i = 0; i < gtaiv::kPadIconSetCount; ++i) {
    EXPECT(std::strcmp(gtaiv::kPadIconSets[i].key, keys[i]) == 0);
    EXPECT(std::strcmp(gtaiv::kPadIconSets[i].prefix, prefixes[i]) == 0);
    EXPECT(gtaiv::ParsePadIconStyle(keys[i]) == int(i));
    char num[2] = {char('0' + i), '\0'};
    EXPECT(gtaiv::ParsePadIconStyle(num) == int(i));
  }
  EXPECT(gtaiv::ParsePadIconStyle("  PS5 ") == 4);
  EXPECT(gtaiv::ParsePadIconStyle("SteamDeck") == 6);
  EXPECT(gtaiv::ParsePadIconStyle("STEAMCONTROLLER") == 7);
}

void TestResolveSet() {
  auto all_complete = [](size_t) { return true; };
  auto stock_only = [](size_t i) { return i == 0; };
  auto no_steam = [](size_t i) { return i < 6; };

  // Automatic uses detected set when complete, else falls back to Xbox 360.
  EXPECT(gtaiv::ResolvePadIconSet(gtaiv::kPadIconsAuto, 4, all_complete) == 4);
  EXPECT(gtaiv::ResolvePadIconSet(gtaiv::kPadIconsAuto, 4, stock_only) == 0);
  EXPECT(gtaiv::ResolvePadIconSet(gtaiv::kPadIconsAuto, 99, all_complete) == 0);
  EXPECT(gtaiv::ResolvePadIconSet(gtaiv::kPadIconsAuto, -2, all_complete) == 0);

  // Explicit override takes precedence over detected pad when its textures exist.
  EXPECT(gtaiv::ResolvePadIconSet(6, 4, all_complete) == 6);
  EXPECT(gtaiv::ResolvePadIconSet(7, 4, all_complete) == 7);
  EXPECT(gtaiv::ResolvePadIconSet(0, 4, all_complete) == 0);
  // Missing explicit set falls back cleanly to Xbox 360 (0).
  EXPECT(gtaiv::ResolvePadIconSet(6, 4, no_steam) == 0);
  EXPECT(gtaiv::ResolvePadIconSet(5, 4, no_steam) == 5);
}

void TestScriptButtonTextures() {
  EXPECT(gtaiv::IsScriptButtonTexture("A_BUTT"));
  EXPECT(gtaiv::IsScriptButtonTexture("b_butt"));
  EXPECT(gtaiv::IsScriptButtonTexture("X_Butt"));
  EXPECT(gtaiv::IsScriptButtonTexture("LT_BUTT"));
  EXPECT(gtaiv::IsScriptButtonTexture("rt_butt"));
  EXPECT(!gtaiv::IsScriptButtonTexture(nullptr));
  EXPECT(!gtaiv::IsScriptButtonTexture(""));
  EXPECT(!gtaiv::IsScriptButtonTexture("Y_BUTT"));
  EXPECT(!gtaiv::IsScriptButtonTexture("PS5_A_BUTT"));
  EXPECT(!gtaiv::IsScriptButtonTexture("A_BUTT_EXTRA"));
  EXPECT(!gtaiv::IsScriptButtonTexture("CONTROLLER"));
}

}  // namespace

int main() {
  TestParseStyle();
  TestResolveSet();
  TestScriptButtonTextures();
  if (g_failures) return 1;
  std::puts("pad_icons_style_test: ok");
  return 0;
}
