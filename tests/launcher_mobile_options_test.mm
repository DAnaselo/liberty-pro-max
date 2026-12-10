#include "launcher_mobile_options.h"
#include <cstdio>
#include <cstring>

int main() {
  @autoreleasepool {
    int failures = 0;
    auto check = [&](bool ok, const char* what) { if (!ok) { std::fprintf(stderr,"FAIL: %s\n",what); failures++; } };
    NSString* suite = [@"launcher-mobile-test-" stringByAppendingString:NSUUID.UUID.UUIDString];
    NSUserDefaults* d = [[NSUserDefaults alloc] initWithSuiteName:suite];
    RegisterMobileDefaults(d, true);
    check([d integerForKey:kTvResolutionKey] == 2,"TV keeps 1080p default");
    check([d integerForKey:kTvFrameLimitKey] == 3,"TV keeps uncapped default");
    check([d integerForKey:kAntiAliasingKey] == 1,"TV keeps SMAA");
    check(![d boolForKey:kHudKey],"HUD follows its setting, not forced");
    check(MobileGameRows(false).count == MobileGameRows(true).count + 1,"TV omits touch controls only");
    bool language = false;
    for (NSArray* row in MobileGameRows(true)) {
      check(![row[1] isEqual:kTouchKey],"no touch option on TV");
      language |= [row[1] isEqual:kSystemLanguageKey];
    }
    check(language,"TV shares language selector");
    check(kTvResolutions[2].w == 1920 && kTvResolutions[2].h == 1080,"TV index maps to 1080p");
    for (const auto& r : kTvResolutions) check(r.w * 9 == r.h * 16,"TV modes are 16:9");
    check(kTvResolutions.size() == 3,"TV offers only the three supported modes");
    for (const auto& r : kTvResolutions) check(r.w <= 1920 && r.h <= 1080,"untested 4K mode is not offered");
    for (NSInteger i = 0; i < MobileFixCount(true); i++)
      check(![MobileFix(i,true).key isEqual:@"SaveSync"],"no unsupported iCloud save sync on TV");
    for (bool tv : {false, true}) {
      RegisterMobileDefaults(d, tv);
      check(MobileFixRowCount(tv) == MobileFixCount(tv) + std::size(CameraChoices()), "all camera choices are present");
      NSInteger fixes = 0, choices = 0;
      NSString* parent = nil;
      for (NSInteger i = 0; i < MobileFixRowCount(tv); ++i) {
        const MobileFixRow row = MobileFixAtRow(i, tv);
        check((row.fix != nullptr) != (row.choice != nullptr), "row contains exactly one setting");
        if (row.fix) {
          check(row.fix == &MobileFix(fixes++, tv), "existing fix order is preserved");
          parent = row.fix->key;
        } else if (row.choice) {
          const CameraChoice& choice = *row.choice;
          ++choices;
          check([choice.owner isEqual:parent], "camera choices follow their own switch");
          check(![d boolForKey:parent], "custom camera switches default Off");
          check(CameraChoiceIndex(d, choice) == choice.initial, "camera choice keeps its feature default");
          [d setInteger:NSInteger(choice.items.count) + 1 forKey:choice.key];
        }
      }
      check(choices == std::size(CameraChoices()), "all camera choices are reachable");
      ApplyMobileOptions(d, tv, 60);
      for (const CameraChoice& choice : CameraChoices()) {
        const auto expected = std::to_string(choice.items.count - 1);
        check(getenv(choice.env) && expected == getenv(choice.env), "camera choice clamps at its own maximum");
        [d removeObjectForKey:choice.key];
      }
    }
    [d setInteger:1 forKey:kTvResolutionKey];
    [d setInteger:1 forKey:kTvFrameLimitKey];
    [d setBool:YES forKey:kHudKey];
    [d setBool:YES forKey:kSystemLanguageKey];
    RegisterMobileDefaults(d,true);
    check([d integerForKey:kTvResolutionKey] == 1,"saved choices survive defaults");
    ApplyMobileOptions(d,true,60);
    check(std::strcmp(getenv("GTAIV_FPS_LIMIT"),"40") == 0,"40 FPS reaches runtime");
    check(std::strcmp(getenv("MTL_HUD_ENABLED"),"1") == 0,"HUD reaches runtime");
    check(getenv("RECOMP_METAL_HUD") && std::strcmp(getenv("RECOMP_METAL_HUD"),"1") == 0,
          "TV HUD selection reaches the layer even after Metal initialized in the launcher");
    [d setBool:NO forKey:kHudKey];
    ApplyMobileOptions(d,true,60);
    check(getenv("MTL_HUD_ENABLED") == nullptr,"HUD Off leaves Metal opt-in unset");
    check(getenv("RECOMP_METAL_HUD") && std::strcmp(getenv("RECOMP_METAL_HUD"),"0") == 0,
          "TV HUD Off explicitly disables the layer overlay");
    check(std::strcmp(getenv("GTAIV_SYSTEM_LANGUAGE"),"1") == 0,"system language setting reaches runtime");
    check(std::strcmp(getenv("GTAIV_TOUCH"),"0") == 0,"touch remains off on TV");
    [d setInteger:3 forKey:kTvFrameLimitKey];
    ApplyMobileOptions(d,true,60);
    check(getenv("GTAIV_FPS_LIMIT") == nullptr,"Off clears an earlier cap");
    check(MobileFrameLimit(0,120) == 60 && MobileFrameLimit(0,60) == 0,"60 follows refresh behavior");
    check(MobileFrameLimit(2,60) == 30 && MobileFrameLimit(3,120) == 0,"30 and Off map correctly");
    // Every visible boolean reaches the runtime in both directions. This
    // also checks separate tab controllers sharing the same defaults.
    for (NSArray* row in MobileGameRows(true)) {
      NSString* key = row[1];
      if ([key isEqual:kSystemLanguageKey]) continue;
      const char* env = [key isEqual:kContinueKey] ? "GTAIV_CONTINUE"
          : [key isEqual:kSkipIntroKey] ? "GTAIV_SKIP_INTRO"
          : [key isEqual:kModsKey] ? "GTAIV_MODS"
          : [key isEqual:kFastLoadingKey] ? "GTAIV_FAST_LOADING"
          : [key isEqual:kStunPunchKey] ? "GTAIV_STUN_PUNCH" : "GTAIV_EXECUTIONS";
      for (bool on : {false,true}) {
        [d setBool:on forKey:key];
        ApplyMobileOptions(d,true,60);
        check(getenv(env) && std::strcmp(getenv(env),on ? "1" : "0") == 0,env);
      }
    }
    for (const Fix& f : kFixes) {
      if (!f.extra && !MobileFixShown(f,true)) continue;
      for (bool on : {false,true}) {
        [d setBool:on forKey:f.key];
        ApplyMobileOptions(d,true,60);
        check(getenv(f.env) && std::strcmp(getenv(f.env),on ? "1" : "0") == 0,f.env);
      }
    }
    [d removeObjectForKey:kCenteredCarCamera.key];
    [d removeObjectForKey:kCenteredFootCamera.key];
    for (bool tv : {false,true}) {
      check(kCenteredCarCamera.Selection(d) == 0 && kCenteredFootCamera.Selection(d) == 0,
            "both centred camera settings default Off");
      kCenteredCarCamera.StoreSelection(d, 1);
      kCenteredFootCamera.StoreSelection(d, 1);
      kCenteredFootCamera.StoreSelection(d, 2);
      ApplyMobileOptions(d,tv,60);
      check(kCenteredFootCamera.Selection(d) == 2,"launcher remembers on-foot Controls ownership");
      check([d boolForKey:kCenteredFootCamera.key],"Controls preserves the earlier on-foot On choice");
      check(getenv(kCenteredFootCamera.ownerEnv) &&
            std::strcmp(getenv(kCenteredFootCamera.ownerEnv),"menu") == 0,
            "on-foot Controls ownership reaches the game");
      check(kCenteredCarCamera.Selection(d) == 1 && !getenv(kCenteredCarCamera.ownerEnv),
            "delegating on-foot centring leaves car centring with the launcher");
      kCenteredCarCamera.StoreSelection(d, 2);
      kCenteredFootCamera.StoreSelection(d, 0);
      ApplyMobileOptions(d,tv,60);
      check(!getenv(kCenteredFootCamera.ownerEnv),"Off clears on-foot Controls ownership");
      check(std::strcmp(getenv("GTAIV_CENTERED_FOOT_CAMERA"),"0") == 0,"on-foot Off reaches the game");
      check(getenv(kCenteredCarCamera.ownerEnv) &&
            std::strcmp(getenv(kCenteredCarCamera.ownerEnv),"menu") == 0,
            "clearing on-foot ownership preserves car Controls ownership");
      kCenteredCarCamera.StoreSelection(d, 0);
      ApplyMobileOptions(d,tv,60);
      check(!getenv(kCenteredCarCamera.ownerEnv),"Off clears car Controls ownership");
      check(std::strcmp(getenv("GTAIV_CENTERED_CAR_CAMERA"),"0") == 0,"car Off reaches the game");
    }
    [d removeObjectForKey:kScopedMovement.key];
    kExtendedScope.StoreSelection(d,2);
    for (bool tv : {false,true}) {
      check(kScopedMovement.Selection(d) == 1,"scoped movement defaults On in the launcher");
      kScopedMovement.StoreSelection(d, 0);
      kScopedMovement.StoreSelection(d, 2);
      ApplyMobileOptions(d,tv,60);
      check(kScopedMovement.Selection(d) == 2,"launcher remembers Scoped Movement ownership");
      check(getenv("GTAIV_SNIPER_MOVEMENT_OWNER") &&
            std::strcmp(getenv("GTAIV_SNIPER_MOVEMENT_OWNER"),"menu") == 0,
            "Scoped Movement ownership reaches the game");
      check(std::strcmp(getenv("GTAIV_SNIPER_MOVEMENT"),"0") == 0,
            "delegating Scoped Movement preserves the earlier Off value");
      const char* scopeOwner = getenv("GTAIV_EXTENDED_SNIPER_OWNER");
      check(scopeOwner && std::strcmp(scopeOwner,"menu") == 0,
            "Scoped Movement does not set the Extended Scope owner");
      kScopedMovement.StoreSelection(d, 1);
      ApplyMobileOptions(d,tv,60);
      check(getenv("GTAIV_SNIPER_MOVEMENT_OWNER") == nullptr,"On clears Scoped Movement ownership");
      check(std::strcmp(getenv("GTAIV_SNIPER_MOVEMENT"),"1") == 0,"Scoped Movement On reaches the game");
    }
    kExtendedScope.StoreSelection(d,0);
    [d removeObjectForKey:kExtendedScope.key];
    kScopedMovement.StoreSelection(d,2);
    for (bool tv : {false,true}) {
      check(kExtendedScope.Selection(d) == 0,"extended scope defaults Off in the launcher");
      kExtendedScope.StoreSelection(d, 1);
      kExtendedScope.StoreSelection(d, 2);
      ApplyMobileOptions(d,tv,60);
      check(kExtendedScope.Selection(d) == 2,"launcher remembers Extended Scope ownership");
      check(getenv("GTAIV_EXTENDED_SNIPER_OWNER") &&
            std::strcmp(getenv("GTAIV_EXTENDED_SNIPER_OWNER"),"menu") == 0,
            "Extended Scope ownership reaches the game");
      check(std::strcmp(getenv("GTAIV_EXTENDED_SNIPER"),"1") == 0,
            "delegating Extended Scope preserves the earlier On value");
      const char* movementOwner = getenv("GTAIV_SNIPER_MOVEMENT_OWNER");
      check(movementOwner && std::strcmp(movementOwner,"menu") == 0,
            "Extended Scope does not set the Scoped Movement owner");
      kExtendedScope.StoreSelection(d, 0);
      ApplyMobileOptions(d,tv,60);
      check(getenv("GTAIV_EXTENDED_SNIPER_OWNER") == nullptr,"Off clears Extended Scope ownership");
      check(std::strcmp(getenv("GTAIV_EXTENDED_SNIPER"),"0") == 0,"Extended Scope Off reaches the game");
    }
    kScopedMovement.StoreSelection(d,1);
    ApplyMobileOptions(d,true,60);
    [d removePersistentDomainForName:suite];
    NSString* install = [NSTemporaryDirectory() stringByAppendingPathComponent:NSUUID.UUID.UUIDString];
    [NSFileManager.defaultManager createDirectoryAtPath:install withIntermediateDirectories:YES attributes:nil error:nil];
    NSString* status = [install stringByAppendingPathComponent:@".gtaiv-transfer-status"];
    check(!MobileTransferInProgress(install),"existing manual installs need no transfer marker");
    check(!MobileTransferRecoveryAvailable(install),"cannot recover without an executable");
    [@"copying\n" writeToFile:status atomically:YES encoding:NSUTF8StringEncoding error:nil];
    check(MobileTransferInProgress(install),"partial transfer blocks Play");
    NSString* exe = [install stringByAppendingPathComponent:@"GTAIV.exe"];
    [@"" writeToFile:exe atomically:YES encoding:NSUTF8StringEncoding error:nil];
    check(!MobileTransferRecoveryAvailable(install),"empty executable cannot be used for recovery");
    [@"existing game executable" writeToFile:exe atomically:YES encoding:NSUTF8StringEncoding error:nil];
    check(MobileTransferRecoveryAvailable(install),"interrupted transfer can explicitly try existing files");
    check(MobileTransferInProgress(install),"recovery inspection keeps the uploader marker for resuming");
    [@"" writeToFile:status atomically:YES encoding:NSUTF8StringEncoding error:nil];
    check(MobileTransferInProgress(install),"truncated marker blocks Play");
    [@"ready\n" writeToFile:status atomically:YES encoding:NSUTF8StringEncoding error:nil];
    check(!MobileTransferInProgress(install),"completed transfer allows Play");
    [NSFileManager.defaultManager removeItemAtPath:install error:nil];
    return failures ? 1 : 0;
  }
}
