// save_cloud_util_test.mm: unit tests for src/save_cloud_util.h (deterministic
// macOS iCloud container selection, collision-safe per-conflict backup paths,
// and atomic file replacement).

#include "save_cloud_util.h"

#include <cstdio>

namespace {

int g_failures = 0;

void Expect(bool ok, const char* what, int line) {
  if (ok) return;
  std::fprintf(stderr, "save_cloud_util_test.mm:%d: FAILED: %s\n", line, what);
  g_failures++;
}
#define EXPECT(x) Expect((x), #x, __LINE__)

NSString* MakeTempDir(NSString* tag) {
  NSString* dir = [NSTemporaryDirectory()
      stringByAppendingPathComponent:[NSString stringWithFormat:@"lpm_save_cloud_%@_%@", tag, NSUUID.UUID.UUIDString]];
  [NSFileManager.defaultManager createDirectoryAtPath:dir withIntermediateDirectories:YES attributes:nil error:nil];
  return dir;
}

void TestSelectContainerName() {
  using gtaiv::save_cloud::SelectContainerName;
  NSFileManager* fm = NSFileManager.defaultManager;
  NSString* root = MakeTempDir(@"containers");

  // No matches -> nil.
  EXPECT(SelectContainerName(@[ @"com~apple~CloudDocs", @"iCloud~other" ], root, nil) == nil);

  // Explicit override wins regardless of candidates.
  EXPECT([SelectContainerName(@[ @"iCloud~a~libertypromax" ], root, @"iCloud~custom")
      isEqualToString:@"iCloud~custom"]);

  // Deterministic lexicographical choice when none has Documents/Saves.
  NSArray<NSString*>* unsorted = @[ @"iCloud~z~libertypromax", @"iCloud~a~LibertyProMax", @"com~apple~CloudDocs" ];
  EXPECT([SelectContainerName(unsorted, root, nil) isEqualToString:@"iCloud~a~LibertyProMax"]);

  // Container with Documents/Saves beats lexicographically earlier empty container.
  NSString* zSaves = [[root stringByAppendingPathComponent:@"iCloud~z~libertypromax"]
      stringByAppendingPathComponent:@"Documents/Saves"];
  [fm createDirectoryAtPath:zSaves withIntermediateDirectories:YES attributes:nil error:nil];
  EXPECT([SelectContainerName(unsorted, root, nil) isEqualToString:@"iCloud~z~libertypromax"]);

  // Among multiple containers with Documents/Saves, newest Saves mtime wins.
  NSString* aSaves = [[root stringByAppendingPathComponent:@"iCloud~a~LibertyProMax"]
      stringByAppendingPathComponent:@"Documents/Saves"];
  [fm createDirectoryAtPath:aSaves withIntermediateDirectories:YES attributes:nil error:nil];
  NSDate* older = [NSDate dateWithTimeIntervalSince1970:1700000000];
  NSDate* newer = [NSDate dateWithTimeIntervalSince1970:1700005000];
  [fm setAttributes:@{NSFileModificationDate : older} ofItemAtPath:zSaves error:nil];
  [fm setAttributes:@{NSFileModificationDate : newer} ofItemAtPath:aSaves error:nil];
  EXPECT([SelectContainerName(unsorted, root, nil) isEqualToString:@"iCloud~a~LibertyProMax"]);

  [fm removeItemAtPath:root error:nil];
}

void TestUniqueBackupPath() {
  using gtaiv::save_cloud::UniqueBackupPath;
  NSFileManager* fm = NSFileManager.defaultManager;
  NSString* cloud = MakeTempDir(@"backups");

  NSDate* t1 = [NSDate dateWithTimeIntervalSince1970:1700000000];
  NSDate* t2 = [NSDate dateWithTimeIntervalSince1970:1700000060];
  NSString* rel = @"user_ee000000deadc0de/SGTA400";

  // Distinct timestamps produce distinct folders.
  NSString* p1 = UniqueBackupPath(cloud, t1, @"MacBook", @"replaced here", rel);
  NSString* p2 = UniqueBackupPath(cloud, t2, @"MacBook", @"replaced here", rel);
  EXPECT(![p1 isEqualToString:p2]);

  // Same-second collision produces a suffixed folder rather than overwriting.
  [fm createDirectoryAtPath:p1.stringByDeletingLastPathComponent withIntermediateDirectories:YES
                 attributes:nil error:nil];
  [@"first" writeToFile:p1 atomically:YES encoding:NSUTF8StringEncoding error:nil];

  NSString* p1Second = UniqueBackupPath(cloud, t1, @"MacBook", @"replaced here", rel);
  EXPECT(![p1Second isEqualToString:p1]);
  EXPECT([p1Second containsString:@"-2/"]);

  [fm createDirectoryAtPath:p1Second.stringByDeletingLastPathComponent withIntermediateDirectories:YES
                 attributes:nil error:nil];
  [@"second" writeToFile:p1Second atomically:YES encoding:NSUTF8StringEncoding error:nil];

  NSString* p1Third = UniqueBackupPath(cloud, t1, @"MacBook", @"replaced here", rel);
  EXPECT([p1Third containsString:@"-3/"]);
  // First backup remains untouched.
  NSString* kept = [NSString stringWithContentsOfFile:p1 encoding:NSUTF8StringEncoding error:nil];
  EXPECT([kept isEqualToString:@"first"]);

  [fm removeItemAtPath:cloud error:nil];
}

void TestReplaceFileAtomically() {
  using gtaiv::save_cloud::ReplaceFileAtomically;
  NSFileManager* fm = NSFileManager.defaultManager;
  NSString* root = MakeTempDir(@"replace");

  NSString* src = [root stringByAppendingPathComponent:@"src.bin"];
  NSString* dst = [[root stringByAppendingPathComponent:@"nested/dir"] stringByAppendingPathComponent:@"SGTA400"];
  [@"v1" writeToFile:src atomically:YES encoding:NSUTF8StringEncoding error:nil];

  EXPECT(ReplaceFileAtomically(src, dst));
  EXPECT([[NSString stringWithContentsOfFile:dst encoding:NSUTF8StringEncoding error:nil] isEqualToString:@"v1"]);

  // Overwrite existing file atomically.
  [@"v2-longer" writeToFile:src atomically:YES encoding:NSUTF8StringEncoding error:nil];
  EXPECT(ReplaceFileAtomically(src, dst));
  EXPECT([[NSString stringWithContentsOfFile:dst encoding:NSUTF8StringEncoding error:nil] isEqualToString:@"v2-longer"]);

  // No leftover .part files.
  NSArray<NSString*>* siblings = [fm contentsOfDirectoryAtPath:dst.stringByDeletingLastPathComponent error:nil];
  EXPECT(siblings.count == 1 && [siblings.firstObject isEqualToString:@"SGTA400"]);

  // Missing source fails cleanly and preserves destination.
  EXPECT(!ReplaceFileAtomically([root stringByAppendingPathComponent:@"missing"], dst));
  EXPECT([[NSString stringWithContentsOfFile:dst encoding:NSUTF8StringEncoding error:nil] isEqualToString:@"v2-longer"]);

  [fm removeItemAtPath:root error:nil];
}

}  // namespace

int main() {
  @autoreleasepool {
    TestSelectContainerName();
    TestUniqueBackupPath();
    TestReplaceFileAtomically();
  }
  if (g_failures) {
    std::fprintf(stderr, "%d failure(s)\n", g_failures);
    return 1;
  }
  return 0;
}
