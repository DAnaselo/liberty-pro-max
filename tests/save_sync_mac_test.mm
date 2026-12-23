// Which files the Mac's sync with the Apple TV (src/save_sync_mac.mm) takes
// for saves, on a temporary folder. The sync itself, which runs devicectl,
// is not called.

#include "../src/save_sync_mac.mm"

int main() {
  @autoreleasepool {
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
    if (![found isEqualToSet:[NSSet setWithArray:@[ @"user_a/SGTA400", @"user_a/ControlMap.dat" ]]]) {
      std::fprintf(stderr, "save_sync_mac_test: FAILED: taken for saves: %s\n", found.description.UTF8String);
      return 1;
    }
  }
  std::puts("save_sync_mac_test: ok");
  return 0;
}
