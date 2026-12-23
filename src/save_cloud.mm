// Saves through iCloud Drive (GTAIV_SAVE_SYNC, on): the iPad app's
// iCloud container (shown in iCloud Drive as "Liberty Pro Max") holds a
// copy of every save, and each device, Mac and iPad, keeps its own saves
// and that copy in step:
//   - at start, before the game reads its saves: newer copies come down;
//   - while it runs, every 20 s, and when it quits: newer saves go up.
// Per file (savegames/user_*/SGTA4nn and ControlMap.dat) the newer one wins
// by the time it was written on the device that wrote it, kept in a sidecar
// (<file>.json: time, SHA-256, device) because iCloud does not carry file
// times; a copy whose content does not match its sidecar yet (still on its
// way) is left for the next round. The loser of every replacement, on
// either side, goes to Backups/<time> <device>/ in the container first, so
// no save is lost to a clash. Nothing is ever deleted.
//
// The container: the iPad app's own (its entitlement); on the Mac, the
// folder iCloud Drive keeps for it under ~/Library/Mobile Documents
// (GTAIV_ICLOUD_CONTAINER: its name, e.g. iCloud~io~github~you~libertypromax;
// default: the one there with "libertypromax" in its name).

#import <CommonCrypto/CommonDigest.h>
#import <Foundation/Foundation.h>
#include <TargetConditionals.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <thread>

#include "save_file.h"
#include "save_cloud_util.h"
#include "save_paths.h"

namespace {

NSString* const kSavesRel = @(save_paths::kSavesRel);

void Say(NSString* s) { std::fprintf(stderr, "save cloud: %s\n", s.UTF8String); }

bool On() {
  const char* e = std::getenv("GTAIV_SAVE_SYNC");
  return !(e && *e == '0');
}

// The port's data folder: XDG_DATA_HOME/gtaiv (set on iOS by main.cpp), or
// the Mac's Application Support/gtaiv.
NSString* DataDir() {
  if (const char* x = std::getenv("XDG_DATA_HOME"); x && *x) return [@(x) stringByAppendingPathComponent:@"gtaiv"];
  return [NSHomeDirectory() stringByAppendingPathComponent:@"Library/Application Support/gtaiv"];
}

NSString* DeviceName() {
#if TARGET_OS_OSX
  return NSHost.currentHost.localizedName ?: @"Mac";
#else
  return NSProcessInfo.processInfo.hostName ?: @"iPad";
#endif
}

// The container's Documents folder, or nil (no iCloud, or not signed in).
NSString* CloudDir() {
  static NSString* dir = [] () -> NSString* {
    if (const char* t = std::getenv("GTAIV_ICLOUD_DIR"); t && *t) return @(t);  // tests: any folder
#if TARGET_OS_OSX
    NSString* mobile = [NSHomeDirectory() stringByAppendingPathComponent:@"Library/Mobile Documents"];
    const char* e = std::getenv("GTAIV_ICLOUD_CONTAINER");
    NSString* overrideName = (e && *e) ? @(e) : nil;
    return gtaiv::save_cloud::MacCloudDocumentsDir(nil, overrideName, mobile);
#else
    NSFileManager* fm = NSFileManager.defaultManager;
    NSURL* u = [fm URLForUbiquityContainerIdentifier:nil];  // slow the first time: not on the main thread
    return u ? [u.path stringByAppendingPathComponent:@"Documents"] : nil;
#endif
  }();
  return dir;
}

NSString* Sha256(NSString* path) {
  NSData* d = [NSData dataWithContentsOfFile:path options:NSDataReadingMappedIfSafe error:nil];
  if (!d) return nil;
  unsigned char h[CC_SHA256_DIGEST_LENGTH];
  CC_SHA256(d.bytes, CC_LONG(d.length), h);
  NSMutableString* s = [NSMutableString string];
  for (unsigned char c : h) [s appendFormat:@"%02x", c];
  return s;
}

bool IsSave(NSString* rel) {
  NSString* name = rel.lastPathComponent;
  return rel.pathComponents.count == 2 && save_paths::IsProfileFolder(rel.pathComponents[0].UTF8String) &&
         ([name hasPrefix:@"SGTA4"] || [name isEqualToString:@"ControlMap.dat"]) && ![name hasSuffix:@".json"] &&
         // Temporary files: Replace's, and save_sync_mac.mm's.
         ![name hasSuffix:@".part"] && ![name hasSuffix:@".sync"];
}

NSDate* MTime(NSString* path) {
  return [NSFileManager.defaultManager attributesOfItemAtPath:path error:nil].fileModificationDate;
}

// A save whose writing was cut short (save_file.h): never copied anywhere.
bool CutShort(NSString* path) {
  const int fd = open(path.fileSystemRepresentation, O_RDONLY);
  if (fd < 0) return false;
  uint8_t head[save_file::kHeaderSize] = {};
  struct stat st;
  const bool cut = fstat(fd, &st) == 0 && read(fd, head, sizeof head) >= 0 &&
                   save_file::IsCutShort(head, uint64_t(st.st_size));
  close(fd);
  return cut;
}

// A cloud copy's sidecar: its write time and hash, or nil when the copy
// and its sidecar do not match (yet), or the copy was cut short.
NSDictionary* CloudMeta(NSString* file) {
  NSData* d = [NSData dataWithContentsOfFile:[file stringByAppendingString:@".json"]];
  NSDictionary* m = d ? [NSJSONSerialization JSONObjectWithData:d options:0 error:nil] : nil;
  if (![m isKindOfClass:NSDictionary.class] || !m[@"time"] || !m[@"sha256"]) return nil;
  if (![Sha256(file) isEqualToString:m[@"sha256"]] || CutShort(file)) return nil;
  return m;
}

// The time a cloud copy's sidecar gives, whether or not the copy matches it
// yet (0: none).
double SidecarTime(NSString* file) {
  NSData* d = [NSData dataWithContentsOfFile:[file stringByAppendingString:@".json"]];
  NSDictionary* m = d ? [NSJSONSerialization JSONObjectWithData:d options:0 error:nil] : nil;
  id t = [m isKindOfClass:NSDictionary.class] ? m[@"time"] : nil;
  return [t isKindOfClass:NSNumber.class] ? [t doubleValue] : 0;
}

// A save the game is writing right now (CreateFile truncates it in place,
// then fills it): true once it has not changed for 2 s; waits at most 2 s.
bool Settled(NSString* path) {
  for (int i = 0;; ++i) {
    NSDate* t = MTime(path);
    if (!t || -t.timeIntervalSinceNow >= 2) return true;
    if (i == 20) return false;
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
  }
}

// Not yet on this device: iCloud keeps a placeholder; ask for the file.
void Fetch(NSString* file) {
#if !TARGET_OS_OSX
  NSFileManager* fm = NSFileManager.defaultManager;
  NSURL* u = [NSURL fileURLWithPath:file];
  [fm startDownloadingUbiquitousItemAtURL:u error:nil];
  [fm startDownloadingUbiquitousItemAtURL:[NSURL fileURLWithPath:[file stringByAppendingString:@".json"]] error:nil];
#else
  (void)file;  // the Mac's iCloud Drive reads dataless files in on access
#endif
}

// Keeps the file at `path`, about to be replaced, in Backups; false when
// that failed, and it must then be left as it is. Every backup gets a folder
// of its own: one already there is never written over (UniqueBackupPath).
// Called under g_mu.
bool Backup(NSString* cloud, NSString* path, NSString* rel, NSString* side) {
  NSFileManager* fm = NSFileManager.defaultManager;
  // The last backup of each file. A replacement that keeps failing is tried
  // again every round: while that backup holds what is there, it will do.
  static NSMutableDictionary<NSString*, NSString*>* last = [NSMutableDictionary dictionary];
  NSString* key = [NSString stringWithFormat:@"%@\n%@", side, path];
  if (last[key] && [fm contentsEqualAtPath:path andPath:last[key]]) return true;
  NSString* backups = [cloud stringByAppendingPathComponent:@"Backups"];
  NSString* dest = gtaiv::save_cloud::UniqueBackupPath(cloud, NSDate.date, DeviceName(), side, rel);
  [fm createDirectoryAtPath:dest.stringByDeletingLastPathComponent withIntermediateDirectories:YES attributes:nil
                      error:nil];
  if ([fm copyItemAtPath:path toPath:dest error:nil]) {
    last[key] = dest;
    return true;
  }
  // The folders just made for it, if empty (rmdir takes no other).
  for (NSString* d = dest.stringByDeletingLastPathComponent; ![d isEqualToString:backups];
       d = d.stringByDeletingLastPathComponent)
    if (rmdir(d.fileSystemRepresentation) != 0) break;
  Say([NSString stringWithFormat:@"%@ not backed up, so not replaced", rel]);
  return false;
}

// Copies `from` over `to` through a temporary file next to it, renamed onto
// `to` in one step: `to` is the old file or the new one at any moment.
bool Replace(NSString* from, NSString* to) {
  return gtaiv::save_cloud::ReplaceFileAtomically(from, to);
}

std::mutex g_mu;

// iCloud renames a folder or file two devices create at once ("user_x 2",
// "SGTA401 2"): every such name is the same save as the one without the
// number.
NSString* Canonical(NSString* rel) {
  static NSRegularExpression* re = [NSRegularExpression regularExpressionWithPattern:@" [0-9]+$" options:0 error:nil];
  NSMutableArray* parts = [NSMutableArray array];
  for (NSString* p in rel.pathComponents) {
    NSString* base = p, *ext = @"";
    if ([p hasSuffix:@".json"]) {
      base = [p substringToIndex:p.length - 5];
      ext = @".json";
    }
    base = [re stringByReplacingMatchesInString:base options:0 range:NSMakeRange(0, base.length) withTemplate:@""];
    [parts addObject:[base stringByAppendingString:ext]];
  }
  return [NSString pathWithComponents:parts];
}

// One round: `down` takes newer cloud copies, `up` sends newer saves.
void Round(bool down, bool up) {
  std::lock_guard<std::mutex> lock(g_mu);
  @autoreleasepool {
    NSString* cloud = CloudDir();
    if (!cloud) return;
    NSString* cloudSaves = [cloud stringByAppendingPathComponent:@"Saves"];
    NSString* local = [DataDir() stringByAppendingPathComponent:kSavesRel];
    NSFileManager* fm = NSFileManager.defaultManager;

    // The cloud's copies of each save, under any of its names.
    NSMutableDictionary<NSString*, NSMutableArray<NSString*>*>* copies = [NSMutableDictionary dictionary];
    // Saves with a copy or sidecar not on this device yet: none goes up over it.
    NSMutableSet<NSString*>* arriving = [NSMutableSet set];
    for (NSString* rel in [fm enumeratorAtPath:cloudSaves]) {
      NSString* r = rel;
      NSString* name = r.lastPathComponent;
      if ([name hasPrefix:@"."] && [name hasSuffix:@".icloud"]) {  // a placeholder: .NAME.icloud
        r = [r.stringByDeletingLastPathComponent
            stringByAppendingPathComponent:[name substringWithRange:NSMakeRange(1, name.length - 8)]];
        Fetch([cloudSaves stringByAppendingPathComponent:r]);
        NSString* c = Canonical(r);
        if ([c hasSuffix:@".json"]) c = [c substringToIndex:c.length - 5];
        [arriving addObject:c];
        continue;
      }
      NSString* c = Canonical(r);
      if (!IsSave(c)) continue;
      if (!copies[c]) copies[c] = [NSMutableArray array];
      [copies[c] addObject:[cloudSaves stringByAppendingPathComponent:r]];
    }
    NSMutableSet<NSString*>* rels = [NSMutableSet setWithArray:copies.allKeys];
    for (NSString* rel in [fm enumeratorAtPath:local])
      if (IsSave(rel) && [Canonical(rel) isEqualToString:rel]) [rels addObject:rel];

    for (NSString* rel in rels) {
      NSString* lp = [local stringByAppendingPathComponent:rel];
      NSString* canonicalCopy = [cloudSaves stringByAppendingPathComponent:rel];
      const bool haveLocal = [fm fileExistsAtPath:lp];
      // The newest complete cloud copy.
      NSString* cp = nil;
      NSDictionary* meta = nil;
      // The newest time any of its sidecars gives, matched or not.
      double claimed = 0;
      for (NSString* candidate in copies[rel]) {
        NSDictionary* m = CloudMeta(candidate);
        if (m && (!meta || [m[@"time"] doubleValue] > [meta[@"time"] doubleValue])) {
          meta = m;
          cp = candidate;
        }
        claimed = std::max(claimed, SidecarTime(candidate));
      }
      const bool settled = !(up && haveLocal) || Settled(lp);
      // (One cut short is older than any other: it stays here, and a cloud
      // copy takes its place.)
      const double lt = haveLocal && !CutShort(lp) ? floor(MTime(lp).timeIntervalSince1970) : 0;
      const double ct = meta ? [meta[@"time"] doubleValue] : 0;
      // A newer copy still on its way (its sidecar ahead of it, or either
      // not downloaded yet) is not sent over: it is left for the next round.
      const bool waiting = [arriving containsObject:rel] || claimed > lt + 1;
      if (down && meta && ct > lt + 1) {
        const bool kept = !haveLocal || Backup(cloud, lp, rel, @"replaced here");
        if (kept && Replace(cp, lp)) {
          [fm setAttributes:@{NSFileModificationDate : [NSDate dateWithTimeIntervalSince1970:ct]} ofItemAtPath:lp
                      error:nil];
          Say([NSString stringWithFormat:@"%@ from iCloud (%@)", rel, meta[@"device"]]);
        }
      } else if (up && haveLocal && settled && !waiting && lt > ct + 1) {
        // Kept first: the copy written over, and the newest one where that
        // is another (a conflict copy).
        const bool kept =
            (![fm fileExistsAtPath:canonicalCopy] || Backup(cloud, canonicalCopy, rel, @"replaced in iCloud")) &&
            (!cp || [cp isEqualToString:canonicalCopy] || Backup(cloud, cp, rel, @"replaced in iCloud"));
        NSDictionary* m = @{@"time" : @(lt), @"sha256" : Sha256(lp) ?: @"", @"device" : DeviceName()};
        if (kept && Replace(lp, canonicalCopy)) {
          // The save's own time on the copy as well: when two devices send
          // the same file before seeing each other's, iCloud keeps the one
          // modified last, the newer save; the other stays a conflict
          // version, and its sidecar no longer matching skips it.
          [fm setAttributes:@{NSFileModificationDate : [NSDate dateWithTimeIntervalSince1970:lt]}
               ofItemAtPath:canonicalCopy error:nil];
          [[NSJSONSerialization dataWithJSONObject:m options:0 error:nil]
              writeToFile:[canonicalCopy stringByAppendingString:@".json"] atomically:YES];
          Say([NSString stringWithFormat:@"%@ to iCloud", rel]);
        }
      }
    }
  }
}

std::atomic<bool> g_running{false};
std::atomic<bool> g_haveDir{false};  // the container's lookup has found it

}  // namespace

// Asks iCloud for every cloud copy not on this device yet and waits for
// them (at most `seconds`).
void FetchAll(double seconds) {
  NSString* cloudSaves = [CloudDir() stringByAppendingPathComponent:@"Saves"];
  NSFileManager* fm = NSFileManager.defaultManager;
  const auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(long(seconds * 1000));
  for (;;) {
    int missing = 0;
    for (NSString* rel in [fm enumeratorAtPath:cloudSaves]) {
      NSString* name = rel.lastPathComponent;
      if (![name hasPrefix:@"."] || ![name hasSuffix:@".icloud"]) continue;
      NSString* real = [rel.stringByDeletingLastPathComponent
          stringByAppendingPathComponent:[name substringWithRange:NSMakeRange(1, name.length - 8)]];
      NSString* full = [cloudSaves stringByAppendingPathComponent:real];
      if (![fm fileExistsAtPath:full]) {
        missing++;
        [fm startDownloadingUbiquitousItemAtURL:[NSURL fileURLWithPath:full] error:nil];
      }
    }
    if (!missing || std::chrono::steady_clock::now() > end) return;
    std::this_thread::sleep_for(std::chrono::milliseconds(500));
  }
}

// Before the game reads its saves: newer copies down (and any save made
// elsewhere since up). Blocking: at most about 15 s when iCloud is slow.
extern "C" void GtaivCloudSavesStart() {
  if (!On()) return;
  // (The container lookup can take a while the first time.)
  __block NSString* dir = nil;
  dispatch_semaphore_t got = dispatch_semaphore_create(0);
  dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
    dir = CloudDir();
    if (dir) g_haveDir = true;
    dispatch_semaphore_signal(got);
  });
  // Still looking after 10 s: the game starts with its own saves, and they
  // go up once the container is found.
  const bool late = dispatch_semaphore_wait(got, dispatch_time(DISPATCH_TIME_NOW, 10 * NSEC_PER_SEC)) != 0;
  if (!late && !dir) {
    Say(@"no iCloud container (iCloud Drive off, or the app without its iCloud entitlement)");
    return;
  }
  if (late) {
    Say(@"the iCloud container is slow to answer: saves go up once it does");
  } else {
    FetchAll(10);
    Round(true, true);
  }
#if !TARGET_OS_OSX
  // The iPad app sent to the background may not come back: saves up then.
  [NSNotificationCenter.defaultCenter addObserverForName:@"UIApplicationDidEnterBackgroundNotification" object:nil
                                                   queue:nil usingBlock:^(NSNotification*) {
                                                     if (g_haveDir) Round(false, true);
                                                   }];
#endif
  // While the game runs: new saves up every 20 s.
  if (!g_running.exchange(true))
    std::thread([] {
      for (;;) {
        std::this_thread::sleep_for(std::chrono::seconds(20));
        if (g_haveDir) Round(false, true);
      }
    }).detach();
}

// When the game quits (or the iPad app goes to the background).
extern "C" void GtaivCloudSavesFlush() {
  if (On() && g_haveDir) Round(false, true);
}
