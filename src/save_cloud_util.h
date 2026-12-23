// save_cloud_util.h: deterministic macOS iCloud container lookup, collision-safe
// per-conflict backup paths, and atomic file replacement shared by save_cloud.mm
// and launcher_mac.mm.

#pragma once

#import <Foundation/Foundation.h>

#include <cstdio>

namespace gtaiv::save_cloud {

// Picks one Liberty Pro Max container name from `candidates` inside `mobileDocsDir`.
// Order of preference:
//   1. Explicit `overrideName` if non-empty.
//   2. Among case-insensitive "*libertypromax*" matches, those with an existing
//      Documents/Saves folder win; ties break by newest Saves modification date,
//      then lexicographical name.
//   3. Otherwise the lexicographically first match (deterministic across runs).
inline NSString* SelectContainerName(NSArray<NSString*>* candidates, NSString* mobileDocsDir,
                                     NSString* overrideName) {
  if (overrideName.length) return overrideName;
  NSMutableArray<NSString*>* matches = [NSMutableArray array];
  for (NSString* n in candidates) {
    if ([n rangeOfString:@"libertypromax" options:NSCaseInsensitiveSearch].location != NSNotFound)
      [matches addObject:n];
  }
  if (!matches.count) return nil;
  [matches sortUsingSelector:@selector(compare:)];
  if (matches.count == 1 || !mobileDocsDir.length) return matches.firstObject;

  NSFileManager* fm = NSFileManager.defaultManager;
  NSString* bestWithSaves = nil;
  NSDate* bestDate = nil;
  for (NSString* n in matches) {
    NSString* saves = [[mobileDocsDir stringByAppendingPathComponent:n]
        stringByAppendingPathComponent:@"Documents/Saves"];
    BOOL isDir = NO;
    if (![fm fileExistsAtPath:saves isDirectory:&isDir] || !isDir) continue;
    NSDate* mod = [fm attributesOfItemAtPath:saves error:nil].fileModificationDate ?: [NSDate distantPast];
    if (!bestWithSaves || [mod compare:bestDate] == NSOrderedDescending) {
      bestWithSaves = n;
      bestDate = mod;
    }
  }
  return bestWithSaves ?: matches.firstObject;
}

// Resolves the macOS iCloud Drive container's Documents path (or nil if absent).
inline NSString* MacCloudDocumentsDir(NSString* envOverrideDir, NSString* envContainerName,
                                      NSString* mobileDocsDir) {
  if (envOverrideDir.length) return envOverrideDir;
  NSArray<NSString*>* contents = [NSFileManager.defaultManager contentsOfDirectoryAtPath:mobileDocsDir error:nil];
  NSString* name = SelectContainerName(contents, mobileDocsDir, envContainerName);
  if (!name.length) return nil;
  return [[mobileDocsDir stringByAppendingPathComponent:name] stringByAppendingPathComponent:@"Documents"];
}

// Formats a timestamped backup path under `<cloudDir>/Backups/` for `rel` that
// never collides with an existing file (appends "-2", "-3", ... if needed).
inline NSString* UniqueBackupPath(NSString* cloudDir, NSDate* when, NSString* deviceName,
                                  NSString* side, NSString* rel) {
  NSDateFormatter* f = [NSDateFormatter new];
  f.locale = [NSLocale localeWithLocaleIdentifier:@"en_US_POSIX"];
  f.dateFormat = @"yyyy-MM-dd HH-mm-ss";
  NSString* stamp = [f stringFromDate:when ?: NSDate.date];
  NSString* backupsRoot = [cloudDir stringByAppendingPathComponent:@"Backups"];
  NSString* baseFolder = [NSString stringWithFormat:@"%@ %@ (%@)", stamp, deviceName ?: @"Mac", side ?: @"backup"];

  NSFileManager* fm = NSFileManager.defaultManager;
  NSString* candidate = [[backupsRoot stringByAppendingPathComponent:baseFolder] stringByAppendingPathComponent:rel];
  for (int suffix = 2; [fm fileExistsAtPath:candidate]; ++suffix) {
    NSString* folder = [NSString stringWithFormat:@"%@-%d", baseFolder, suffix];
    candidate = [[backupsRoot stringByAppendingPathComponent:folder] stringByAppendingPathComponent:rel];
  }
  return candidate;
}

// Copies `from` over `to` via a sibling temporary file and POSIX atomic rename
// so `to` is never absent mid-update.
inline bool ReplaceFileAtomically(NSString* from, NSString* to) {
  NSFileManager* fm = NSFileManager.defaultManager;
  if (![fm fileExistsAtPath:from]) return false;
  [fm createDirectoryAtPath:to.stringByDeletingLastPathComponent withIntermediateDirectories:YES
                 attributes:nil error:nil];
  // One fixed name: what a replacement cut short leaves goes with the next.
  NSString* tmp = [to stringByAppendingString:@".part"];
  [fm removeItemAtPath:tmp error:nil];
  if (![fm copyItemAtPath:from toPath:tmp error:nil]) return false;
  if (std::rename(tmp.fileSystemRepresentation, to.fileSystemRepresentation) != 0) {
    [fm removeItemAtPath:tmp error:nil];
    return false;
  }
  return true;
}

}  // namespace gtaiv::save_cloud
