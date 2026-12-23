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
    @"NowPlaying", @"PadFeedback", @"PhoneCheats", @"PlayerFullDamage", @"Achievements"
  ];
  const Fix* spatial = Find(@"SpatialAudio");
  EXPECT(spatial && spatial->extra && spatial->on && !spatial->hidden);
  EXPECT(spatial && !IpadExtraShown(*spatial));
  // The trainer patches the game's code at run time: the Mac's only, off.
  const Fix* trainer = Find(@"Trainer");
  EXPECT(trainer && trainer->extra && !trainer->on && !trainer->hidden);
  EXPECT(trainer && !IpadExtraShown(*trainer) && !IpadFixShown(*trainer));
  // The higher TLAD bike camera changes the stock camera: off.
  const Fix* bike = Find(@"TladBikeCamera");
  EXPECT(bike && !bike->extra && !bike->on && !bike->hidden);
  // The Steam sync needs the Mac's Steam client: off until turned on.
  const Fix* steam = Find(@"SteamAchievements");
  EXPECT(steam && steam->extra && !steam->on && !IpadExtraShown(*steam));
  const Fix* notify = Find(@"SteamNotify");
  EXPECT(notify && notify->extra && !notify->on && !IpadExtraShown(*notify));
  EXPECT(ExtraCount() == NSInteger(want.count));
  for (NSInteger i = 0; i < ExtraCount() && i < NSInteger(want.count); i++) {
    const Fix& f = ExtraAt(i);
    EXPECT([f.key isEqualToString:want[i]]);
    EXPECT(f.on == [f.key isEqualToString:@"EpisodeRadioOwn"]);
    EXPECT(!f.hidden);
  }
}

// Extras are on neither the Advanced tab nor the iPad's Fixes list.
void TestListsApart() {
  NSInteger advanced = 0, ipad = 0;
  for (const Fix& f : kFixes) {
    if (f.extra) {
      EXPECT(!AdvancedFixShown(f));
      EXPECT(!IpadFixShown(f));
    }
    advanced += AdvancedFixShown(f);
    ipad += IpadFixShown(f);
  }
  EXPECT(ShownFixCount() == ipad);
  EXPECT(ipad == advanced - 2);  // the Mac's RunInBackground and BundledFusionFix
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
  EXPECT([defaults[@"PlayerFullDamage"] isEqual:@NO]);
  EXPECT([defaults[@"EpisodeRadioOwn"] isEqual:@YES]);
  EXPECT([defaults[@"HighDetailReflections"] isEqual:@NO]);
  EXPECT([defaults[@"ShadowReuse"] isEqual:@NO]);
  EXPECT([defaults[@"ReflectionCulling"] isEqual:@NO]);
  [d setVolatileDomain:@{@"HighDetailReflections":@YES} forName:NSArgumentDomain];
  ApplyOptions(d);
  EXPECT(std::string(std::getenv("GTAIV_HIGH_DETAIL_REFLECTIONS") ?: "") == "1");
  EXPECT(std::string(std::getenv("GTAIV_REFLECTION_CULLING") ?: "") == "0");
  EXPECT(std::string(std::getenv("GTAIV_SHADOW_REUSE") ?: "") == "0");
  [d setVolatileDomain:@{@"ReflectionCulling":@YES, @"ShadowReuse":@YES}
               forName:NSArgumentDomain];
  ApplyOptions(d);
  EXPECT(std::string(std::getenv("GTAIV_REFLECTION_CULLING") ?: "") == "1");
  EXPECT(std::string(std::getenv("GTAIV_SHADOW_REUSE") ?: "") == "1");
  [d removeVolatileDomainForName:NSArgumentDomain];
  EXPECT([defaults[kModsKey] isEqual:@YES]);
  EXPECT([defaults[kSystemLanguageKey] isEqual:@YES]);  // the game in the system's language
  for (NSString* k in DefaultsTurnedOff()) {
    EXPECT(Find(k) != nullptr);
    EXPECT(Find(k) && !Find(k)->on);
  }
}

void TestFrameLimit() {
  NSUserDefaults* d = [[NSUserDefaults alloc] initWithSuiteName:@"launcher_options_test.frame_limit"];
  [d removePersistentDomainForName:@"launcher_options_test.frame_limit"];
  RegisterDefaults(d);
  EXPECT([d integerForKey:kFrameLimitKey] == 0);
  const int want[] = {0, 30, 40, 45, 50, 60, 72, 90, 120, 144, 240};
  EXPECT(sizeof(kMacFrameLimits) / sizeof(kMacFrameLimits[0]) == sizeof(want) / sizeof(want[0]));
  EXPECT(kMacCustomLimitIndex == 11);
  for (NSInteger i = 0; i < 11; ++i) {
    EXPECT(kMacFrameLimits[i] == want[i]);
    EXPECT(MacFrameLimitForMenuIndex(i) == want[i]);
    [d setInteger:want[i] forKey:kFrameLimitKey];
    unsetenv("GTAIV_FPS_LIMIT");
    ApplyOptions(d);
    const char* got = std::getenv("GTAIV_FPS_LIMIT");
    EXPECT(want[i] ? got && std::string(got) == std::to_string(want[i]) : got == nullptr);
    EXPECT(MacFrameLimitIndex(want[i]) == i);
  }
  // The old menu indexes keep their meanings after the list grew.
  // Unknown values keep the old clamping behavior as well.
  const struct {
    NSInteger stored;
    int limit;
    NSInteger index;
  } cases[] = {{0, 0, 0}, {1, 30, 1}, {2, 60, 5}, {3, 120, 8},
               {-1, 0, 0}, {7, 120, 8}, {9, 120, 8}, {1000, 120, 8},
               // This branch's earlier menu: 144, 240 and Custom (100 here).
               {4, 144, 9}, {5, 240, 10}, {6, 100, 11},
               // Custom's numbers, stored as they were typed.
               {10, 10, 11}, {59, 59, 11}, {100, 100, 11}, {999, 999, 11}};
  [d setInteger:100 forKey:kCustomFpsKey];
  for (const auto& c : cases) {
    [d setInteger:c.stored forKey:kFrameLimitKey];
    unsetenv("GTAIV_FPS_LIMIT");
    ApplyOptions(d);
    const char* got = std::getenv("GTAIV_FPS_LIMIT");
    EXPECT(c.limit ? got && std::string(got) == std::to_string(c.limit) : got == nullptr);
    EXPECT(MacFrameLimit(d) == c.limit);
    EXPECT(MacFrameLimitIndex(MacFrameLimit(d)) == c.index);
    NSString* line = [NSString stringWithFormat:@"FrameLimit = %d fps", c.limit];
    EXPECT([ModifiedOptionSummaries(d) containsObject:line] == (c.limit != 0));
  }
  // Custom's last number, where there is none it takes: 60.
  for (NSNumber* fps in @[ @0, @9, @1000 ]) {
    [d setObject:fps forKey:kCustomFpsKey];
    EXPECT(CustomFps(d) == 60);
  }
  // Every number Custom takes is stored, read back and used unchanged.
  for (int fps = kCustomLimitMin; fps <= kCustomLimitMax; ++fps) {
    EXPECT(MacFrameLimitForMenuIndex(kMacCustomLimitIndex, @(fps).stringValue) == fps);
    EXPECT(MacFrameLimitValue(fps) == fps);
  }
  // No other text is taken; the menu's own entries don't look at it.
  for (NSString* text in @[ @"", @"0", @"9", @"1000", @"-60", @"+60", @"60.5", @"60 ", @"60fps", @"4294967356", @"\u0666\u0660" ]) {
    EXPECT(MacFrameLimitForMenuIndex(kMacCustomLimitIndex, text) == 0);
    EXPECT(MacFrameLimitForMenuIndex(5, text) == 60);
  }
  EXPECT(MacFrameLimitForMenuIndex(kMacCustomLimitIndex) == 0);
  [d removePersistentDomainForName:@"launcher_options_test.frame_limit"];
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

void TestHdr() {
  NSUserDefaults* d = [[NSUserDefaults alloc] initWithSuiteName:@"launcher_options_test.hdr"];
  [d removePersistentDomainForName:@"launcher_options_test.hdr"];
  RegisterDefaults(d);
  EXPECT([kHdrKey isEqualToString:@"AutoHdr"]);
  EXPECT([d integerForKey:kHdrKey] == 0);
  setenv("RECOMP_HDR", "1", 1);
  ApplyOptions(d);
  EXPECT(std::getenv("RECOMP_HDR") == nullptr);
  const char* peaks[] = {nullptr, "2.5", "4", "6"};
  for (NSInteger mode = 1; mode < 4; mode++) {
    [d setInteger:mode forKey:kHdrKey];
    ApplyOptions(d);
    EXPECT(std::getenv("RECOMP_HDR") && std::strcmp(std::getenv("RECOMP_HDR"), "1") == 0);
    EXPECT(std::getenv("RECOMP_HDR_PEAK") && std::strcmp(std::getenv("RECOMP_HDR_PEAK"), peaks[mode]) == 0);
    EXPECT(std::getenv("RECOMP_HDR_KNEE") && std::getenv("RECOMP_HDR_SATURATION"));
  }
  [d setInteger:9 forKey:kHdrKey];
  ApplyOptions(d);
  EXPECT(std::getenv("RECOMP_HDR_PEAK") && std::strcmp(std::getenv("RECOMP_HDR_PEAK"), "6") == 0);
  [d setInteger:0 forKey:kHdrKey];
  ApplyOptions(d);
  EXPECT(std::getenv("RECOMP_HDR") == nullptr);
  EXPECT(std::getenv("RECOMP_HDR_PEAK") == nullptr);  // the preset before Off leaves nothing
  EXPECT(std::getenv("RECOMP_HDR_KNEE") == nullptr);
  EXPECT(std::getenv("RECOMP_HDR_SATURATION") == nullptr);
  [d removePersistentDomainForName:@"launcher_options_test.hdr"];
}

// LAN multiplayer: off by default, and then no network setting reaches
// the game, not even one inherited from the launcher's environment; on,
// the name and hosts trimmed, and gone again when emptied.
void TestNetwork() {
  NSUserDefaults* d = [[NSUserDefaults alloc] initWithSuiteName:@"launcher_options_test.net"];
  [d removePersistentDomainForName:@"launcher_options_test.net"];
  RegisterDefaults(d);
  auto env = [](const char* n) { return std::string(std::getenv(n) ?: "(unset)"); };
  EXPECT(![d boolForKey:kNetLanKey]);
  setenv("GTAIV_NET_NAME", "inherited", 1);
  setenv("GTAIV_NET_HOSTS", "10.0.0.9", 1);
  [d setObject:@"  Niko " forKey:kNetNameKey];
  [d setObject:@"100.101.102.103, host.example" forKey:kNetHostsKey];
  ApplyOptions(d);
  EXPECT(env("GTAIV_NET_LAN") == "0");
  EXPECT(env("GTAIV_NET_NAME") == "(unset)" && env("GTAIV_NET_HOSTS") == "(unset)");
  [d setBool:YES forKey:kNetLanKey];
  ApplyOptions(d);
  EXPECT(env("GTAIV_NET_LAN") == "1");
  EXPECT(env("GTAIV_NET_NAME") == "Niko");
  EXPECT(env("GTAIV_NET_HOSTS") == "100.101.102.103, host.example");
  [d setObject:@"   " forKey:kNetNameKey];
  [d removeObjectForKey:kNetHostsKey];
  ApplyOptions(d);
  EXPECT(env("GTAIV_NET_LAN") == "1");
  EXPECT(env("GTAIV_NET_NAME") == "(unset)" && env("GTAIV_NET_HOSTS") == "(unset)");
  [d removePersistentDomainForName:@"launcher_options_test.net"];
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
  [d setVolatileDomain:@{} forName:NSArgumentDomain];
  [d removeVolatileDomainForName:NSArgumentDomain];
}

void TestSearchResetAndModifiedSummaries() {
  const Fix* bike = Find(@"TladBikeCamera");
  EXPECT(bike != nullptr);
  if (bike) {
    EXPECT(FixMatchesSearch(*bike, @""));
    EXPECT(FixMatchesSearch(*bike, @"   "));
    EXPECT(FixMatchesSearch(*bike, @"bike"));
    EXPECT(FixMatchesSearch(*bike, @"TLADBIKECAMERA"));
    EXPECT(FixMatchesSearch(*bike, @"gtaiv_tlad_bike_camera"));
    EXPECT(!FixMatchesSearch(*bike, @"nonexistent_term_xyz"));
  }

  NSString* suite = [@"launcher_options_test.reset." stringByAppendingString:NSUUID.UUID.UUIDString];
  NSUserDefaults* d = [[NSUserDefaults alloc] initWithSuiteName:suite];
  RegisterDefaults(d);
  EXPECT(ModifiedOptionSummaries(d).count == 0);

  // Set a mix of General, Extras, and Advanced options.
  [d setObject:@"/tmp/fake-gtaiv" forKey:kFolderKey];
  [d setBool:YES forKey:kWindowKey];
  [d setBool:YES forKey:@"Episodes"];
  [d setInteger:1 forKey:kShadowsKey];
  [d setInteger:3 forKey:kFovKey];
  [d setBool:NO forKey:kFastLoadingKey];
  [d setBool:YES forKey:@"TladBikeCamera"];
  [d setBool:YES forKey:kBloomInGameKey];

  NSArray<NSString*>* modsBefore = ModifiedOptionSummaries(d);
  EXPECT(modsBefore.count == 7);
  EXPECT([modsBefore containsObject:@"Windowed = 1"]);
  EXPECT([modsBefore containsObject:@"Episodes = 1"]);
  EXPECT([modsBefore containsObject:@"ShadowResolution = 1"]);
  EXPECT([modsBefore containsObject:@"TladBikeCamera = 1"]);
  EXPECT(![modsBefore containsObject:@"GameFolder = /tmp/fake-gtaiv"]);

  ResetAdvancedDefaults(d);
  // General, Extras and GameFolder preserved.
  EXPECT([[d stringForKey:kFolderKey] isEqualToString:@"/tmp/fake-gtaiv"]);
  EXPECT([d boolForKey:kWindowKey]);
  EXPECT([d boolForKey:@"Episodes"]);
  // Advanced options and non-extra fixes reverted to defaults.
  EXPECT([d integerForKey:kShadowsKey] == 0);
  EXPECT([d integerForKey:kFovKey] == 0);
  EXPECT([d boolForKey:kFastLoadingKey]);
  EXPECT(![d boolForKey:@"TladBikeCamera"]);
  EXPECT(![d boolForKey:kBloomInGameKey]);
  EXPECT(BloomSelection(d) == 1);

  EXPECT(ModifiedOptionSummaries(d).count == 2);
  [d removePersistentDomainForName:suite];
}

void TestLowLatencyAndRtQuality() {
  NSString* suite = @"launcher_options_test.perf_rt";
  NSUserDefaults* d = [[NSUserDefaults alloc] initWithSuiteName:suite];
  [d removePersistentDomainForName:suite];
  RegisterDefaults(d);

  // Defaults: low latency ON, RT quality Balanced (1), RT denoiser OFF.
  EXPECT([d boolForKey:kLowLatencyKey]);
  EXPECT([d integerForKey:kRtQualityKey] == 1);
  EXPECT(![d boolForKey:kRtDenoiseKey]);

  ApplyOptions(d);
  EXPECT(std::string(std::getenv("RECOMP_LOW_LATENCY") ?: "") == "1");
  EXPECT(std::string(std::getenv("GTAIV_LOW_LATENCY") ?: "") == "1");
  EXPECT(std::string(std::getenv("GTAIV_RT_BOUNCE") ?: "") == "1");
  EXPECT(std::string(std::getenv("GTAIV_RT_OCCLUSION") ?: "") == "0");
  EXPECT(std::string(std::getenv("GTAIV_RT_FORWARD_LIGHTS_HALF") ?: "") == "0");
  EXPECT(std::getenv("RECOMP_FOG") == nullptr);
  EXPECT(std::string(std::getenv("GTAIV_RT_DENOISE") ?: "") == "0");

  // Low latency OFF + RT Performance (0) + Denoiser ON.
  [d setBool:NO forKey:kLowLatencyKey];
  [d setInteger:0 forKey:kRtQualityKey];
  [d setBool:YES forKey:kRtDenoiseKey];
  ApplyOptions(d);
  EXPECT(std::string(std::getenv("RECOMP_LOW_LATENCY") ?: "") == "0");
  EXPECT(std::string(std::getenv("GTAIV_LOW_LATENCY") ?: "") == "0");
  EXPECT(std::string(std::getenv("GTAIV_RT_BOUNCE") ?: "") == "0");
  EXPECT(std::string(std::getenv("GTAIV_RT_OCCLUSION") ?: "") == "0");
  EXPECT(std::string(std::getenv("GTAIV_RT_FORWARD_LIGHTS_HALF") ?: "") == "1");
  EXPECT(std::getenv("RECOMP_FOG") && std::string(std::getenv("RECOMP_FOG")).empty());
  EXPECT(std::string(std::getenv("GTAIV_RT_DENOISE") ?: "") == "1");

  // RT Quality (2) enables RT occlusion and unsets RECOMP_FOG override.
  [d setInteger:2 forKey:kRtQualityKey];
  ApplyOptions(d);
  EXPECT(std::string(std::getenv("GTAIV_RT_BOUNCE") ?: "") == "1");
  EXPECT(std::string(std::getenv("GTAIV_RT_OCCLUSION") ?: "") == "1");
  EXPECT(std::string(std::getenv("GTAIV_RT_FORWARD_LIGHTS_HALF") ?: "") == "0");
  EXPECT(std::getenv("RECOMP_FOG") == nullptr);

  // MetalFX DRS + Frame Gen + Denoiser Upscaling render scale.
  EXPECT([d integerForKey:kDrsTargetKey] == 0);
  EXPECT(![d boolForKey:kFrameGenKey]);
  EXPECT(std::getenv("RECOMP_DRS_TARGET_FPS") == nullptr);
  EXPECT(std::string(std::getenv("RECOMP_FRAME_GEN") ?: "") == "0");

  [d setInteger:1 forKey:kDrsTargetKey];
  [d setBool:YES forKey:kFrameGenKey];
  [d setInteger:3 forKey:kAntiAliasingKey];  // TAA selected, but RT + denoiser active -> render scale still applies
  [d setInteger:2 forKey:kRayTracingKey];
  [d setInteger:2 forKey:kMetalFXScaleKey];  // Balanced (0.58)
  unsetenv("RECOMP_RENDER_SCALE");
  ApplyOptions(d);
  EXPECT(std::string(std::getenv("RECOMP_DRS_TARGET_FPS") ?: "") == "60");
  EXPECT(std::string(std::getenv("RECOMP_FRAME_GEN") ?: "") == "1");
  EXPECT(std::string(std::getenv("RECOMP_RENDER_SCALE") ?: "") == "0.58");

  [d setInteger:2 forKey:kDrsTargetKey];
  ApplyOptions(d);
  EXPECT(std::string(std::getenv("RECOMP_DRS_TARGET_FPS") ?: "") == "120");

  // Modified summaries + ResetAdvancedDefaults restores RT keys while keeping General keys.
  NSArray<NSString*>* mods = ModifiedOptionSummaries(d);
  EXPECT([mods containsObject:@"LowLatency = 0"]);
  EXPECT([mods containsObject:@"MetalFXDynamicRes = 2"]);
  EXPECT([mods containsObject:@"MetalFXFrameGen = 1"]);
  EXPECT([mods containsObject:@"RayTracingQuality = 2"]);
  EXPECT([mods containsObject:@"RayTracingDenoiser = 1"]);
  ResetAdvancedDefaults(d);
  EXPECT(![d boolForKey:kLowLatencyKey]);
  EXPECT([d integerForKey:kDrsTargetKey] == 2);
  EXPECT([d boolForKey:kFrameGenKey]);
  EXPECT([d integerForKey:kRtQualityKey] == 1);
  EXPECT(![d boolForKey:kRtDenoiseKey]);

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
    TestFrameLimit();
    TestClearedOnce();
    TestSharpening();
    TestConsoleGamma();
    TestBloomOwnership();
    TestColourFilter();
    TestHdr();
    TestNetwork();
    TestEpisodesNote();
    TestTvDefaults();
    TestLauncherLanguage();
    TestRayTracing();
    TestSearchResetAndModifiedSummaries();
    TestLowLatencyAndRtQuality();
  }
  if (g_failures) return 1;
  std::puts("launcher_options_test: ok");
  return 0;
}
