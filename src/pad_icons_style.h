// Pad icon set selection and script-sprite matching (src/pad_icons.cpp).
// Keeps the option parsing and fallback rules pure C++ so unit tests can cover
// them without SDL or the lifted game image.
//
// Art set order and script texture names follow FusionFix 5.1.2 (GPL-3.0,
// ThirteenAG and contributors, source/buttons.ixx).
#pragma once

#include <cctype>
#include <cstddef>
#include <string>

namespace gtaiv {

struct PadIconSet {
  const char* key;
  const char* prefix;
  const char* label;
};

constexpr PadIconSet kPadIconSets[] = {
    {"xbox360", "", "Xbox 360"},
    {"xbone", "XBONE_", "Xbox One / Series"},
    {"ps3", "PS3_", "PlayStation 3"},
    {"ps4", "PS4_", "PlayStation 4"},
    {"ps5", "PS5_", "PlayStation 5"},
    {"switch", "SWITCH_", "Nintendo Switch"},
    {"steamdeck", "SD_", "Steam Deck"},
    {"steamcontroller", "SC_", "Steam Controller"},
};

constexpr size_t kPadIconSetCount = sizeof kPadIconSets / sizeof kPadIconSets[0];
constexpr int kPadIconsAuto = -1;

// Parse GTAIV_PAD_ICONS_STYLE: "auto" (or empty/unknown) returns kPadIconsAuto;
// a known key (case-insensitive) or decimal index "0".."7" returns 0..7.
inline int ParsePadIconStyle(const char* raw) {
  if (!raw || !*raw) return kPadIconsAuto;
  std::string norm;
  for (const unsigned char* p = reinterpret_cast<const unsigned char*>(raw); *p; ++p) {
    if (!std::isspace(*p)) norm.push_back(char(std::tolower(*p)));
  }
  if (norm.empty() || norm == "auto" || norm == "automatic") return kPadIconsAuto;
  if (norm.size() == 1 && norm[0] >= '0' && norm[0] < char('0' + kPadIconSetCount))
    return norm[0] - '0';
  for (size_t i = 0; i < kPadIconSetCount; ++i) {
    if (norm == kPadIconSets[i].key) return int(i);
  }
  return kPadIconsAuto;
}

// Choose the active art set given an explicit override (or kPadIconsAuto),
// the SDL-detected set, and a predicate checking whether a set's textures are
// loaded. Falls back to Xbox 360 (0) whenever the chosen set is incomplete.
template <typename CompleteFn>
inline int ResolvePadIconSet(int override_style, int detected_style, CompleteFn&& complete) {
  int candidate = (override_style >= 0 && override_style < int(kPadIconSetCount))
                      ? override_style
                      : ((detected_style >= 0 && detected_style < int(kPadIconSetCount)) ? detected_style : 0);
  if (candidate != 0 && !complete(size_t(candidate))) return 0;
  return candidate;
}

// Scripts call GET_TEXTURE with one of these five button names (buttons.ixx).
inline bool IsScriptButtonTexture(const char* name) {
  if (!name || !*name) return false;
  static const char* const kScriptButtons[] = {"A_BUTT", "B_BUTT", "X_BUTT", "LT_BUTT", "RT_BUTT"};
  for (const char* ref : kScriptButtons) {
    const unsigned char* a = reinterpret_cast<const unsigned char*>(name);
    const unsigned char* b = reinterpret_cast<const unsigned char*>(ref);
    while (*a && *b && std::toupper(*a) == *b) {
      ++a;
      ++b;
    }
    if (*a == '\0' && *b == '\0') return true;
  }
  return false;
}

}  // namespace gtaiv
