// The Mac's sync with the Apple TV (src/save_sync_mac.mm): which files it
// takes for saves, and what it does with them, against a pretend devicectl
// whose device is a temporary folder. No device and no real save is touched.

#import <Foundation/Foundation.h>
#import <objc/runtime.h>

namespace {
NSString* g_tv;    // the device's app data container
NSString* g_fail;  // the devicectl command that fails ("info files", ...), or nil
}  // namespace

// NSTask, as far as the sync uses it to run "xcrun devicectl".
@interface PretendTask : NSObject
@property NSURL* executableURL;
@property NSArray<NSString*>* arguments;
@property id standardOutput, standardError;
@property int terminationStatus;
@end
@implementation PretendTask
- (NSString*)option:(NSString*)name {
  const NSUInteger at = [self.arguments indexOfObject:name];
  return at == NSNotFound ? nil : self.arguments[at + 1];
}
- (NSArray*)filesIn:(NSString*)folder {
  NSFileManager* fm = NSFileManager.defaultManager;
  if (![fm fileExistsAtPath:folder]) return nil;
  NSMutableArray* files = [NSMutableArray array];
  NSDirectoryEnumerator* e = [fm enumeratorAtPath:folder];
  for (NSString* rel in e) {
    if ([self.arguments containsObject:@"--no-recurse"]) [e skipDescendants];
    NSString* when = [[NSISO8601DateFormatter new] stringFromDate:e.fileAttributes.fileModificationDate];
    [files addObject:@{
      @"relativePath" : rel,
      @"resources" : @{@"isDirectory" : @([e.fileAttributes.fileType isEqual:NSFileTypeDirectory])},
      @"metadata" : @{@"lastModDate" : when}
    }];
  }
  return files;
}
- (BOOL)launchAndReturnError:(NSError**)error {
  NSFileManager* fm = NSFileManager.defaultManager;
  NSArray* a = self.arguments;
  NSString* command = [NSString stringWithFormat:@"%@ %@", a[2], a[3]];  // after "devicectl device"
  NSDictionary* result = nil;
  if ([a[1] isEqual:@"list"]) {
    result = @{
      @"devices" : @[ @{
        @"identifier" : @"TV",
        @"hardwareProperties" : @{@"platform" : @"tvOS", @"reality" : @"physical"},
        @"connectionProperties" : @{@"tunnelState" : @"connected"},
        @"deviceProperties" : @{@"name" : @"TV"}
      } ]
    };
  } else if ([command isEqual:g_fail]) {
  } else if ([command isEqual:@"info apps"]) {
    result = @{@"apps" : @[ @{@"bundleIdentifier" : @"io.example.libertypromax"} ]};
  } else if ([command isEqual:@"info files"]) {
    NSArray* files = [self filesIn:[g_tv stringByAppendingPathComponent:[self option:@"--subdirectory"]]];
    if (files) result = @{@"files" : files};
  } else if ([a[2] isEqual:@"copy"]) {
    const bool to = [a[3] isEqual:@"to"];
    NSString* from = [self option:@"--source"];
    NSString* dest = [self option:@"--destination"];
    (to ? dest : from) = [g_tv stringByAppendingPathComponent:to ? dest : from];
    [fm createDirectoryAtPath:dest.stringByDeletingLastPathComponent withIntermediateDirectories:YES attributes:nil
                        error:nil];
    [fm removeItemAtPath:dest error:nil];
    if ([fm copyItemAtPath:from toPath:dest error:nil]) result = @{};
  }
  self.terminationStatus = result ? 0 : 1;
  if (result)
    [[NSJSONSerialization dataWithJSONObject:@{@"result" : result} options:0 error:nil]
        writeToFile:[self option:@"--json-output"] atomically:NO];
  return YES;
}
- (void)waitUntilExit {
}
@end

#include "save_file.h"

#define NSTask PretendTask
#include "../src/save_sync_mac.mm"
#undef NSTask

namespace {

int g_failures = 0;

void Expect(bool ok, const char* what, int line) {
  if (ok) return;
  std::fprintf(stderr, "save_sync_mac_test.mm:%d: FAILED: %s\n", line, what);
  g_failures++;
}
#define EXPECT(x) Expect((x), #x, __LINE__)

constexpr double kTime = 1700000000;

// A save as the game writes it, as far as its size goes: `size` bytes of
// which the first `have` were written.
NSData* GameSave(uint32_t size, uint32_t have) {
  NSMutableData* d = [NSMutableData dataWithLength:size];
  auto* p = static_cast<uint8_t*>(d.mutableBytes);
  save_file::PutLe32(p + save_file::kSizeAt, size);
  std::memcpy(p + 0xC, "SAVE", 4);
  return [d subdataWithRange:NSMakeRange(0, have)];
}

void WriteData(NSString* path, NSData* data, double time) {
  NSFileManager* fm = NSFileManager.defaultManager;
  [fm createDirectoryAtPath:path.stringByDeletingLastPathComponent withIntermediateDirectories:YES attributes:nil
                      error:nil];
  [data writeToFile:path atomically:NO];
  [fm setAttributes:@{NSFileModificationDate : [NSDate dateWithTimeIntervalSince1970:time]} ofItemAtPath:path
              error:nil];
}

void Write(NSString* path, NSString* text, double time) {
  WriteData(path, [text dataUsingEncoding:NSUTF8StringEncoding], time);
}

NSString* Read(NSString* path) {
  return [NSString stringWithContentsOfFile:path encoding:NSUTF8StringEncoding error:nil];
}

NSString* Mac(NSString* rel) {
  return [[DataDir() stringByAppendingPathComponent:kSavesRel] stringByAppendingPathComponent:rel];
}

NSString* Tv(NSString* rel) {
  return [[[g_tv stringByAppendingPathComponent:@"Library/Caches/gtaiv"] stringByAppendingPathComponent:kSavesRel]
      stringByAppendingPathComponent:rel];
}

void TestWhatIsASave() {
  NSFileManager* fm = NSFileManager.defaultManager;
  NSString* root = [NSTemporaryDirectory() stringByAppendingPathComponent:NSUUID.UUID.UUIDString];
  NSString* profile = [root stringByAppendingPathComponent:@"user_a"];
  [fm createDirectoryAtPath:profile withIntermediateDirectories:YES attributes:nil error:nil];
  for (NSString* name in @[
         @"SGTA400", @"ControlMap.dat", @"SGTA400.part", @"SGTA400.sync", @"ControlMap.dat.part",
         @"ControlMap.dat.sync"
       ])
    [NSData.data writeToFile:[profile stringByAppendingPathComponent:name] atomically:NO];
  NSSet* found = [NSSet setWithArray:LocalSaves(root).allKeys];
  [fm removeItemAtPath:root error:nil];
  EXPECT([found isEqualToSet:([NSSet setWithArray:@[ @"user_a/SGTA400", @"user_a/ControlMap.dat" ]])]);
}

// A device without the port's data gets the Mac's saves; afterwards the
// newer one wins on either side.
void TestNewerWins() {
  NSString* rel = @"user_a/SGTA400";
  [NSFileManager.defaultManager createDirectoryAtPath:[g_tv stringByAppendingPathComponent:@"Library/Caches/game"]
                          withIntermediateDirectories:YES attributes:nil error:nil];
  Write(Mac(rel), @"mac1", kTime);
  GtaivSyncSaves("test");
  EXPECT([Read(Tv(rel)) isEqual:@"mac1"]);
  Write(Tv(rel), @"tv", kTime + 100);
  GtaivSyncSaves("test");
  EXPECT([Read(Mac(rel)) isEqual:@"tv"]);
  Write(Mac(rel), @"mac2", kTime + 200);
  GtaivSyncSaves("test");
  EXPECT([Read(Tv(rel)) isEqual:@"mac2"]);
}

// The device's saves cannot be listed: its newer save is not written over.
void TestListingFails() {
  NSString* rel = @"user_b/SGTA400";
  Write(Mac(rel), @"mac", kTime);
  Write(Tv(rel), @"tv", kTime + 100);
  g_fail = @"info files";
  GtaivSyncSaves("test");
  g_fail = nil;
  EXPECT([Read(Tv(rel)) isEqual:@"tv"]);
  EXPECT([Read(Mac(rel)) isEqual:@"mac"]);
  GtaivSyncSaves("test");
  EXPECT([Read(Mac(rel)) isEqual:@"tv"]);
}

// The Mac's save being replaced is never taken away before the new one is
// there, and one that cannot be backed up is not replaced.
void TestReplace() {
  NSFileManager* fm = NSFileManager.defaultManager;
  NSString* save = Mac(@"user_c/SGTA400");
  Write(save, @"mac", kTime);
  Write(Tv(@"user_c/SGTA400"), @"tv", kTime + 100);
  // Watches every removal the sync asks of the file manager.
  __block int removed = 0;
  Method method = class_getInstanceMethod(fm.class, @selector(removeItemAtPath:error:));
  auto original = reinterpret_cast<BOOL (*)(id, SEL, NSString*, NSError**)>(method_getImplementation(method));
  method_setImplementation(method, imp_implementationWithBlock(^BOOL(id self, NSString* path, NSError** error) {
                             if ([save isEqual:path]) removed++;
                             return original(self, @selector(removeItemAtPath:error:), path, error);
                           }));
  GtaivSyncSaves("test");
  method_setImplementation(method, reinterpret_cast<IMP>(original));
  EXPECT([Read(save) isEqual:@"tv"]);
  EXPECT(removed == 0);
  EXPECT(![fm fileExistsAtPath:[save stringByAppendingString:@".sync"]]);

  Write(Tv(@"user_c/SGTA400"), @"tv2", kTime + 200);
  NSString* backups = [DataDir() stringByAppendingPathComponent:@"save-backups"];
  [fm removeItemAtPath:backups error:nil];
  Write(backups, @"in the way", kTime);
  GtaivSyncSaves("test");
  EXPECT([Read(save) isEqual:@"tv"]);
  [fm removeItemAtPath:backups error:nil];
}

// The device's save is kept on the Mac before the Mac's newer one goes over
// it, or it is left as it is.
void TestDeviceBackup() {
  NSFileManager* fm = NSFileManager.defaultManager;
  NSString* rel = @"user_d/SGTA400";
  Write(Tv(rel), @"tv", kTime);
  Write(Mac(rel), @"mac", kTime + 100);
  g_fail = @"copy from";
  GtaivSyncSaves("test");
  g_fail = nil;
  EXPECT([Read(Tv(rel)) isEqual:@"tv"]);
  GtaivSyncSaves("test");
  EXPECT([Read(Tv(rel)) isEqual:@"mac"]);
  NSString* backups = [DataDir() stringByAppendingPathComponent:@"save-backups"];
  bool kept = false;
  for (NSString* p in [fm enumeratorAtPath:backups])
    if ([p hasSuffix:rel] && [Read([backups stringByAppendingPathComponent:p]) isEqual:@"tv"]) kept = true;
  EXPECT(kept);
}

// A save cut short while it was written is newer than the whole one on the
// other side, but the whole one replaces it.
void TestCutShort() {
  NSData* whole = GameSave(1000, 1000);
  WriteData(Mac(@"user_e/SGTA400"), GameSave(1000, 600), kTime + 100);
  WriteData(Tv(@"user_e/SGTA400"), whole, kTime);
  WriteData(Mac(@"user_e/SGTA401"), whole, kTime);
  WriteData(Tv(@"user_e/SGTA401"), NSData.data, kTime + 100);
  WriteData(Mac(@"user_e/SGTA402"), NSData.data, kTime);
  GtaivSyncSaves("test");
  for (NSString* rel in @[ @"user_e/SGTA400", @"user_e/SGTA401" ]) {
    EXPECT([[NSData dataWithContentsOfFile:Mac(rel)] isEqual:whole]);
    EXPECT([[NSData dataWithContentsOfFile:Tv(rel)] isEqual:whole]);
  }
  EXPECT(![NSFileManager.defaultManager fileExistsAtPath:Tv(@"user_e/SGTA402")]);
}

}  // namespace

int main() {
  @autoreleasepool {
    NSFileManager* fm = NSFileManager.defaultManager;
    NSString* root = [NSTemporaryDirectory() stringByAppendingPathComponent:NSUUID.UUID.UUIDString];
    g_tv = [root stringByAppendingPathComponent:@"tv"];
    if (setenv("XDG_DATA_HOME", [root stringByAppendingPathComponent:@"data"].fileSystemRepresentation, 1) ||
        setenv("GTAIV_SAVE_SYNC", "1", 1))
      return 1;
    TestWhatIsASave();
    TestNewerWins();
    TestListingFails();
    TestReplace();
    TestDeviceBackup();
    TestCutShort();
    [fm removeItemAtPath:root error:nil];
  }
  if (g_failures) return 1;
  std::puts("save_sync_mac_test: ok");
  return 0;
}
