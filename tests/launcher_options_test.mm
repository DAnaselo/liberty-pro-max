// launcher_options (src/launcher_options.h): the Extras, their defaults,
// the lists they stay out of, what the Mac launcher clears once when it
// moves to storing only changed options, the sharpening and the console
// gamma as the runtime gets them, and the episodes' note for a game folder
// on disk.

#include "launcher_options.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

namespace {

int g_failures = 0;

void Expect(bool ok, const char* what, int line) {
  if (ok) return;
  std::fprintf(stderr, "launcher_options_test.mm:%d: FAILED: %s\n", line, what);
  g_failures++;
}
#define EXPECT(x) Expect((x), #x, __LINE__)

const Fix* Find(NSString* key) {
  for (const Fix& f : kFixes)
    if ([f.key isEqualToString:key]) return &f;
  return nullptr;
}

// The iPad's and iPhone's Extras, in the order shown: off, but the
// episodes' own radio songs. Spatial Audio is an extra of the Mac's only,
// on by default. Local achievements are off until turned on.
void TestExtras() {
  NSArray<NSString*>* want = @[
    @"Episodes", @"EpisodeRadioOwn", @"TurnIndicators", @"TurnIndicatorsManual", @"RouteIndicators", @"PadIcons",
    @"PadFeedback", @"PhoneCheats", @"SeasonalCheats", @"WinterWeather", @"WinterVehicleTextures", @"WinterSurfaceEffects",
    @"WinterGroundSnow", @"WinterLightVolumes", @"WinterPedestrianReactions", @"PlayerFullDamage", @"Achievements"
  ];
  const Fix* spatial = Find(@"SpatialAudio");
  EXPECT(spatial && spatial->extra && spatial->on && !spatial->hidden);
  EXPECT(spatial && !IpadExtraShown(*spatial));
  EXPECT(ExtraCount() == NSInteger(want.count));
  for (NSInteger i = 0; i < ExtraCount() && i < NSInteger(want.count); i++) {
    const Fix& f = ExtraAt(i);
    EXPECT([f.key isEqualToString:want[i]]);
    EXPECT(f.on == ([f.key isEqualToString:@"EpisodeRadioOwn"] ||
                    [f.key isEqualToString:@"WinterWeather"] || [f.key isEqualToString:@"WinterVehicleTextures"] ||
                    [f.key isEqualToString:@"WinterSurfaceEffects"] || [f.key isEqualToString:@"WinterGroundSnow"] ||
                    [f.key isEqualToString:@"WinterLightVolumes"] || [f.key isEqualToString:@"WinterPedestrianReactions"]));
    EXPECT(!f.hidden);
  }
}

// Extras are on neither the Advanced tab nor the iPad's Fixes list.
void TestListsApart() {
  NSInteger ipad = 0;
  NSMutableSet* macOnly = [NSMutableSet set];
  for (const Fix& f : kFixes) {
    if (f.extra) {
      EXPECT(!AdvancedFixShown(f));
      EXPECT(!IpadFixShown(f));
    }
    if (AdvancedFixShown(f) && !IpadFixShown(f)) [macOnly addObject:f.key];
    ipad += IpadFixShown(f);
  }
  EXPECT(ShownFixCount() == ipad);
  NSSet* expectedMacOnly = [NSSet setWithArray:@[kRunInBackgroundKey, @"IgnoreUnfocusedInput", @"BundledFusionFix"]];
  EXPECT([macOnly isEqualToSet:expectedMacOnly]);
  for (NSInteger i = 0; i < ShownFixCount(); i++) EXPECT(!ShownFix(i).extra);
  // Each key once.
  NSMutableSet* keys = [NSMutableSet set];
  for (const Fix& f : kFixes) {
    EXPECT(![keys containsObject:f.key]);
    [keys addObject:f.key];
  }
}

// The defaults registered for every option.
void TestDefaults() {
  NSUserDefaults* d = [[NSUserDefaults alloc] initWithSuiteName:@"launcher_options_test.unused"];
  RegisterDefaults(d);
  NSDictionary* defaults = [d volatileDomainForName:NSRegistrationDomain];
  EXPECT([defaults[@"Episodes"] isEqual:@NO]);
  EXPECT([defaults[@"PhoneCheats"] isEqual:@NO]);
  EXPECT([defaults[@"SeasonalCheats"] isEqual:@NO]);
  EXPECT([defaults[@"WinterWeather"] isEqual:@YES]);
  EXPECT([defaults[@"WinterVehicleTextures"] isEqual:@YES]);
  EXPECT([defaults[@"WinterSurfaceEffects"] isEqual:@YES]);
  EXPECT([defaults[@"WinterLightVolumes"] isEqual:@YES]);
  EXPECT([defaults[@"PlayerFullDamage"] isEqual:@NO]);
  EXPECT([defaults[@"EpisodeRadioOwn"] isEqual:@YES]);
  EXPECT([defaults[@"IgnoreUnfocusedInput"] isEqual:@NO]);
  EXPECT([defaults[kModsKey] isEqual:@YES]);
  EXPECT([defaults[kSystemLanguageKey] isEqual:@YES]);  // the game in the system's language
  for (NSString* k in DefaultsTurnedOff()) {
    EXPECT(Find(k) != nullptr);
    EXPECT(Find(k) && !Find(k)->on);
  }
}

// The Apple TV's own, over those: with no settings screen there, the
// episodes are on; the phone cheats and the episodes' radio stay as
// everywhere. (The registration domain is the process's: this runs last.)
void TestTvDefaults() {
  NSUserDefaults* d = [[NSUserDefaults alloc] initWithSuiteName:@"launcher_options_test.unused"];
  RegisterDefaults(d);
  // Every key it sets is an option's: one RegisterDefaults registers, read
  // before TvDefaults is registered over them.
  NSDictionary* table = [[d volatileDomainForName:NSRegistrationDomain] copy];
  for (NSString* k in TvDefaults()) EXPECT(table[k] != nil);
  EXPECT([table[@"Episodes"] isEqual:@NO]);
  [d registerDefaults:TvDefaults()];
  EXPECT([d boolForKey:@"Episodes"]);
  EXPECT(![d boolForKey:@"PhoneCheats"]);
  EXPECT([d boolForKey:@"EpisodeRadioOwn"]);
  EXPECT(TvDefaults()[@"PhoneCheats"] == nil);
  EXPECT(TvDefaults()[@"EpisodeRadioOwn"] == nil);
}

// The sharpening: its key kept from when it was TAA's (the players'
// choices stay), medium by default, each level's amount in
// RECOMP_SHARPNESS whatever the anti-aliasing, and which anti-aliasing
// choices it applies to (the option greyed for the others).
void TestSharpening() {
  EXPECT([kTaaSharpeningKey isEqualToString:@"TaaSharpening"]);
  NSUserDefaults* d = [[NSUserDefaults alloc] initWithSuiteName:@"launcher_options_test.sharpening"];
  [d removePersistentDomainForName:@"launcher_options_test.sharpening"];
  RegisterDefaults(d);
  EXPECT([d integerForKey:kTaaSharpeningKey] == 2);
  const char* want[] = {"0", "0.5", "0.75", "0.9"};
  for (NSInteger aa : {0, 1, 2, 3, 4})
    for (NSInteger level = 0; level < 4; level++) {
      [d setInteger:aa forKey:kAntiAliasingKey];
      [d setInteger:level forKey:kTaaSharpeningKey];
      unsetenv("RECOMP_SHARPNESS");
      ApplyOptions(d);
      const char* got = std::getenv("RECOMP_SHARPNESS");
      EXPECT(got && std::strcmp(got, want[level]) == 0);
    }
  EXPECT(std::strcmp(SharpnessFor(-1), "0") == 0);
  EXPECT(std::strcmp(SharpnessFor(9), "0.9") == 0);
  EXPECT(!SharpeningApplies(0));  // off
  EXPECT(!SharpeningApplies(1));  // SMAA
  EXPECT(SharpeningApplies(2));   // MetalFX
  EXPECT(SharpeningApplies(3));   // TAA
  EXPECT(SharpeningApplies(4));   // SMAA + MetalFX spatial
  [d removePersistentDomainForName:@"launcher_options_test.sharpening"];
}

// The console gamma: off by default (the variable unset), the Xbox 360's
// curve (sRGB decoded, BT.709 encoded) or the PS3's (a power of 1.2) in
// RECOMP_OUTPUT_CURVE whatever the anti-aliasing; out of range clamped.
void TestConsoleGamma() {
  NSUserDefaults* d = [[NSUserDefaults alloc] initWithSuiteName:@"launcher_options_test.gamma"];
  [d removePersistentDomainForName:@"launcher_options_test.gamma"];
  RegisterDefaults(d);
  EXPECT([kConsoleGammaKey isEqualToString:@"ConsoleGamma"]);
  EXPECT([d integerForKey:kConsoleGammaKey] == 0);
  const char* want[] = {nullptr, "bt709", "1.2"};
  for (NSInteger aa : {0, 1, 2, 3, 4})
    for (NSInteger mode = 0; mode < 3; mode++) {
      [d setInteger:aa forKey:kAntiAliasingKey];
      [d setInteger:mode forKey:kConsoleGammaKey];
      setenv("RECOMP_OUTPUT_CURVE", "stale", 1);
      ApplyOptions(d);
      const char* got = std::getenv("RECOMP_OUTPUT_CURVE");
      EXPECT(want[mode] ? got && std::strcmp(got, want[mode]) == 0 : got == nullptr);
    }
  [d setInteger:9 forKey:kConsoleGammaKey];
  ApplyOptions(d);
  EXPECT(std::getenv("RECOMP_OUTPUT_CURVE") && std::strcmp(std::getenv("RECOMP_OUTPUT_CURVE"), "1.2") == 0);
  [d setInteger:-1 forKey:kConsoleGammaKey];
  ApplyOptions(d);
  EXPECT(std::getenv("RECOMP_OUTPUT_CURVE") == nullptr);
  [d removePersistentDomainForName:@"launcher_options_test.gamma"];
}

// The colour filter: unset by default (the game's, or natural with ray
// tracing, the game decides), natural and cool when chosen.
void TestColourFilter() {
  NSUserDefaults* d = [[NSUserDefaults alloc] initWithSuiteName:@"launcher_options_test.colour"];
  [d removePersistentDomainForName:@"launcher_options_test.colour"];
  RegisterDefaults(d);
  EXPECT([kColourFilterKey isEqualToString:@"ColourFilter"]);
  EXPECT([d integerForKey:kColourFilterKey] == 0);
  const char* want[] = {nullptr, "natural", "cool"};
  for (NSInteger mode = 0; mode < 3; mode++) {
    [d setInteger:mode forKey:kColourFilterKey];
    setenv("GTAIV_COLOUR_FILTER", "stale", 1);
    ApplyOptions(d);
    const char* got = std::getenv("GTAIV_COLOUR_FILTER");
    EXPECT(want[mode] ? got && std::strcmp(got, want[mode]) == 0 : got == nullptr);
  }
  [d setInteger:9 forKey:kColourFilterKey];
  ApplyOptions(d);
  EXPECT(std::getenv("GTAIV_COLOUR_FILTER") && std::strcmp(std::getenv("GTAIV_COLOUR_FILTER"), "cool") == 0);
  [d removePersistentDomainForName:@"launcher_options_test.colour"];
}

bool Has(NSArray* a, NSString* k) { return [a containsObject:k]; }

void TestLauncherLanguage() {
  NSString* suite = [@"launcher_options_test.language." stringByAppendingString:NSUUID.UUID.UUIDString];
  NSUserDefaults* d = [[NSUserDefaults alloc] initWithSuiteName:suite];
  RegisterDefaults(d);
  EXPECT(LauncherLanguageIndex(d) == 0);
  [d setBool:NO forKey:kSystemLanguageKey];
  EXPECT(LauncherLanguageIndex(d) == 1);  // migrate the old English-only preference
  [d setObject:@"system" forKey:kGameLanguageKey];
  EXPECT(LauncherLanguageIndex(d) == 0);  // a new choice supersedes the legacy boolean

  auto envIs = [](const char* key, const char* value) {
    const char* got = std::getenv(key);
    return got && std::strcmp(got, value) == 0;
  };
  const char* ids[] = {"", "0x0409", "0x040C", "0x0407", "0x0410", "0x0C0A", "0x0419"};
  NSArray<NSString*>* titles = @[
    @"Same as the system", @"English", @"French", @"German", @"Italian", @"Spanish", @"Russian"
  ];
  EXPECT([LauncherLanguageTitles() isEqualToArray:titles]);
  for (NSInteger i = 1; i < 7; ++i) {
    [d setObject:LauncherLanguageCode(i) forKey:kGameLanguageKey];
    ApplyOptions(d);
    ApplyLauncherLanguage(d);
    EXPECT(LauncherLanguageIndex(d) == i);
    EXPECT(envIs("GTAIV_LANG_ID", ids[i]));
    EXPECT(envIs("GTAIV_SYSTEM_LANGUAGE", "0"));
    EXPECT(envIs("GTAIV_LAUNCHER_LANGUAGE", "1"));
  }
  EXPECT([LauncherLanguageCode(6) isEqualToString:@"ru"]);
  // Returning from a manual choice must not leave Russian forced in the
  // environment passed to the next game process.
  [d setObject:@"system" forKey:kGameLanguageKey];
  ApplyLauncherLanguage(d);
  EXPECT(std::getenv("GTAIV_LANG_ID") == nullptr);
  EXPECT(std::getenv("GTAIV_LAUNCHER_LANGUAGE") == nullptr);
  EXPECT(envIs("GTAIV_SYSTEM_LANGUAGE", "1"));
  // An external diagnostic override remains supported in automatic mode.
  setenv("GTAIV_LANG_ID", "0x040C", 1);
  ApplyLauncherLanguage(d);
  EXPECT(envIs("GTAIV_LANG_ID", "0x040C"));
  for (id invalid in @[ @"unknown", @42 ]) {
    [d setObject:invalid forKey:kGameLanguageKey];
    EXPECT(LauncherLanguageIndex(d) == 0);
  }
  unsetenv("GTAIV_LANG_ID");
  [d removePersistentDomainForName:suite];
}

// Ray tracing: off unless the launcher's choice says otherwise, whatever a
// shell's GTAIV_RT says; a stored value that is no choice is off.
void TestRayTracing() {
  NSUserDefaults* d = [[NSUserDefaults alloc] initWithSuiteName:@"launcher_options_test.rays"];
  [d removePersistentDomainForName:@"launcher_options_test.rays"];
  RegisterDefaults(d);
  auto applied = [&] {
    ApplyOptions(d);
    const char* e = std::getenv("GTAIV_RT");
    return std::string(e ? e : "(unset)");
  };
  setenv("GTAIV_RT", "reflections", 1);
  EXPECT(RayTracingIndex(d) == 0);
  EXPECT(applied() == "off");
  const struct {
    NSInteger stored;
    const char* want;
  } kCases[] = {{0, "off"}, {1, "shadows"}, {2, "reflections"}, {3, "off"}, {-1, "off"}, {5, "off"}};
  for (const auto& c : kCases) {
    setenv("GTAIV_RT", "shadows", 1);
    [d setInteger:c.stored forKey:kRayTracingKey];
    EXPECT(applied() == c.want);
  }
  [d removePersistentDomainForName:@"launcher_options_test.rays"];
}

// The one move to storing only changes: what earlier versions stored on
// Play, the old defaults among it.
void TestClearedOnce() {
  NSDictionary* defaults = @{@"Episodes" : @NO, @"PhoneCheats" : @NO, @"PlayerFullDamage" : @NO,
                             @"EpisodeRadioOwn" : @YES, @"FixLadders" : @YES, @"AlwaysRun" : @NO};
  // Everything stored as the old version had it on Play: the episodes and
  // the phone cheats on (their old default), the player's own choices.
  NSDictionary* stored = @{@"Episodes" : @YES, @"PhoneCheats" : @YES, @"PlayerFullDamage" : @NO,
                           @"EpisodeRadioOwn" : @NO, @"FixLadders" : @YES, @"AlwaysRun" : @YES};
  NSArray* cleared = ClearedOnce(stored, defaults);
  EXPECT(Has(cleared, @"Episodes"));      // an old default: the new one
  EXPECT(Has(cleared, @"PhoneCheats"));   // the same
  EXPECT(Has(cleared, @"FixLadders"));    // equal to its default
  EXPECT(Has(cleared, @"PlayerFullDamage"));
  EXPECT(!Has(cleared, @"EpisodeRadioOwn"));  // turned off by the player: kept
  EXPECT(!Has(cleared, @"AlwaysRun"));        // turned on by the player: kept
  // Each key once, though both rules take it.
  NSUInteger n = 0;
  for (NSString* k in cleared) n += [k isEqualToString:@"PlayerFullDamage"];
  EXPECT(n == 1);
  // Nothing stored: nothing but the defaults themselves to clear.
  NSArray* none = ClearedOnce(defaults, defaults);
  for (NSString* k in none) EXPECT(defaults[k] != nil);
  EXPECT(!Has(ClearedOnce(@{}, defaults), @"Episodes"));
}

// The episodes' note for a game folder on disk: none for a folder without
// episodes or with complete ones; for an episode's folder with setup2.xml
// and no list, the folder and the file. Names are found without case.
void TestEpisodesNote() {
  NSFileManager* fm = NSFileManager.defaultManager;
  // A throwaway folder in the current directory (the build directory under ctest).
  NSString* game = [fm.currentDirectoryPath stringByAppendingPathComponent:@"launcher_options_test.game"];
  [fm removeItemAtPath:game error:nil];
  auto file = [&](NSString* rel) {
    NSString* path = [game stringByAppendingPathComponent:rel];
    [fm createDirectoryAtPath:path.stringByDeletingLastPathComponent withIntermediateDirectories:YES attributes:nil error:nil];
    EXPECT([fm createFileAtPath:path contents:[NSData data] attributes:nil]);
  };
  auto says = [](NSString* note, NSString* what) { return note && [note rangeOfString:what].location != NSNotFound; };
  EXPECT(EpisodesNote(nil) == nil);
  EXPECT(EpisodesNote(@"") == nil);
  EXPECT(EpisodesNote(game) == nil);  // no such folder
  file(@"GTAIV.exe");
  EXPECT(EpisodesNote(game) == nil);  // no episodes
  file(@"TLAD/setup2.xml");
  NSString* note = EpisodesNote(game);
  EXPECT(says(note, @"TLAD") && says(note, @"E1_List.txt") && !says(note, @"E2_List.txt"));
  // A folder of that name is not the file.
  [fm createDirectoryAtPath:[game stringByAppendingPathComponent:@"TLAD/E1_List.txt"] withIntermediateDirectories:YES attributes:nil error:nil];
  EXPECT(EpisodesNote(game) != nil);
  [fm removeItemAtPath:[game stringByAppendingPathComponent:@"TLAD/E1_List.txt"] error:nil];
  file(@"TLAD/e1_list.TXT");  // without case
  EXPECT(EpisodesNote(game) == nil);
  file(@"tbogt/SETUP2.XML");  // without case
  note = EpisodesNote(game);
  EXPECT(says(note, @"TBoGT") && says(note, @"E2_List.txt") && !says(note, @"E1_List.txt"));
  file(@"tbogt/E2_List.txt");
  EXPECT(EpisodesNote(game) == nil);
  [fm removeItemAtPath:game error:nil];
}

void TestBloomOwnership() {
  NSUserDefaults* d = [[NSUserDefaults alloc] initWithSuiteName:@"launcher_options_test.bloom"];
  RegisterDefaults(d);
  EXPECT(BloomSelection(d) == 1);
  [d setVolatileDomain:@{kBloomKey:@NO, kBloomInGameKey:@YES} forName:NSArgumentDomain];
  EXPECT(BloomSelection(d) == 2);
  ApplyOptions(d);
  ApplyBloomOwner(d);
  EXPECT(std::string(std::getenv("GTAIV_BLOOM") ?: "") == "0");
  EXPECT(std::string(std::getenv("GTAIV_BLOOM_OWNER") ?: "") == "menu");
  [d setVolatileDomain:@{kBloomKey:@NO, kBloomInGameKey:@NO} forName:NSArgumentDomain];
  EXPECT(BloomSelection(d) == 0);
  ApplyOptions(d);
  ApplyBloomOwner(d);
  EXPECT(std::getenv("GTAIV_BLOOM_OWNER") == nullptr);
  EXPECT(std::string(std::getenv("GTAIV_BLOOM") ?: "") == "0");
  [d removeVolatileDomainForName:NSArgumentDomain];
}

void TestScreenFilterOwnership() {
  NSUserDefaults* d = [[NSUserDefaults alloc] initWithSuiteName:@"launcher_options_test.screen_filter"];
  EXPECT(ScreenFilterSelection(d) == 0);
  [d setVolatileDomain:@{kScreenFilterKey:@3, kScreenFilterInGameKey:@YES} forName:NSArgumentDomain];
  EXPECT(ScreenFilterSelection(d) == kScreenFilterInGame);
  ApplyScreenFilter(d);
  EXPECT(std::string(std::getenv("GTAIV_FF_SCREEN_FILTER") ?: "") == "3");
  EXPECT(std::string(std::getenv("GTAIV_FF_SCREEN_FILTER_OWNER") ?: "") == "menu");
  [d setVolatileDomain:@{kScreenFilterKey:@4} forName:NSArgumentDomain];
  EXPECT(ScreenFilterSelection(d) == 4);
  ApplyScreenFilter(d);
  EXPECT(std::getenv("GTAIV_FF_SCREEN_FILTER_OWNER") == nullptr);
  EXPECT(std::string(std::getenv("GTAIV_FF_SCREEN_FILTER") ?: "") == "4");
  [d setVolatileDomain:@{kScreenFilterKey:@99} forName:NSArgumentDomain];
  EXPECT(ScreenFilterSelection(d) == 0);
  [d removeVolatileDomainForName:NSArgumentDomain];
}

void TestInstantStopTaxiOwnership() {
  NSUserDefaults* d = [[NSUserDefaults alloc] initWithSuiteName:@"launcher_options_test.instant_stop_taxi"];
  EXPECT(InstantStopTaxiSelection(d) == 0);
  [d setVolatileDomain:@{kInstantStopTaxiKey:@YES, kInstantStopTaxiInGameKey:@YES} forName:NSArgumentDomain];
  EXPECT(InstantStopTaxiSelection(d) == 2);
  ApplyInstantStopTaxi(d);
  EXPECT(std::string(std::getenv("GTAIV_FF_INSTANT_TAXI_STOP") ?: "") == "1");
  EXPECT(std::string(std::getenv("GTAIV_FF_INSTANT_TAXI_STOP_OWNER") ?: "") == "menu");
  [d setVolatileDomain:@{kInstantStopTaxiKey:@NO} forName:NSArgumentDomain];
  EXPECT(InstantStopTaxiSelection(d) == 0);
  ApplyInstantStopTaxi(d);
  EXPECT(std::getenv("GTAIV_FF_INSTANT_TAXI_STOP_OWNER") == nullptr);
  EXPECT(std::string(std::getenv("GTAIV_FF_INSTANT_TAXI_STOP") ?: "") == "0");
  [d removeVolatileDomainForName:NSArgumentDomain];
}

void TestCenteredCameraOwnership() {
  NSUserDefaults* d = [[NSUserDefaults alloc] initWithSuiteName:@"launcher_options_test.centered_cameras"];
  [d setVolatileDomain:@{kCenteredCarCameraKey:@YES, kCenteredFootCameraKey:@NO,
                        kCenteredFootCameraInGameKey:@YES} forName:NSArgumentDomain];
  EXPECT(ControlsToggleSelection(d, kCenteredCarCameraKey, kCenteredCarCameraInGameKey) == 1);
  EXPECT(ControlsToggleSelection(d, kCenteredFootCameraKey, kCenteredFootCameraInGameKey) == 2);
  ApplyOptions(d);
  ApplyCenteredCameraOwners(d);
  EXPECT(std::string(std::getenv("GTAIV_CENTERED_CAR_CAMERA") ?: "") == "1");
  EXPECT(std::string(std::getenv("GTAIV_CENTERED_FOOT_CAMERA") ?: "") == "0");
  EXPECT(std::getenv("GTAIV_CENTERED_CAR_CAMERA_OWNER") == nullptr);
  EXPECT(std::string(std::getenv("GTAIV_CENTERED_FOOT_CAMERA_OWNER") ?: "") == "menu");
  [d setVolatileDomain:@{kCenteredCarCameraKey:@NO, kCenteredCarCameraInGameKey:@YES,
                        kCenteredFootCameraKey:@YES} forName:NSArgumentDomain];
  EXPECT(ControlsToggleSelection(d, kCenteredCarCameraKey, kCenteredCarCameraInGameKey) == 2);
  EXPECT(ControlsToggleSelection(d, kCenteredFootCameraKey, kCenteredFootCameraInGameKey) == 1);
  ApplyOptions(d);
  ApplyCenteredCameraOwners(d);
  EXPECT(std::string(std::getenv("GTAIV_CENTERED_CAR_CAMERA_OWNER") ?: "") == "menu");
  EXPECT(std::getenv("GTAIV_CENTERED_FOOT_CAMERA_OWNER") == nullptr);
  unsetenv("GTAIV_CENTERED_CAR_CAMERA_OWNER");
  [d removeVolatileDomainForName:NSArgumentDomain];
}

void TestAlwaysRunOwnership() {
  NSUserDefaults* d = [[NSUserDefaults alloc] initWithSuiteName:@"launcher_options_test.always_run"];
  EXPECT(ControlsToggleSelection(d, kAlwaysRunKey, kAlwaysRunInGameKey) == 0);
  [d setVolatileDomain:@{kAlwaysRunKey:@YES, kAlwaysRunInGameKey:@YES} forName:NSArgumentDomain];
  EXPECT(ControlsToggleSelection(d, kAlwaysRunKey, kAlwaysRunInGameKey) == 2);
  ApplyOptions(d);
  ApplyAlwaysRunOwner(d);
  EXPECT(std::string(std::getenv("GTAIV_ALWAYS_RUN") ?: "") == "1");
  EXPECT(std::string(std::getenv("GTAIV_ALWAYS_RUN_OWNER") ?: "") == "menu");
  [d setVolatileDomain:@{kAlwaysRunKey:@NO} forName:NSArgumentDomain];
  EXPECT(ControlsToggleSelection(d, kAlwaysRunKey, kAlwaysRunInGameKey) == 0);
  ApplyOptions(d);
  ApplyAlwaysRunOwner(d);
  EXPECT(std::string(std::getenv("GTAIV_ALWAYS_RUN") ?: "") == "0");
  EXPECT(std::getenv("GTAIV_ALWAYS_RUN_OWNER") == nullptr);
  [d removeVolatileDomainForName:NSArgumentDomain];
}

void TestAutoClimbLaddersOwnership() {
  NSUserDefaults* d = [[NSUserDefaults alloc] initWithSuiteName:@"launcher_options_test.auto_climb_ladders"];
  EXPECT(ControlsToggleSelection(d, kAutoClimbLaddersKey, kAutoClimbLaddersInGameKey) == 0);
  [d setVolatileDomain:@{kAutoClimbLaddersKey:@YES, kAutoClimbLaddersInGameKey:@YES} forName:NSArgumentDomain];
  EXPECT(ControlsToggleSelection(d, kAutoClimbLaddersKey, kAutoClimbLaddersInGameKey) == 2);
  ApplyOptions(d);
  ApplyAutoClimbLaddersOwner(d);
  EXPECT(std::string(std::getenv("GTAIV_AUTO_LADDERS") ?: "") == "1");
  EXPECT(std::string(std::getenv("GTAIV_AUTO_LADDERS_OWNER") ?: "") == "menu");
  [d setVolatileDomain:@{kAutoClimbLaddersKey:@NO} forName:NSArgumentDomain];
  EXPECT(ControlsToggleSelection(d, kAutoClimbLaddersKey, kAutoClimbLaddersInGameKey) == 0);
  ApplyOptions(d);
  ApplyAutoClimbLaddersOwner(d);
  EXPECT(std::string(std::getenv("GTAIV_AUTO_LADDERS") ?: "") == "0");
  EXPECT(std::getenv("GTAIV_AUTO_LADDERS_OWNER") == nullptr);
  [d removeVolatileDomainForName:NSArgumentDomain];
}

void TestCameraShakeOwnership() {
  NSUserDefaults* d = [[NSUserDefaults alloc] initWithSuiteName:@"launcher_options_test.camera_shake"];
  RegisterDefaults(d);
  EXPECT(ControlsToggleSelection(d, kCameraShakeKey, kCameraShakeInGameKey) == 1);
  [d setVolatileDomain:@{kCameraShakeKey:@NO, kCameraShakeInGameKey:@YES} forName:NSArgumentDomain];
  EXPECT(ControlsToggleSelection(d, kCameraShakeKey, kCameraShakeInGameKey) == 2);
  ApplyOptions(d);
  ApplyCameraShakeOwner(d);
  EXPECT(std::string(std::getenv("GTAIV_CAMERA_SHAKE") ?: "") == "0");
  EXPECT(std::string(std::getenv("GTAIV_CAMERA_SHAKE_OWNER") ?: "") == "menu");
  [d setVolatileDomain:@{kCameraShakeKey:@YES} forName:NSArgumentDomain];
  EXPECT(ControlsToggleSelection(d, kCameraShakeKey, kCameraShakeInGameKey) == 1);
  ApplyOptions(d);
  ApplyCameraShakeOwner(d);
  EXPECT(std::string(std::getenv("GTAIV_CAMERA_SHAKE") ?: "") == "1");
  EXPECT(std::getenv("GTAIV_CAMERA_SHAKE_OWNER") == nullptr);
  [d removeVolatileDomainForName:NSArgumentDomain];
}

void TestActionCameraOwnership() {
  NSUserDefaults* d = [[NSUserDefaults alloc] initWithSuiteName:@"launcher_options_test.action_camera"];
  RegisterDefaults(d);
  EXPECT(ControlsToggleSelection(d, kActionCameraKey, kActionCameraInGameKey) == 1);
  [d setVolatileDomain:@{kActionCameraKey:@NO, kActionCameraInGameKey:@YES} forName:NSArgumentDomain];
  EXPECT(ControlsToggleSelection(d, kActionCameraKey, kActionCameraInGameKey) == 2);
  ApplyOptions(d);
  ApplyActionCameraOwner(d);
  EXPECT(std::string(std::getenv("GTAIV_ACTION_CAMERA") ?: "") == "0");
  EXPECT(std::string(std::getenv("GTAIV_ACTION_CAMERA_OWNER") ?: "") == "menu");
  [d setVolatileDomain:@{kActionCameraKey:@YES} forName:NSArgumentDomain];
  EXPECT(ControlsToggleSelection(d, kActionCameraKey, kActionCameraInGameKey) == 1);
  ApplyOptions(d);
  ApplyActionCameraOwner(d);
  EXPECT(std::string(std::getenv("GTAIV_ACTION_CAMERA") ?: "") == "1");
  EXPECT(std::getenv("GTAIV_ACTION_CAMERA_OWNER") == nullptr);
  [d removeVolatileDomainForName:NSArgumentDomain];
}

void TestStuntJumpCameraOwnership() {
  NSUserDefaults* d = [[NSUserDefaults alloc] initWithSuiteName:@"launcher_options_test.stunt_jump_camera"];
  RegisterDefaults(d);
  EXPECT(ControlsToggleSelection(d, kStuntJumpCameraKey, kStuntJumpCameraInGameKey) == 1);
  [d setVolatileDomain:@{kStuntJumpCameraKey:@NO, kStuntJumpCameraInGameKey:@YES} forName:NSArgumentDomain];
  EXPECT(ControlsToggleSelection(d, kStuntJumpCameraKey, kStuntJumpCameraInGameKey) == 2);
  ApplyOptions(d);
  ApplyStuntJumpCameraOwner(d);
  EXPECT(std::string(std::getenv("GTAIV_STUNT_JUMP_CAMERA") ?: "") == "0");
  EXPECT(std::string(std::getenv("GTAIV_STUNT_JUMP_CAMERA_OWNER") ?: "") == "menu");
  [d setVolatileDomain:@{kStuntJumpCameraKey:@YES} forName:NSArgumentDomain];
  EXPECT(ControlsToggleSelection(d, kStuntJumpCameraKey, kStuntJumpCameraInGameKey) == 1);
  ApplyOptions(d);
  ApplyStuntJumpCameraOwner(d);
  EXPECT(std::string(std::getenv("GTAIV_STUNT_JUMP_CAMERA") ?: "") == "1");
  EXPECT(std::getenv("GTAIV_STUNT_JUMP_CAMERA_OWNER") == nullptr);
  [d removeVolatileDomainForName:NSArgumentDomain];
}

void TestTurnIndicatorsOwnership() {
  NSUserDefaults* d = [[NSUserDefaults alloc] initWithSuiteName:@"launcher_options_test.turn_indicators"];
  EXPECT(ControlsToggleSelection(d, kTurnIndicatorsKey, kTurnIndicatorsInGameKey) == 0);
  [d setVolatileDomain:@{kTurnIndicatorsKey:@YES, kTurnIndicatorsInGameKey:@YES,
                        @"TurnIndicatorsManual":@YES, @"RouteIndicators":@NO} forName:NSArgumentDomain];
  EXPECT(ControlsToggleSelection(d, kTurnIndicatorsKey, kTurnIndicatorsInGameKey) == 2);
  ApplyOptions(d);
  ApplyTurnIndicatorsOwner(d);
  EXPECT(std::string(std::getenv("GTAIV_TURN_INDICATORS") ?: "") == "1");
  EXPECT(std::string(std::getenv("GTAIV_TURN_INDICATORS_OWNER") ?: "") == "menu");
  EXPECT(std::string(std::getenv("GTAIV_TURN_INDICATORS_MANUAL") ?: "") == "1");
  EXPECT(std::string(std::getenv("GTAIV_TURN_INDICATORS_ROUTE") ?: "") == "0");
  [d setVolatileDomain:@{kTurnIndicatorsKey:@NO, @"RouteIndicators":@YES} forName:NSArgumentDomain];
  EXPECT(ControlsToggleSelection(d, kTurnIndicatorsKey, kTurnIndicatorsInGameKey) == 0);
  ApplyOptions(d);
  ApplyTurnIndicatorsOwner(d);
  EXPECT(std::string(std::getenv("GTAIV_TURN_INDICATORS") ?: "") == "0");
  EXPECT(std::getenv("GTAIV_TURN_INDICATORS_OWNER") == nullptr);
  EXPECT(std::string(std::getenv("GTAIV_TURN_INDICATORS_ROUTE") ?: "") == "1");
  [d removeVolatileDomainForName:NSArgumentDomain];
}

void TestBulletTracersOwnership() {
  NSUserDefaults* d = [[NSUserDefaults alloc] initWithSuiteName:@"launcher_options_test.bullet_traces"];
  EXPECT(ControlsToggleSelection(d, kBulletTracersKey, kBulletTracersInGameKey) == 0);
  [d setVolatileDomain:@{kBulletTracersKey:@YES, kBulletTracersInGameKey:@YES,
                        @"TBoGTTracerFx":@NO} forName:NSArgumentDomain];
  EXPECT(ControlsToggleSelection(d, kBulletTracersKey, kBulletTracersInGameKey) == 2);
  ApplyOptions(d);
  ApplyBulletTracersOwner(d);
  EXPECT(std::string(std::getenv("GTAIV_BULLET_TRACERS") ?: "") == "1");
  EXPECT(std::string(std::getenv("GTAIV_BULLET_TRACERS_OWNER") ?: "") == "menu");
  EXPECT(std::string(std::getenv("GTAIV_TBOGT_TRACER_FX") ?: "") == "0");
  [d setVolatileDomain:@{kBulletTracersKey:@NO, @"TBoGTTracerFx":@YES} forName:NSArgumentDomain];
  EXPECT(ControlsToggleSelection(d, kBulletTracersKey, kBulletTracersInGameKey) == 0);
  ApplyOptions(d);
  ApplyBulletTracersOwner(d);
  EXPECT(std::string(std::getenv("GTAIV_BULLET_TRACERS") ?: "") == "0");
  EXPECT(std::getenv("GTAIV_BULLET_TRACERS_OWNER") == nullptr);
  EXPECT(std::string(std::getenv("GTAIV_TBOGT_TRACER_FX") ?: "") == "1");
  [d removeVolatileDomainForName:NSArgumentDomain];
}

void TestSkipIntroOwnership() {
  NSUserDefaults* d = [[NSUserDefaults alloc] initWithSuiteName:@"launcher_options_test.skip_intro"];
  RegisterDefaults(d);
  EXPECT(ControlsToggleSelection(d, kSkipIntroKey, kSkipIntroInGameKey) == 1);
  ApplyOptions(d);
  ApplySkipIntroOwner(d);
  EXPECT(std::string(std::getenv("GTAIV_SKIP_INTRO") ?: "") == "1");
  EXPECT(std::getenv("GTAIV_SKIP_INTRO_OWNER") == nullptr);
  [d setVolatileDomain:@{kSkipIntroKey:@NO, kSkipIntroInGameKey:@YES} forName:NSArgumentDomain];
  EXPECT(ControlsToggleSelection(d, kSkipIntroKey, kSkipIntroInGameKey) == 2);
  ApplyOptions(d);
  ApplySkipIntroOwner(d);
  EXPECT(std::string(std::getenv("GTAIV_SKIP_INTRO") ?: "") == "0");
  EXPECT(std::string(std::getenv("GTAIV_SKIP_INTRO_OWNER") ?: "") == "menu");
  [d setVolatileDomain:@{kSkipIntroKey:@NO} forName:NSArgumentDomain];
  EXPECT(ControlsToggleSelection(d, kSkipIntroKey, kSkipIntroInGameKey) == 0);
  ApplyOptions(d);
  ApplySkipIntroOwner(d);
  EXPECT(std::string(std::getenv("GTAIV_SKIP_INTRO") ?: "") == "0");
  EXPECT(std::getenv("GTAIV_SKIP_INTRO_OWNER") == nullptr);
  [d removeVolatileDomainForName:NSArgumentDomain];
}

void TestSkipMenuOwnership() {
  NSUserDefaults* d = [[NSUserDefaults alloc] initWithSuiteName:@"launcher_options_test.skip_menu"];
  RegisterDefaults(d);
  EXPECT(ControlsToggleSelection(d, kContinueKey, kContinueInGameKey) == 1);
  ApplyOptions(d);
  ApplySkipMenuOwner(d);
  EXPECT(std::string(std::getenv("GTAIV_CONTINUE") ?: "") == "1");
  EXPECT(std::getenv("GTAIV_CONTINUE_OWNER") == nullptr);
  [d setVolatileDomain:@{kContinueKey:@NO, kContinueInGameKey:@YES} forName:NSArgumentDomain];
  EXPECT(ControlsToggleSelection(d, kContinueKey, kContinueInGameKey) == 2);
  ApplyOptions(d);
  ApplySkipMenuOwner(d);
  EXPECT(std::string(std::getenv("GTAIV_CONTINUE") ?: "") == "0");
  EXPECT(std::string(std::getenv("GTAIV_CONTINUE_OWNER") ?: "") == "menu");
  [d setVolatileDomain:@{kContinueKey:@NO} forName:NSArgumentDomain];
  EXPECT(ControlsToggleSelection(d, kContinueKey, kContinueInGameKey) == 0);
  ApplyOptions(d);
  ApplySkipMenuOwner(d);
  EXPECT(std::string(std::getenv("GTAIV_CONTINUE") ?: "") == "0");
  EXPECT(std::getenv("GTAIV_CONTINUE_OWNER") == nullptr);
  [d removeVolatileDomainForName:NSArgumentDomain];
}

void TestFocusPauseOwnership() {
  NSUserDefaults* d = [[NSUserDefaults alloc] initWithSuiteName:@"launcher_options_test.focus_pause"];
  RegisterDefaults(d);
  EXPECT(ControlsToggleSelection(d, kRunInBackgroundKey, kRunInBackgroundInGameKey) == 0);
  ApplyOptions(d);
  ApplyFocusPauseOwner(d);
  EXPECT(std::string(std::getenv("GTAIV_RUN_IN_BACKGROUND") ?: "") == "0");
  EXPECT(std::getenv("GTAIV_RUN_IN_BACKGROUND_OWNER") == nullptr);
  [d setVolatileDomain:@{kRunInBackgroundKey:@YES, kRunInBackgroundInGameKey:@YES} forName:NSArgumentDomain];
  EXPECT(ControlsToggleSelection(d, kRunInBackgroundKey, kRunInBackgroundInGameKey) == 2);
  ApplyOptions(d);
  ApplyFocusPauseOwner(d);
  EXPECT(std::string(std::getenv("GTAIV_RUN_IN_BACKGROUND") ?: "") == "1");
  EXPECT(std::string(std::getenv("GTAIV_RUN_IN_BACKGROUND_OWNER") ?: "") == "menu");
  [d setVolatileDomain:@{kRunInBackgroundKey:@YES} forName:NSArgumentDomain];
  EXPECT(ControlsToggleSelection(d, kRunInBackgroundKey, kRunInBackgroundInGameKey) == 1);
  ApplyOptions(d);
  ApplyFocusPauseOwner(d);
  EXPECT(std::string(std::getenv("GTAIV_RUN_IN_BACKGROUND") ?: "") == "1");
  EXPECT(std::getenv("GTAIV_RUN_IN_BACKGROUND_OWNER") == nullptr);
  [d removeVolatileDomainForName:NSArgumentDomain];
}

void TestLetterboxOwnership() {
  NSUserDefaults* d = [[NSUserDefaults alloc] initWithSuiteName:@"launcher_options_test.letterbox"];
  const char* const values[] = {nullptr, "0", "1", nullptr, nullptr};
  for (NSInteger choice = 0; choice < 5; ++choice) {
    [d setVolatileDomain:@{kLetterboxKey:@(choice)} forName:NSArgumentDomain];
    ApplyLetterbox(d);
    EXPECT(LetterboxSelection(d) == (choice == 4 ? 0 : choice));
    const char* value = std::getenv("GTAIV_CUTSCENE_LETTERBOX");
    EXPECT(values[choice] ? value && std::strcmp(value, values[choice]) == 0 : value == nullptr);
    const char* owner = std::getenv("GTAIV_CUTSCENE_LETTERBOX_OWNER");
    EXPECT(choice == 3 ? owner && std::strcmp(owner, "menu") == 0 : owner == nullptr);
  }
  [d removeVolatileDomainForName:NSArgumentDomain];
}

void TestPillarboxOwnership() {
  NSUserDefaults* d = [[NSUserDefaults alloc] initWithSuiteName:@"launcher_options_test.pillarbox"];
  RegisterDefaults(d);
  EXPECT(ControlsToggleSelection(d, kPillarboxKey, kPillarboxInGameKey) == 1);
  [d setVolatileDomain:@{kPillarboxKey:@NO, kPillarboxInGameKey:@YES} forName:NSArgumentDomain];
  EXPECT(ControlsToggleSelection(d, kPillarboxKey, kPillarboxInGameKey) == 2);
  ApplyOptions(d);
  ApplyPillarboxOwner(d);
  const char* seed = std::getenv("GTAIV_CUTSCENE_PILLARS");
  EXPECT(seed && std::strcmp(seed, "0") == 0);
  const char* owner = std::getenv("GTAIV_CUTSCENE_PILLARS_OWNER");
  EXPECT(owner && std::strcmp(owner, "menu") == 0);
  [d setVolatileDomain:@{kPillarboxKey:@NO} forName:NSArgumentDomain];
  EXPECT(ControlsToggleSelection(d, kPillarboxKey, kPillarboxInGameKey) == 0);
  ApplyPillarboxOwner(d);
  EXPECT(std::getenv("GTAIV_CUTSCENE_PILLARS_OWNER") == nullptr);
  [d removeVolatileDomainForName:NSArgumentDomain];
}

void TestTransparentMapOwnership() {
  NSUserDefaults* d = [[NSUserDefaults alloc] initWithSuiteName:@"launcher_options_test.transparent_map"];
  RegisterDefaults(d);
  EXPECT(ControlsToggleSelection(d, kTransparentMapKey, kTransparentMapInGameKey) == 0);
  [d setVolatileDomain:@{kTransparentMapKey:@YES, kTransparentMapInGameKey:@YES} forName:NSArgumentDomain];
  EXPECT(ControlsToggleSelection(d, kTransparentMapKey, kTransparentMapInGameKey) == 2);
  ApplyOptions(d);
  ApplyTransparentMapOwner(d);
  const char* value = std::getenv("GTAIV_TRANSPARENT_MAP");
  EXPECT(value && std::strcmp(value, "1") == 0);
  const char* owner = std::getenv("GTAIV_TRANSPARENT_MAP_OWNER");
  EXPECT(owner && std::strcmp(owner, "menu") == 0);
  [d setVolatileDomain:@{kTransparentMapKey:@YES} forName:NSArgumentDomain];
  EXPECT(ControlsToggleSelection(d, kTransparentMapKey, kTransparentMapInGameKey) == 1);
  ApplyTransparentMapOwner(d);
  EXPECT(std::getenv("GTAIV_TRANSPARENT_MAP_OWNER") == nullptr);
  [d removeVolatileDomainForName:NSArgumentDomain];
}

void TestFpsCounterOwnership() {
  NSUserDefaults* d = [[NSUserDefaults alloc] initWithSuiteName:@"launcher_options_test.fps_counter"];
  RegisterDefaults(d);
  ApplyOptions(d);
  EXPECT(std::strcmp(std::getenv("GTAIV_FPS_COUNTER"), "0") == 0);
  EXPECT(std::strcmp(std::getenv("GTAIV_FPS_COUNTER_MEMORY"), "0") == 0);
  EXPECT(ControlsToggleSelection(d, kFpsCounterKey, kFpsCounterInGameKey) == 0);
  [d setVolatileDomain:@{kFpsCounterKey:@YES, kFpsCounterInGameKey:@YES, @"FpsCounterMemory":@YES}
                forName:NSArgumentDomain];
  EXPECT(ControlsToggleSelection(d, kFpsCounterKey, kFpsCounterInGameKey) == 2);
  ApplyOptions(d);
  ApplyFpsCounterOwner(d);
  const char* owner = std::getenv("GTAIV_FPS_COUNTER_OWNER");
  EXPECT(owner && std::strcmp(owner, "menu") == 0);
  EXPECT(std::strcmp(std::getenv("GTAIV_FPS_COUNTER"), "1") == 0);
  EXPECT(std::strcmp(std::getenv("GTAIV_FPS_COUNTER_MEMORY"), "1") == 0);
  [d setVolatileDomain:@{kFpsCounterKey:@YES} forName:NSArgumentDomain];
  EXPECT(ControlsToggleSelection(d, kFpsCounterKey, kFpsCounterInGameKey) == 1);
  ApplyFpsCounterOwner(d);
  EXPECT(std::getenv("GTAIV_FPS_COUNTER_OWNER") == nullptr);
  [d removeVolatileDomainForName:NSArgumentDomain];
}

void TestWindowModeOwnership() {
  NSUserDefaults* d = [[NSUserDefaults alloc] initWithSuiteName:@"launcher_options_test.window_mode"];
  RegisterDefaults(d);
  EXPECT(WindowModeSelection(d) == 0);
  ApplyOptions(d);
  ApplyWindowModeOwner(d);
  EXPECT(std::string(std::getenv("GTAIV_FULLSCREEN") ?: "") == "desktop");
  EXPECT(std::getenv("GTAIV_WINDOWED_OWNER") == nullptr);

  [d setVolatileDomain:@{kWindowKey:@YES, kWindowModeInGameKey:@YES} forName:NSArgumentDomain];
  EXPECT(WindowModeSelection(d) == kWindowModeInGame);
  ApplyOptions(d);
  ApplyWindowModeOwner(d);
  EXPECT(std::string(std::getenv("GTAIV_FULLSCREEN") ?: "") == "desktop");
  EXPECT(std::string(std::getenv("GTAIV_WINDOWED_OWNER") ?: "") == "menu");
  EXPECT(std::string(std::getenv("GTAIV_WINDOWED") ?: "") == "1");

  [d setVolatileDomain:@{kWindowKey:@YES} forName:NSArgumentDomain];
  EXPECT(WindowModeSelection(d) == 1);
  ApplyOptions(d);
  ApplyWindowModeOwner(d);
  EXPECT(std::string(std::getenv("GTAIV_FULLSCREEN") ?: "") == "window");
  EXPECT(std::getenv("GTAIV_WINDOWED_OWNER") == nullptr);
  EXPECT(std::getenv("GTAIV_WINDOWED") == nullptr);
  [d removeVolatileDomainForName:NSArgumentDomain];
}

void TestCutsceneAudioSyncOwnership() {
  auto* d = [NSUserDefaults standardUserDefaults];
  [d setVolatileDomain:@{kCutsceneClockKey:@NO} forName:NSArgumentDomain];
  ApplyOptions(d);
  ApplyCutsceneAudioSync(d);
  EXPECT(CutsceneAudioSyncSelection(d) == 0);
  EXPECT(std::string(std::getenv("GTAIV_CUTSCENE_CLOCK") ?: "") == "0");
  EXPECT(std::getenv("GTAIV_CUTSCENE_SYNC_MODE") == nullptr);
  EXPECT(std::getenv("GTAIV_CUTSCENE_SYNC_OWNER") == nullptr);

  [d setVolatileDomain:@{kCutsceneAudioSyncKey:@(kCutsceneAudioSyncInGame)} forName:NSArgumentDomain];
  ApplyCutsceneAudioSync(d);
  EXPECT(CutsceneAudioSyncSelection(d) == kCutsceneAudioSyncInGame);
  EXPECT(std::string(std::getenv("GTAIV_CUTSCENE_SYNC_OWNER") ?: "") == "menu");
  EXPECT(std::getenv("GTAIV_CUTSCENE_SYNC_MODE") == nullptr);

  for (NSInteger choice = 1; choice < kCutsceneAudioSyncInGame; ++choice) {
    [d setVolatileDomain:@{kCutsceneAudioSyncKey:@(choice)} forName:NSArgumentDomain];
    ApplyCutsceneAudioSync(d);
    EXPECT(CutsceneAudioSyncSelection(d) == choice);
    EXPECT(std::string(std::getenv("GTAIV_CUTSCENE_SYNC_MODE") ?: "") == std::to_string(choice - 1));
    EXPECT(std::getenv("GTAIV_CUTSCENE_SYNC_OWNER") == nullptr);
  }
  [d setVolatileDomain:@{kCutsceneAudioSyncKey:@99} forName:NSArgumentDomain];
  ApplyCutsceneAudioSync(d);
  EXPECT(CutsceneAudioSyncSelection(d) == 0);
  EXPECT(std::getenv("GTAIV_CUTSCENE_SYNC_MODE") == nullptr);
  [d removeVolatileDomainForName:NSArgumentDomain];
  unsetenv("GTAIV_CUTSCENE_CLOCK");
}

void TestAlternativeDialoguesOwnership() {
  auto* d = [NSUserDefaults standardUserDefaults];
  [d setVolatileDomain:@{kAltDialogueKey:@YES, kAltDialogueInGameKey:@YES}
                forName:NSArgumentDomain];
  ApplyOptions(d);
  ApplyAltDialogueOwner(d);
  EXPECT(ControlsToggleSelection(d, kAltDialogueKey, kAltDialogueInGameKey) == 2);
  EXPECT(std::string(std::getenv("GTAIV_ALT_DIALOGUE") ?: "") == "1");
  EXPECT(std::string(std::getenv("GTAIV_ALT_DIALOGUE_OWNER") ?: "") == "menu");

  [d setVolatileDomain:@{kAltDialogueKey:@YES} forName:NSArgumentDomain];
  ApplyOptions(d);
  ApplyAltDialogueOwner(d);
  EXPECT(ControlsToggleSelection(d, kAltDialogueKey, kAltDialogueInGameKey) == 1);
  EXPECT(std::string(std::getenv("GTAIV_ALT_DIALOGUE") ?: "") == "1");
  EXPECT(std::getenv("GTAIV_ALT_DIALOGUE_OWNER") == nullptr);
  [d removeVolatileDomainForName:NSArgumentDomain];
  unsetenv("GTAIV_ALT_DIALOGUE");
}

void TestSeasonalEventsOwnership() {
  auto* d = [NSUserDefaults standardUserDefaults];
  [d setVolatileDomain:@{} forName:NSArgumentDomain];
  ApplySeasonalEventsOwner(d);
  EXPECT(ControlsToggleSelection(d, kSeasonalEventsKey, kSeasonalEventsInGameKey) == 0);
  EXPECT(std::string(std::getenv("GTAIV_SEASONAL_EVENTS") ?: "") == "0");
  EXPECT(std::getenv("GTAIV_SEASONAL_EVENTS_OWNER") == nullptr);

  [d setVolatileDomain:@{kSeasonalEventsKey:@YES, kSeasonalEventsInGameKey:@YES}
                forName:NSArgumentDomain];
  ApplySeasonalEventsOwner(d);
  EXPECT(ControlsToggleSelection(d, kSeasonalEventsKey, kSeasonalEventsInGameKey) == 2);
  EXPECT(std::string(std::getenv("GTAIV_SEASONAL_EVENTS") ?: "") == "1");
  EXPECT(std::string(std::getenv("GTAIV_SEASONAL_EVENTS_OWNER") ?: "") == "menu");

  [d setVolatileDomain:@{kSeasonalEventsKey:@YES} forName:NSArgumentDomain];
  ApplySeasonalEventsOwner(d);
  EXPECT(ControlsToggleSelection(d, kSeasonalEventsKey, kSeasonalEventsInGameKey) == 1);
  EXPECT(std::getenv("GTAIV_SEASONAL_EVENTS_OWNER") == nullptr);
  [d removeVolatileDomainForName:NSArgumentDomain];
  unsetenv("GTAIV_SEASONAL_EVENTS");
}

void TestBorderlessOwnership() {
  NSUserDefaults* d = [[NSUserDefaults alloc] initWithSuiteName:@"launcher_options_test.borderless"];
  RegisterDefaults(d);
  EXPECT(ControlsToggleSelection(d, kBorderlessKey, kBorderlessInGameKey) == 0);
  ApplyBorderlessOwner(d);
  EXPECT(std::string(std::getenv("GTAIV_WINDOW_BORDERLESS") ?: "") == "0");
  EXPECT(std::getenv("GTAIV_WINDOW_BORDERLESS_OWNER") == nullptr);

  [d setVolatileDomain:@{kBorderlessKey:@YES, kBorderlessInGameKey:@YES} forName:NSArgumentDomain];
  EXPECT(ControlsToggleSelection(d, kBorderlessKey, kBorderlessInGameKey) == 2);
  ApplyBorderlessOwner(d);
  EXPECT(std::string(std::getenv("GTAIV_WINDOW_BORDERLESS") ?: "") == "1");
  EXPECT(std::string(std::getenv("GTAIV_WINDOW_BORDERLESS_OWNER") ?: "") == "menu");

  [d setVolatileDomain:@{kBorderlessKey:@YES} forName:NSArgumentDomain];
  EXPECT(ControlsToggleSelection(d, kBorderlessKey, kBorderlessInGameKey) == 1);
  ApplyBorderlessOwner(d);
  EXPECT(std::string(std::getenv("GTAIV_WINDOW_BORDERLESS") ?: "") == "1");
  EXPECT(std::getenv("GTAIV_WINDOW_BORDERLESS_OWNER") == nullptr);
  [d removeVolatileDomainForName:NSArgumentDomain];
}

void TestExtraNightShadowOwnership() {
  NSUserDefaults* d = [[NSUserDefaults alloc] initWithSuiteName:@"launcher_options_test.night_shadows"];
  RegisterDefaults(d);
  EXPECT(ExtraNightShadowSelection(d) == 0);
  ApplyExtraNightShadows(d);
  EXPECT(std::string(std::getenv("GTAIV_EXTRA_NIGHT_SHADOWS") ?: "") == "0");
  EXPECT(std::getenv("GTAIV_EXTRA_NIGHT_SHADOWS_OWNER") == nullptr);

  [d setVolatileDomain:@{kExtraNightShadowsKey:@2, kExtraNightShadowsInGameKey:@YES}
                forName:NSArgumentDomain];
  EXPECT(ExtraNightShadowSelection(d) == kExtraNightShadowsInGame);
  ApplyExtraNightShadows(d);
  EXPECT(std::string(std::getenv("GTAIV_EXTRA_NIGHT_SHADOWS") ?: "") == "2");
  EXPECT(std::string(std::getenv("GTAIV_EXTRA_NIGHT_SHADOWS_OWNER") ?: "") == "menu");

  [d setVolatileDomain:@{kExtraNightShadowsKey:@3} forName:NSArgumentDomain];
  EXPECT(ExtraNightShadowSelection(d) == 3);
  ApplyExtraNightShadows(d);
  EXPECT(std::string(std::getenv("GTAIV_EXTRA_NIGHT_SHADOWS") ?: "") == "3");
  EXPECT(std::getenv("GTAIV_EXTRA_NIGHT_SHADOWS_OWNER") == nullptr);

  [d setVolatileDomain:@{kExtraNightShadowsKey:@99} forName:NSArgumentDomain];
  EXPECT(ExtraNightShadowSelection(d) == 0);
  [d removeVolatileDomainForName:NSArgumentDomain];
}

void TestSniperOwnership() {
  NSUserDefaults* d = [[NSUserDefaults alloc] initWithSuiteName:@"launcher_options_test.sniper"];
  RegisterDefaults(d);
  EXPECT(ControlsToggleSelection(d, kScopedMovementKey, kScopedMovementInGameKey) == 1);
  EXPECT(ControlsToggleSelection(d, kExtendedSniperKey, kExtendedSniperInGameKey) == 0);
  [d setVolatileDomain:@{kScopedMovementKey:@NO, kScopedMovementInGameKey:@YES,
                        kExtendedSniperKey:@YES} forName:NSArgumentDomain];
  ApplyOptions(d);
  ApplySniperOwners(d);
  EXPECT(std::string(std::getenv("GTAIV_SNIPER_MOVEMENT") ?: "") == "0");
  EXPECT(std::string(std::getenv("GTAIV_SNIPER_MOVEMENT_OWNER") ?: "") == "menu");
  EXPECT(std::string(std::getenv("GTAIV_EXTENDED_SNIPER") ?: "") == "1");
  EXPECT(std::getenv("GTAIV_EXTENDED_SNIPER_OWNER") == nullptr);
  [d setVolatileDomain:@{kExtendedSniperInGameKey:@YES} forName:NSArgumentDomain];
  ApplyOptions(d);
  ApplySniperOwners(d);
  EXPECT(std::getenv("GTAIV_SNIPER_MOVEMENT_OWNER") == nullptr);
  EXPECT(std::string(std::getenv("GTAIV_EXTENDED_SNIPER_OWNER") ?: "") == "menu");
  unsetenv("GTAIV_EXTENDED_SNIPER_OWNER");
  [d removeVolatileDomainForName:NSArgumentDomain];
}

void TestFovOwnership() {
  NSUserDefaults* d = [[NSUserDefaults alloc] initWithSuiteName:@"launcher_options_test.fov"];
  EXPECT(FovSelection(d) == 0);
  [d setVolatileDomain:@{kFovKey:@3, kFovInGameKey:@YES} forName:NSArgumentDomain];
  EXPECT(FovSelection(d) == kFovInGame);
  ApplyOptions(d);
  ApplyFovOwner(d);
  EXPECT(std::string(std::getenv("GTAIV_FOV") ?: "") == "15");
  EXPECT(std::string(std::getenv("GTAIV_FOV_OWNER") ?: "") == "menu");
  [d setVolatileDomain:@{kFovKey:@2} forName:NSArgumentDomain];
  EXPECT(FovSelection(d) == 2);
  ApplyOptions(d);
  ApplyFovOwner(d);
  EXPECT(std::string(std::getenv("GTAIV_FOV") ?: "") == "10");
  EXPECT(std::getenv("GTAIV_FOV_OWNER") == nullptr);
  [d removeVolatileDomainForName:NSArgumentDomain];
}

void TestFrameLimitOwnership() {
  NSUserDefaults* d = [[NSUserDefaults alloc] initWithSuiteName:@"launcher_options_test.frame_limit"];
  [d setVolatileDomain:@{kFrameLimitKey:@2, kFrameLimitInGameKey:@YES} forName:NSArgumentDomain];
  EXPECT(FrameLimitSelection(d) == kFrameLimitInGame);
  ApplyOptions(d);
  ApplyFrameLimitOwner(d);
  EXPECT(std::string(std::getenv("GTAIV_FPS_LIMIT") ?: "") == "60");
  EXPECT(std::string(std::getenv("GTAIV_FPS_LIMIT_OWNER") ?: "") == "menu");
  [d setVolatileDomain:@{kFrameLimitKey:@1} forName:NSArgumentDomain];
  EXPECT(FrameLimitSelection(d) == 1);
  ApplyOptions(d);
  ApplyFrameLimitOwner(d);
  EXPECT(std::getenv("GTAIV_FPS_LIMIT_OWNER") == nullptr);
  EXPECT(std::string(std::getenv("GTAIV_FPS_LIMIT") ?: "") == "30");
  [d setVolatileDomain:@{kFrameLimitKey:@0} forName:NSArgumentDomain];
  setenv("GTAIV_FPS_LIMIT", "36.5", 1);
  ApplyOptions(d);
  EXPECT(std::string(std::getenv("GTAIV_FPS_LIMIT") ?: "") == "36.5");
  unsetenv("GTAIV_FPS_LIMIT");
  [d removeVolatileDomainForName:NSArgumentDomain];
}

void TestWardrobeTransitionOwnership() {
  NSUserDefaults* d = [[NSUserDefaults alloc] initWithSuiteName:@"launcher_options_test.wardrobe_transition"];
  EXPECT(WardrobeTransitionSelection(d) == 0);
  [d setVolatileDomain:@{kDisableWardrobeTransitionKey:@YES, kWardrobeTransitionInGameKey:@YES}
                forName:NSArgumentDomain];
  EXPECT(WardrobeTransitionSelection(d) == 2);
  ApplyWardrobeTransition(d);
  EXPECT(std::string(std::getenv("GTAIV_FF_NO_WARDROBE_FADE") ?: "") == "1");
  EXPECT(std::string(std::getenv("GTAIV_FF_NO_WARDROBE_FADE_OWNER") ?: "") == "menu");
  [d setVolatileDomain:@{kDisableWardrobeTransitionKey:@NO} forName:NSArgumentDomain];
  EXPECT(WardrobeTransitionSelection(d) == 0);
  ApplyWardrobeTransition(d);
  EXPECT(std::getenv("GTAIV_FF_NO_WARDROBE_FADE_OWNER") == nullptr);
  EXPECT(std::string(std::getenv("GTAIV_FF_NO_WARDROBE_FADE") ?: "") == "0");
  [d removeVolatileDomainForName:NSArgumentDomain];
}

void TestRadarZoomDelay() {
  NSUserDefaults* d = [[NSUserDefaults alloc] initWithSuiteName:@"launcher_options_test.radarZoom"];
  RegisterDefaults(d);
  EXPECT([[[d volatileDomainForName:NSRegistrationDomain] objectForKey:kRadarZoomDelayMsKey] isEqual:@3000]);
  EXPECT(LauncherRadarZoomDelayMs(d) == 3000);
  ApplyOptions(d);
  EXPECT(std::string(std::getenv("GTAIV_RADAR_ZOOM_DELAY") ?: "") == "1");
  EXPECT(std::string(std::getenv("GTAIV_RADAR_ZOOM_DELAY_MS") ?: "") == "3000");

  [d setVolatileDomain:@{@"RadarZoomDelay": @NO, kRadarZoomDelayMsKey: @1734} forName:NSArgumentDomain];
  ApplyOptions(d);
  EXPECT(std::string(std::getenv("GTAIV_RADAR_ZOOM_DELAY") ?: "") == "0");
  EXPECT(std::string(std::getenv("GTAIV_RADAR_ZOOM_DELAY_MS") ?: "") == "1734");
  [d setVolatileDomain:@{kRadarZoomDelayMsKey: @0} forName:NSArgumentDomain];
  ApplyOptions(d);
  EXPECT(std::string(std::getenv("GTAIV_RADAR_ZOOM_DELAY_MS") ?: "") == "0");
  [d setVolatileDomain:@{kRadarZoomDelayMsKey: @"invalid"} forName:NSArgumentDomain];
  EXPECT(LauncherRadarZoomDelayMs(d) == 3000);
  [d removeVolatileDomainForName:NSArgumentDomain];

  using recomp::gen::ParseRadarZoomDelayMs;
  EXPECT(ParseRadarZoomDelayMs("-5") == 0);
  EXPECT(ParseRadarZoomDelayMs("60001") == 60000);
  EXPECT(ParseRadarZoomDelayMs("99999999999999999999999") == 60000);
  EXPECT(ParseRadarZoomDelayMs("1200ms") == 3000);
}

void TestCameraSensitivityOptions() {
  auto* d = [NSUserDefaults standardUserDefaults];
  RegisterDefaults(d);
  [d removeVolatileDomainForName:NSArgumentDomain];
  EXPECT(![d boolForKey:kCustomCameraSensitivityKey]);
  EXPECT(CameraSensitivityIndex(d, kPadLookSensitivityKey) == 10);
  EXPECT(CameraSensitivityIndex(d, kPadAimSensitivityKey) == 10);
  EXPECT(CameraSensitivityIndex(d, kMouseAimSensitivityKey) == 10);
  ApplyOptions(d);
  EXPECT(std::string(std::getenv("GTAIV_CUSTOM_CAMERA_SENSITIVITY") ?: "") == "0");
  EXPECT(std::string(std::getenv("GTAIV_PAD_LOOK_SENSITIVITY") ?: "") == "10");
  EXPECT(std::string(std::getenv("GTAIV_PAD_AIM_SENSITIVITY") ?: "") == "10");
  EXPECT(std::string(std::getenv("GTAIV_MOUSE_AIM_SENSITIVITY") ?: "") == "10");

  [d setVolatileDomain:@{
    kCustomCameraSensitivityKey : @YES,
    kPadLookSensitivityKey : @20,
    kPadAimSensitivityKey : @0,
    kMouseAimSensitivityKey : @99,
  }
               forName:NSArgumentDomain];
  ApplyOptions(d);
  EXPECT(std::string(std::getenv("GTAIV_CUSTOM_CAMERA_SENSITIVITY") ?: "") == "1");
  EXPECT(std::string(std::getenv("GTAIV_PAD_LOOK_SENSITIVITY") ?: "") == "20");
  EXPECT(std::string(std::getenv("GTAIV_PAD_AIM_SENSITIVITY") ?: "") == "0");
  EXPECT(std::string(std::getenv("GTAIV_MOUSE_AIM_SENSITIVITY") ?: "") == "20");
  [d removeVolatileDomainForName:NSArgumentDomain];
}

void TestPadIconsStyle() {
  NSString* suite = [@"launcher_options_test.pad_icons." stringByAppendingString:NSUUID.UUID.UUIDString];
  NSUserDefaults* d = [[NSUserDefaults alloc] initWithSuiteName:suite];
  RegisterDefaults(d);
  EXPECT([kPadIconsStyleKey isEqualToString:@"PadIconsStyle"]);
  EXPECT([[d stringForKey:kPadIconsStyleKey] isEqualToString:@"auto"]);
  EXPECT(PadIconsStyleTitles().count == 9);
  EXPECT(PadIconsStyleKeys().count == 9);
  EXPECT(PadIconsStyleIndex(nil) == 0);
  EXPECT(PadIconsStyleIndex(@"unknown") == 0);
  for (NSUInteger i = 0; i < PadIconsStyleKeys().count; ++i) {
    NSString* key = PadIconsStyleKeys()[i];
    EXPECT(PadIconsStyleIndex(key) == NSInteger(i));
    EXPECT(PadIconsStyleIndex(key.uppercaseString) == NSInteger(i));
    [d setObject:key forKey:kPadIconsStyleKey];
    ApplyOptions(d);
    const char* got = std::getenv("GTAIV_PAD_ICONS_STYLE");
    EXPECT(got && std::strcmp(got, key.UTF8String) == 0);
  }
  [d removePersistentDomainForName:suite];
}

void TestRawInputOption() {
  NSString* suite = [@"launcher_options_test.raw_input." stringByAppendingString:NSUUID.UUID.UUIDString];
  NSUserDefaults* d = [[NSUserDefaults alloc] initWithSuiteName:suite];
  RegisterDefaults(d);
  EXPECT(Find(@"RawInput") != nullptr);
  EXPECT(Find(@"RawInput") && !Find(@"RawInput")->on && !Find(@"RawInput")->extra && !Find(@"RawInput")->hidden);
  EXPECT(![d boolForKey:@"RawInput"]);
  ApplyOptions(d);
  EXPECT(std::getenv("GTAIV_RAW_INPUT") && std::strcmp(std::getenv("GTAIV_RAW_INPUT"), "0") == 0);
  [d setBool:YES forKey:@"RawInput"];
  ApplyOptions(d);
  EXPECT(std::getenv("GTAIV_RAW_INPUT") && std::strcmp(std::getenv("GTAIV_RAW_INPUT"), "1") == 0);
  [d removePersistentDomainForName:suite];
}

void TestCrouchCameraTimingOption() {
  NSString* suite = [@"launcher_options_test.crouch_cam." stringByAppendingString:NSUUID.UUID.UUIDString];
  NSUserDefaults* d = [[NSUserDefaults alloc] initWithSuiteName:suite];
  RegisterDefaults(d);
  EXPECT(Find(@"CrouchCameraTiming") != nullptr);
  EXPECT(Find(@"CrouchCameraTiming") && !Find(@"CrouchCameraTiming")->on && !Find(@"CrouchCameraTiming")->extra &&
         !Find(@"CrouchCameraTiming")->hidden);
  EXPECT(![d boolForKey:@"CrouchCameraTiming"]);
  ApplyOptions(d);
  EXPECT(std::getenv("GTAIV_CROUCH_CAMERA_TIMING") &&
         std::strcmp(std::getenv("GTAIV_CROUCH_CAMERA_TIMING"), "0") == 0);
  [d setBool:YES forKey:@"CrouchCameraTiming"];
  ApplyOptions(d);
  EXPECT(std::getenv("GTAIV_CROUCH_CAMERA_TIMING") &&
         std::strcmp(std::getenv("GTAIV_CROUCH_CAMERA_TIMING"), "1") == 0);
  [d removePersistentDomainForName:suite];
}

void TestFusionFixShadersOptions() {
  NSString* suite = @"launcher_options_test.ff_shaders";
  NSUserDefaults* d = [[NSUserDefaults alloc] initWithSuiteName:suite];
  [d removePersistentDomainForName:suite];
  RegisterDefaults(d);

  const Fix* master = Find(@"FusionFixShaders");
  EXPECT(master && !master->on && !master->extra && !master->hidden && AdvancedFixShown(*master));
  EXPECT(!FixRequiresFusionFixShaders(*master));

  const Fix* tree = Find(@"TreeShadows");
  const Fix* tone = Find(@"FFToneMapping");
  const Fix* veh = Find(@"VehicleNightShadows");
  EXPECT(tree && !tree->hidden && AdvancedFixShown(*tree) && FixRequiresFusionFixShaders(*tree));
  EXPECT(tone && !tone->hidden && AdvancedFixShown(*tone) && FixRequiresFusionFixShaders(*tone));
  EXPECT(veh && !veh->hidden && AdvancedFixShown(*veh) && FixRequiresFusionFixShaders(*veh));

  ApplyOptions(d);
  EXPECT(std::getenv("GTAIV_FF_SHADERS") && std::strcmp(std::getenv("GTAIV_FF_SHADERS"), "0") == 0);
  EXPECT(std::getenv("GTAIV_EXTRA_DYNAMIC_SHADOWS") &&
         std::strcmp(std::getenv("GTAIV_EXTRA_DYNAMIC_SHADOWS"), "2") == 0);

  [d setBool:YES forKey:@"FusionFixShaders"];
  [d setInteger:3 forKey:@"FFExtraDynamicShadows"];
  [d setInteger:2 forKey:@"FFShadowFilter"];
  ApplyOptions(d);
  EXPECT(std::getenv("GTAIV_FF_SHADERS") && std::strcmp(std::getenv("GTAIV_FF_SHADERS"), "1") == 0);
  EXPECT(std::getenv("GTAIV_EXTRA_DYNAMIC_SHADOWS") &&
         std::strcmp(std::getenv("GTAIV_EXTRA_DYNAMIC_SHADOWS"), "3") == 0);
  EXPECT(std::getenv("GTAIV_FF_SHADOW_FILTER") &&
         std::strcmp(std::getenv("GTAIV_FF_SHADOW_FILTER"), "2") == 0);
  [d removePersistentDomainForName:suite];
}

}  // namespace

int main() {
  @autoreleasepool {
    NSUserDefaults* hud = [[NSUserDefaults alloc] initWithSuiteName:@"launcher_options_test.hud"];
    [hud setVolatileDomain:@{kHudKey:@NO} forName:NSArgumentDomain];
    setenv("MTL_HUD_ENABLED", "1", 1);
    ApplyLauncherHud(hud);
    EXPECT(std::getenv("MTL_HUD_ENABLED") == nullptr);
    [hud setVolatileDomain:@{kHudKey:@YES} forName:NSArgumentDomain];
    ApplyLauncherHud(hud);
    EXPECT(std::getenv("MTL_HUD_ENABLED") && std::string(std::getenv("MTL_HUD_ENABLED")) == "1");
    [hud removeVolatileDomainForName:NSArgumentDomain];
    TestExtras();
    TestListsApart();
    TestDefaults();
    TestClearedOnce();
    TestSharpening();
    TestConsoleGamma();
    TestBloomOwnership();
    TestCameraSensitivityOptions();
    TestColourFilter();
    TestScreenFilterOwnership();
    TestInstantStopTaxiOwnership();
    TestWardrobeTransitionOwnership();
    TestFrameLimitOwnership();
    TestCenteredCameraOwnership();
    TestAlwaysRunOwnership();
    TestAutoClimbLaddersOwnership();
    TestSniperOwnership();
    TestTurnIndicatorsOwnership();
    TestBulletTracersOwnership();
    TestSkipIntroOwnership();
    TestSkipMenuOwnership();
    TestFocusPauseOwnership();
    TestLetterboxOwnership();
    TestPillarboxOwnership();
    TestTransparentMapOwnership();
    TestFpsCounterOwnership();
    TestWindowModeOwnership();
    TestBorderlessOwnership();
    TestSeasonalEventsOwnership();
    TestAlternativeDialoguesOwnership();
    TestCutsceneAudioSyncOwnership();
    TestExtraNightShadowOwnership();
    TestCameraShakeOwnership();
    TestActionCameraOwnership();
    TestStuntJumpCameraOwnership();
    TestFovOwnership();
    TestEpisodesNote();
    TestTvDefaults();
    TestLauncherLanguage();
    TestRayTracing();
    TestRadarZoomDelay();
    TestPadIconsStyle();
    TestRawInputOption();
    TestCrouchCameraTimingOption();
    TestFusionFixShadersOptions();
  }
  if (g_failures) return 1;
  std::puts("launcher_options_test: ok");
  return 0;
}
