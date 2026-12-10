// An on/off option from the environment (the launcher sets each): "1" on,
// "0" off, unset its default.
#pragma once

#include <algorithm>
#include <cstdint>
#include <cstdlib>

inline bool OptionOn(const char* name, bool def) {
  const char* e = std::getenv(name);
  if (!e || !*e) return def;
  return *e != '0';
}

namespace recomp::gen {
enum class CutsceneLetterbox { Stock, Off, On };
enum class CutsceneAudioSync { Off, Alternative, On, Smooth, Default };
enum class ExtraNightShadows { Stock, Off, Lamps, LampsAndHeadlights, LampsHeadlightsAndVehicles };
CutsceneAudioSync GtaivCutsceneAudioSync();  // display_menu.cpp
CutsceneLetterbox GtaivCutsceneLetterbox();  // display_menu.cpp
ExtraNightShadows GtaivExtraNightShadows();
bool GtaivVehicleNightShadowsAvailable();
bool GtaivPillarboxEnabled();
bool GtaivPillarboxMenuOwned();
bool GtaivTransparentMapEnabled();
bool GtaivFpsCounterVisible();

inline constexpr int kDefaultRadarZoomDelayMs = 3000;
inline constexpr int kMaxRadarZoomDelayMs = 60000;

inline int ParseRadarZoomDelayMs(const char* value) {
  if (!value || !*value) return kDefaultRadarZoomDelayMs;
  char* end = nullptr;
  const long delay = std::strtol(value, &end, 10);
  if (end == value || *end) return kDefaultRadarZoomDelayMs;
  return static_cast<int>(std::clamp<long>(delay, 0, kMaxRadarZoomDelayMs));
}

// The episodes' option, GTAIV_EPISODES, with its fallback: the one reader
// (src/episodes.cpp).
bool EpisodesOn();
// Whether an episode (1 TLAD, 2 TBoGT) is installed in its folder, so that
// the game takes it (src/episode_files.h; src/episodes.cpp).
bool EpisodeInstalled(uint32_t episode);
}  // namespace recomp::gen
