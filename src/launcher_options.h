// The port's options, shared by the Mac launcher (launcher_mac.mm) and the
// iPad's (launcher_ios.mm): their keys in the user defaults, the community
// fixes and FusionFix shader choices, the defaults, and the environment
// variables the game reads them from (ApplyOptions). Included by one
// source file per target.
#pragma once

#import <Foundation/Foundation.h>

#include <algorithm>
#include <cstdlib>
#include <string>

#include "episode_files.h"
#include "option.h"

namespace {

NSString* const kFolderKey = @"GameFolder";
NSString* const kWindowKey = @"Windowed";
NSString* const kWindowModeInGameKey = @"WindowModeInGame";
NSString* const kBorderlessKey = @"BorderlessWindow";
NSString* const kBorderlessInGameKey = @"BorderlessWindowInGame";
constexpr NSInteger kWindowModeInGame = 2;

inline NSInteger WindowModeSelection(NSUserDefaults* d) {
  if ([d boolForKey:kWindowModeInGameKey]) return kWindowModeInGame;
  return [d boolForKey:kWindowKey] ? 1 : 0;
}

inline void ApplyWindowModeOwner(NSUserDefaults* d) {
  if ([d boolForKey:kWindowModeInGameKey]) {
    setenv("GTAIV_WINDOWED_OWNER", "menu", 1);
    setenv("GTAIV_WINDOWED", [d boolForKey:kWindowKey] ? "1" : "0", 1);
    setenv("GTAIV_FULLSCREEN", "desktop", 1);
  } else {
    unsetenv("GTAIV_WINDOWED_OWNER");
    unsetenv("GTAIV_WINDOWED");
  }
}

inline void ApplyBorderlessOwner(NSUserDefaults* d) {
  setenv("GTAIV_WINDOW_BORDERLESS", [d boolForKey:kBorderlessKey] ? "1" : "0", 1);
  if ([d boolForKey:kBorderlessInGameKey]) setenv("GTAIV_WINDOW_BORDERLESS_OWNER", "menu", 1);
  else unsetenv("GTAIV_WINDOW_BORDERLESS_OWNER");
}

NSString* const kTouchKey = @"TouchControls";
NSString* const kOverNotchKey = @"FullScreenOverNotch";
NSString* const kVsyncKey = @"VerticalSync";  // 0 the game's setting, 1 on, 2 off
// The Mac's frame limit (the iPad has its own, launcher_ios.mm): 0 off, 1-3 an entry of kMacFrameLimits.
NSString* const kFrameLimitKey = @"FrameLimit";
NSString* const kFrameLimitInGameKey = @"FrameLimitInGame";
const int kMacFrameLimits[] = {0, 30, 60, 120};
constexpr NSInteger kFrameLimitInGame = 4;

inline NSInteger FrameLimitSelection(NSUserDefaults* d) {
  if ([d boolForKey:kFrameLimitInGameKey]) return kFrameLimitInGame;
  return std::clamp<NSInteger>([d integerForKey:kFrameLimitKey], 0, kFrameLimitInGame - 1);
}

inline void ApplyFrameLimitOwner(NSUserDefaults* d) {
  if ([d boolForKey:kFrameLimitInGameKey]) setenv("GTAIV_FPS_LIMIT_OWNER", "menu", 1);
  else unsetenv("GTAIV_FPS_LIMIT_OWNER");
}
NSString* const kMetalFXKey = @"MetalFX";      // earlier versions: on/off
NSString* const kAntiAliasingKey = @"AntiAliasing";  // 0 off, 1 SMAA, 2 MetalFX, 3 TAA, 4 SMAA + MetalFX spatial
NSString* const kMetalFXScaleKey = @"MetalFXScale";  // 0 native, 1 quality, 2 balanced, 3 performance
// The sharpening after TAA and MetalFX: 0 off, 1 low, 2 medium, 3 high.
// (The key keeps its name from when it was TAA's only.)
NSString* const kTaaSharpeningKey = @"TaaSharpening";
// RECOMP_SHARPNESS for each: the runtime's amount, 0..1 to 2..0 stops of
// RCAS (1, half and a fifth of a stop for low, medium and high).
inline const char* SharpnessFor(NSInteger level) {
  static const char* const kSharpness[] = {"0", "0.5", "0.75", "0.9"};
  return kSharpness[std::clamp<NSInteger>(level, 0, 3)];
}
// Whether an anti-aliasing choice (kAntiAliasingKey) is sharpened: TAA and
// both MetalFX upscales are; off and SMAA are not (their option greyed).
inline bool SharpeningApplies(NSInteger aa) { return aa >= 2 && aa <= 4; }
// The console gamma: 0 off, 1 the Xbox 360's
// (sRGB decoded, BT.709 encoded), 2 the PS3's (a power of 1.2), the
// runtime's RECOMP_OUTPUT_CURVE for each (nullptr: none).
NSString* const kConsoleGammaKey = @"ConsoleGamma";
inline const char* OutputCurveFor(NSInteger mode) {
  static const char* const kCurves[] = {nullptr, "bt709", "1.2"};
  return kCurves[std::clamp<NSInteger>(mode, 0, 2)];
}
// The timecycle's colour filter (colour_filter.h): 0 unset (the game's own,
// natural with ray tracing), 1 natural, 2 cool; GTAIV_COLOUR_FILTER for each
// (nullptr: unset).
NSString* const kColourFilterKey = @"ColourFilter";
inline const char* ColourFilterFor(NSInteger mode) {
  static const char* const kFilters[] = {nullptr, "natural", "cool"};
  return kFilters[std::clamp<NSInteger>(mode, 0, 2)];
}
NSString* const kHudKey = @"PerformanceOverlay";
NSString* const kSkipKey = @"SkipLauncher";
NSString* const kSkipIntroKey = @"SkipIntro";
NSString* const kSkipIntroInGameKey = @"SkipIntroInGame";
NSString* const kContinueKey = @"ContinueLastSave";
NSString* const kContinueInGameKey = @"ContinueLastSaveInGame";
NSString* const kRunInBackgroundKey = @"RunInBackground";
NSString* const kRunInBackgroundInGameKey = @"RunInBackgroundInGame";
// The game in the system's language (YES) or always in English (NO).
NSString* const kSystemLanguageKey = @"SystemLanguage";
// The Mac, iPhone and iPad launchers' explicit choice; absent in older versions.
NSString* const kGameLanguageKey = @"GameLanguage";
inline NSArray<NSString*>* LauncherLanguageTitles() {
  return @[ @"Same as the system", @"English", @"French", @"German", @"Italian", @"Spanish", @"Russian" ];
}
inline NSString* LauncherLanguageCode(NSInteger index) {
  return @[ @"system", @"en", @"fr", @"de", @"it", @"es", @"ru" ][std::clamp<NSInteger>(index, 0, 6)];
}
inline NSInteger LauncherLanguageIndex(NSUserDefaults* d) {
  id saved = [d objectForKey:kGameLanguageKey];
  if (!saved) return [d boolForKey:kSystemLanguageKey] ? 0 : 1;
  for (NSInteger i = 0; i < 7; ++i)
    if ([LauncherLanguageCode(i) isEqual:saved]) return i;
  return 0;
}
// Called by the Mac, iPhone and iPad launchers after ApplyOptions. The marker lets an
// explicit choice win over SETTINGS.CFG, and identifies an override to clear
// if a relaunched launcher returns to following the system.
inline void ApplyLauncherLanguage(NSUserDefaults* d) {
  const NSInteger index = LauncherLanguageIndex(d);
  if (index == 0) {
    const char* previous = std::getenv("GTAIV_LAUNCHER_LANGUAGE");
    if (previous && std::string(previous) == "1") unsetenv("GTAIV_LANG_ID");
    unsetenv("GTAIV_LAUNCHER_LANGUAGE");
    setenv("GTAIV_SYSTEM_LANGUAGE", "1", 1);
    return;
  }
  static const char* const ids[] = {"", "0x0409", "0x040C", "0x0407", "0x0410", "0x0C0A", "0x0419"};
  setenv("GTAIV_LANG_ID", ids[index], 1);
  setenv("GTAIV_SYSTEM_LANGUAGE", "0", 1);
  setenv("GTAIV_LAUNCHER_LANGUAGE", "1", 1);
}
// The player's mods (mods.cpp).
NSString* const kModsKey = @"Mods";
// Advanced: 0 the game's own, 1 high.
NSString* const kShadowsKey = @"ShadowResolution";
NSString* const kReflectionsKey = @"ReflectionResolution";
// 0 off, 1 shadows, 2 reflections (and shadows); shown where the GPU
// traces rays in hardware: x86recomp's RtSupported, runtime/gfx/
// rt_support.h.
NSString* const kRayTracingKey = @"RayTracing";
NSString* const kFastLoadingKey = @"FastLoading";

struct CameraChoice {
  NSString* owner;
  NSString* key;
  NSString* title;
  const char* env;
  NSArray<NSString*>* items;
  NSInteger initial;
};

inline const auto& CameraChoices() {
  static NSArray<NSString*>* const delays =
      @[ @"0 s", @"0.5 s", @"1 s", @"1.5 s", @"2 s", @"2.5 s", @"3 s", @"3.5 s", @"4 s", @"4.5 s" ];
  static NSArray<NSString*>* const speeds = @[ @"0 (stock)", @"1", @"2", @"3", @"4", @"5", @"6", @"7" ];
  static const CameraChoice choices[] = {
      {@"CustomOnFootCameraDelay", @"OnFootMouseDelay", @"On-foot mouse delay", "GTAIV_ON_FOOT_MOUSE_DELAY_STEPS", delays, 4},
      {@"CustomOnFootCameraDelay", @"OnFootPadDelay", @"On-foot controller delay", "GTAIV_ON_FOOT_PAD_DELAY_STEPS", delays, 0},
      {@"CustomVehicleCameraDelay", @"VehicleMouseDelay", @"Vehicle mouse delay", "GTAIV_VEHICLE_MOUSE_DELAY_STEPS", delays, 0},
      {@"CustomVehicleCameraDelay", @"VehiclePadDelay", @"Vehicle controller delay", "GTAIV_VEHICLE_PAD_DELAY_STEPS", delays, 0},
      {@"CustomVehicleCameraReturnSpeed", @"VehicleMouseReturnSpeed", @"Vehicle mouse return speed", "GTAIV_VEHICLE_MOUSE_RETURN_SPEED", speeds, 3},
      {@"CustomVehicleCameraReturnSpeed", @"VehiclePadReturnSpeed", @"Vehicle controller return speed", "GTAIV_VEHICLE_PAD_RETURN_SPEED", speeds, 0},
  };
  return choices;
}

inline NSInteger CameraChoiceIndex(NSUserDefaults* d, const CameraChoice& choice) {
  return std::clamp<NSInteger>([d integerForKey:choice.key], 0, NSInteger(choice.items.count) - 1);
}


NSString* const kRadarZoomDelayMsKey = @"RadarZoomDelayMs";
inline int LauncherRadarZoomDelayMs(NSUserDefaults* d) {
  return recomp::gen::ParseRadarZoomDelayMs([d stringForKey:kRadarZoomDelayMsKey].UTF8String);
}

NSString* const kCustomCameraSensitivityKey = @"CustomCameraSensitivity";
NSString* const kPadLookSensitivityKey = @"PadLookSensitivity";
NSString* const kPadAimSensitivityKey = @"PadAimSensitivity";
NSString* const kMouseAimSensitivityKey = @"MouseAimSensitivity";

inline NSArray<NSString*>* CameraSensitivitySteps() {
  return @[
    @"0", @"1", @"2", @"3", @"4", @"5", @"6", @"7", @"8", @"9", @"10",
    @"11", @"12", @"13", @"14", @"15", @"16", @"17", @"18", @"19", @"20",
  ];
}
inline NSInteger CameraSensitivityIndex(NSUserDefaults* d, NSString* key) {
  return std::clamp<NSInteger>([d integerForKey:key], 0, 20);
}
inline NSArray* CameraSensitivityRows() {
  return @[
    @[ @"Controller look sensitivity:", kPadLookSensitivityKey, CameraSensitivitySteps() ],
    @[ @"Controller aim sensitivity:", kPadAimSensitivityKey, CameraSensitivitySteps() ],
    @[ @"Mouse aim sensitivity:", kMouseAimSensitivityKey, CameraSensitivitySteps() ],
  ];
}
NSString* const kFovKey = @"ExtraFieldOfView";  // 0-4: +0, +5, +10, +15, +20 degrees
NSString* const kFovInGameKey = @"ExtraFieldOfViewInGame";
constexpr NSInteger kFovInGame = 5;

inline NSInteger LauncherFovIndex(NSUserDefaults* d) {
  return std::clamp<NSInteger>([d integerForKey:kFovKey], 0, kFovInGame - 1);
}

inline NSInteger FovSelection(NSUserDefaults* d) {
  return [d boolForKey:kFovInGameKey] ? kFovInGame : LauncherFovIndex(d);
}

inline void ApplyFovOwner(NSUserDefaults* d) {
  if ([d boolForKey:kFovInGameKey]) setenv("GTAIV_FOV_OWNER", "menu", 1);
  else unsetenv("GTAIV_FOV_OWNER");
}

NSString* const kStunPunchKey = @"StunPunchAnywhere";
NSString* const kExecutionsKey = @"ExecutionsAnywhere";
// GTAIV_ACHIEVEMENT_STYLE. The titles are the launcher's; the keys are the env.
NSString* const kAchievementStyleKey = @"AchievementStyle";
inline NSArray<NSString*>* AchievementStyleTitles() {
  return @[ @"Classic", @"Silver", @"Minimal", @"Glass", @"Gold", @"Crest", @"Card" ];
}
inline NSArray<NSString*>* AchievementStyleKeys() {
  return @[ @"classic", @"silver", @"minimal", @"glass", @"gold", @"crest", @"card" ];
}
inline NSInteger AchievementStyleIndex(NSString* key) {
  const NSUInteger i = [AchievementStyleKeys() indexOfObject:key.lowercaseString ?: @""];
  return i == NSNotFound ? 0 : NSInteger(i);
}
// GTAIV_ACHIEVEMENT_POSITION. Default keeps each style's own corner.
NSString* const kAchievementPositionKey = @"AchievementPosition";
inline NSArray<NSString*>* AchievementPositionTitles() {
  return @[ @"Default", @"Top left", @"Top right", @"Bottom left", @"Bottom right", @"Top centre", @"Bottom centre" ];
}
inline NSArray<NSString*>* AchievementPositionKeys() {
  return @[ @"default", @"top_left", @"top_right", @"bottom_left", @"bottom_right", @"top", @"bottom" ];
}
inline NSInteger AchievementPositionIndex(NSString* key) {
  const NSUInteger i = [AchievementPositionKeys() indexOfObject:key.lowercaseString ?: @""];
  return i == NSNotFound ? 0 : NSInteger(i);
}
// GTAIV_PAD_ICONS_STYLE: automatic (first connected gamepad) or a fixed art set.
NSString* const kPadIconsStyleKey = @"PadIconsStyle";
inline NSArray<NSString*>* PadIconsStyleTitles() {
  return @[
    @"Automatic (connected pad)", @"Xbox 360", @"Xbox One / Series", @"PlayStation 3", @"PlayStation 4",
    @"PlayStation 5", @"Nintendo Switch", @"Steam Deck", @"Steam Controller"
  ];
}
inline NSArray<NSString*>* PadIconsStyleKeys() {
  return @[ @"auto", @"xbox360", @"xbone", @"ps3", @"ps4", @"ps5", @"switch", @"steamdeck", @"steamcontroller" ];
}
inline NSInteger PadIconsStyleIndex(NSString* key) {
  const NSUInteger i = [PadIconsStyleKeys() indexOfObject:key.lowercaseString ?: @""];
  return i == NSNotFound ? 0 : NSInteger(i);
}

// Keep the existing Bloom checkbox value for users upgrading the launcher.
NSString* const kBloomKey = @"Bloom";
NSString* const kBloomInGameKey = @"BloomInGame";

inline NSInteger BloomSelection(NSUserDefaults* d) {
  if ([d boolForKey:kBloomInGameKey]) return 2;
  return [d boolForKey:kBloomKey] ? 1 : 0;
}

inline void ApplyBloomOwner(NSUserDefaults* d) {
  if ([d boolForKey:kBloomInGameKey]) setenv("GTAIV_BLOOM_OWNER", "menu", 1);
  else unsetenv("GTAIV_BLOOM_OWNER");
}

NSString* const kScreenFilterKey = @"ScreenFilter";
NSString* const kScreenFilterInGameKey = @"ScreenFilterInGame";
constexpr NSInteger kScreenFilterInGame = 5;

inline NSInteger ScreenFilterPreset(NSUserDefaults* d) {
  const NSInteger preset = [d integerForKey:kScreenFilterKey];
  return preset >= 0 && preset < kScreenFilterInGame ? preset : 0;
}

inline NSInteger ScreenFilterSelection(NSUserDefaults* d) {
  return [d boolForKey:kScreenFilterInGameKey] ? kScreenFilterInGame : ScreenFilterPreset(d);
}

inline void ApplyScreenFilter(NSUserDefaults* d) {
  setenv("GTAIV_FF_SCREEN_FILTER", std::to_string(ScreenFilterPreset(d)).c_str(), 1);
  if ([d boolForKey:kScreenFilterInGameKey]) setenv("GTAIV_FF_SCREEN_FILTER_OWNER", "menu", 1);
  else unsetenv("GTAIV_FF_SCREEN_FILTER_OWNER");
}

NSString* const kInstantStopTaxiKey = @"InstantStopTaxi";
NSString* const kInstantStopTaxiInGameKey = @"InstantStopTaxiInGame";

inline NSInteger InstantStopTaxiSelection(NSUserDefaults* d) {
  if ([d boolForKey:kInstantStopTaxiInGameKey]) return 2;
  return [d boolForKey:kInstantStopTaxiKey] ? 1 : 0;
}

inline void ApplyInstantStopTaxi(NSUserDefaults* d) {
  setenv("GTAIV_FF_INSTANT_TAXI_STOP", [d boolForKey:kInstantStopTaxiKey] ? "1" : "0", 1);
  if ([d boolForKey:kInstantStopTaxiInGameKey]) setenv("GTAIV_FF_INSTANT_TAXI_STOP_OWNER", "menu", 1);
  else unsetenv("GTAIV_FF_INSTANT_TAXI_STOP_OWNER");
}

NSString* const kDisableWardrobeTransitionKey = @"DisableWardrobeTransition";
NSString* const kWardrobeTransitionInGameKey = @"WardrobeTransitionInGame";

inline NSInteger WardrobeTransitionSelection(NSUserDefaults* d) {
  if ([d boolForKey:kWardrobeTransitionInGameKey]) return 2;
  return [d boolForKey:kDisableWardrobeTransitionKey] ? 1 : 0;
}

inline void ApplyWardrobeTransition(NSUserDefaults* d) {
  setenv("GTAIV_FF_NO_WARDROBE_FADE", [d boolForKey:kDisableWardrobeTransitionKey] ? "1" : "0", 1);
  if ([d boolForKey:kWardrobeTransitionInGameKey]) setenv("GTAIV_FF_NO_WARDROBE_FADE_OWNER", "menu", 1);
  else unsetenv("GTAIV_FF_NO_WARDROBE_FADE_OWNER");
}

NSString* const kCenteredCarCameraKey = @"CenteredCarCamera";
NSString* const kCenteredFootCameraKey = @"CenteredFootCamera";
NSString* const kCenteredCarCameraInGameKey = @"CenteredCarCameraInGame";
NSString* const kCenteredFootCameraInGameKey = @"CenteredFootCameraInGame";
NSString* const kAlwaysRunKey = @"AlwaysRun";
NSString* const kAlwaysRunInGameKey = @"AlwaysRunInGame";
NSString* const kAutoClimbLaddersKey = @"AutoLadders";
NSString* const kAutoClimbLaddersInGameKey = @"AutoLaddersInGame";
NSString* const kScopedMovementKey = @"SniperMovement";
NSString* const kScopedMovementInGameKey = @"SniperMovementInGame";
NSString* const kExtendedSniperKey = @"ExtendedSniper";
NSString* const kExtendedSniperInGameKey = @"ExtendedSniperInGame";

NSString* const kCutsceneClockKey = @"CutsceneClock";
NSString* const kCutsceneAudioSyncKey = @"CutsceneAudioSync";
constexpr NSInteger kCutsceneAudioSyncInGame = 5;

inline NSInteger CutsceneAudioSyncSelection(NSUserDefaults* d) {
  const NSInteger selection = [d integerForKey:kCutsceneAudioSyncKey];
  return selection >= 0 && selection <= kCutsceneAudioSyncInGame ? selection : 0;
}

inline void ApplyCutsceneAudioSync(NSUserDefaults* d) {
  const NSInteger selection = CutsceneAudioSyncSelection(d);
  if (selection == kCutsceneAudioSyncInGame) setenv("GTAIV_CUTSCENE_SYNC_OWNER", "menu", 1);
  else unsetenv("GTAIV_CUTSCENE_SYNC_OWNER");
  if (selection > 0 && selection < kCutsceneAudioSyncInGame)
    setenv("GTAIV_CUTSCENE_SYNC_MODE", std::to_string(selection - 1).c_str(), 1);
  else
    unsetenv("GTAIV_CUTSCENE_SYNC_MODE");
}

NSString* const kAltDialogueKey = @"AltDialogue";
NSString* const kAltDialogueInGameKey = @"AltDialogueInGame";

NSString* const kCameraShakeKey = @"CameraShake";
NSString* const kCameraShakeInGameKey = @"CameraShakeInGame";
NSString* const kActionCameraKey = @"ActionCamera";
NSString* const kActionCameraInGameKey = @"ActionCameraInGame";
NSString* const kStuntJumpCameraKey = @"StuntJumpCamera";
NSString* const kStuntJumpCameraInGameKey = @"StuntJumpCameraInGame";
NSString* const kTurnIndicatorsKey = @"TurnIndicators";
NSString* const kTurnIndicatorsInGameKey = @"TurnIndicatorsInGame";
NSString* const kBulletTracersKey = @"BulletTracers";
NSString* const kBulletTracersInGameKey = @"BulletTracersInGame";

inline NSInteger ControlsToggleSelection(NSUserDefaults* d, NSString* key, NSString* in_game_key) {
  if ([d boolForKey:in_game_key]) return 2;
  return [d boolForKey:key] ? 1 : 0;
}

// Preserve each launcher override while Controls owns the setting.
struct ControlsToggleChoice {
  NSString* key;
  NSString* inGameKey;
  NSString* title;
  const char* ownerEnv;

  NSInteger Selection(NSUserDefaults* d) const {
    return ControlsToggleSelection(d, key, inGameKey);
  }

  void StoreSelection(NSUserDefaults* d, NSInteger selection) const {
    [d setBool:selection == 2 forKey:inGameKey];
    if (selection < 2) [d setBool:selection == 1 forKey:key];
  }

  void ApplyOwner(NSUserDefaults* d) const {
    if ([d boolForKey:inGameKey]) setenv(ownerEnv, "menu", 1);
    else unsetenv(ownerEnv);
  }
};

const ControlsToggleChoice kCenteredCarCamera = {
    kCenteredCarCameraKey, kCenteredCarCameraInGameKey, @"Centred car camera", "GTAIV_CENTERED_CAR_CAMERA_OWNER"};
const ControlsToggleChoice kCenteredFootCamera = {
    kCenteredFootCameraKey, kCenteredFootCameraInGameKey, @"Centred on-foot camera", "GTAIV_CENTERED_FOOT_CAMERA_OWNER"};

const ControlsToggleChoice kScopedMovement = {
    kScopedMovementKey, kScopedMovementInGameKey, @"Scoped movement", "GTAIV_SNIPER_MOVEMENT_OWNER"};

const ControlsToggleChoice kExtendedScope = {
    kExtendedSniperKey, kExtendedSniperInGameKey, @"Extended scope", "GTAIV_EXTENDED_SNIPER_OWNER"};

inline const ControlsToggleChoice* ControlsToggleForKey(NSString* key) {
  if ([key isEqualToString:kExtendedScope.key]) return &kExtendedScope;
  if ([key isEqualToString:kScopedMovement.key]) return &kScopedMovement;
  if ([key isEqualToString:kCenteredCarCamera.key]) return &kCenteredCarCamera;
  if ([key isEqualToString:kCenteredFootCamera.key]) return &kCenteredFootCamera;
  return nullptr;
}

inline void ApplySkipIntroOwner(NSUserDefaults* d) {
  if ([d boolForKey:kSkipIntroInGameKey]) setenv("GTAIV_SKIP_INTRO_OWNER", "menu", 1);
  else unsetenv("GTAIV_SKIP_INTRO_OWNER");
}

inline void ApplySkipMenuOwner(NSUserDefaults* d) {
  if ([d boolForKey:kContinueInGameKey]) setenv("GTAIV_CONTINUE_OWNER", "menu", 1);
  else unsetenv("GTAIV_CONTINUE_OWNER");
}

NSString* const kPillarboxKey = @"CutscenePillars";
NSString* const kPillarboxInGameKey = @"CutscenePillarsInGame";

inline void ApplyPillarboxOwner(NSUserDefaults* d) {
  if ([d boolForKey:kPillarboxInGameKey]) setenv("GTAIV_CUTSCENE_PILLARS_OWNER", "menu", 1);
  else unsetenv("GTAIV_CUTSCENE_PILLARS_OWNER");
}

NSString* const kTransparentMapKey = @"TransparentMap";
NSString* const kTransparentMapInGameKey = @"TransparentMapInGame";

inline void ApplyTransparentMapOwner(NSUserDefaults* d) {
  if ([d boolForKey:kTransparentMapInGameKey]) setenv("GTAIV_TRANSPARENT_MAP_OWNER", "menu", 1);
  else unsetenv("GTAIV_TRANSPARENT_MAP_OWNER");
}

NSString* const kFpsCounterKey = @"FpsCounter";
NSString* const kFpsCounterInGameKey = @"FpsCounterInGame";

inline void ApplyFpsCounterOwner(NSUserDefaults* d) {
  if ([d boolForKey:kFpsCounterInGameKey]) setenv("GTAIV_FPS_COUNTER_OWNER", "menu", 1);
  else unsetenv("GTAIV_FPS_COUNTER_OWNER");
}

NSString* const kSeasonalEventsKey = @"SeasonalEvents";
NSString* const kSeasonalEventsInGameKey = @"SeasonalEventsInGame";

inline void ApplySeasonalEventsOwner(NSUserDefaults* d) {
  setenv("GTAIV_SEASONAL_EVENTS", [d boolForKey:kSeasonalEventsKey] ? "1" : "0", 1);
  if ([d boolForKey:kSeasonalEventsInGameKey]) setenv("GTAIV_SEASONAL_EVENTS_OWNER", "menu", 1);
  else unsetenv("GTAIV_SEASONAL_EVENTS_OWNER");
}

NSString* const kLetterboxKey = @"CutsceneLetterbox";
NSString* const kExtraNightShadowsKey = @"ExtraNightShadows";
NSString* const kExtraNightShadowsInGameKey = @"ExtraNightShadowsInGame";
constexpr NSInteger kExtraNightShadowsInGame = 4;

inline NSInteger ExtraNightShadowPreset(NSUserDefaults* d) {
  const NSInteger preset = [d integerForKey:kExtraNightShadowsKey];
  return preset >= 0 && preset < kExtraNightShadowsInGame ? preset : 0;
}

inline NSInteger ExtraNightShadowSelection(NSUserDefaults* d) {
  return [d boolForKey:kExtraNightShadowsInGameKey] ? kExtraNightShadowsInGame : ExtraNightShadowPreset(d);
}

inline void ApplyExtraNightShadows(NSUserDefaults* d) {
  setenv("GTAIV_EXTRA_NIGHT_SHADOWS", std::to_string(ExtraNightShadowPreset(d)).c_str(), 1);
  if ([d boolForKey:kExtraNightShadowsInGameKey]) setenv("GTAIV_EXTRA_NIGHT_SHADOWS_OWNER", "menu", 1);
  else unsetenv("GTAIV_EXTRA_NIGHT_SHADOWS_OWNER");
}

inline NSInteger LetterboxSelection(NSUserDefaults* d) {
  const NSInteger selection = [d integerForKey:kLetterboxKey];
  return selection >= 0 && selection <= 3 ? selection : 0;
}

inline void ApplyLetterbox(NSUserDefaults* d) {
  const auto selection = LetterboxSelection(d);
  if (selection == 3) setenv("GTAIV_CUTSCENE_LETTERBOX_OWNER", "menu", 1);
  else unsetenv("GTAIV_CUTSCENE_LETTERBOX_OWNER");
  if (selection == 1 || selection == 2) setenv("GTAIV_CUTSCENE_LETTERBOX", selection == 2 ? "1" : "0", 1);
  else unsetenv("GTAIV_CUTSCENE_LETTERBOX");
}

inline void ApplyFocusPauseOwner(NSUserDefaults* d) {
  if ([d boolForKey:kRunInBackgroundInGameKey]) setenv("GTAIV_RUN_IN_BACKGROUND_OWNER", "menu", 1);
  else unsetenv("GTAIV_RUN_IN_BACKGROUND_OWNER");
}

inline void ApplyAlwaysRunOwner(NSUserDefaults* d) {
  if ([d boolForKey:kAlwaysRunInGameKey]) setenv("GTAIV_ALWAYS_RUN_OWNER", "menu", 1);
  else unsetenv("GTAIV_ALWAYS_RUN_OWNER");
}

inline void ApplyAutoClimbLaddersOwner(NSUserDefaults* d) {
  if ([d boolForKey:kAutoClimbLaddersInGameKey]) setenv("GTAIV_AUTO_LADDERS_OWNER", "menu", 1);
  else unsetenv("GTAIV_AUTO_LADDERS_OWNER");
}

inline void ApplyAltDialogueOwner(NSUserDefaults* d) {
  if ([d boolForKey:kAltDialogueInGameKey]) setenv("GTAIV_ALT_DIALOGUE_OWNER", "menu", 1);
  else unsetenv("GTAIV_ALT_DIALOGUE_OWNER");
}

inline void ApplyCameraShakeOwner(NSUserDefaults* d) {
  if ([d boolForKey:kCameraShakeInGameKey]) setenv("GTAIV_CAMERA_SHAKE_OWNER", "menu", 1);
  else unsetenv("GTAIV_CAMERA_SHAKE_OWNER");
}

inline void ApplyActionCameraOwner(NSUserDefaults* d) {
  if ([d boolForKey:kActionCameraInGameKey]) setenv("GTAIV_ACTION_CAMERA_OWNER", "menu", 1);
  else unsetenv("GTAIV_ACTION_CAMERA_OWNER");
}

inline void ApplyStuntJumpCameraOwner(NSUserDefaults* d) {
  if ([d boolForKey:kStuntJumpCameraInGameKey]) setenv("GTAIV_STUNT_JUMP_CAMERA_OWNER", "menu", 1);
  else unsetenv("GTAIV_STUNT_JUMP_CAMERA_OWNER");
}

inline void ApplyTurnIndicatorsOwner(NSUserDefaults* d) {
  if ([d boolForKey:kTurnIndicatorsInGameKey]) setenv("GTAIV_TURN_INDICATORS_OWNER", "menu", 1);
  else unsetenv("GTAIV_TURN_INDICATORS_OWNER");
}

inline void ApplyBulletTracersOwner(NSUserDefaults* d) {
  if ([d boolForKey:kBulletTracersInGameKey]) setenv("GTAIV_BULLET_TRACERS_OWNER", "menu", 1);
  else unsetenv("GTAIV_BULLET_TRACERS_OWNER");
}

inline void ApplySniperOwners(NSUserDefaults* d) {
  kScopedMovement.ApplyOwner(d);
  kExtendedScope.ApplyOwner(d);
}

inline void ApplyCenteredCameraOwners(NSUserDefaults* d) {
  kCenteredCarCamera.ApplyOwner(d);
  kCenteredFootCamera.ApplyOwner(d);
}

// Advanced, the community's fixes (community_fixes.cpp, widescreen.cpp):
// each a checkbox, on unless the player turns it off. Extras, the port's
// own additions: a tab (Mac) and a section (iPad, iPhone) of their own,
// off until the player turns them on (but for the episodes' own radio
// songs and Spatial Audio, which are on).
struct Fix {
  NSString* key;
  const char* env;
  NSString* title;
  bool on = true;  // by default
  bool extra = false;  // one of the port's own additions: the Extras tab or section
  bool hidden = false;  // omitted from launchers when true
};
const Fix kFixes[] = {
    {@"FixLadders", "GTAIV_LADDER_FIX", @"Ladders: no stalls before climbing at high frame rates"},
    {@"FixDrawDistance", "GTAIV_DRAW_DISTANCE_FIX", @"Draw distance settings apply from the start (costs fps)", false},
    {@"FixRadio", "GTAIV_RADIO_FIX", @"Radio keeps playing after cutscenes"},
    {@"InstantMenus", "GTAIV_INSTANT_MENUS", @"Pause menu opens and closes without delay"},
    {@"SkipLoadingSpinner", "GTAIV_SKIP_LOADING_SPINNER", @"Skip the loading spinner", false},
    {@"VehicleBudget", "GTAIV_VEHICLE_BUDGET", @"More kinds of cars in traffic (no streets full of taxis)"},
    {@"BiggerPools", "GTAIV_BIGGER_POOLS", @"Twice the game's limits for people's actions and object lists"},
    {@"DrawableLimit", "GTAIV_DRAWABLE_LIMIT", @"No crash in \"In the Crosshairs\" at long draw distance"},
    {@"SaveInVehicle", "GTAIV_SAVE_IN_VEHICLE", @"Saving from the phone works in vehicles"},
    {@"PauseMapAspect", "GTAIV_PAUSE_MAP_ASPECT", @"Pause menu map fits wide screens"},
    {@"FpsCounter", "GTAIV_FPS_COUNTER", @"Episode-colored FPS counter", false},
    {@"FpsCounterMemory", "GTAIV_FPS_COUNTER_MEMORY", @"Show memory usage with the FPS counter", false},
    {@"TransparentMap", "GTAIV_TRANSPARENT_MAP", @"Draw the paused scene behind the map", false},
    {@"CutscenePillars", "GTAIV_CUTSCENE_PILLARS", @"Cutscenes framed 16:9 with side bars on wide screens"},
    {@"WebPages", "GTAIV_WEB_PAGES", @"In-game internet and police computer fit wide screens"},
    {@"MouseRecoil", "GTAIV_MOUSE_RECOIL", @"Weapon recoil with the mouse as with a gamepad"},
    {@"CoverCamera", "GTAIV_COVER_CAMERA", @"No forced camera centring at the edge of cover"},
    {@"LodLights", "GTAIV_LOD_LIGHTS", @"Distant city lights as on consoles (from 7 pm, street level)"},
    {@"CursorSize", "GTAIV_CURSOR_SIZE", @"Mouse cursor scaled to the screen"},
    {@"HideCursorOnPad", "GTAIV_HIDE_CURSOR_ON_PAD", @"Menu cursor hidden while playing with a gamepad"},
    {@"ReticleHealth", "GTAIV_RETICLE_HEALTH", @"Target health on the reticle with the mouse"},
    {@"SaveHealthCap", "GTAIV_SAVE_HEALTH_CAP", @"Health from a save at most a full bar (trainer saves)"},
    {@"SaveLiveChecksum", "GTAIV_SAVE_LIVE_CHECKSUM", @"Saves made with Games for Windows Live can be loaded (checked by their own sum)"},
    {@"SaveSync", "GTAIV_SAVE_SYNC", @"Saves synced with your iPad, iPhone and Apple TV at start and quit (Apple TV: needs Xcode)"},
    {@"RadarZoomDelay", "GTAIV_RADAR_ZOOM_DELAY", @"Keep the radar zoomed out after release"},
    {@"TrainLanes", "GTAIV_TRAIN_LANES", @"Cars do not swerve under trains"},
    {@"DateFix", "GTAIV_DATE_FIX", @"Date does not go back after dying or arrest"},
    {@"NoMemRestrict", "GTAIV_NO_MEM_RESTRICT", @"City not held back from loading by the game's memory limit"},
    {@"TimerFloor", "GTAIV_TIMER_FLOOR", @"No speed-up above 300 fps"},
    {@"HeliCeiling", "GTAIV_HELI_CEILING", @"Helicopters fly up to 770 m (as in TBoGT)", false},
    {@"PhysicsStep", "GTAIV_PHYSICS_STEP", @"Vehicle and ragdoll physics steady at high frame rates"},
    {@"SlideObject", "GTAIV_SLIDE_OBJECT", @"Scripted doors and gates move at the right speed"},
    {@"ShakeFix", "GTAIV_SHAKE_FIX", @"Camera shake as strong at any frame rate"},
    {@"CameraShake", "GTAIV_CAMERA_SHAKE", @"Keep camera shake (hand-held, drunk, vehicles)"},
    {@"CutsceneCamera", "GTAIV_CUTSCENE_CAMERA", @"Cutscene cameras steady, without sudden zooms or flicker at cuts"},
    {@"CutsceneClock", "GTAIV_CUTSCENE_CLOCK", @"Cutscene animations smooth and in sync with their audio"},
    {@"HeliRotorDamage", "GTAIV_HELI_ROTOR_DAMAGE", @"Helicopter rotors break as easily at any frame rate"},
    {@"LoadingAnimation", "GTAIV_LOADING_ANIMATION", @"Loading screen pictures move at console speed"},
    {@"WaterFlip", "GTAIV_WATER_FLIP", @"No water flicker"},
    {@"Minigame30", "GTAIV_MINIGAME_30FPS", @"30 fps in pool, air hockey, arm wrestling, bowling, drinking"},
    {@"RadarEveryFrame", "GTAIV_RADAR_EVERY_FRAME", @"Radar moves smoothly at high frame rates"},
    {@"HoodCamera", "GTAIV_HOOD_CAMERA", @"Bonnet camera sway smooth at high frame rates"},
    {@"CarCameraReturn", "GTAIV_CAR_CAMERA_RETURN", @"Car camera swings back faster with keyboard and mouse"},
    {@"TladIvBikeCamera", "GTAIV_TLAD_IV_BIKE_CAMERA", @"Use the GTA IV motorcycle camera in TLAD", false},
    {@"FusionFixData", "GTAIV_FF_DATA", @"Use FusionFix's mission and model fixes if installed (update folder)"},
    {@"BundledFusionFix", "GTAIV_FF_BUNDLE", @"Use FusionFix data imported by the Builder", false},
    {@"FusionFixShaders", "GTAIV_FF_SHADERS", @"Use FusionFix's extended shaders if installed (update folder)", false},
    {@"RunInBackground", "GTAIV_RUN_IN_BACKGROUND", @"Keep running when the window is not in front", false},
    {@"IgnoreUnfocusedInput", "GTAIV_IGNORE_UNFOCUSED_INPUT", @"Ignore gameplay input when a windowed game loses focus (Mac)", false},
    {@"MenuRightClick", "GTAIV_MENU_RIGHT_CLICK", @"Right click goes back in menus and steps an option down"},
    {@"ActionCamera", "GTAIV_ACTION_CAMERA", @"Cinematic camera when vaulting walls and jacking cars"},
    {@"StuntJumpCamera", "GTAIV_STUNT_JUMP_CAMERA", @"Cinematic camera and slow motion on stunt jumps"},
    {@"ConsoleReflections", "GTAIV_CONSOLE_REFLECTIONS", @"Reflections and car dirt as on consoles"},
    {@"MirrorOffset", "GTAIV_MIRROR_OFFSET", @"Mirrors show graffiti and other marks near them"},
    {@"WaterTiling", "GTAIV_WATER_TILING", @"Water surface tiling as on consoles"},
    {@"MouseCameraDelay", "GTAIV_MOUSE_CAMERA_DELAY", @"On foot, the camera waits 2 s after the mouse before recentring"},
    {@"CoronaLimit", "GTAIV_CORONA_LIMIT", @"No flickering lights where there are many"},
    {@"CopHats", "GTAIV_COP_HATS", @"Cops take off their hats in vehicles (as on consoles)"},
    {@"CounterDeathAnim", "GTAIV_COUNTER_DEATH_ANIM", @"No double death animation after a melee counter"},
    {@"ReversingLights", "GTAIV_REVERSING_LIGHTS", @"Reversing lights at the back of the car"},
    {@"BikeFeet", "GTAIV_BIKE_FEET", @"Bikes: feet down when stopped on the phone and when reversing"},
    {@"SniperMovement", "GTAIV_SNIPER_MOVEMENT", @"Walk while zoomed in with a sniper rifle"},
    {@"RainLighting", "GTAIV_RAIN_LIGHTING", @"Rain lit as on consoles (visible at night)"},
    {@"HeliSearchlights", "GTAIV_HELI_SEARCHLIGHTS", @"Police helicopter searchlights do not flicker"},
    {@"NightShadowResolution", "GTAIV_NIGHT_SHADOW_RESOLUTION", @"The Night Shadows setting changes how sharp night shadows are"},
    {@"NightShadowStable", "GTAIV_NIGHT_SHADOW_STABLE", @"Street lamps keep the shadows of people and cars when the camera turns or cars drive by"},
    {@"CenteredCarCamera", "GTAIV_CENTERED_CAR_CAMERA", @"Car camera centred behind the car", false},
    {@"CenteredFootCamera", "GTAIV_CENTERED_FOOT_CAMERA", @"On-foot camera centred behind the player", false},
    {@"BrakeLightsStopped", "GTAIV_BRAKE_LIGHTS_STOPPED", @"Brake lights stay on while your car stands", false},
    {@"Bloom", "GTAIV_BLOOM", @"Keep bloom (glow around bright lights)"},
    {@"DepthOfField", "GTAIV_DEPTH_OF_FIELD", @"Keep depth of field blur"},
    {@"PadCameraDelay", "GTAIV_PAD_CAMERA_DELAY", @"On foot with a gamepad: camera waits 2 s before recentring", false},
    {@"CarCameraDelay", "GTAIV_CAR_CAMERA_DELAY", @"In vehicles: camera waits 2 s before recentring", false},
    {@"CustomOnFootCameraDelay", "GTAIV_CUSTOM_ON_FOOT_CAMERA_DELAY", @"Custom on-foot camera delays", false},
    {@"CustomVehicleCameraDelay", "GTAIV_CUSTOM_VEHICLE_CAMERA_DELAY", @"Custom vehicle camera delays", false},
    {@"CustomVehicleCameraReturnSpeed", "GTAIV_CUSTOM_VEHICLE_CAMERA_RETURN_SPEED", @"Custom vehicle camera return speeds", false},
    {@"CustomCameraSensitivity", "GTAIV_CUSTOM_CAMERA_SENSITIVITY", @"Custom look and aim sensitivity", false},
    {@"AimZoomMemory", "GTAIV_AIM_ZOOM_MEMORY", @"Aiming zoom remembered between aims (as on Xbox)", false},
    {@"HeliPadReticle", "GTAIV_HELI_PAD_RETICLE", @"First-person helicopter reticle with a gamepad", true},
    {@"AutoLadders", "GTAIV_AUTO_LADDERS", @"Climb ladders by walking into them", false},
    {@"WheelStuntCamera", "GTAIV_WHEEL_STUNT_CAMERA", @"Stunt jumps: mouse wheel sets the slow motion", true},
    {@"VehicleNightShadows", "GTAIV_VEHICLE_NIGHT_SHADOWS", @"Vehicles cast shadows from street lights (needs FusionFix shaders)"},
    {@"EmissiveNoDepthWrite", "GTAIV_EMISSIVE_NO_DEPTH_WRITE", @"The glow of lamps and signs does not cut into what is in front of it"},
    {@"SignGlowFix", "GTAIV_SIGN_GLOW_FIX", @"Neon signs glow from every angle"},
    {@"DynamicShadowsEverywhere", "GTAIV_DYNAMIC_SHADOWS_EVERYWHERE", @"Every light casts moving shadows (very slow)", false},
    {@"CarShadowAnyDistance", "GTAIV_CAR_SHADOW_ANY_DISTANCE", @"Shadow under cars at any distance"},
    {@"NoStaticCarShadows", "GTAIV_NO_STATIC_CAR_SHADOWS", @"No shadow patch under cars", false},
    {@"NoCutsceneStaticCarShadows", "GTAIV_NO_CUTSCENE_STATIC_CAR_SHADOWS", @"No shadow patch under cars in cutscenes", false},
    {@"HighDetailReflections", "GTAIV_HIGH_DETAIL_REFLECTIONS", @"High detail reflections (heavy for the GPU)", false},
    {@"ShakeBlurFix", "GTAIV_SHAKE_BLUR_FIX", @"No motion blur flicker while the camera shakes (drunk)"},
    {@"ExtraStreamingMemory", "GTAIV_EXTRA_STREAMING_MEMORY", @"More memory for loading the city", false},
    {@"MenuExtraInfo", "GTAIV_MENU_EXTRA_INFO", @"Pause menu shows the game's version, the archives open and memory use", false},
    {@"GlassShardColours", "GTAIV_GLASS_SHARD_COLOURS", @"Red and amber glass from broken tail lights and indicators"},
    {@"BulletTracers", "GTAIV_BULLET_TRACERS", @"Tracer on every shot", false},
    {@"TBoGTTracerFx", "GTAIV_TBOGT_TRACER_FX", @"TBoGT: tracers drawn in the right place"},
    {@"PauseInfoSpacing", "GTAIV_PAUSE_INFO_SPACING", @"Pause menu time and money spaced as on consoles"},
    {@"CompareStringFix", "GTAIV_COMPARE_STRING_FIX", @"No crash on phone calls in The Lost and Damned"},
    {@"LongMenuLists", "GTAIV_LONG_MENU_LISTS", @"Menu lists show 32 rows before scrolling"},
    {@"DeathMusic", "GTAIV_DEATH_MUSIC", @"Death and arrest music (cut on PC)", false},
    {@"EditorFreeCamera", "GTAIV_EDITOR_FREE_CAMERA", @"Video editor: free camera without bounds"},
    {@"ErrorsToLog", "GTAIV_ERRORS_TO_LOG", @"Game errors only to the log, no error box (may crash later)", false},
    {@"NoPhysicsSleep", "GTAIV_NO_PHYSICS_SLEEP", @"Cars roll to a stop instead of freezing (costs CPU)", false},
    {@"KeepWheelsTurned", "GTAIV_KEEP_WHEELS_TURNED", @"Parked vehicles keep their wheels turned", false},
    {@"FFToneMapping", "GTAIV_FF_TONE_MAPPING", @"FusionFix shaders: tone mapping (highlights not clipped)", false},
    {@"FFNoBloomColorShift", "GTAIV_FF_NO_BLOOM_COLOR_SHIFT", @"FusionFix shaders: bloom keeps its colour with tone mapping"},
    {@"FFAutoExposure", "GTAIV_FF_AUTO_EXPOSURE", @"FusionFix shaders: exposure adapts as on consoles"},
    {@"FFDefinition", "GTAIV_FF_DEFINITION", @"FusionFix shaders: definition (sharper image)"},
    {@"FFUnclampLighting", "GTAIV_FF_UNCLAMP_LIGHTING", @"FusionFix shaders: unclamped sunlight", false},
    {@"FFSmoothShorelines", "GTAIV_FF_SMOOTH_SHORELINES", @"FusionFix shaders: smooth shorelines"},
    {@"FFSmoothLightVolumes", "GTAIV_FF_SMOOTH_LIGHT_VOLUMES", @"FusionFix shaders: smooth light volumes"},
    {@"FFCascadeShadows", "GTAIV_FF_CASCADE_SHADOWS", @"FusionFix shaders: cascaded shadow fixes (atlas, ranges)"},
    {@"DrivebyFovFix", "GTAIV_DRIVEBY_FOV_FIX", @"Drive-by shots land in the crosshair when high up"},
    {@"AlwaysRun", "GTAIV_ALWAYS_RUN", @"Always run (tap sprint: run or jog, hold: sprint)", false},
    {@"ExtendedSniper", "GTAIV_EXTENDED_SNIPER", @"Sniper rifles aim over the shoulder; Jump toggles the scope", false},
    {@"ExtendedScopeRecoil", "GTAIV_EXTENDED_SCOPE_RECOIL", @"Lighter recoil during Extended Scope shoulder aim", false},
    {@"TreeShadows", "GTAIV_TREE_SHADOWS", @"Trees and bushes cast real shadows (needs FusionFix shaders)"},
    {@"NoImpostorHeightCutoff", "GTAIV_NO_IMPOSTOR_HEIGHT_CUTOFF", @"Distant traffic on every road at any height"},
    {@"FFHighResShadows", "GTAIV_FF_HIGH_RES_SHADOWS", @"FusionFix shaders: high resolution cascaded shadows (heavy)", false},
    {@"FFVolumetricFog", "GTAIV_FF_VOLUMETRIC_FOG", @"FusionFix shaders: volumetric fog", false},
    {@"FFPreAlphaDepth", "GTAIV_FF_PRE_ALPHA_DEPTH", @"FusionFix shaders: pre-alpha depth buffer copy"},
    {@"FFRaindropRefraction", "GTAIV_FF_RAINDROP_REFRACTION", @"FusionFix shaders: raindrop scene refraction"},
    {@"FFStippleFilter", "GTAIV_FF_STIPPLE_FILTER", @"FusionFix shaders: stipple filter (smooth screen-door fades)"},
    {@"FFSeparatedDof", "GTAIV_FF_SEPARATED_DOF", @"FusionFix shaders: separated depth of field"},
    {@"FFSunShafts", "GTAIV_FF_SUN_SHAFTS", @"FusionFix shaders: sun shafts"},
    {@"OutOfCommissionFix", "GTAIV_OUT_OF_COMMISSION_FIX", @"Final mission: helicopter climb not harder at high frame rates"},
    {@"AltDialogue", "GTAIV_ALT_DIALOGUE", @"Missions play the alternative car banter", false},
    {@"AimProjectileFix", "GTAIV_AIM_PROJECTILE_FIX", @"No crash when someone other than the player aims a thrown weapon"},
    {@"RawInput", "GTAIV_RAW_INPUT", @"Raw mouse input (bypass 8-bit quantization and deadzone)", false},
    {@"CrouchCameraTiming", "GTAIV_CROUCH_CAMERA_TIMING", @"Crouch camera height transition smooth at high frame rates", false},
    // Extras (Fix::extra), in the order shown.
    {@"Episodes", "GTAIV_EPISODES", @"The episodes, when their folders are in the game's", false, true},
    {@"EpisodeRadioOwn", "GTAIV_EPISODE_RADIO_OWN", @"Episodes' radio songs only in their own episode, not in IV", true, true},
    {@"TurnIndicators", "GTAIV_TURN_INDICATORS", @"Turn indicators when steering, hazard lights after a crash", false, true},
    {@"TurnIndicatorsManual", "GTAIV_TURN_INDICATORS_MANUAL", @"Turn indicators by hand: [ and ] or bumpers, both for hazards (needs Turn indicators)", false, true},
    {@"RouteIndicators", "GTAIV_TURN_INDICATORS_ROUTE", @"Route indicators: with a GPS route, the turn indicator comes on before the turn and towards the kerb on arriving (needs Turn indicators, not by hand)", false, true},
    {@"PadIcons", "GTAIV_PAD_ICONS", @"Pad icons: PlayStation, Xbox, Switch and Steam buttons on screen (needs their textures in the update folder)", false, true},
    {@"PadFeedback", "GTAIV_PAD_FEEDBACK", @"DualSense: adaptive triggers when driving and with a gun in hand, light bar flashes red and blue while wanted", false, true},
    {@"SpatialAudio", "GTAIV_SPATIAL_AUDIO", @"Spatial Audio: the game's 5.1 sound around your head, with head tracking on AirPods", true, true},
    {@"PhoneCheats", "GTAIV_PHONE_CHEATS", @"Phone cheats: beta gloves (458-555-0100), beta hair (288-555-0100)", false, true},
    {@"SeasonalCheats", "GTAIV_SEASONAL_CHEATS", @"Seasonal cheats", false, true},
    {@"WinterWeather", "GTAIV_WINTER_WEATHER", @"Falling snow during the winter event", true, true},
    {@"WinterVehicleTextures", "GTAIV_WINTER_VEHICLE_TEXTURES", @"Snow on vehicles during the winter event", true, true},
    {@"WinterSurfaceEffects", "GTAIV_WINTER_SURFACE_EFFECTS", @"Winter surface effects", true, true},
    {@"WinterGroundSnow", "GTAIV_WINTER_GROUND_SNOW", @"Snow on world surfaces during the winter event", true, true},
    {@"WinterLightVolumes", "GTAIV_WINTER_LIGHT_VOLUMES", @"Light shafts from streetlamps during winter", true, true},
    {@"WinterPedestrianReactions", "GTAIV_WINTER_PEDESTRIAN_REACTIONS", @"Quieter pedestrian reactions to driving during winter", true, true},
    {@"PlayerFullDamage", "GTAIV_PLAYER_FULL_DAMAGE", @"Full damage: the player takes bullet damage ×3, explosion, fire and thrown object damage ×1.5", false, true},
    {@"Achievements", "GTAIV_ACHIEVEMENTS", @"Achievements (local)", false, true},
};

// Options hidden from launchers (Fix::hidden).
inline bool FixShown(const Fix& f) {
  return !f.hidden;
}
// Whether a Fix takes effect only when FusionFix's extended shaders
// (GTAIV_FF_SHADERS) are enabled.
inline bool FixRequiresFusionFixShaders(const Fix& f) {
  return [f.key hasPrefix:@"FF"] || [f.key isEqualToString:@"TreeShadows"] ||
         [f.key isEqualToString:@"VehicleNightShadows"];
}
// The Mac's Advanced tab: the shown fixes but the extras (their own tab).
inline bool AdvancedFixShown(const Fix& f) {
  return FixShown(f) && !f.extra;
}
// The iPad's Fixes list (launcher_ios.mm): the Advanced tab's but the
// Mac's own, keeping running behind other windows (iOS suspends an app
// that is not in front).
inline bool IpadFixShown(const Fix& f) {
  return AdvancedFixShown(f) && ![f.key isEqualToString:kRunInBackgroundKey] &&
         ![f.key isEqualToString:@"IgnoreUnfocusedInput"] &&
         ![f.key isEqualToString:@"BundledFusionFix"];
}
inline NSInteger ShownFixCount() {
  NSInteger n = 0;
  for (const Fix& f : kFixes) n += IpadFixShown(f);
  return n;
}
inline const Fix& ShownFix(NSInteger row) {
  for (const Fix& f : kFixes)
    if (IpadFixShown(f) && row-- == 0) return f;
  return kFixes[0];
}
// The Extras section of the iPad and iPhone (launcher_ios.mm): the Mac's
// Extras tab but Spatial Audio, which only the Mac renders (on the iPad
// and iPhone the system spatialises the game's stereo itself; main.cpp
// keeps it off there whatever is stored).
inline bool IpadExtraShown(const Fix& f) {
  return f.extra && ![f.key isEqualToString:@"SpatialAudio"];
}
inline NSInteger ExtraCount() {
  NSInteger n = 0;
  for (const Fix& f : kFixes) n += IpadExtraShown(f);
  return n;
}
inline const Fix& ExtraAt(NSInteger row) {
  for (const Fix& f : kFixes)
    if (IpadExtraShown(f) && row-- == 0) return f;
  return kFixes[0];
}

// Whether a file is in a game folder (`rel` below it, with backslashes, as
// episode_files.h asks), names without case, as the game finds its files.
// The folder itself only: not the mods or the update folder.
inline bool GameFolderHasFile(NSString* dir, const std::string& rel) {
  NSFileManager* fm = NSFileManager.defaultManager;
  NSString* at = dir;
  if (!at.length) return false;
  for (NSString* part in [@(rel.c_str()) componentsSeparatedByString:@"\\"]) {
    NSString* found = nil;
    for (NSString* name in [fm contentsOfDirectoryAtPath:at error:nil])
      if ([name caseInsensitiveCompare:part] == NSOrderedSame) {
        found = name;
        break;
      }
    if (!found) return false;
    at = [at stringByAppendingPathComponent:found];
  }
  BOOL folder = NO;
  return [fm fileExistsAtPath:at isDirectory:&folder] && !folder;
}

// The note by the episodes' option, for a game folder with an episode's
// folder the game will not take (setup2.xml and no list of the episode's
// files: episode_files.h); nil when there is none.
inline NSString* EpisodesNote(NSString* game_dir) {
  const std::string note = episode_files::MissingListNote(
      episode_files::MissingLists([&](const std::string& rel) { return GameFolderHasFile(game_dir, rel); }));
  return note.empty() ? nil : @(note.c_str());
}

// The options whose default went from on to off since the Mac launcher
// stored every option on Play (the defaults too, so a stored "on" may be
// the old default, not the player's choice): its one move to storing only
// changes (launcher_mac.mm) clears them where on. The iPad and iPhone store
// only what the player switches.
inline NSArray<NSString*>* DefaultsTurnedOff() {
  return @[ @"PlayerFullDamage", @"Episodes", @"PhoneCheats" ];
}
// What that move clears, from the values in effect (`values`, the stored
// ones over the defaults) and the defaults: an option of DefaultsTurnedOff
// that is on, and every value equal to its default.
inline NSArray<NSString*>* ClearedOnce(NSDictionary* values, NSDictionary* defaults) {
  NSMutableArray<NSString*>* out = [NSMutableArray array];
  for (NSString* k in DefaultsTurnedOff())
    if ([values[k] boolValue]) [out addObject:k];
  for (NSString* k in defaults)
    if ([values[k] isEqual:defaults[k]] && ![out containsObject:k]) [out addObject:k];
  return out;
}

// Advanced, FusionFix's shader settings: a popup each, the item's index
// as the variable's value (ff_shaders.cpp reads 0-n). They take effect
// with FusionFix's shaders (GTAIV_FF_SHADERS).
struct ShaderChoice {
  NSString* key;
  const char* env;
  NSString* title;
  NSArray<NSString*>* items;
  NSInteger def;
};
const ShaderChoice kShaderChoices[] = {
    {@"FFShadowFilter", "GTAIV_FF_SHADOW_FILTER", @"Shadow filter:", @[ @"Sharp", @"Soft", @"Contact hardening" ], 0},
    {@"FFTreeLighting", "GTAIV_FF_TREE_LIGHTING", @"Tree lighting:", @[ @"PC", @"PC+", @"Console" ], 1},
    {@"FFTreeAlpha", "GTAIV_FF_TREE_ALPHA", @"Tree leaves:", @[ @"PC", @"PC+", @"Console" ], 0},
    {@"FFMotionBlur", "GTAIV_MOTION_BLUR", @"Motion blur:", @[ @"Off", @"1/8", @"1/4", @"1/2", @"Full" ], 2},
    {@"FFExtraDynamicShadows", "GTAIV_EXTRA_DYNAMIC_SHADOWS", @"Extra dynamic shadows:",
     @[ @"Off", @"Vegetation", @"Vegetation & Props", @"All (incl. Roads)" ], 2},
};

// The port's data directory: $XDG_DATA_HOME/gtaiv, else
// ~/Library/Application Support/gtaiv - the runtime's DataDir.
NSString* DataFolder() {
  NSString* root;
  if (const char* x = std::getenv("XDG_DATA_HOME"); x && *x)
    root = @(x);
  else
    root = [NSHomeDirectory() stringByAppendingPathComponent:@"Library/Application Support"];
  return [root stringByAppendingPathComponent:@"gtaiv"];
}

// The mods' folder (mods.cpp reads it from the port's data directory).
NSString* ModsFolder() {
  return [DataFolder() stringByAppendingPathComponent:@"drive_c/mods"];
}

// The defaults of every option (the player's choices override them).
void RegisterDefaults(NSUserDefaults* d) {
  NSMutableDictionary* defaults =
      [NSMutableDictionary dictionaryWithDictionary:@{kHudKey : @YES, kTouchKey : @YES, kSkipIntroKey : @YES, kFastLoadingKey : @YES, kModsKey : @YES, kStunPunchKey : @YES, kExecutionsKey : @YES, kContinueKey : @YES, kSystemLanguageKey : @YES, kMetalFXScaleKey : @1, kTaaSharpeningKey : @2, kAntiAliasingKey : @3, kAchievementStyleKey : @"classic", kAchievementPositionKey : @"default"}];
  for (const CameraChoice& choice : CameraChoices()) defaults[choice.key] = @(choice.initial);
  defaults[kPadLookSensitivityKey] = @10;
  defaults[kPadAimSensitivityKey] = @10;
  defaults[kMouseAimSensitivityKey] = @10;
  defaults[kPadIconsStyleKey] = @"auto";
  for (const Fix& f : kFixes) defaults[f.key] = @(f.on);
  for (const ShaderChoice& sc : kShaderChoices) defaults[sc.key] = @(sc.def);
  defaults[kRadarZoomDelayMsKey] = @(recomp::gen::kDefaultRadarZoomDelayMs);
  [d registerDefaults:defaults];
}

// The Apple TV's defaults over those (launcher_tvos.mm): its settings
// screen preserves these earlier defaults: 1920x1080 with SMAA, no
// performance overlay, the graphics menu's settings applied from the start,
// and the episodes on, as before they were off by default elsewhere: off,
// nothing there could turn them on. The phone cheats stay off.
inline NSDictionary* TvDefaults() {
  return @{kAntiAliasingKey : @1, kHudKey : @NO, @"FixDrawDistance" : @YES, @"Episodes" : @YES};
}

// Apply before cache inspection can create the first Metal device. Opt in
// only when requested; turning the option off removes our environment flag.
inline void ApplyLauncherHud(NSUserDefaults* d) {
  if ([d boolForKey:kHudKey]) setenv("MTL_HUD_ENABLED", "1", 1);
  else unsetenv("MTL_HUD_ENABLED");
}

// The ray tracing choice (kRayTracingKey) as the game gets it and the
// launchers show it (Off, Shadows, Reflections): the stored value if it is
// one of 0 (off), 1 (shadows) and 2 (reflections), else 0.
inline NSInteger RayTracingIndex(NSUserDefaults* d) {
  const NSInteger v = [d integerForKey:kRayTracingKey];
  return v >= 0 && v <= 2 ? v : 0;
}

// The options as the game reads them: environment variables of this process.
void ApplyOptions(NSUserDefaults* d) {
  setenv("GTAIV_FULLSCREEN", [d boolForKey:kWindowKey] ? "window" : "desktop", 1);
  setenv("GTAIV_TOUCH", [d boolForKey:kTouchKey] ? "1" : "0", 1);
  setenv("GTAIV_OVER_NOTCH", [d boolForKey:kOverNotchKey] ? "1" : "0", 1);
  switch ([d integerForKey:kVsyncKey]) {
    case 1: setenv("GTAIV_VSYNC", "1", 1); break;
    case 2: setenv("GTAIV_VSYNC", "0", 1); break;
    default: unsetenv("GTAIV_VSYNC"); break;
  }
  // At most this many frames a second (the runtime's limiter); off, the
  // variable is left as it is.
  if (const int limit = kMacFrameLimits[std::clamp<NSInteger>([d integerForKey:kFrameLimitKey], 0,
                                                            kFrameLimitInGame - 1)])
    setenv("GTAIV_FPS_LIMIT", std::to_string(limit).c_str(), 1);
  // The Metal renderer (its anti-aliasing, upscalers and fixes): without
  // GTAIV_GFX the runtime takes its generic SDL GPU path, much slower.
  setenv("GTAIV_GFX", "metal", 0);
  switch ([d integerForKey:kAntiAliasingKey]) {
    case 1: setenv("RECOMP_UPSCALER", "smaa", 1); break;
    case 2:
    case 4: {
      // MetalFX upscales: the scene drawn at this share of the screen.
      static const char* const kScales[] = {"1.0", "0.67", "0.58", "0.5"};
      setenv("RECOMP_UPSCALER", [d integerForKey:kAntiAliasingKey] == 4 ? "metalfx-spatial" : "metalfx", 1);
      setenv("RECOMP_RENDER_SCALE", kScales[std::clamp<NSInteger>([d integerForKey:kMetalFXScaleKey], 0, 3)], 1);
      break;
    }
    case 3: setenv("RECOMP_UPSCALER", "taa", 1); break;
    default: unsetenv("RECOMP_UPSCALER"); break;
  }
  setenv("RECOMP_SHARPNESS", SharpnessFor([d integerForKey:kTaaSharpeningKey]), 1);
  if (const char* curve = OutputCurveFor([d integerForKey:kConsoleGammaKey]))
    setenv("RECOMP_OUTPUT_CURVE", curve, 1);
  else
    unsetenv("RECOMP_OUTPUT_CURVE");
  if (const char* filter = ColourFilterFor([d integerForKey:kColourFilterKey]))
    setenv("GTAIV_COLOUR_FILTER", filter, 1);
  else
    unsetenv("GTAIV_COLOUR_FILTER");
  setenv("MTL_HUD_ENABLED", [d boolForKey:kHudKey] ? "1" : "0", 1);
  setenv("GTAIV_SKIP_INTRO", [d boolForKey:kSkipIntroKey] ? "1" : "0", 1);
  for (const CameraChoice& choice : CameraChoices())
    setenv(choice.env, std::to_string(CameraChoiceIndex(d, choice)).c_str(), 1);
  setenv("GTAIV_PAD_LOOK_SENSITIVITY",
         std::to_string(CameraSensitivityIndex(d, kPadLookSensitivityKey)).c_str(), 1);
  setenv("GTAIV_PAD_AIM_SENSITIVITY",
         std::to_string(CameraSensitivityIndex(d, kPadAimSensitivityKey)).c_str(), 1);
  setenv("GTAIV_MOUSE_AIM_SENSITIVITY",
         std::to_string(CameraSensitivityIndex(d, kMouseAimSensitivityKey)).c_str(), 1);
  // Render targets made larger (RECOMP_RT_BOOST): the shadow maps (the
  // cascades' atlas 8192x2048, 2048 and 1024 maps), the reflections (512
  // and 256).
  std::string boost;
  if ([d integerForKey:kShadowsKey] == 1) boost += "8192x2048:2,2048x2048:2,1024x1024:2,";
  if ([d integerForKey:kReflectionsKey] == 1) boost += "512x512:2,256x256:2,";
  setenv("GTAIV_FAST_LOADING", [d boolForKey:kFastLoadingKey] ? "1" : "0", 1);
  const NSInteger fov = LauncherFovIndex(d);
  if (fov) setenv("GTAIV_FOV", std::to_string(fov * 5).c_str(), 1);
  else unsetenv("GTAIV_FOV");
  if (boost.empty()) unsetenv("RECOMP_RT_BOOST");
  else setenv("RECOMP_RT_BOOST", boost.substr(0, boost.size() - 1).c_str(), 1);
  // Ray tracing (GTAIV_RT; RECOMP_RT_BOOST above is render targets): always
  // written, so that with Off a value from the shell does not reach the game.
  static const char* const kRayTracing[] = {"off", "shadows", "reflections"};
  setenv("GTAIV_RT", kRayTracing[RayTracingIndex(d)], 1);
  setenv("GTAIV_CONTINUE", [d boolForKey:kContinueKey] ? "1" : "0", 1);
  // The game's process reads the system's language itself (main.cpp).
  setenv("GTAIV_SYSTEM_LANGUAGE", [d boolForKey:kSystemLanguageKey] ? "1" : "0", 1);
  setenv("GTAIV_MODS", [d boolForKey:kModsKey] ? "1" : "0", 1);
  setenv("GTAIV_STUN_PUNCH", [d boolForKey:kStunPunchKey] ? "1" : "0", 1);
  setenv("GTAIV_EXECUTIONS", [d boolForKey:kExecutionsKey] ? "1" : "0", 1);
  for (const Fix& f : kFixes) setenv(f.env, [d boolForKey:f.key] ? "1" : "0", 1);
  setenv("GTAIV_RADAR_ZOOM_DELAY_MS", std::to_string(LauncherRadarZoomDelayMs(d)).c_str(), 1);
  setenv("GTAIV_ACHIEVEMENT_STYLE",
         AchievementStyleKeys()[AchievementStyleIndex([d stringForKey:kAchievementStyleKey])].UTF8String, 1);
  setenv("GTAIV_ACHIEVEMENT_POSITION",
         AchievementPositionKeys()[AchievementPositionIndex([d stringForKey:kAchievementPositionKey])].UTF8String, 1);
  setenv("GTAIV_PAD_ICONS_STYLE",
         PadIconsStyleKeys()[PadIconsStyleIndex([d stringForKey:kPadIconsStyleKey])].UTF8String, 1);
  for (const ShaderChoice& sc : kShaderChoices) {
    const NSInteger v = std::clamp<NSInteger>([d integerForKey:sc.key], 0, NSInteger(sc.items.count) - 1);
    setenv(sc.env, std::to_string(v).c_str(), 1);
  }

}

}  // namespace
