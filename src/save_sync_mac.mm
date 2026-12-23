// Saves shared between the Mac and the player's Apple TV
// (GTAIV_SAVE_SYNC, the launcher's "Saves synced" option, on): before the
// game starts (the launcher) and after it quits (main.cpp), the Mac finds
// its paired devices with this port's app (a bundle id with
// "libertypromax") through Xcode's devicectl, by cable or network, and per
// save file (savegames/user_*/SGTA4nn and ControlMap.dat) the newer copy
// wins: copied to the side that has an older one or none. A copy about to
// be replaced is kept first on the Mac, in <data>/save-backups/<time>/, the
// device's in <data>/save-backups/<time> (Apple TV)/. Files are never
// deleted (devicectl cannot). Without Xcode, or with no device in reach,
// nothing happens.

#import <Foundation/Foundation.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>

#include "save_file.h"
#include "save_paths.h"

namespace {

NSString* const kSavesRel = @(save_paths::kSavesRel);

void Say(NSString* s) { std::fprintf(stderr, "save sync: %s\n", s.UTF8String); }

// The port's data folder (the runtime's DataDir on macOS).
NSString* DataDir() {
  if (const char* x = std::getenv("XDG_DATA_HOME"); x && *x) return [@(x) stringByAppendingPathComponent:@"gtaiv"];
  return [NSHomeDirectory() stringByAppendingPathComponent:@"Library/Application Support/gtaiv"];
}

// xcrun devicectl ARGS --json-output FILE: its "result", or nil.
NSDictionary* Devicectl(NSArray<NSString*>* args) {
  NSString* json = [NSTemporaryDirectory() stringByAppendingPathComponent:NSUUID.UUID.UUIDString];
  NSTask* t = [NSTask new];
  t.executableURL = [NSURL fileURLWithPath:@"/usr/bin/xcrun"];
  NSMutableArray* a = [NSMutableArray arrayWithObject:@"devicectl"];
  [a addObjectsFromArray:args];
  [a addObjectsFromArray:@[ @"--timeout", @"20", @"--quiet", @"--json-output", json ]];
  t.arguments = a;
  t.standardOutput = NSFileHandle.fileHandleWithNullDevice;
  t.standardError = NSFileHandle.fileHandleWithNullDevice;
  if (![t launchAndReturnError:nil]) return nil;
  [t waitUntilExit];
  NSData* d = [NSData dataWithContentsOfFile:json];
  [NSFileManager.defaultManager removeItemAtPath:json error:nil];
  if (t.terminationStatus != 0 || !d) return nil;
  NSDictionary* j = [NSJSONSerialization JSONObjectWithData:d options:0 error:nil];
  return [j isKindOfClass:NSDictionary.class] ? j[@"result"] : nil;
}

bool DevicectlCopy(NSArray<NSString*>* args) {
  return Devicectl(args) != nil;
}

bool IsSave(NSString* rel) {
  NSString* name = rel.lastPathComponent;
  return rel.pathComponents.count == 2 && save_paths::IsProfileFolder(rel.pathComponents[0].UTF8String) &&
         ([name hasPrefix:@"SGTA4"] || [name isEqualToString:@"ControlMap.dat"]) &&
         // Temporary files: this sync's, and save_cloud.mm's.
         ![name hasSuffix:@".sync"] && ![name hasSuffix:@".part"];
}

// The saves on the Mac: relative path -> modification time.
NSDictionary<NSString*, NSDate*>* LocalSaves(NSString* root) {
  NSMutableDictionary* out = [NSMutableDictionary dictionary];
  NSDirectoryEnumerator* e = [NSFileManager.defaultManager enumeratorAtPath:root];
  for (NSString* rel in e) {
    if (!IsSave(rel)) continue;
    NSDictionary* attrs = [NSFileManager.defaultManager attributesOfItemAtPath:[root stringByAppendingPathComponent:rel]
                                                                         error:nil];
    if ([attrs.fileType isEqualToString:NSFileTypeRegular]) out[rel] = attrs.fileModificationDate;
  }
  return out;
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

// The files in a folder of the app's data on the device, or nil when that failed.
NSArray<NSDictionary*>* DeviceFiles(NSString* device, NSString* app, NSString* folder, bool only_top) {
  NSArray* args = @[ @"device", @"info", @"files", @"--device", device, @"--domain-type", @"appDataContainer",
                     @"--domain-identifier", app, @"--subdirectory", folder ];
  return Devicectl(only_top ? [args arrayByAddingObject:@"--no-recurse"] : args)[@"files"];
}

// Whether the port has no data on the device yet, asked when its saves could
// not be listed. That fails on a new device, but also when it goes to sleep
// or out of reach: taken for a device without saves, it would get every save
// of the Mac's, over newer ones of its own.
bool IsNew(NSString* device, NSString* app) {
  // (Where install-ios.sh puts the game, so it is there.)
  NSArray<NSDictionary*>* files = DeviceFiles(device, app, @"Library/Caches", true);
  for (NSDictionary* f in files)
    if ([[f[@"relativePath"] pathComponents].firstObject isEqual:@"gtaiv"]) return false;
  return files != nil;
}

// Where to keep a save that is about to be replaced: in `backups`, or in
// "<backups>-2" and so on where this run has kept one already (two devices
// in one run). Its folder is made.
NSString* BackupPath(NSString* backups, NSString* rel) {
  NSFileManager* fm = NSFileManager.defaultManager;
  NSString* keep = [backups stringByAppendingPathComponent:rel];
  for (int n = 2; [fm fileExistsAtPath:keep]; ++n)
    keep = [[backups stringByAppendingFormat:@"-%d", n] stringByAppendingPathComponent:rel];
  [fm createDirectoryAtPath:keep.stringByDeletingLastPathComponent withIntermediateDirectories:YES attributes:nil
                      error:nil];
  return keep;
}

void SyncDevice(NSString* device, NSString* name, NSString* app, NSString* deviceRoot, NSString* localRoot,
                NSString* backups) {
  NSArray* files = DeviceFiles(device, app, deviceRoot, false);
  if (!files && !IsNew(device, app)) {
    Say([NSString stringWithFormat:@"%@: its saves could not be listed, so nothing is copied", name]);
    return;
  }
  NSMutableDictionary<NSString*, NSDate*>* remote = [NSMutableDictionary dictionary];
  NSISO8601DateFormatter* iso = [NSISO8601DateFormatter new];
  iso.formatOptions = NSISO8601DateFormatWithInternetDateTime | NSISO8601DateFormatWithFractionalSeconds;
  for (NSDictionary* f in files) {
    NSString* rel = f[@"relativePath"];
    if (![f[@"resources"][@"isDirectory"] boolValue] && IsSave(rel)) {
      NSString* when = f[@"metadata"][@"lastModDate"];
      NSDate* d = [iso dateFromString:when];
      if (!d) d = [[NSISO8601DateFormatter new] dateFromString:when];  // without fractions
      if (d) remote[rel] = d;
    }
  }
  NSDictionary<NSString*, NSDate*>* local = LocalSaves(localRoot);
  NSMutableSet* all = [NSMutableSet setWithArray:local.allKeys];
  [all addObjectsFromArray:remote.allKeys];
  NSFileManager* fm = NSFileManager.defaultManager;
  auto fromDevice = [&](NSString* rel, NSString* dest) {
    return DevicectlCopy(@[ @"device", @"copy", @"from", @"--device", device, @"--domain-type", @"appDataContainer",
                            @"--domain-identifier", app, @"--source",
                            [deviceRoot stringByAppendingPathComponent:rel], @"--destination", dest ]);
  };
  for (NSString* rel in all) {
    NSDate* l = local[rel];
    NSDate* r = remote[rel];
    NSString* path = [localRoot stringByAppendingPathComponent:rel];
    // Seconds only: devicectl lists whole seconds.
    // (One cut short is older than any other.)
    const double lt = l && !CutShort(path) ? floor(l.timeIntervalSince1970) : 0;
    double rt = r ? floor(r.timeIntervalSince1970) : 0;
    if (rt > lt + 1) {  // the device's is newer: to the Mac
      NSString* tmp = [path stringByAppendingString:@".sync"];
      [fm createDirectoryAtPath:path.stringByDeletingLastPathComponent withIntermediateDirectories:YES
                     attributes:nil error:nil];
      bool ok = fromDevice(rel, tmp);
      if (ok && CutShort(tmp)) {
        [fm removeItemAtPath:tmp error:nil];
        Say([NSString stringWithFormat:@"%@ on %@ is cut short", rel, name]);
        rt = 0;  // the Mac's, if it has one, goes over it
      } else if (ok && l && ![fm copyItemAtPath:path toPath:BackupPath(backups, rel) error:nil]) {
        [fm removeItemAtPath:tmp error:nil];
        Say([NSString stringWithFormat:@"%@ not backed up, so not replaced", rel]);
      } else {
        // In one step, with its time already set: cut short anywhere, there
        // is the old save or the new one.
        ok = ok && [fm setAttributes:@{NSFileModificationDate : r} ofItemAtPath:tmp error:nil] &&
             std::rename(tmp.fileSystemRepresentation, path.fileSystemRepresentation) == 0;
        if (!ok) [fm removeItemAtPath:tmp error:nil];
        Say([NSString stringWithFormat:ok ? @"%@ from %@" : @"%@ from %@: copy failed", rel, name]);
      }
    }
    if (lt > rt + 1) {  // the Mac's is newer: to the device
      // (Newer by its clock: the device's is kept too, one of them may be wrong.)
      if (rt > 0 && !fromDevice(rel, BackupPath([backups stringByAppendingString:@" (Apple TV)"], rel))) {
        Say([NSString stringWithFormat:@"%@ on %@ not backed up, so not replaced", rel, name]);
        continue;
      }
      if (DevicectlCopy(@[ @"device", @"copy", @"to", @"--device", device, @"--domain-type",
                           @"appDataContainer", @"--domain-identifier", app, @"--source", path,
                           @"--destination", [deviceRoot stringByAppendingPathComponent:rel] ]))
        Say([NSString stringWithFormat:@"%@ to %@", rel, name]);
      else
        Say([NSString stringWithFormat:@"%@ to %@: copy failed", rel, name]);
    }
  }
}

}  // namespace

// Blocking; `when` is for the log ("before the game", "after the game").
extern "C" void GtaivSyncSaves(const char* when) {
  const char* on = std::getenv("GTAIV_SAVE_SYNC");
  if (on && *on == '0') return;
  @autoreleasepool {
    if (![NSFileManager.defaultManager isExecutableFileAtPath:@"/usr/bin/xcrun"]) return;
    NSDictionary* list = Devicectl(@[ @"list", @"devices" ]);
    if (!list) return;  // no Xcode
    NSString* localRoot = [DataDir() stringByAppendingPathComponent:kSavesRel];
    NSDateFormatter* stamp = [NSDateFormatter new];
    stamp.dateFormat = @"yyyy-MM-dd_HH-mm-ss";
    NSString* backups = [[DataDir() stringByAppendingPathComponent:@"save-backups"]
        stringByAppendingPathComponent:[stamp stringFromDate:NSDate.date]];
    Say([NSString stringWithFormat:@"%s", when]);
    for (NSDictionary* dev in list[@"devices"]) {
      NSString* platform = dev[@"hardwareProperties"][@"platform"];
      if (![dev[@"hardwareProperties"][@"reality"] isEqual:@"physical"] ||
          ![platform isEqual:@"tvOS"] ||  // (the iPad: through iCloud, save_cloud.mm)
          [dev[@"connectionProperties"][@"tunnelState"] isEqual:@"unavailable"])
        continue;
      NSString* device = dev[@"identifier"];
      NSString* name = dev[@"deviceProperties"][@"name"] ?: device;
      NSDictionary* apps = Devicectl(@[ @"device", @"info", @"apps", @"--device", device ]);
      for (NSDictionary* a in apps[@"apps"]) {
        NSString* bundle = a[@"bundleIdentifier"];
        if ([bundle rangeOfString:@"libertypromax"].location == NSNotFound) continue;
        // Its data: Documents/gtaiv on the iPad, Library/Caches/gtaiv on Apple TV.
        NSString* data = [platform isEqual:@"tvOS"] ? @"Library/Caches/gtaiv" : @"Documents/gtaiv";
        SyncDevice(device, name, bundle, [data stringByAppendingPathComponent:kSavesRel], localRoot, backups);
      }
    }
  }
}
