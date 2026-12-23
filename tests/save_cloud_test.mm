// The iCloud save sync (src/save_cloud.mm), run as the game runs it, on a
// data folder and a "container" that are both temporary directories
// (XDG_DATA_HOME, GTAIV_ICLOUD_DIR). No iCloud and no real save is touched.

#import <CommonCrypto/CommonDigest.h>
#import <Foundation/Foundation.h>
#import <objc/runtime.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "save_file.h"
#include "save_paths.h"

extern "C" void GtaivCloudSavesStart();
extern "C" void GtaivCloudSavesFlush();

namespace {

int g_failures = 0;

void Expect(bool ok, const char* what, int line) {
  if (ok) return;
  std::fprintf(stderr, "save_cloud_test.mm:%d: FAILED: %s\n", line, what);
  g_failures++;
}
#define EXPECT(x) Expect((x), #x, __LINE__)

// Any time well in the past: the sync waits for a file just written.
constexpr double kTime = 1700000000;

NSString* g_local;  // the game's saves folder
NSString* g_cloud;  // the container's Documents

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

NSString* Local(NSString* rel) { return [g_local stringByAppendingPathComponent:rel]; }

NSString* Cloud(NSString* rel) {
  return [[g_cloud stringByAppendingPathComponent:@"Saves"] stringByAppendingPathComponent:rel];
}

// A copy another device sent: the file and its sidecar.
void WriteCloudData(NSString* rel, NSData* d, double time) {
  WriteData(Cloud(rel), d, time);
  unsigned char h[CC_SHA256_DIGEST_LENGTH];
  CC_SHA256(d.bytes, CC_LONG(d.length), h);
  NSMutableString* sha = [NSMutableString string];
  for (unsigned char c : h) [sha appendFormat:@"%02x", c];
  NSDictionary* m = @{@"time" : @(time), @"sha256" : sha, @"device" : @"other"};
  [[NSJSONSerialization dataWithJSONObject:m options:0 error:nil]
      writeToFile:[Cloud(rel) stringByAppendingString:@".json"] atomically:YES];
}

void WriteCloud(NSString* rel, NSString* text, double time) {
  WriteCloudData(rel, [text dataUsingEncoding:NSUTF8StringEncoding], time);
}

// What the backups of one save hold, sorted.
NSArray<NSString*>* Backups(NSString* rel) {
  NSString* root = [g_cloud stringByAppendingPathComponent:@"Backups"];
  NSMutableArray<NSString*>* texts = [NSMutableArray array];
  for (NSString* p in [NSFileManager.defaultManager enumeratorAtPath:root])
    if ([p hasSuffix:[@"/" stringByAppendingString:rel]])
      [texts addObject:Read([root stringByAppendingPathComponent:p]) ?: @""];
  [texts sortUsingSelector:@selector(compare:)];
  return texts;
}

// Sent up twice over an older copy: both older copies are still there.
void TestBackupsInCloud() {
  NSString* rel = @"user_a/SGTA400";
  Write(Local(rel), @"v1", kTime);
  GtaivCloudSavesStart();
  EXPECT([Read(Cloud(rel)) isEqualToString:@"v1"]);
  Write(Local(rel), @"v2", kTime + 100);
  GtaivCloudSavesFlush();
  Write(Local(rel), @"v3", kTime + 200);
  GtaivCloudSavesFlush();
  EXPECT([Read(Cloud(rel)) isEqualToString:@"v3"]);
  EXPECT([Backups(rel) isEqualToArray:(@[ @"v1", @"v2" ])]);
}

// The same for a save replaced here twice.
void TestBackupsHere() {
  NSString* rel = @"user_a/SGTA401";
  Write(Local(rel), @"here", kTime);
  WriteCloud(rel, @"there1", kTime + 100);
  GtaivCloudSavesStart();
  EXPECT([Read(Local(rel)) isEqualToString:@"there1"]);
  WriteCloud(rel, @"there2", kTime + 200);
  GtaivCloudSavesStart();
  EXPECT([Read(Local(rel)) isEqualToString:@"there2"]);
  EXPECT([Backups(rel) isEqualToArray:(@[ @"here", @"there1" ])]);
}

// A .part left by a replacement that was cut short, or a .sync by the Mac's
// sync with the Apple TV, is not a save: it is neither sent up nor brought
// down.
void TestPartIsNotASave() {
  NSFileManager* fm = NSFileManager.defaultManager;
  NSString* up = @"user_b/SGTA400.part";
  NSString* down = @"user_b/SGTA401.part";
  Write(Local(up), @"half", kTime);
  WriteCloud(down, @"half", kTime);
  GtaivCloudSavesStart();
  EXPECT(![fm fileExistsAtPath:Cloud(up)]);
  EXPECT(![fm fileExistsAtPath:Local(down)]);
  Write(Local(@"user_b/SGTA402.sync"), @"half", kTime);
  WriteCloud(@"user_b/SGTA403.sync", @"half", kTime);
  GtaivCloudSavesStart();
  EXPECT(![fm fileExistsAtPath:Cloud(@"user_b/SGTA402.sync")]);
  EXPECT(![fm fileExistsAtPath:Local(@"user_b/SGTA403.sync")]);
}

// The save being replaced is never taken away first, on either side, so it
// is there if the process stops half way; and no .part stays behind.
void TestReplaceInPlace() {
  NSFileManager* fm = NSFileManager.defaultManager;
  NSString* rel = @"user_c/SGTA400";
  Write(Local(rel), @"old", kTime);
  GtaivCloudSavesStart();

  // Watches every removal the sync asks of the file manager.
  NSArray<NSString*>* saves = @[ Local(rel), Cloud(rel) ];
  __block int removed = 0;
  Method method = class_getInstanceMethod(fm.class, @selector(removeItemAtPath:error:));
  auto original = reinterpret_cast<BOOL (*)(id, SEL, NSString*, NSError**)>(method_getImplementation(method));
  method_setImplementation(method, imp_implementationWithBlock(^BOOL(id self, NSString* path, NSError** error) {
                             if ([saves containsObject:path]) removed++;
                             return original(self, @selector(removeItemAtPath:error:), path, error);
                           }));

  // Left over from a replacement cut short: in the way of the next one.
  Write([Cloud(rel) stringByAppendingString:@".part"], @"half", kTime);
  Write(Local(rel), @"new here", kTime + 100);
  GtaivCloudSavesFlush();
  EXPECT([Read(Cloud(rel)) isEqualToString:@"new here"]);
  Write([Local(rel) stringByAppendingString:@".part"], @"half", kTime);
  WriteCloud(rel, @"new there", kTime + 200);
  GtaivCloudSavesStart();
  EXPECT([Read(Local(rel)) isEqualToString:@"new there"]);

  method_setImplementation(method, reinterpret_cast<IMP>(original));
  EXPECT(removed == 0);
  EXPECT(![fm fileExistsAtPath:[Cloud(rel) stringByAppendingString:@".part"]]);
  EXPECT(![fm fileExistsAtPath:[Local(rel) stringByAppendingString:@".part"]]);
}

// Puts a file where the Backups folder goes, so that no backup can be made,
// or takes it away again.
void BlockBackups(bool block) {
  NSFileManager* fm = NSFileManager.defaultManager;
  NSString* backups = [g_cloud stringByAppendingPathComponent:@"Backups"];
  NSString* aside = [g_cloud stringByAppendingPathComponent:@"Backups.aside"];
  if (block) {
    [fm moveItemAtPath:backups toPath:aside error:nil];
    Write(backups, @"in the way", kTime);
  } else {
    [fm removeItemAtPath:backups error:nil];
    [fm moveItemAtPath:aside toPath:backups error:nil];
  }
}

// A save that cannot be backed up is not replaced, here or in iCloud.
void TestNoBackupNoReplace() {
  NSString* here = @"user_d/SGTA400";
  NSString* there = @"user_d/SGTA401";
  NSString* bare = @"user_d/SGTA402";  // a copy without its sidecar
  Write(Local(here), @"old", kTime);
  Write(Local(there), @"old", kTime);
  GtaivCloudSavesStart();
  BlockBackups(true);
  WriteCloud(here, @"new", kTime + 100);
  Write(Local(there), @"new", kTime + 100);
  Write(Cloud(bare), @"old", kTime);
  Write(Local(bare), @"new", kTime + 100);
  GtaivCloudSavesStart();
  EXPECT([Read(Local(here)) isEqualToString:@"old"]);
  EXPECT([Read(Cloud(there)) isEqualToString:@"old"]);
  EXPECT([Read(Cloud(bare)) isEqualToString:@"old"]);
  BlockBackups(false);
  GtaivCloudSavesStart();
  EXPECT([Read(Local(here)) isEqualToString:@"new"]);
  EXPECT([Read(Cloud(there)) isEqualToString:@"new"]);
  EXPECT([Read(Cloud(bare)) isEqualToString:@"new"]);
  for (NSString* rel in @[ here, there, bare ]) EXPECT([Backups(rel) isEqualToArray:@[ @"old" ]]);
}

// A step that keeps failing is tried every round without adding to Backups.
void TestFailureDoesNotPileUp() {
  NSFileManager* fm = NSFileManager.defaultManager;
  // The copy to iCloud fails (a folder that cannot be written to): one backup.
  NSString* rel = @"user_e/SGTA400";
  Write(Local(rel), @"old", kTime);
  GtaivCloudSavesStart();
  NSString* folder = Cloud(rel).stringByDeletingLastPathComponent;
  [fm setAttributes:@{NSFilePosixPermissions : @0500} ofItemAtPath:folder error:nil];
  Write(Local(rel), @"new", kTime + 100);
  for (int i = 0; i < 3; ++i) GtaivCloudSavesFlush();
  EXPECT([Read(Cloud(rel)) isEqualToString:@"old"]);
  EXPECT([Backups(rel) isEqualToArray:@[ @"old" ]]);
  [fm setAttributes:@{NSFilePosixPermissions : @0700} ofItemAtPath:folder error:nil];
  GtaivCloudSavesFlush();
  EXPECT([Read(Cloud(rel)) isEqualToString:@"new"]);
  EXPECT([Backups(rel) isEqualToArray:@[ @"old" ]]);

  // The backup itself fails (a save that cannot be read): no empty folders.
  NSString* locked = @"user_f/SGTA400";
  NSString* backups = [g_cloud stringByAppendingPathComponent:@"Backups"];
  Write(Local(locked), @"old", kTime);
  WriteCloud(locked, @"new", kTime + 100);
  [fm setAttributes:@{NSFilePosixPermissions : @0} ofItemAtPath:Local(locked) error:nil];
  const NSUInteger before = [fm subpathsAtPath:backups].count;
  GtaivCloudSavesStart();
  GtaivCloudSavesStart();
  EXPECT([fm subpathsAtPath:backups].count == before);
  [fm setAttributes:@{NSFilePosixPermissions : @0600} ofItemAtPath:Local(locked) error:nil];
  EXPECT([Read(Local(locked)) isEqualToString:@"old"]);
}

// The newest cloud copy is one iCloud renamed: it and the copy under the
// save's own name, which is written over, are both kept, or nothing is
// written.
void TestConflictCopy() {
  NSFileManager* fm = NSFileManager.defaultManager;
  NSString* rel = @"user_g/SGTA400";
  WriteCloud(rel, @"canonical", kTime + 10);
  WriteCloud(@"user_g/SGTA400 2", @"conflict", kTime + 20);
  Write(Local(rel), @"mine", kTime + 100);
  GtaivCloudSavesStart();
  EXPECT([Read(Cloud(rel)) isEqualToString:@"mine"]);
  EXPECT([Backups(rel) isEqualToArray:(@[ @"canonical", @"conflict" ])]);

  NSString* locked = @"user_h/SGTA400";
  Write(Cloud(locked), @"canonical", kTime + 10);
  [fm setAttributes:@{NSFilePosixPermissions : @0} ofItemAtPath:Cloud(locked) error:nil];
  WriteCloud(@"user_h/SGTA400 2", @"conflict", kTime + 20);
  Write(Local(locked), @"mine", kTime + 100);
  GtaivCloudSavesFlush();
  [fm setAttributes:@{NSFilePosixPermissions : @0600} ofItemAtPath:Cloud(locked) error:nil];
  EXPECT([Read(Cloud(locked)) isEqualToString:@"canonical"]);
}

// A save cut short while it was written is newer than the whole one on the
// other side, but it does not replace it: it is not sent, and not taken; at
// the next start the whole one replaces it here.
void TestCutShort() {
  NSData* whole = GameSave(1000, 1000);
  NSString* rel = @"user_i/SGTA400";
  WriteCloudData(rel, whole, kTime);
  WriteData(Local(rel), GameSave(1000, 600), kTime + 100);
  GtaivCloudSavesFlush();
  EXPECT([[NSData dataWithContentsOfFile:Cloud(rel)] isEqual:whole]);
  GtaivCloudSavesStart();
  EXPECT([[NSData dataWithContentsOfFile:Local(rel)] isEqual:whole]);

  WriteData(Local(@"user_i/SGTA401"), whole, kTime);
  WriteCloudData(@"user_i/SGTA401", GameSave(1000, 600), kTime + 100);
  WriteData(Local(@"user_i/SGTA402"), NSData.data, kTime);
  GtaivCloudSavesStart();
  EXPECT([[NSData dataWithContentsOfFile:Local(@"user_i/SGTA401")] isEqual:whole]);
  EXPECT(![NSFileManager.defaultManager fileExistsAtPath:Cloud(@"user_i/SGTA402")]);
}

}  // namespace

int main() {
  @autoreleasepool {
    NSFileManager* fm = NSFileManager.defaultManager;
    NSString* root = [NSTemporaryDirectory() stringByAppendingPathComponent:NSUUID.UUID.UUIDString];
    g_cloud = [root stringByAppendingPathComponent:@"cloud"];
    NSString* data = [root stringByAppendingPathComponent:@"data"];
    g_local = [[data stringByAppendingPathComponent:@"gtaiv"] stringByAppendingPathComponent:@(save_paths::kSavesRel)];
    if (![fm createDirectoryAtPath:g_cloud withIntermediateDirectories:YES attributes:nil error:nil] ||
        setenv("GTAIV_ICLOUD_DIR", g_cloud.fileSystemRepresentation, 1) ||
        setenv("XDG_DATA_HOME", data.fileSystemRepresentation, 1) || setenv("GTAIV_SAVE_SYNC", "1", 1))
      return 1;
    TestBackupsInCloud();
    TestBackupsHere();
    TestPartIsNotASave();
    TestReplaceInPlace();
    TestNoBackupNoReplace();
    TestFailureDoesNotPileUp();
    TestConflictCopy();
    TestCutShort();
    [fm removeItemAtPath:root error:nil];
  }
  if (g_failures) return 1;
  std::puts("save_cloud_test: ok");
  return 0;
}
