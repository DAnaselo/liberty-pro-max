// The port's options, shared by the Mac launcher (launcher_mac.mm) and the
// iPad's (launcher_ios.mm): their keys in the user defaults, the community
// fixes and FusionFix shader choices, the defaults, and the environment
// variables the game reads them from (ApplyOptions). Included by one
// source file per target.
#pragma once

#import <Foundation/Foundation.h>

#include <algorithm>
#include <cstdlib>
#include <iterator>
#include <string>

#include "episode_files.h"

namespace {

NSString* const kFolderKey = @"GameFolder";
NSString* const kWindowKey = @"Windowed";
NSString* const kTouchKey = @"TouchControls";
NSString* const kOverNotchKey = @"FullScreenOverNotch";
NSString* const kVsyncKey = @"VerticalSync";  // 0 the game's setting, 1 on, 2 off
// The Mac's frame limit (the iPad has its own, launcher_ios.mm), stored as
// fps: one of the menu's, or the number typed for its last entry, Custom.
// Earlier versions stored the menu index instead.
NSString* const kFrameLimitKey = @"FrameLimit";
const int kMacFrameLimits[] = {0, 30, 40, 45, 50, 60, 72, 90, 120, 144, 240};
constexpr NSInteger kMacCustomLimitIndex = std::size(kMacFrameLimits);
// What Custom takes. From 10, so that no number reads as an earlier
// version's menu index.
constexpr int kCustomLimitMin = 10, kCustomLimitMax = 999;
inline int MacFrameLimitValue(NSInteger stored) {
  // Earlier versions stored 0 off, 1 for 30, 2 for 60 and 3 for 120.
  static const int kOldLimits[] = {0, 30, 60, 120};
  if (stored >= 0 && stored <= 3) return kOldLimits[stored];
  if (stored >= kCustomLimitMin && stored <= kCustomLimitMax) return int(stored);
  // Earlier versions clamped stored values to their old menu range.
  return stored < 0 ? kOldLimits[0] : kOldLimits[3];
}
inline NSInteger MacFrameLimitIndex(NSInteger stored) {
  const int limit = MacFrameLimitValue(stored);
  NSInteger index = 0;
  for (int choice : kMacFrameLimits) {
    if (choice == limit) return index;
    ++index;
  }
  return kMacCustomLimitIndex;
}
// The typed number as fps, or 0 if it is not a whole number Custom takes.
inline int ParseCustomLimit(NSString* text) {
  int fps = 0;
  if (!text.length || text.length > 3) return 0;
  for (NSUInteger i = 0; i < text.length; ++i) {
    const unichar c = [text characterAtIndex:i];
    if (c < '0' || c > '9') return 0;
    fps = fps * 10 + (c - '0');
  }
  return fps >= kCustomLimitMin && fps <= kCustomLimitMax ? fps : 0;
}
// Convert the popup's index to the fps value stored on Play; Custom's is
// the number typed (0 if it takes no such number).
inline int MacFrameLimitForMenuIndex(NSInteger index, NSString* custom = nil) {
  return index == kMacCustomLimitIndex ? ParseCustomLimit(custom) : kMacFrameLimits[index];
}
// The number last typed for Custom, kept while another limit is chosen. The
// iPhone, iPad and Apple TV store their menu index and take Custom's from here.
NSString* const kCustomFpsKey = @"CustomFPS";
inline int CustomFps(NSUserDefaults* d) {
  const NSInteger fps = [d integerForKey:kCustomFpsKey];
  return fps >= kCustomLimitMin && fps <= kCustomLimitMax ? int(fps) : 60;
}
// The Mac's limit in fps, 0 for off. This branch's earlier builds went on
// with 4 for 144, 5 for 240 and 6 for Custom.
inline int MacFrameLimit(NSUserDefaults* d) {
  const NSInteger stored = [d integerForKey:kFrameLimitKey];
  switch (stored) {
    case 4: return 144;
    case 5: return 240;
    case 6: return CustomFps(d);
    default: return MacFrameLimitValue(stored);
  }
}
// Low-latency frame pacing (RECOMP_LOW_LATENCY / GTAIV_LOW_LATENCY): on by default.
NSString* const kLowLatencyKey = @"LowLatency";
NSString* const kMetalFXKey = @"MetalFX";      // earlier versions: on/off
NSString* const kAntiAliasingKey = @"AntiAliasing";  // 0 off, 1 SMAA, 2 MetalFX, 3 TAA, 4 SMAA + MetalFX spatial
NSString* const kMetalFXScaleKey = @"MetalFXScale";  // 0 native, 1 quality, 2 balanced, 3 performance
// MetalFX Dynamic Resolution Scaling (RECOMP_DRS_TARGET_FPS): 0 off, 1 target 60 fps, 2 target 120 fps.
NSString* const kDrsTargetKey = @"MetalFXDynamicRes";
// MetalFX Frame Interpolation (RECOMP_FRAME_GEN, macOS 26+): off by default.
NSString* const kFrameGenKey = @"MetalFXFrameGen";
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
// Auto HDR (the runtime's auto_hdr.h): 0 off, 1 subtle, 2 balanced, 3
// vivid; RECOMP_HDR_PEAK, _KNEE and _SATURATION for each (the peak in SDR
// whites, never above the screen's headroom; nullptr: off).
NSString* const kHdrKey = @"AutoHdr";
struct HdrPreset {
  const char *peak, *knee, *saturation;
};
inline const HdrPreset* HdrPresetFor(NSInteger mode) {
  static const HdrPreset kPresets[] = {{"2.5", "0.6", "0.95"}, {"4", "0.5", "0.95"}, {"6", "0.45", "1"}};
  mode = std::clamp<NSInteger>(mode, 0, 3);
  return mode ? &kPresets[mode - 1] : nullptr;
}
inline const char* ColourFilterFor(NSInteger mode) {
  static const char* const kFilters[] = {nullptr, "natural", "cool"};
  return kFilters[std::clamp<NSInteger>(mode, 0, 2)];
}
NSString* const kHudKey = @"PerformanceOverlay";
NSString* const kSkipKey = @"SkipLauncher";
NSString* const kSkipIntroKey = @"SkipIntro";
NSString* const kContinueKey = @"ContinueLastSave";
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
// Network play (xlive's LAN layer): the player's name (empty: this Mac's
// name) and the hosts to ask directly, beyond this network (empty: none).
NSString* const kNetLanKey = @"NetworkLAN";  // off: no network play at all
NSString* const kNetNameKey = @"NetworkName";
NSString* const kNetHostsKey = @"NetworkHosts";
// Advanced: 0 the game's own, 1 high.
NSString* const kShadowsKey = @"ShadowResolution";
NSString* const kReflectionsKey = @"ReflectionResolution";
// 0 off, 1 shadows, 2 reflections (and shadows); shown where the GPU
// traces rays in hardware: x86recomp's RtSupported, runtime/gfx/
// rt_support.h.
NSString* const kRayTracingKey = @"RayTracing";
// Ray tracing quality preset: 0 performance, 1 balanced (default), 2 quality.
NSString* const kRtQualityKey = @"RayTracingQuality";
// MetalFX temporal ray denoiser (GTAIV_RT_DENOISE): off by default.
NSString* const kRtDenoiseKey = @"RayTracingDenoiser";
NSString* const kFastLoadingKey = @"FastLoading";
NSString* const kFovKey = @"ExtraFieldOfView";  // 0-4: +0, +5, +10, +15, +20 degrees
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
  bool hidden = false;  // needs the extended shaders (GTAIV_FF_SHADERS, not finished): not shown
};
const Fix kFixes[] = {
    {@"FixLadders", "GTAIV_LADDER_FIX", @"Ladders: no stalls before climbing at high frame rates"},
    {@"FixDrawDistance", "GTAIV_DRAW_DISTANCE_FIX", @"Draw distance settings apply from the start (costs fps)", false},
    {@"FixRadio", "GTAIV_RADIO_FIX", @"Radio keeps playing after cutscenes"},
    {@"InstantMenus", "GTAIV_INSTANT_MENUS", @"Pause menu opens and closes without delay"},
    {@"VehicleBudget", "GTAIV_VEHICLE_BUDGET", @"More kinds of cars in traffic (no streets full of taxis)"},
    {@"BiggerPools", "GTAIV_BIGGER_POOLS", @"Twice the game's limits for people's actions and object lists"},
    {@"DrawableLimit", "GTAIV_DRAWABLE_LIMIT", @"No crash in \"In the Crosshairs\" at long draw distance"},
    {@"SaveInVehicle", "GTAIV_SAVE_IN_VEHICLE", @"Saving from the phone works in vehicles"},
    {@"PauseMapAspect", "GTAIV_PAUSE_MAP_ASPECT", @"Pause menu map fits wide screens"},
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
    {@"RadarZoomDelay", "GTAIV_RADAR_ZOOM_DELAY", @"Radar stays zoomed out for 3 seconds"},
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
    {@"TladBikeCamera", "GTAIV_TLAD_BIKE_CAMERA", @"TLAD: higher bike camera", false},
    {@"FusionFixData", "GTAIV_FF_DATA", @"Use FusionFix's mission and model fixes if installed (update folder)"},
    {@"BundledFusionFix", "GTAIV_FF_BUNDLE", @"Use FusionFix data imported by the Builder", false},
    {@"RunInBackground", "GTAIV_RUN_IN_BACKGROUND", @"Keep running when the window is not in front", false},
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
    {@"ShadowReuse", "GTAIV_SHADOW_REUSE", @"Reuse distant sun shadows for one frame at high FPS", false},
    {@"NightShadowResolution", "GTAIV_NIGHT_SHADOW_RESOLUTION", @"The Night Shadows setting changes how sharp night shadows are"},
    {@"NightShadowStable", "GTAIV_NIGHT_SHADOW_STABLE", @"Street lamps keep the shadows of people and cars when the camera turns or cars drive by"},
    {@"CenteredCarCamera", "GTAIV_CENTERED_CAR_CAMERA", @"Car camera centred behind the car", false},
    {@"CenteredFootCamera", "GTAIV_CENTERED_FOOT_CAMERA", @"On-foot camera centred behind the player", false},
    {@"BrakeLightsStopped", "GTAIV_BRAKE_LIGHTS_STOPPED", @"Brake lights stay on while your car stands", false},
    {@"Bloom", "GTAIV_BLOOM", @"Keep bloom (glow around bright lights)"},
    {@"DepthOfField", "GTAIV_DEPTH_OF_FIELD", @"Keep depth of field blur"},
    {@"PadCameraDelay", "GTAIV_PAD_CAMERA_DELAY", @"On foot with a gamepad: camera waits 2 s before recentring", false},
    {@"CarCameraDelay", "GTAIV_CAR_CAMERA_DELAY", @"In vehicles: camera waits 2 s before recentring", false},
    {@"AimZoomMemory", "GTAIV_AIM_ZOOM_MEMORY", @"Aiming zoom remembered between aims (as on Xbox)", false},
    {@"HeliPadReticle", "GTAIV_HELI_PAD_RETICLE", @"First-person helicopter reticle with a gamepad", true},
    {@"AutoLadders", "GTAIV_AUTO_LADDERS", @"Climb ladders by walking into them", false},
    {@"WheelStuntCamera", "GTAIV_WHEEL_STUNT_CAMERA", @"Stunt jumps: mouse wheel sets the slow motion", true},
    {@"VehicleNightShadows", "GTAIV_VEHICLE_NIGHT_SHADOWS", @"Vehicles cast shadows from street lights (needs FusionFix shaders)", true, false, true},
    {@"EmissiveNoDepthWrite", "GTAIV_EMISSIVE_NO_DEPTH_WRITE", @"The glow of lamps and signs does not cut into what is in front of it"},
    {@"SignGlowFix", "GTAIV_SIGN_GLOW_FIX", @"Neon signs glow from every angle"},
    {@"DynamicShadowsEverywhere", "GTAIV_DYNAMIC_SHADOWS_EVERYWHERE", @"Every light casts moving shadows (very slow)", false},
    {@"CarShadowAnyDistance", "GTAIV_CAR_SHADOW_ANY_DISTANCE", @"Shadow under cars at any distance"},
    {@"NoStaticCarShadows", "GTAIV_NO_STATIC_CAR_SHADOWS", @"No shadow patch under cars", false},
    {@"NoCutsceneStaticCarShadows", "GTAIV_NO_CUTSCENE_STATIC_CAR_SHADOWS", @"No shadow patch under cars in cutscenes", false},
    {@"HighDetailReflections", "GTAIV_HIGH_DETAIL_REFLECTIONS", @"High detail reflections (heavy for the GPU)", false},
    {@"ReflectionCulling", "GTAIV_REFLECTION_CULLING", @"Reduce distant scenery in high detail reflections", false},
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
    {@"FFToneMapping", "GTAIV_FF_TONE_MAPPING", @"FusionFix shaders: tone mapping (highlights not clipped)", false, false, true},
    {@"FFNoBloomColorShift", "GTAIV_FF_NO_BLOOM_COLOR_SHIFT", @"FusionFix shaders: bloom keeps its colour with tone mapping", true, false, true},
    {@"FFAutoExposure", "GTAIV_FF_AUTO_EXPOSURE", @"FusionFix shaders: exposure adapts as on consoles", true, false, true},
    {@"FFDefinition", "GTAIV_FF_DEFINITION", @"FusionFix shaders: definition (sharper image)", true, false, true},
    {@"FFUnclampLighting", "GTAIV_FF_UNCLAMP_LIGHTING", @"FusionFix shaders: unclamped sunlight", false, false, true},
    {@"FFSmoothShorelines", "GTAIV_FF_SMOOTH_SHORELINES", @"FusionFix shaders: smooth shorelines", true, false, true},
    {@"FFSmoothLightVolumes", "GTAIV_FF_SMOOTH_LIGHT_VOLUMES", @"FusionFix shaders: smooth light volumes", true, false, true},
    {@"FFCascadeShadows", "GTAIV_FF_CASCADE_SHADOWS", @"FusionFix shaders: cascaded shadow fixes (atlas, ranges)", true, false, true},
    {@"DrivebyFovFix", "GTAIV_DRIVEBY_FOV_FIX", @"Drive-by shots land in the crosshair when high up"},
    {@"AlwaysRun", "GTAIV_ALWAYS_RUN", @"Always run (tap sprint: run or jog, hold: sprint)", false},
    {@"ExtendedSniper", "GTAIV_EXTENDED_SNIPER", @"Sniper rifles aim over the shoulder; Jump toggles the scope", false},
    {@"TreeShadows", "GTAIV_TREE_SHADOWS", @"Trees and bushes cast real shadows (needs FusionFix shaders)", true, false, true},
    {@"NoImpostorHeightCutoff", "GTAIV_NO_IMPOSTOR_HEIGHT_CUTOFF", @"Distant traffic on every road at any height"},
    {@"FFHighResShadows", "GTAIV_FF_HIGH_RES_SHADOWS", @"FusionFix shaders: high resolution cascaded shadows (heavy)", false, false, true},
    {@"FFVolumetricFog", "GTAIV_FF_VOLUMETRIC_FOG", @"FusionFix shaders: volumetric fog", false, false, true},
    {@"OutOfCommissionFix", "GTAIV_OUT_OF_COMMISSION_FIX", @"Final mission: helicopter climb not harder at high frame rates"},
    {@"AltDialogue", "GTAIV_ALT_DIALOGUE", @"Missions play the alternative car banter", false},
    {@"AimProjectileFix", "GTAIV_AIM_PROJECTILE_FIX", @"No crash when someone other than the player aims a thrown weapon"},
    // Extras (Fix::extra), in the order shown.
    {@"Episodes", "GTAIV_EPISODES", @"The episodes, when their folders are in the game's", false, true},
    {@"EpisodeRadioOwn", "GTAIV_EPISODE_RADIO_OWN", @"Episodes' radio songs only in their own episode, not in IV", true, true},
    {@"TurnIndicators", "GTAIV_TURN_INDICATORS", @"Turn indicators when steering, hazard lights after a crash", false, true},
    {@"TurnIndicatorsManual", "GTAIV_TURN_INDICATORS_MANUAL", @"Turn indicators by hand: [ and ] or bumpers, both for hazards (needs Turn indicators)", false, true},
    {@"RouteIndicators", "GTAIV_TURN_INDICATORS_ROUTE", @"Route indicators: with a GPS route, the turn indicator comes on before the turn and towards the kerb on arriving (needs Turn indicators, not by hand)", false, true},
    {@"PadIcons", "GTAIV_PAD_ICONS", @"Pad icons: PlayStation, Xbox One and Switch buttons on screen, for the first connected pad (needs their textures in the update folder)", false, true},
    {@"NowPlaying", "GTAIV_NOW_PLAYING", @"Now playing: in a vehicle, the song and artist on the radio (as ZiT names them) on screen when you get in, retune or the song changes", false, true},
    {@"PadFeedback", "GTAIV_PAD_FEEDBACK", @"DualSense: adaptive triggers when driving and with a gun in hand, light bar flashes red and blue while wanted", false, true},
    {@"SpatialAudio", "GTAIV_SPATIAL_AUDIO", @"Spatial Audio: the game's 5.1 sound around your head, with head tracking on AirPods", true, true},
    {@"PhoneCheats", "GTAIV_PHONE_CHEATS", @"Phone cheats: beta gloves (458-555-0100), beta hair (288-555-0100)", false, true},
    {@"PlayerFullDamage", "GTAIV_PLAYER_FULL_DAMAGE", @"Full damage: the player takes bullet damage ×3, explosion, fire and thrown object damage ×1.5", false, true},
    {@"Achievements", "GTAIV_ACHIEVEMENTS", @"Achievements (local)", false, true},
    {@"Trainer", "GTAIV_TRAINER", @"Trainer: F4 opens a menu (god mode, wanted level, cars, weather, teleport), F5 to F9 quick keys; achievements are not recorded while it is on (Mac)", false, true},
    {@"SteamAchievements", "GTAIV_STEAM_ACHIEVEMENTS", @"Steam achievements (Mac): unlock them on your Steam account (needs the game on Steam and the Steam client open; unofficial, at your own risk)", false, true},
    {@"SteamNotify", "GTAIV_STEAM_NOTIFY", @"Steam achievements: also show a macOS notification for each unlock (needs Steam achievements)", false, true},
};

// The options that need the extended shaders (Fix::hidden): not shown, as
// those shaders are off (GTAIV_FF_SHADERS, work in progress) and the
// options would do nothing.
inline bool FixShown(const Fix& f) {
  return !f.hidden;
}
// The Mac's Advanced tab: the shown fixes but the extras (their own tab).
inline bool AdvancedFixShown(const Fix& f) {
  return FixShown(f) && !f.extra;
}
// The iPad's Fixes list (launcher_ios.mm): the Advanced tab's but the
// Mac's own, keeping running behind other windows (iOS suspends an app
// that is not in front).
inline bool IpadFixShown(const Fix& f) {
  return AdvancedFixShown(f) && ![f.key isEqualToString:@"RunInBackground"] &&
         ![f.key isEqualToString:@"BundledFusionFix"] && ![f.key isEqualToString:@"Trainer"];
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
  return f.extra && ![f.key isEqualToString:@"SpatialAudio"] && ![f.key isEqualToString:@"Trainer"] &&
         ![f.key isEqualToString:@"SteamAchievements"] && ![f.key isEqualToString:@"SteamNotify"];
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

// Per-mod enable/disable state and load order (mods_config.h).
NSString* ModsConfigFile() {
  return [DataFolder() stringByAppendingPathComponent:@"mods.conf"];
}

// Whether a fix matches a launcher search string (case-insensitive substring
// across its visible title, key and environment variable). Empty query matches all.
inline bool FixMatchesSearch(const Fix& f, NSString* query) {
  NSString* trimmed = [query stringByTrimmingCharactersInSet:NSCharacterSet.whitespaceAndNewlineCharacterSet];
  if (!trimmed.length) return true;
  const NSStringCompareOptions opts = NSCaseInsensitiveSearch | NSDiacriticInsensitiveSearch;
  if ([f.title rangeOfString:trimmed options:opts].location != NSNotFound) return true;
  if ([f.key rangeOfString:trimmed options:opts].location != NSNotFound) return true;
  if (f.env && [@(f.env) rangeOfString:trimmed options:opts].location != NSNotFound) return true;
  return false;
}

// Removes all Advanced tab options and fixes from `d` so they return to their
// registered defaults. Preserves General, Extras, Network, Achievements and GameFolder.
inline void ResetAdvancedDefaults(NSUserDefaults* d) {
  for (NSString* key in @[
         kShadowsKey, kReflectionsKey, kRayTracingKey, kRtQualityKey, kRtDenoiseKey,
         kFovKey, kFastLoadingKey, kStunPunchKey, kExecutionsKey, kBloomKey, kBloomInGameKey,
       ]) {
    [d removeObjectForKey:key];
  }
  for (const Fix& f : kFixes) {
    if (!f.extra) [d removeObjectForKey:f.key];
  }
  for (const ShaderChoice& sc : kShaderChoices) {
    [d removeObjectForKey:sc.key];
  }
}

// Sorted "Key = value" lines for every launcher option stored in `d` whose
// value differs from its registered default (excluding internal/path keys).
inline NSArray<NSString*>* ModifiedOptionSummaries(NSUserDefaults* d) {
  NSDictionary* reg = [d volatileDomainForName:NSRegistrationDomain];
  NSMutableArray<NSString*>* keys = [NSMutableArray array];
  [keys addObjectsFromArray:@[
    kWindowKey, kOverNotchKey, kVsyncKey, kFrameLimitKey, kLowLatencyKey, kAntiAliasingKey, kMetalFXScaleKey,
    kDrsTargetKey, kFrameGenKey, kTaaSharpeningKey, kConsoleGammaKey, kColourFilterKey, kHdrKey, kHudKey,
    kSkipIntroKey, kContinueKey, kGameLanguageKey, kModsKey, kNetLanKey, kShadowsKey, kReflectionsKey,
    kRayTracingKey, kRtQualityKey, kRtDenoiseKey, kFovKey, kFastLoadingKey, kStunPunchKey,
    kExecutionsKey, kBloomInGameKey, kAchievementStyleKey, kAchievementPositionKey,
  ]];
  for (const Fix& f : kFixes) [keys addObject:f.key];
  for (const ShaderChoice& sc : kShaderChoices) [keys addObject:sc.key];
  NSMutableSet<NSString*>* seen = [NSMutableSet set];
  NSMutableArray<NSString*>* lines = [NSMutableArray array];
  for (NSString* key in keys) {
    if ([seen containsObject:key]) continue;
    [seen addObject:key];
    id val = [d objectForKey:key];
    if (!val) continue;
    if ([key isEqual:kFrameLimitKey]) {
      if (const int fps = MacFrameLimit(d)) [lines addObject:[NSString stringWithFormat:@"FrameLimit = %d fps", fps]];
      continue;
    }
    id def = reg[key] ?: @0;
    if ([key isEqualToString:kGameLanguageKey]) def = @"system";
    if ([val isEqual:def]) continue;
    [lines addObject:[NSString stringWithFormat:@"%@ = %@", key, val]];
  }
  [lines sortUsingSelector:@selector(compare:)];
  return lines;
}

// The defaults of every option (the player's choices override them).
void RegisterDefaults(NSUserDefaults* d) {
  NSMutableDictionary* defaults =
      [NSMutableDictionary dictionaryWithDictionary:@{kHudKey : @YES, kTouchKey : @YES, kLowLatencyKey : @YES, kDrsTargetKey : @0, kFrameGenKey : @NO, kRtQualityKey : @1, kRtDenoiseKey : @NO, kSkipIntroKey : @YES, kFastLoadingKey : @YES, kModsKey : @YES, kStunPunchKey : @YES, kExecutionsKey : @YES, kContinueKey : @YES, kSystemLanguageKey : @YES, kMetalFXScaleKey : @1, kTaaSharpeningKey : @2, kAntiAliasingKey : @3, kAchievementStyleKey : @"classic", kAchievementPositionKey : @"default"}];
  for (const Fix& f : kFixes) defaults[f.key] = @(f.on);
  for (const ShaderChoice& sc : kShaderChoices) defaults[sc.key] = @(sc.def);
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
  if (const int limit = MacFrameLimit(d))
    setenv("GTAIV_FPS_LIMIT", std::to_string(limit).c_str(), 1);
  // Low-latency pacing (Metal Reflex-style JIT pacing + main-thread pacer +
  // 5 ms audio mixer period).
  const char* low_lat = [d boolForKey:kLowLatencyKey] ? "1" : "0";
  setenv("RECOMP_LOW_LATENCY", low_lat, 1);
  setenv("GTAIV_LOW_LATENCY", low_lat, 1);
  // The Metal renderer (its anti-aliasing, upscalers and fixes): without
  // GTAIV_GFX the runtime takes its generic SDL GPU path, much slower.
  setenv("GTAIV_GFX", "metal", 0);
  // Safe Metal depth-clear savings (skip redundant DepthProxy copy on clear
  // and avoid loading colour when clearing depth/stencil alone).
  setenv("RECOMP_SKIP_CLEARED_DEPTH_COPY", "1", 0);
  setenv("RECOMP_DEPTH_ONLY_CLEAR", "1", 0);
  static const char* const kScales[] = {"1.0", "0.67", "0.58", "0.5"};
  const char* scale_str = kScales[std::clamp<NSInteger>([d integerForKey:kMetalFXScaleKey], 0, 3)];
  switch ([d integerForKey:kAntiAliasingKey]) {
    case 1: setenv("RECOMP_UPSCALER", "smaa", 1); break;
    case 2:
    case 4: {
      // MetalFX upscales: the scene drawn at this share of the screen.
      setenv("RECOMP_UPSCALER", [d integerForKey:kAntiAliasingKey] == 4 ? "metalfx-spatial" : "metalfx", 1);
      setenv("RECOMP_RENDER_SCALE", scale_str, 1);
      break;
    }
    case 3: setenv("RECOMP_UPSCALER", "taa", 1); break;
    default: unsetenv("RECOMP_UPSCALER"); break;
  }
  // When MetalFX temporal ray denoiser is enabled with ray tracing, it also
  // upscales from RECOMP_RENDER_SCALE to native output resolution.
  if (RayTracingIndex(d) > 0 && [d boolForKey:kRtDenoiseKey])
    setenv("RECOMP_RENDER_SCALE", scale_str, 1);
  // MetalFX Dynamic Resolution Scaling target FPS.
  switch (std::clamp<NSInteger>([d integerForKey:kDrsTargetKey], 0, 2)) {
    case 1: setenv("RECOMP_DRS_TARGET_FPS", "60", 1); break;
    case 2: setenv("RECOMP_DRS_TARGET_FPS", "120", 1); break;
    default: unsetenv("RECOMP_DRS_TARGET_FPS"); break;
  }
  // MetalFX Frame Interpolation (macOS 26+).
  setenv("RECOMP_FRAME_GEN", [d boolForKey:kFrameGenKey] ? "1" : "0", 1);
  setenv("RECOMP_SHARPNESS", SharpnessFor([d integerForKey:kTaaSharpeningKey]), 1);
  if (const char* curve = OutputCurveFor([d integerForKey:kConsoleGammaKey]))
    setenv("RECOMP_OUTPUT_CURVE", curve, 1);
  else
    unsetenv("RECOMP_OUTPUT_CURVE");
  if (const HdrPreset* hdr = HdrPresetFor([d integerForKey:kHdrKey])) {
    setenv("RECOMP_HDR", "1", 1);
    setenv("RECOMP_HDR_PEAK", hdr->peak, 1);
    setenv("RECOMP_HDR_KNEE", hdr->knee, 1);
    setenv("RECOMP_HDR_SATURATION", hdr->saturation, 1);
  } else {
    // An earlier preset's numbers go too: nothing of it is left set.
    for (const char* name : {"RECOMP_HDR", "RECOMP_HDR_PEAK", "RECOMP_HDR_KNEE", "RECOMP_HDR_SATURATION"})
      unsetenv(name);
  }
  if (const char* filter = ColourFilterFor([d integerForKey:kColourFilterKey]))
    setenv("GTAIV_COLOUR_FILTER", filter, 1);
  else
    unsetenv("GTAIV_COLOUR_FILTER");
  setenv("MTL_HUD_ENABLED", [d boolForKey:kHudKey] ? "1" : "0", 1);
  setenv("GTAIV_SKIP_INTRO", [d boolForKey:kSkipIntroKey] ? "1" : "0", 1);
  // Render targets made larger (RECOMP_RT_BOOST): the shadow maps (the
  // cascades' atlas 8192x2048, 2048 and 1024 maps), the reflections (512
  // and 256).
  std::string boost;
  if ([d integerForKey:kShadowsKey] == 1) boost += "8192x2048:2,2048x2048:2,1024x1024:2,";
  if ([d integerForKey:kReflectionsKey] == 1) boost += "512x512:2,256x256:2,";
  setenv("GTAIV_FAST_LOADING", [d boolForKey:kFastLoadingKey] ? "1" : "0", 1);
  const NSInteger fov = std::clamp<NSInteger>([d integerForKey:kFovKey], 0, 4);
  if (fov) setenv("GTAIV_FOV", std::to_string(fov * 5).c_str(), 1);
  else unsetenv("GTAIV_FOV");
  if (boost.empty()) unsetenv("RECOMP_RT_BOOST");
  else setenv("RECOMP_RT_BOOST", boost.substr(0, boost.size() - 1).c_str(), 1);
  // Ray tracing (GTAIV_RT; RECOMP_RT_BOOST above is render targets): always
  // written, so that with Off a value from the shell does not reach the game.
  static const char* const kRayTracing[] = {"off", "shadows", "reflections"};
  setenv("GTAIV_RT", kRayTracing[RayTracingIndex(d)], 1);
  // Ray tracing quality preset: 0 performance, 1 balanced (default), 2 quality.
  const NSInteger rtq = std::clamp<NSInteger>([d integerForKey:kRtQualityKey], 0, 2);
  if (rtq == 0) {
    setenv("GTAIV_RT_BOUNCE", "0", 1);
    setenv("GTAIV_RT_OCCLUSION", "0", 1);
    setenv("GTAIV_RT_FORWARD_LIGHTS_HALF", "1", 1);
    setenv("RECOMP_FOG", "", 1);
  } else if (rtq == 2) {
    setenv("GTAIV_RT_BOUNCE", "1", 1);
    setenv("GTAIV_RT_OCCLUSION", "1", 1);
    setenv("GTAIV_RT_FORWARD_LIGHTS_HALF", "0", 1);
    unsetenv("RECOMP_FOG");
  } else {
    setenv("GTAIV_RT_BOUNCE", "1", 1);
    setenv("GTAIV_RT_OCCLUSION", "0", 1);
    setenv("GTAIV_RT_FORWARD_LIGHTS_HALF", "0", 1);
    unsetenv("RECOMP_FOG");
  }
  setenv("GTAIV_RT_DENOISE", [d boolForKey:kRtDenoiseKey] ? "1" : "0", 1);
  setenv("GTAIV_CONTINUE", [d boolForKey:kContinueKey] ? "1" : "0", 1);
  // The game's process reads the system's language itself (main.cpp).
  setenv("GTAIV_SYSTEM_LANGUAGE", [d boolForKey:kSystemLanguageKey] ? "1" : "0", 1);
  setenv("GTAIV_MODS", [d boolForKey:kModsKey] ? "1" : "0", 1);
  // Network play only when switched on; the name and hosts only then, and
  // not inherited from the environment the launcher was started in.
  const bool lan = [d boolForKey:kNetLanKey];
  setenv("GTAIV_NET_LAN", lan ? "1" : "0", 1);
  for (NSArray* pair in @[ @[ kNetNameKey, @"GTAIV_NET_NAME" ], @[ kNetHostsKey, @"GTAIV_NET_HOSTS" ] ]) {
    NSString* v = [[d stringForKey:pair[0]] ?: @""
        stringByTrimmingCharactersInSet:NSCharacterSet.whitespaceAndNewlineCharacterSet];
    if (lan && v.length)
      setenv([pair[1] UTF8String], v.UTF8String, 1);
    else
      unsetenv([pair[1] UTF8String]);
  }
  setenv("GTAIV_STUN_PUNCH", [d boolForKey:kStunPunchKey] ? "1" : "0", 1);
  setenv("GTAIV_EXECUTIONS", [d boolForKey:kExecutionsKey] ? "1" : "0", 1);
  for (const Fix& f : kFixes) setenv(f.env, [d boolForKey:f.key] ? "1" : "0", 1);
  setenv("GTAIV_ACHIEVEMENT_STYLE",
         AchievementStyleKeys()[AchievementStyleIndex([d stringForKey:kAchievementStyleKey])].UTF8String, 1);
  setenv("GTAIV_ACHIEVEMENT_POSITION",
         AchievementPositionKeys()[AchievementPositionIndex([d stringForKey:kAchievementPositionKey])].UTF8String, 1);
  for (const ShaderChoice& sc : kShaderChoices) {
    const NSInteger v = std::clamp<NSInteger>([d integerForKey:sc.key], 0, NSInteger(sc.items.count) - 1);
    setenv(sc.env, std::to_string(v).c_str(), 1);
  }

}

}  // namespace
