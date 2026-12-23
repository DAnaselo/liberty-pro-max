// The Mac app's launcher: the first window of "Liberty Pro Max.app". It
// picks the game folder and the port's options, then starts the game as a
// new instance of the app with them (--no-launcher, through Launch
// Services): the game gets a process of its own from the start, so options
// read when it loads (the Metal HUD) apply, SDL sets up the application as
// it expects, and macOS turns Game Mode on for it.
//
// Shown when the executable runs from the app bundle; with "Skip this
// window" set, only while Option is held at launch.
//
// While it is open, the shaders and pipelines earlier runs compiled are
// compiled again in the background if the caches for this macOS version
// and GPU lack them (after an OS update, they are all gone): PrewarmCaches
// (runtime/gfx/prewarm.h), shown as a line under the buttons. Play or
// Quit stops it at once; the game, a new instance of this app, shares
// macOS's cache of compiled shaders with it.

#import <AppKit/AppKit.h>

#include <arpa/inet.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#include <sys/sysctl.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "achievement_overlay.h"
#include "achievements.h"
#include "game_exe.h"
#include "launch_failure.h"
#include "launcher_diagnostics.h"
#include "launcher_options.h"
#include "launcher_shader_preparation.h"
#include "mods_config.h"
#include "save_cloud_util.h"
#include "save_paths.h"
#include "runtime/gfx/rt_denoise.h"
#include "runtime/gfx/rt_support.h"

namespace {

// A folder the game can start from (game_exe.h): the game's, and with the
// executable the game's code is from, the folder's or the app's own copy.
game_exe::Folder GameFolder(NSString* dir) {
  return game_exe::Check(game_exe::Resources(), dir.length ? dir.fileSystemRepresentation : "");
}

bool HasGame(NSString* dir) { return GameFolder(dir) == game_exe::Folder::kReady; }

// What to tell the player of a folder the game cannot start from; nil for
// one it can. Each sentence must fit one line of the window: its label
// does not wrap.
NSString* FolderProblem(game_exe::Folder folder) {
  switch (folder) {
    case game_exe::Folder::kReady: return nil;
    case game_exe::Folder::kNoGame:
      return @"Choose the folder of your Grand Theft Auto IV (PC) install: the one with GTAIV.exe.";
    case game_exe::Folder::kUnsupported:
      return @"This is not Rockstar's GTAIV.exe 1.0.8.0. For the Complete Edition, build the app with the Builder and Patch 8.";
  }
  return nil;
}

// The arguments this process was given: a game folder to start with and
// the game's own (after "--"), passed on.
struct Args {
  NSString* game_dir = nil;
  std::vector<std::string> game_args;
};

Args ParseArgs(int argc, char** argv) {
  Args a;
  for (int i = 1; i < argc; i++) {
    if (!std::strcmp(argv[i], "--game-dir") && i + 1 < argc) {
      // nil if the path is not valid UTF-8: the saved folder is used.
      a.game_dir = [NSString stringWithUTF8String:argv[++i]];
      if (!a.game_dir) std::fprintf(stderr, "gtaiv: --game-dir is not valid UTF-8, ignored\n");
    } else if (!std::strcmp(argv[i], "--")) {
      for (i++; i < argc; i++) a.game_args.push_back(argv[i]);
    }
  }
  return a;
}

// Stores a choice only where it is not the default (RegisterDefaults; a
// key without one reads as 0): an option left at its default follows it
// when a later version changes it.
void Store(NSUserDefaults* d, NSString* key, id value) {
  id def = [[d volatileDomainForName:NSRegistrationDomain] objectForKey:key];
  if ([value isEqual:def ?: @0]) [d removeObjectForKey:key];
  else [d setObject:value forKey:key];
}

// Set once the settings hold only what differs from the defaults.
NSString* const kChangesOnlyKey = @"StoredChangesOnly";

extern "C" void GtaivSyncSaves(const char* when);  // save_sync_mac.mm

// Runs the game: this executable again, with the options in its
// environment. Exits once macOS has started it; returns only if it did
// not, with the error from Launch Services (LaunchFailed shows it).
NSError* Launch(NSString* folder, NSUserDefaults* d, const Args& args) {
  ApplyOptions(d);
  ApplyLauncherLanguage(d);
  ApplyBloomOwner(d);
  // The newest saves from the player's iPad and Apple TV first.
  GtaivSyncSaves("before the game");

  // The game's log: ~/Library/Logs/gtaiv.log unless given (main.cpp). The
  // last runs' logs are kept beside it, gtaiv.1.log the run before, up to
  // gtaiv.4.log: a crash's log is still there after the next start.
  if (!std::getenv("GTAIV_LOG")) {
    NSString* logs = [NSHomeDirectory() stringByAppendingPathComponent:@"Library/Logs"];
    auto path = [&](int k) {
      return std::string([logs stringByAppendingPathComponent:(k ? [NSString stringWithFormat:@"gtaiv.%d.log", k]
                                                                 : @"gtaiv.log")]
                             .fileSystemRepresentation);
    };
    for (int k = 3; k >= 0; k--) std::rename(path(k).c_str(), path(k + 1).c_str());
    setenv("GTAIV_LOG", path(0).c_str(), 0);
  }

  // A new instance of the app started by Launch Services, as a double click
  // would: macOS then treats the game as the game it is (Game Mode). Run
  // again in this process (execv), it did not.
  NSMutableArray<NSString*>* arguments =
      [NSMutableArray arrayWithObjects:@"--no-launcher", @"--game-dir", folder, nil];
  // The game's own arguments are put together in the game's process
  // (main.cpp, on --no-launcher): the port's defaults, the player's
  // commandline.txt as the game reads it (its bytes, whatever their
  // encoding), then those given here after "--", passed on.
  if (!args.game_args.empty()) {
    [arguments addObject:@"--"];
    for (const std::string& a : args.game_args) {
      // An argument that is not valid UTF-8 has no NSString to pass on.
      if (NSString* s = [NSString stringWithUTF8String:a.c_str()]) [arguments addObject:s];
      else std::fprintf(stderr, "gtaiv: a game argument is not valid UTF-8, left out\n");
    }
  }
  NSWorkspaceOpenConfiguration* config = [NSWorkspaceOpenConfiguration configuration];
  config.createsNewApplicationInstance = YES;
  config.arguments = arguments;
  config.environment = NSProcessInfo.processInfo.environment;  // with the options set above
  config.activates = YES;
  dispatch_semaphore_t done = dispatch_semaphore_create(0);
  __block NSError* failed = nil;
  [NSWorkspace.sharedWorkspace openApplicationAtURL:NSBundle.mainBundle.bundleURL
                                      configuration:config
                                  completionHandler:^(NSRunningApplication*, NSError* error) {
                                    failed = error;
                                    dispatch_semaphore_signal(done);
                                  }];
  dispatch_semaphore_wait(done, DISPATCH_TIME_FOREVER);
  if (failed) std::fprintf(stderr, "gtaiv: launching the game: %s\n", launch_failure::Reason(failed).UTF8String);
  std::fflush(nullptr);
  if (!failed) std::exit(0);
  return failed;
}

// The game was not started (Launch): says why and exits. The launcher's
// stderr is seen only from a terminal, so the reason goes in an alert. It
// needs the application, which Launch is also called without (with "Skip
// this window" set).
[[noreturn]] void LaunchFailed(NSError* error) {
  [NSApplication sharedApplication];
  [NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];
  [NSApp activateIgnoringOtherApps:YES];
  NSAlert* a = [NSAlert new];
  a.messageText = @"The game could not be started.";
  a.informativeText = launch_failure::Reason(error);
  [a runModal];
  std::exit(1);
}

// Resolves the active macOS iCloud Drive container Documents path, if any.
NSString* ActiveMacCloudDocumentsDir() {
  const char* overrideDir = std::getenv("GTAIV_ICLOUD_DIR");
  const char* overrideContainer = std::getenv("GTAIV_ICLOUD_CONTAINER");
  NSString* mobile = [NSHomeDirectory() stringByAppendingPathComponent:@"Library/Mobile Documents"];
  return gtaiv::save_cloud::MacCloudDocumentsDir(
      (overrideDir && *overrideDir) ? @(overrideDir) : nil,
      (overrideContainer && *overrideContainer) ? @(overrideContainer) : nil,
      mobile);
}

}  // namespace

// The Achievements tab: all 65, grouped by game, plus the toast style.
// The on/off switch stays on Extras.
@interface GtaivAchievementsTab : NSObject <NSTableViewDataSource, NSTableViewDelegate>
@property(strong) NSView* view;
@property(strong) NSPopUpButton* style;
@property(strong) NSPopUpButton* place;
@property(strong) NSImageView* preview;
@property(strong) NSSegmentedControl* filter;
@property(strong) NSTextField* summary;
@property(strong) NSTableView* table;
@property(strong) NSMutableArray<NSDictionary<NSString*, NSString*>*>* rows;
@property int64_t seenMs;
@end

static NSString* AchievementGameTitle(gtaiv::achievements::Game game) {
  switch (game) {
    case gtaiv::achievements::Game::iv: return @"GTA IV";
    case gtaiv::achievements::Game::tlad: return @"The Lost and Damned";
    case gtaiv::achievements::Game::tbogt: return @"The Ballad of Gay Tony";
    case gtaiv::achievements::Game::unknown: return @"Other";
  }
  return @"Other";
}

@implementation GtaivAchievementsTab

- (void)buildWithDefaults:(NSUserDefaults*)d {
  self.rows = [NSMutableArray new];
  NSTextField* styleLabel = [NSTextField labelWithString:@"Achievement style:"];
  self.style = [[NSPopUpButton alloc] initWithFrame:NSZeroRect pullsDown:NO];
  [self.style addItemsWithTitles:AchievementStyleTitles()];
  [self.style selectItemAtIndex:AchievementStyleIndex([d stringForKey:kAchievementStyleKey])];
  self.style.target = self;
  self.style.action = @selector(styleChanged:);
  NSStackView* styleRow = [NSStackView stackViewWithViews:@[ styleLabel, self.style ]];
  NSTextField* placeLabel = [NSTextField labelWithString:@"Achievement position:"];
  self.place = [[NSPopUpButton alloc] initWithFrame:NSZeroRect pullsDown:NO];
  [self.place addItemsWithTitles:AchievementPositionTitles()];
  [self.place selectItemAtIndex:AchievementPositionIndex([d stringForKey:kAchievementPositionKey])];
  self.place.target = self;
  self.place.action = @selector(placeChanged:);
  NSStackView* placeRow = [NSStackView stackViewWithViews:@[ placeLabel, self.place ]];
  self.preview = [NSImageView new];
  self.preview.imageScaling = NSImageScaleProportionallyUpOrDown;
  self.preview.imageAlignment = NSImageAlignCenter;
  [self.preview setContentHuggingPriority:NSLayoutPriorityDefaultHigh forOrientation:NSLayoutConstraintOrientationVertical];
  [self.preview.heightAnchor constraintEqualToConstant:82].active = YES;
  [self.preview.widthAnchor constraintEqualToConstant:432].active = YES;
  self.filter = [NSSegmentedControl segmentedControlWithLabels:@[ @"All", @"Unlocked", @"Locked" ]
                                                  trackingMode:NSSegmentSwitchTrackingSelectOne
                                                        target:self
                                                        action:@selector(reload)];
  self.filter.selectedSegment = 0;
  self.summary = [NSTextField wrappingLabelWithString:@""];
  self.summary.font = [NSFont systemFontOfSize:NSFont.smallSystemFontSize];
  self.table = [[NSTableView alloc] initWithFrame:NSZeroRect];
  self.table.usesAlternatingRowBackgroundColors = YES;
  self.table.rowHeight = 36;
  self.table.dataSource = self;
  self.table.delegate = self;
  NSTextFieldCell* wrapping = [NSTextFieldCell new];
  wrapping.wraps = YES;
  wrapping.scrollable = NO;
  wrapping.lineBreakMode = NSLineBreakByWordWrapping;
  wrapping.truncatesLastVisibleLine = YES;
  for (NSArray* col in @[
         @[ @"state", @"", @78 ],
         @[ @"points", @"G", @36 ],
         @[ @"name", @"Achievement", @170 ],
         @[ @"detail", @"How", @250 ],
         @[ @"when", @"Unlocked", @130 ],
       ]) {
    NSTableColumn* column = [[NSTableColumn alloc] initWithIdentifier:col[0]];
    column.title = col[1];
    column.width = [col[2] doubleValue];
    column.dataCell = [wrapping copy];
    [self.table addTableColumn:column];
  }
  NSScrollView* scroll = [[NSScrollView alloc] initWithFrame:NSZeroRect];
  scroll.hasVerticalScroller = YES;
  scroll.documentView = self.table;
  scroll.translatesAutoresizingMaskIntoConstraints = NO;
  [scroll setContentHuggingPriority:NSLayoutPriorityDefaultLow forOrientation:NSLayoutConstraintOrientationVertical];
  [scroll.heightAnchor constraintGreaterThanOrEqualToConstant:220].active = YES;
  NSButton* reset = [NSButton buttonWithTitle:@"Reset…" target:self action:@selector(reset:)];
  NSMutableArray<NSView*>* parts = [NSMutableArray arrayWithObjects:styleRow, placeRow, self.preview, nil];
  [parts addObjectsFromArray:@[ self.filter, self.summary, scroll, reset ]];
  NSStackView* all = [NSStackView stackViewWithViews:parts];
  all.orientation = NSUserInterfaceLayoutOrientationVertical;
  all.alignment = NSLayoutAttributeLeading;
  all.spacing = 8;
  all.edgeInsets = NSEdgeInsetsMake(4, 4, 4, 4);
  all.translatesAutoresizingMaskIntoConstraints = NO;
  [all setCustomSpacing:4 afterView:self.summary];
  NSView* page = [NSView new];
  [page addSubview:all];
  [NSLayoutConstraint activateConstraints:@[
    [all.leadingAnchor constraintEqualToAnchor:page.leadingAnchor],
    [all.trailingAnchor constraintEqualToAnchor:page.trailingAnchor],
    [all.topAnchor constraintEqualToAnchor:page.topAnchor],
    [all.bottomAnchor constraintEqualToAnchor:page.bottomAnchor],
    [self.summary.widthAnchor constraintEqualToAnchor:all.widthAnchor constant:-16],
    [scroll.widthAnchor constraintEqualToAnchor:all.widthAnchor constant:-16],
  ]];
  self.view = page;
  [self showPreview];
  [self reload];
}

- (int64_t)fileMs {
  NSString* path = @(gtaiv::achievements::DefaultPath().c_str());
  NSDate* modified = [NSFileManager.defaultManager attributesOfItemAtPath:path error:nil][NSFileModificationDate];
  return modified ? int64_t(modified.timeIntervalSince1970 * 1000.0) : 0;
}

- (void)showPreview {
  GtaivToastBitmap bitmap{};
  NSString* key = AchievementStyleKeys()[self.style.indexOfSelectedItem];
  if (!gtaiv_achievement_preview(key.UTF8String, &bitmap) || !bitmap.rgba || bitmap.width < 1 || bitmap.height < 1) {
    self.preview.image = nil;
    return;
  }
  const int w = bitmap.width, h = bitmap.height;
  std::vector<uint8_t> raw(size_t(w * h * 4));
  const size_t stride = size_t(w) * 4;
  // Same order as the in-game texture: the first row is the top.
  gtaiv::achievements::CopyToastRows(bitmap.rgba, raw.data(), w, h);
  CGColorSpaceRef space = CGColorSpaceCreateDeviceRGB();
  CGContextRef ctx = CGBitmapContextCreate(raw.data(), size_t(w), size_t(h), 8, stride, space,
                                           kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big);
  CGColorSpaceRelease(space);
  if (!ctx) return;
  CGImageRef image = CGBitmapContextCreateImage(ctx);
  CGContextRelease(ctx);
  if (!image) return;
  self.preview.image = [[NSImage alloc] initWithCGImage:image size:NSMakeSize(w, h)];
  CGImageRelease(image);
}

- (void)styleChanged:(id)sender {
  NSString* key = AchievementStyleKeys()[self.style.indexOfSelectedItem];
  [NSUserDefaults.standardUserDefaults setObject:key forKey:kAchievementStyleKey];
  [self showPreview];
}

- (void)placeChanged:(id)sender {
  NSString* key = AchievementPositionKeys()[self.place.indexOfSelectedItem];
  [NSUserDefaults.standardUserDefaults setObject:key forKey:kAchievementPositionKey];
}

- (void)reload {
  const auto store = gtaiv::achievements::Store::Load(gtaiv::achievements::DefaultPath());
  const auto all = gtaiv::achievements::Rows(store);
  const NSInteger filter = self.filter.selectedSegment;
  NSMutableString* summary = [NSMutableString string];
  [self.rows removeAllObjects];
  const gtaiv::achievements::Game order[] = {gtaiv::achievements::Game::iv, gtaiv::achievements::Game::tlad,
                                             gtaiv::achievements::Game::tbogt, gtaiv::achievements::Game::unknown};
  for (auto game : order) {
    int total = 0, open = 0, points = 0, earned = 0;
    NSMutableArray<NSDictionary<NSString*, NSString*>*>* items = [NSMutableArray new];
    for (const auto& row : all) {
      if (row.game != game) continue;
      total++;
      if (row.points > 0) points += row.points;
      if (row.unlocked) {
        open++;
        if (row.points > 0) earned += row.points;
      }
      if (filter == 1 && !row.unlocked) continue;
      if (filter == 2 && row.unlocked) continue;
      NSString* when = @"—";
      if (row.unlocked && row.unlocked_at > 0)
        when = [NSDateFormatter localizedStringFromDate:[NSDate dateWithTimeIntervalSince1970:row.unlocked_at]
                                               dateStyle:NSDateFormatterMediumStyle
                                               timeStyle:NSDateFormatterShortStyle];
      [items addObject:@{
        @"kind" : @"item",
        @"state" : row.unlocked ? @"Unlocked" : @"Locked",
        @"points" : row.points < 0 ? @"—" : [NSString stringWithFormat:@"%d", row.points],
        @"name" : @(row.name.c_str()),
        @"detail" : @(row.description.c_str()),
        @"when" : when,
      }];
    }
    if (total == 0) continue;
    [summary appendFormat:@"%@: %d/%d unlocked, %d/%d G\n", AchievementGameTitle(game), open, total, earned, points];
    if (items.count == 0) continue;
    [self.rows addObject:@{
      @"kind" : @"header",
      @"state" : @"",
      @"points" : @"",
      @"name" : [NSString stringWithFormat:@"%@    %d/%d unlocked, %d/%d G", AchievementGameTitle(game), open, total,
                                          earned, points],
      @"detail" : @"",
      @"when" : @"",
    }];
    [self.rows addObjectsFromArray:items];
  }
  self.summary.stringValue = summary.length ? summary : @"No achievements in the table.";
  self.seenMs = [self fileMs];
  [self.table reloadData];
}

- (void)refreshIfChanged {
  const int64_t now = [self fileMs];
  if (now != self.seenMs) [self reload];
}

- (void)reset:(id)sender {
  NSAlert* alert = [NSAlert new];
  alert.messageText = @"Reset local achievements?";
  alert.informativeText = @"This clears the list stored on this Mac. Save files are not changed. "
                          @"Achievements already earned in a save are not added back here until the game awards them again.";
  [alert addButtonWithTitle:@"Reset"];
  [alert addButtonWithTitle:@"Cancel"];
  alert.alertStyle = NSAlertStyleWarning;
  NSWindow* window = self.view.window;
  void (^apply)(NSModalResponse) = ^(NSModalResponse response) {
    if (response != NSAlertFirstButtonReturn) return;
    auto store = gtaiv::achievements::Store::Load(gtaiv::achievements::DefaultPath());
    store.Clear();
    if (!store.Save()) {
      std::fprintf(stderr, "achievement: could not reset %s\n", store.path.c_str());
      return;
    }
    [self reload];
  };
  if (window)
    [alert beginSheetModalForWindow:window completionHandler:apply];
  else
    apply([alert runModal]);
}

- (NSInteger)numberOfRowsInTableView:(NSTableView*)table {
  return NSInteger(self.rows.count);
}

- (id)tableView:(NSTableView*)table objectValueForTableColumn:(NSTableColumn*)column row:(NSInteger)row {
  return self.rows[NSUInteger(row)][column.identifier];
}

- (BOOL)tableView:(NSTableView*)table shouldSelectRow:(NSInteger)row {
  return ![self.rows[NSUInteger(row)][@"kind"] isEqualToString:@"header"];
}

- (void)tableView:(NSTableView*)table willDisplayCell:(id)cell forTableColumn:(NSTableColumn*)column row:(NSInteger)row {
  const BOOL header = [self.rows[NSUInteger(row)][@"kind"] isEqualToString:@"header"];
  [cell setFont:header ? [NSFont boldSystemFontOfSize:NSFont.systemFontSize] : [NSFont systemFontOfSize:NSFont.smallSystemFontSize]];
}

@end

// Mod manager sheet: per-mod enable/disable, load order, conflict detection
// and warnings for unsupported Windows binaries (.asi/.dll/.exe/.bat/.cmd).
@interface GtaivModsSheet : NSObject <NSTableViewDataSource, NSTableViewDelegate>
@property(strong) NSWindow* sheet;
@property(strong) NSTableView* table;
@property(strong) NSButton* moveUp;
@property(strong) NSButton* moveDown;
@property(strong) NSTextField* summary;
@property(strong) NSTextView* details;
@property(copy) void (^onClose)(void);
@end

@implementation GtaivModsSheet {
  std::vector<gtaiv::mods::ModEntry> _entries;
  gtaiv::mods::Inspection _inspection;
}

+ (NSString*)summaryTextForInspection:(const gtaiv::mods::Inspection&)ins {
  if (ins.mods.empty()) {
    return @"Each folder there is a mod: its files replace the game's at the same path. "
           @"Your game folder is not changed.";
  }
  NSMutableArray<NSString*>* parts = [NSMutableArray array];
  [parts addObject:[NSString stringWithFormat:@"%zu %@ active", ins.enabled_count,
                                              ins.enabled_count == 1 ? @"mod" : @"mods"]];
  if (ins.disabled_count > 0)
    [parts addObject:[NSString stringWithFormat:@"%zu disabled", ins.disabled_count]];
  if (ins.total_conflicts > 0)
    [parts addObject:[NSString stringWithFormat:@"%zu file %@", ins.total_conflicts,
                                                ins.total_conflicts == 1 ? @"conflict" : @"conflicts"]];
  if (ins.total_unsupported_binaries > 0)
    [parts addObject:[NSString stringWithFormat:@"%zu .asi/.dll ignored", ins.total_unsupported_binaries]];
  return [[parts componentsJoinedByString:@" · "] stringByAppendingString:@". Later mods win."];
}

- (void)presentOnWindow:(NSWindow*)parent {
  _entries = gtaiv::mods::Resolve(ModsFolder().fileSystemRepresentation, ModsConfigFile().fileSystemRepresentation);
  [self reinspect];

  self.sheet = [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, 660, 460)
                                           styleMask:NSWindowStyleMaskTitled
                                             backing:NSBackingStoreBuffered
                                               defer:NO];
  self.sheet.title = @"Manage Mods";

  NSTextField* heading = [NSTextField labelWithString:@"Mod Load Order"];
  heading.font = [NSFont boldSystemFontOfSize:NSFont.systemFontSize + 2];
  NSTextField* hint = [NSTextField wrappingLabelWithString:
      @"Mods load from top to bottom; later mods win when two replace the same file. "
      @"Windows script binaries (.asi, .dll) are listed as warnings and do not run."];
  hint.textColor = NSColor.secondaryLabelColor;
  hint.font = [NSFont systemFontOfSize:NSFont.smallSystemFontSize];

  self.table = [[NSTableView alloc] initWithFrame:NSZeroRect];
  self.table.usesAlternatingRowBackgroundColors = YES;
  self.table.rowHeight = 24;
  self.table.dataSource = self;
  self.table.delegate = self;
  for (NSArray* col in @[
         @[ @"enabled", @"", @28 ],
         @[ @"order", @"#", @34 ],
         @[ @"name", @"Mod Folder", @240 ],
         @[ @"files", @"Files", @56 ],
         @[ @"status", @"Status", @250 ],
       ]) {
    NSTableColumn* c = [[NSTableColumn alloc] initWithIdentifier:col[0]];
    c.title = col[1];
    c.width = [col[2] doubleValue];
    c.editable = NO;
    [self.table addTableColumn:c];
  }
  NSScrollView* tableScroll = [[NSScrollView alloc] initWithFrame:NSZeroRect];
  tableScroll.hasVerticalScroller = YES;
  tableScroll.borderType = NSBezelBorder;
  tableScroll.documentView = self.table;
  tableScroll.translatesAutoresizingMaskIntoConstraints = NO;
  [tableScroll.heightAnchor constraintGreaterThanOrEqualToConstant:190].active = YES;

  self.moveUp = [NSButton buttonWithTitle:@"Move Up" target:self action:@selector(moveSelectedUp:)];
  self.moveDown = [NSButton buttonWithTitle:@"Move Down" target:self action:@selector(moveSelectedDown:)];
  NSButton* refresh = [NSButton buttonWithTitle:@"Refresh" target:self action:@selector(refreshFromDisk:)];
  NSButton* openFolder = [NSButton buttonWithTitle:@"Open Folder" target:self action:@selector(openModsFolder:)];
  NSView* barSpacer = [NSView new];
  [barSpacer setContentHuggingPriority:NSLayoutPriorityDefaultLow forOrientation:NSLayoutConstraintOrientationHorizontal];
  NSStackView* orderBar = [NSStackView stackViewWithViews:@[ self.moveUp, self.moveDown, barSpacer, refresh, openFolder ]];

  self.summary = [NSTextField labelWithString:@""];
  self.summary.font = [NSFont systemFontOfSize:NSFont.smallSystemFontSize];
  self.summary.textColor = NSColor.secondaryLabelColor;

  self.details = [[NSTextView alloc] initWithFrame:NSMakeRect(0, 0, 600, 90)];
  self.details.editable = NO;
  self.details.selectable = YES;
  self.details.font = [NSFont monospacedSystemFontOfSize:11 weight:NSFontWeightRegular];
  self.details.drawsBackground = YES;
  self.details.backgroundColor = NSColor.textBackgroundColor;
  self.details.autoresizingMask = NSViewWidthSizable;
  NSScrollView* detailScroll = [[NSScrollView alloc] initWithFrame:NSZeroRect];
  detailScroll.hasVerticalScroller = YES;
  detailScroll.borderType = NSBezelBorder;
  detailScroll.documentView = self.details;
  detailScroll.translatesAutoresizingMaskIntoConstraints = NO;
  [detailScroll.heightAnchor constraintEqualToConstant:96].active = YES;

  NSButton* cancel = [NSButton buttonWithTitle:@"Cancel" target:self action:@selector(cancelSheet:)];
  cancel.keyEquivalent = @"\e";
  NSButton* done = [NSButton buttonWithTitle:@"Done" target:self action:@selector(closeSheet:)];
  done.keyEquivalent = @"\r";
  NSView* btnSpacer = [NSView new];
  [btnSpacer setContentHuggingPriority:NSLayoutPriorityDefaultLow forOrientation:NSLayoutConstraintOrientationHorizontal];
  NSStackView* bottom = [NSStackView stackViewWithViews:@[ btnSpacer, cancel, done ]];

  NSStackView* stack = [NSStackView stackViewWithViews:@[ heading, hint, tableScroll, orderBar, self.summary, detailScroll, bottom ]];
  stack.orientation = NSUserInterfaceLayoutOrientationVertical;
  stack.alignment = NSLayoutAttributeLeading;
  stack.spacing = 10;
  stack.edgeInsets = NSEdgeInsetsMake(18, 20, 18, 20);
  stack.translatesAutoresizingMaskIntoConstraints = NO;
  NSView* content = self.sheet.contentView;
  [content addSubview:stack];
  [NSLayoutConstraint activateConstraints:@[
    [stack.leadingAnchor constraintEqualToAnchor:content.leadingAnchor],
    [stack.trailingAnchor constraintEqualToAnchor:content.trailingAnchor],
    [stack.topAnchor constraintEqualToAnchor:content.topAnchor],
    [stack.bottomAnchor constraintEqualToAnchor:content.bottomAnchor],
    [hint.widthAnchor constraintEqualToAnchor:stack.widthAnchor constant:-40],
    [tableScroll.widthAnchor constraintEqualToAnchor:stack.widthAnchor constant:-40],
    [orderBar.widthAnchor constraintEqualToAnchor:stack.widthAnchor constant:-40],
    [detailScroll.widthAnchor constraintEqualToAnchor:stack.widthAnchor constant:-40],
    [bottom.widthAnchor constraintEqualToAnchor:stack.widthAnchor constant:-40],
  ]];

  [self updateUI];
  [parent beginSheet:self.sheet completionHandler:^(NSModalResponse) {
    if (self.onClose) self.onClose();
  }];
}

- (void)reinspect {
  _inspection = gtaiv::mods::Inspect(ModsFolder().fileSystemRepresentation, _entries);
}

- (void)updateUI {
  self.summary.stringValue = [GtaivModsSheet summaryTextForInspection:_inspection];
  const NSInteger row = self.table.selectedRow;
  self.moveUp.enabled = row > 0;
  self.moveDown.enabled = row >= 0 && row + 1 < NSInteger(_entries.size());
  [self updateDetailsForRow:row];
}

- (void)updateDetailsForRow:(NSInteger)row {
  NSMutableString* text = [NSMutableString string];
  if (row >= 0 && size_t(row) < _inspection.mods.size()) {
    const gtaiv::mods::ModReport& r = _inspection.mods[size_t(row)];
    [text appendFormat:@"%@ — %zu %@%@\n", @(r.name.c_str()), r.file_count, r.file_count == 1 ? @"file" : @"files",
                       r.enabled ? @"" : @" (disabled)"];
    for (const auto& c : r.overridden_by_later)
      [text appendFormat:@"  overridden by %@: %@\n", @(c.other_mod.c_str()), @(c.rel_path.c_str())];
    for (const auto& c : r.overrides_earlier)
      [text appendFormat:@"  overrides %@: %@\n", @(c.other_mod.c_str()), @(c.rel_path.c_str())];
    for (const std::string& bin : r.unsupported_binaries)
      [text appendFormat:@"  unsupported binary (ignored): %@\n", @(bin.c_str())];
    if (r.overridden_by_later.empty() && r.overrides_earlier.empty() && r.unsupported_binaries.empty())
      [text appendString:@"  No conflicts or unsupported binaries."];
  } else if (_inspection.mods.empty()) {
    [text appendString:@"No mod folders found. Click Open Folder and drop mod folders inside."];
  } else {
    [text appendString:@"Select a mod to inspect conflicting files or unsupported binaries."];
  }
  self.details.string = text;
}

- (void)toggleMod:(NSButton*)sender {
  const NSInteger row = sender.tag;
  if (row < 0 || size_t(row) >= _entries.size()) return;
  _entries[size_t(row)].enabled = (sender.state == NSControlStateValueOn);
  [self reinspect];
  const NSInteger selected = self.table.selectedRow;
  [self.table reloadData];
  if (selected >= 0 && selected < NSInteger(_entries.size()))
    [self.table selectRowIndexes:[NSIndexSet indexSetWithIndex:NSUInteger(selected)] byExtendingSelection:NO];
  [self updateUI];
}

- (void)moveSelectedUp:(id)sender {
  const NSInteger row = self.table.selectedRow;
  if (row <= 0 || size_t(row) >= _entries.size()) return;
  std::swap(_entries[size_t(row)], _entries[size_t(row - 1)]);
  [self reinspect];
  [self.table reloadData];
  [self.table selectRowIndexes:[NSIndexSet indexSetWithIndex:NSUInteger(row - 1)] byExtendingSelection:NO];
  [self updateUI];
}

- (void)moveSelectedDown:(id)sender {
  const NSInteger row = self.table.selectedRow;
  if (row < 0 || size_t(row + 1) >= _entries.size()) return;
  std::swap(_entries[size_t(row)], _entries[size_t(row + 1)]);
  [self reinspect];
  [self.table reloadData];
  [self.table selectRowIndexes:[NSIndexSet indexSetWithIndex:NSUInteger(row + 1)] byExtendingSelection:NO];
  [self updateUI];
}

- (void)refreshFromDisk:(id)sender {
  const auto on_disk = gtaiv::mods::DiscoverFolders(ModsFolder().fileSystemRepresentation);
  const std::set<std::string> disk_set(on_disk.begin(), on_disk.end());
  std::vector<gtaiv::mods::ModEntry> merged;
  std::set<std::string> listed;
  for (const auto& e : _entries)
    if (disk_set.count(e.name) && listed.insert(e.name).second) merged.push_back(e);
  for (const auto& name : on_disk)
    if (listed.insert(name).second) merged.push_back(gtaiv::mods::ModEntry{name, true});
  _entries = std::move(merged);
  [self reinspect];
  [self.table reloadData];
  [self updateUI];
}

- (void)openModsFolder:(id)sender {
  [NSFileManager.defaultManager createDirectoryAtPath:ModsFolder() withIntermediateDirectories:YES attributes:nil error:nil];
  [NSWorkspace.sharedWorkspace openURL:[NSURL fileURLWithPath:ModsFolder()]];
}

- (void)cancelSheet:(id)sender {
  [self.sheet.sheetParent endSheet:self.sheet returnCode:NSModalResponseCancel];
}

- (void)closeSheet:(id)sender {
  gtaiv::mods::SaveConfig(ModsConfigFile().fileSystemRepresentation, _entries);
  [self.sheet.sheetParent endSheet:self.sheet returnCode:NSModalResponseOK];
}

- (NSInteger)numberOfRowsInTableView:(NSTableView*)tableView {
  return NSInteger(_inspection.mods.size());
}

- (NSView*)tableView:(NSTableView*)tableView viewForTableColumn:(NSTableColumn*)col row:(NSInteger)row {
  if (row < 0 || size_t(row) >= _inspection.mods.size()) return nil;
  const gtaiv::mods::ModReport& r = _inspection.mods[size_t(row)];
  if ([col.identifier isEqualToString:@"enabled"]) {
    NSButton* check = [NSButton checkboxWithTitle:@"" target:self action:@selector(toggleMod:)];
    check.state = r.enabled ? NSControlStateValueOn : NSControlStateValueOff;
    check.tag = row;
    return check;
  }
  NSTextField* label = [NSTextField labelWithString:@""];
  label.lineBreakMode = NSLineBreakByTruncatingTail;
  label.font = [NSFont systemFontOfSize:NSFont.smallSystemFontSize];
  if ([col.identifier isEqualToString:@"order"]) {
    label.stringValue = [NSString stringWithFormat:@"%ld", (long)(row + 1)];
    label.textColor = NSColor.secondaryLabelColor;
  } else if ([col.identifier isEqualToString:@"name"]) {
    label.stringValue = @(r.name.c_str());
    label.textColor = r.enabled ? NSColor.labelColor : NSColor.secondaryLabelColor;
  } else if ([col.identifier isEqualToString:@"files"]) {
    label.stringValue = [NSString stringWithFormat:@"%zu", r.file_count];
    label.textColor = NSColor.secondaryLabelColor;
  } else if ([col.identifier isEqualToString:@"status"]) {
    NSMutableArray<NSString*>* tags = [NSMutableArray array];
    if (!r.enabled) {
      [tags addObject:@"Disabled"];
    } else {
      if (!r.overrides_earlier.empty())
        [tags addObject:[NSString stringWithFormat:@"Overrides %zu", r.overrides_earlier.size()]];
      if (!r.overridden_by_later.empty())
        [tags addObject:[NSString stringWithFormat:@"Overridden (%zu)", r.overridden_by_later.size()]];
    }
    if (!r.unsupported_binaries.empty())
      [tags addObject:[NSString stringWithFormat:@"%zu .asi/.dll ignored", r.unsupported_binaries.size()]];
    label.stringValue = tags.count ? [tags componentsJoinedByString:@" · "] : @"OK";
    if (!r.unsupported_binaries.empty() || !r.overridden_by_later.empty())
      label.textColor = NSColor.systemOrangeColor;
    else
      label.textColor = NSColor.secondaryLabelColor;
  }
  return label;
}

- (void)tableViewSelectionDidChange:(NSNotification*)notification {
  [self updateUI];
}

@end

@interface GtaivLauncher : NSObject <NSApplicationDelegate, NSWindowDelegate, NSTabViewDelegate, NSSearchFieldDelegate>
@property(strong) NSWindow* window;
@property(strong) NSTextField* folderField;
@property(strong) NSTextField* problem;
@property(strong) NSPopUpButton* preset;
@property(strong) NSPopUpButton* display;
@property(strong) NSTextField* displayInfo;
@property(strong) NSPopUpButton* vsync;
@property(strong) NSPopUpButton* frameLimit;
@property(strong) NSTextField* customLimit;  // shown for the frame limit's Custom
@property(strong) NSButton* lowLatency;
@property(strong) NSPopUpButton* language;
@property(strong) NSPopUpButton* antialiasing;
@property(strong) NSPopUpButton* metalfxScale;
@property(strong) NSPopUpButton* drsTarget;
@property(strong) NSButton* frameGen;
@property BOOL frameGenSupported;
@property(strong) NSPopUpButton* sharpening;
@property(strong) NSPopUpButton* consoleGamma;
@property(strong) NSPopUpButton* colourFilter;
@property(strong) NSPopUpButton* hdr;
@property(strong) NSButton* hud;
@property(strong) NSButton* skipIntro;
@property(strong) NSButton* continueSave;
@property(strong) NSButton* overNotch;
@property(strong) NSButton* mods;
@property(strong) NSTextField* modsNote;
@property(strong) NSTextField* episodesNote;
@property(strong) NSGridRow* episodesNoteRow;
@property(strong) NSTabView* tabs;
@property(strong) NSPopUpButton* shadows;
@property(strong) NSPopUpButton* reflections;
@property(strong) NSPopUpButton* rayTracing;
@property(strong) NSPopUpButton* rtQuality;
@property(strong) NSButton* rtDenoiser;
// The anti-aliasing row's note while ray tracing on a GPU with MetalFX's
// denoiser: the denoiser replaces it (rayTracingChanged:).
@property(strong) NSTextField* denoiseNote;
@property(strong) NSGridView* generalGrid;
@property BOOL denoiser;
@property(strong) NSPopUpButton* fov;
@property(strong) NSPopUpButton* bloom;
@property(strong) NSButton* fastLoading;
@property(strong) NSButton* stunPunch;
@property(strong) NSButton* executions;
@property(strong) NSMutableArray<NSButton*>* fixes;
@property(strong) NSMutableArray<NSPopUpButton*>* shaderChoices;
@property(strong) NSGridView* advGrid;
@property(strong) NSSearchField* fixSearch;
@property(strong) NSButton* modifiedOnly;
@property(strong) NSTextField* fixCountLabel;
@property(strong) NSButton* resetAdvanced;
@property(strong) NSButton* diagnosticsButton;
@property(strong) GtaivModsSheet* modsSheet;
@property BOOL raysSupported;
@property(strong) NSButton* skip;
@property(strong) NSButton* play;
@property(strong) NSTextField* preparing;
@property(strong) NSProgressIndicator* shaderProgress;
@property(strong) NSButton* shaderAction;
@property(strong) NSStackView* shaderRow;
@property(strong) LpmShaderPreparation* shaderPrep;
@property BOOL shaderAutoStarted;
@property(strong) NSTextField* savesSyncNote;
@property(strong) NSStackView* stack;
@property(strong) GtaivAchievementsTab* achievementsTab;
@property(strong) NSButton* netLan;
@property(strong) NSTextField* netName;
@property(strong) NSTextField* netHosts;
@property(copy) NSString* folder;
@property NSModalResponse response;
@end

// A document view laid out from the top (the Advanced tab scrolls).
@interface GtaivFlippedView : NSView
@end
@implementation GtaivFlippedView
- (BOOL)isFlipped {
  return YES;
}
@end

@implementation GtaivLauncher {
  std::vector<NSGridRow*> _advHeaderRows;
  std::vector<NSGridRow*> _fixRows;
  NSGridRow* _bloomRow;
  NSGridRow* _rayTracingRow;
  NSGridRow* _rtQualityRow;
  NSGridRow* _rtDenoiserRow;
  NSGridRow* _rayNoteRow;
  BOOL _applyingPreset;
}

// The window's width; notes wrap within the grid's second column.
constexpr CGFloat kWindowWidth = 760, kNoteWidth = 520;

- (NSTextField*)label:(NSString*)text {
  NSTextField* t = [NSTextField labelWithString:text];
  t.alignment = NSTextAlignmentRight;
  return t;
}

- (NSPopUpButton*)popup:(NSArray<NSString*>*)items selected:(NSInteger)i {
  NSPopUpButton* p = [[NSPopUpButton alloc] initWithFrame:NSZeroRect pullsDown:NO];
  [p addItemsWithTitles:items];
  [p selectItemAtIndex:i];
  return p;
}

- (void)build:(NSUserDefaults*)d {
  self.window = [[NSWindow alloc]
      initWithContentRect:NSMakeRect(0, 0, kWindowWidth, 620)
                styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskClosable | NSWindowStyleMaskResizable
                  backing:NSBackingStoreBuffered
                    defer:NO];
  self.window.title = @"Liberty Pro Max";
  self.window.releasedWhenClosed = NO;
  self.window.delegate = self;
  self.window.minSize = NSMakeSize(kWindowWidth, 500);
  self.window.maxSize = NSMakeSize(kWindowWidth, CGFLOAT_MAX);

  NSTextField* title = [NSTextField labelWithString:@"Liberty Pro Max"];
  title.font = [NSFont systemFontOfSize:22 weight:NSFontWeightBold];
  NSTextField* subtitle = [NSTextField labelWithString:@"Grand Theft Auto IV, running natively on your Mac"];
  subtitle.textColor = NSColor.secondaryLabelColor;

  self.folderField = [NSTextField labelWithString:@""];
  self.folderField.lineBreakMode = NSLineBreakByTruncatingMiddle;
  [self.folderField setContentCompressionResistancePriority:NSLayoutPriorityDefaultLow
                                             forOrientation:NSLayoutConstraintOrientationHorizontal];
  NSButton* choose = [NSButton buttonWithTitle:@"Choose…" target:self action:@selector(choose:)];
  NSStackView* folderRow = [NSStackView stackViewWithViews:@[ self.folderField, choose ]];

  const bool rays = recomp::gfx::RtSupportedHere();
  self.raysSupported = rays;
  NSMutableArray<NSString*>* presetTitles =
      [NSMutableArray arrayWithArray:@[ @"Custom", @"Max FPS", @"Balanced", @"Visuals" ]];
  if (rays) [presetTitles addObject:@"Visuals + Ray Tracing"];
  self.preset = [self popup:presetTitles selected:0];
  self.preset.target = self;
  self.preset.action = @selector(presetChanged:);

  self.display = [self popup:@[ @"Full screen", @"Window" ] selected:[d boolForKey:kWindowKey] ? 1 : 0];
  NSScreen* mainScr = NSScreen.mainScreen ?: NSScreen.screens.firstObject;
  NSString* scrInfo = @"";
  if (mainScr) {
    const CGFloat scale = mainScr.backingScaleFactor > 0 ? mainScr.backingScaleFactor : 1.0;
    const long pw = lround(mainScr.frame.size.width * scale);
    const long ph = lround(mainScr.frame.size.height * scale);
    const long hz = (long)mainScr.maximumFramesPerSecond;
    scrInfo = hz > 0 ? [NSString stringWithFormat:@"%ld×%ld · %ld Hz", pw, ph, hz]
                     : [NSString stringWithFormat:@"%ld×%ld", pw, ph];
  }
  self.displayInfo = [NSTextField labelWithString:scrInfo];
  self.displayInfo.textColor = NSColor.secondaryLabelColor;
  self.displayInfo.font = [NSFont systemFontOfSize:NSFont.smallSystemFontSize];
  NSStackView* displayRow = [NSStackView stackViewWithViews:@[ self.display, self.displayInfo ]];
  displayRow.alignment = NSLayoutAttributeCenterY;
  displayRow.spacing = 10;

  self.vsync = [self popup:@[ @"As set in the game", @"On", @"Off" ]
                  selected:std::clamp<NSInteger>([d integerForKey:kVsyncKey], 0, 2)];
  self.vsync.target = self;
  self.vsync.action = @selector(generalOptionChanged:);
  const int limitNow = MacFrameLimit(d);
  self.frameLimit = [self popup:@[
    @"Off", @"30 fps", @"40 fps", @"45 fps", @"50 fps", @"60 fps", @"72 fps", @"90 fps", @"120 fps", @"144 fps",
    @"240 fps", @"Custom"
  ]
                       selected:MacFrameLimitIndex(limitNow)];
  self.frameLimit.target = self;
  self.frameLimit.action = @selector(generalOptionChanged:);
  const bool limitTyped = self.frameLimit.indexOfSelectedItem == kMacCustomLimitIndex;
  self.customLimit = [NSTextField textFieldWithString:@(limitTyped ? limitNow : CustomFps(d)).stringValue];
  self.customLimit.accessibilityLabel = @"Custom frame limit in fps";
  self.customLimit.toolTip =
      [NSString stringWithFormat:@"%d to %d frames a second", kCustomLimitMin, kCustomLimitMax];
  [self.customLimit.widthAnchor constraintEqualToConstant:56].active = YES;
  self.customLimit.hidden = !limitTyped;
  NSStackView* limitRow = [NSStackView stackViewWithViews:@[ self.frameLimit, self.customLimit ]];
  self.lowLatency = [NSButton checkboxWithTitle:@"Low-latency frame pacing (reduces input and audio lag)"
                                         target:self
                                         action:@selector(generalOptionChanged:)];
  self.lowLatency.state = [d boolForKey:kLowLatencyKey] ? NSControlStateValueOn : NSControlStateValueOff;
  self.language = [self popup:LauncherLanguageTitles() selected:LauncherLanguageIndex(d)];
  self.antialiasing = [self popup:@[
    @"Off", @"SMAA (light)", @"MetalFX (temporal)", @"TAA (temporal, light)", @"SMAA + MetalFX spatial (fast)"
  ]
                         selected:std::clamp<NSInteger>([d integerForKey:kAntiAliasingKey], 0, 4)];
  self.antialiasing.target = self;
  self.antialiasing.action = @selector(antialiasingChanged:);
  self.metalfxScale = [self popup:@[ @"Native (100%)", @"Quality (67%)", @"Balanced (58%)", @"Performance (50%)" ]
                         selected:std::clamp<NSInteger>([d integerForKey:kMetalFXScaleKey], 0, 3)];
  self.metalfxScale.target = self;
  self.metalfxScale.action = @selector(generalOptionChanged:);
  self.drsTarget = [self popup:@[ @"Off", @"Target 60 fps", @"Target 120 fps" ]
                      selected:std::clamp<NSInteger>([d integerForKey:kDrsTargetKey], 0, 2)];
  self.drsTarget.target = self;
  self.drsTarget.action = @selector(generalOptionChanged:);
  self.frameGenSupported = recomp::gfx::FrameGenSupportedHere();
  self.frameGen = [NSButton checkboxWithTitle:@"MetalFX frame generation (interpolates extra frames; keeps HUD sharp)"
                                       target:self
                                       action:@selector(generalOptionChanged:)];
  self.frameGen.state = (self.frameGenSupported && [d boolForKey:kFrameGenKey]) ? NSControlStateValueOn : NSControlStateValueOff;
  self.sharpening = [self popup:@[ @"Off", @"Low", @"Medium", @"High" ]
                       selected:std::clamp<NSInteger>([d integerForKey:kTaaSharpeningKey], 0, 3)];
  self.sharpening.target = self;
  self.sharpening.action = @selector(generalOptionChanged:);
  [self antialiasingChanged:nil];
  self.consoleGamma = [self popup:@[ @"Off", @"Xbox 360", @"PS3" ]
                         selected:std::clamp<NSInteger>([d integerForKey:kConsoleGammaKey], 0, 2)];
  self.colourFilter = [self popup:@[ @"Game's", @"Natural (neutral)", @"Cool (less yellow)" ]
                         selected:std::clamp<NSInteger>([d integerForKey:kColourFilterKey], 0, 2)];
  self.hdr = [self popup:@[ @"Off", @"Subtle", @"Balanced", @"Vivid" ]
                selected:std::clamp<NSInteger>([d integerForKey:kHdrKey], 0, 3)];
  NSTextField* hdrNote = [NSTextField
      wrappingLabelWithString:@"Auto HDR: lights, sky and reflections lifted into an HDR display's extra "
                      @"brightness (MacBook Pro, Pro Display XDR); shadows and middle tones stay as they are, "
                      @"and with TAA or MetalFX the HUD too."];
  hdrNote.textColor = NSColor.secondaryLabelColor;
  hdrNote.font = [NSFont systemFontOfSize:NSFont.smallSystemFontSize];
  NSTextField* aaNote = [NSTextField
      wrappingLabelWithString:@"SMAA smooths edges cheaply. TAA also steadies wires, fences and leaves at little cost; "
                      @"MetalFX does it best and, below native resolution, also raises the frame rate. "
                      @"SMAA + MetalFX spatial upscales without history: the fastest below native resolution."];
  aaNote.textColor = NSColor.secondaryLabelColor;
  aaNote.font = [NSFont systemFontOfSize:NSFont.smallSystemFontSize];
  self.hud = [NSButton checkboxWithTitle:@"Show the performance overlay (frame rate, frame times)"
                                  target:nil
                                  action:nil];
  self.hud.state = [d boolForKey:kHudKey] ? NSControlStateValueOn : NSControlStateValueOff;

  self.skipIntro = [NSButton checkboxWithTitle:@"Skip the logo and legal screens" target:nil action:nil];
  self.skipIntro.state = [d boolForKey:kSkipIntroKey] ? NSControlStateValueOn : NSControlStateValueOff;
  // macOS keeps a full screen Space below a display's notch; a borderless
  // window covers it all. (Shown only with a notch, below.)
  self.overNotch = [NSButton checkboxWithTitle:@"Use the whole screen, behind the notch" target:nil action:nil];
  self.overNotch.state = [d boolForKey:kOverNotchKey] ? NSControlStateValueOn : NSControlStateValueOff;
  self.continueSave = [NSButton checkboxWithTitle:@"Continue from the last save (no main menu)"
                                          target:nil
                                          action:nil];
  self.continueSave.state = [d boolForKey:kContinueKey] ? NSControlStateValueOn : NSControlStateValueOff;

  // The player's mods (mods.cpp).
  self.mods = [NSButton checkboxWithTitle:@"Load mods" target:nil action:nil];
  self.mods.state = [d boolForKey:kModsKey] ? NSControlStateValueOn : NSControlStateValueOff;
  NSButton* modsFolder = [NSButton buttonWithTitle:@"Open Mods Folder" target:self action:@selector(openMods:)];
  NSButton* manageMods = [NSButton buttonWithTitle:@"Manage Mods…" target:self action:@selector(manageMods:)];
  NSStackView* modsRow = [NSStackView stackViewWithViews:@[ modsFolder, manageMods ]];
  self.modsNote = [NSTextField
      wrappingLabelWithString:@"Each folder there is a mod: its files replace the game's at the same path. "
                               "Your game folder is not changed."];
  self.modsNote.textColor = NSColor.secondaryLabelColor;
  self.modsNote.font = [NSFont systemFontOfSize:NSFont.smallSystemFontSize];
  // The folder the game reads its saves from (SGTA400 to SGTA414), backups, log & diagnostics.
  NSButton* savesFolder = [NSButton buttonWithTitle:@"Open Saves Folder" target:self action:@selector(openSaves:)];
  NSButton* saveBackups = [NSButton buttonWithTitle:@"Open Save Backups" target:self action:@selector(openSaveBackups:)];
  NSButton* revealLog = [NSButton buttonWithTitle:@"Reveal Log" target:self action:@selector(revealLog:)];
  self.diagnosticsButton = [NSButton buttonWithTitle:@"Copy Diagnostics" target:self action:@selector(copyDiagnostics:)];
  NSStackView* savesRow = [NSStackView stackViewWithViews:@[ savesFolder, saveBackups ]];
  NSStackView* toolsRow = [NSStackView stackViewWithViews:@[ revealLog, self.diagnosticsButton ]];
  self.savesSyncNote = [NSTextField wrappingLabelWithString:@""];
  self.savesSyncNote.textColor = NSColor.secondaryLabelColor;
  self.savesSyncNote.font = [NSFont systemFontOfSize:NSFont.smallSystemFontSize];
  self.savesSyncNote.preferredMaxLayoutWidth = kNoteWidth;

  self.denoiseNote = [NSTextField labelWithString:@"Ray tracing uses MetalFX's denoiser & upscaler at the MetalFX resolution below."];
  self.denoiseNote.textColor = NSColor.secondaryLabelColor;
  self.denoiseNote.font = [NSFont systemFontOfSize:NSFont.smallSystemFontSize];
  NSGridView* grid = [NSGridView gridViewWithViews:@[
    @[ [self label:@"Game folder:"], folderRow ],
    @[ [self label:@"Preset:"], self.preset ],
    @[ [self label:@"Display:"], displayRow ],
    @[ NSGridCell.emptyContentView, self.overNotch ],
    @[ [self label:@"Vertical sync:"], self.vsync ],
    @[ [self label:@"Frame limit:"], limitRow ],
    @[ NSGridCell.emptyContentView, self.lowLatency ],
    @[ [self label:@"Anti-aliasing:"], self.antialiasing ],
    @[ NSGridCell.emptyContentView, self.denoiseNote ],
    @[ [self label:@"MetalFX resolution:"], self.metalfxScale ],
    @[ [self label:@"Dynamic resolution:"], self.drsTarget ],
    @[ NSGridCell.emptyContentView, self.frameGen ],
    @[ NSGridCell.emptyContentView, aaNote ],
    @[ [self label:@"Sharpening:"], self.sharpening ],
    @[ [self label:@"Console gamma:"], self.consoleGamma ],
    @[ [self label:@"Colour:"], self.colourFilter ],
    @[ [self label:@"HDR:"], self.hdr ],
    @[ NSGridCell.emptyContentView, hdrNote ],
    @[ NSGridCell.emptyContentView, self.hud ],
    @[ [self label:@"Start:"], self.skipIntro ],
    @[ NSGridCell.emptyContentView, self.continueSave ],
    @[ [self label:@"Language:"], self.language ],
    @[ [self label:@"Mods:"], self.mods ],
    @[ NSGridCell.emptyContentView, modsRow ],
    @[ NSGridCell.emptyContentView, self.modsNote ],
    @[ [self label:@"Saves:"], savesRow ],
    @[ NSGridCell.emptyContentView, self.savesSyncNote ],
    @[ [self label:@"Diagnostics:"], toolsRow ],
  ]];
  grid.rowSpacing = 8;
  BOOL notch = NO;
  for (NSScreen* s in NSScreen.screens) notch = notch || s.safeAreaInsets.top > 0;
  [grid cellForView:self.overNotch].row.hidden = !notch;
  [grid cellForView:self.frameGen].row.hidden = !self.frameGenSupported;
  grid.columnSpacing = 10;
  [grid columnAtIndex:0].xPlacement = NSGridCellPlacementTrailing;
  grid.rowAlignment = NSGridRowAlignmentFirstBaseline;

  // Advanced: the port's improvements, each on its own.
  self.shadows = [self popup:@[ @"As in the game", @"High (twice the resolution)" ]
                    selected:std::clamp<NSInteger>([d integerForKey:kShadowsKey], 0, 1)];
  self.shadows.target = self;
  self.shadows.action = @selector(advancedOptionChanged:);
  NSTextField* shadowNote = [NSTextField labelWithString:@"Sharper shadow edges; about 3 ms of GPU time a frame."];
  self.reflections = [self popup:@[ @"As in the game", @"High (twice the resolution)" ]
                        selected:std::clamp<NSInteger>([d integerForKey:kReflectionsKey], 0, 1)];
  self.reflections.target = self;
  self.reflections.action = @selector(advancedOptionChanged:);
  NSTextField* reflNote = [NSTextField labelWithString:@"Sharper reflections on water and cars."];
  // (Shown only where the GPU traces rays in hardware, below.)
  self.rayTracing = [self popup:@[ @"Off", @"Shadows", @"Shadows and reflections" ] selected:RayTracingIndex(d)];
  self.rtQuality = [self popup:@[ @"Performance (faster, no RT fog/bounce)", @"Balanced (default)", @"Quality (adds RT ambient occlusion)" ]
                      selected:std::clamp<NSInteger>([d integerForKey:kRtQualityKey], 0, 2)];
  self.rtQuality.target = self;
  self.rtQuality.action = @selector(advancedOptionChanged:);
  self.rtDenoiser = [NSButton checkboxWithTitle:@"MetalFX temporal ray denoiser + upscaler (uses MetalFX resolution)"
                                         target:self
                                         action:@selector(rayTracingChanged:)];
  self.rtDenoiser.state = [d boolForKey:kRtDenoiseKey] ? NSControlStateValueOn : NSControlStateValueOff;
  NSTextField* rayNote = [NSTextField
      wrappingLabelWithString:@"Shadows: sun, street-light and headlight shadows traced by the GPU. Shadows and "
                              @"reflections: also reflections on wet streets, windows and car glass. "
                              @"Experimental and heavy: off by default, shown on Macs whose GPU traces rays "
                              @"(M3 and newer); best with TAA."];
  self.fov = [self popup:@[ @"As in the game", @"+5°", @"+10°", @"+15°", @"+20°" ]
                selected:std::clamp<NSInteger>([d integerForKey:kFovKey], 0, 4)];
  self.fov.target = self;
  self.fov.action = @selector(advancedOptionChanged:);
  NSTextField* fovNote = [NSTextField labelWithString:@"A wider view for wide and ultrawide screens."];
  self.fastLoading = [NSButton checkboxWithTitle:@"Fast loading" target:self action:@selector(advancedOptionChanged:)];
  self.fastLoading.state = [d boolForKey:kFastLoadingKey] ? NSControlStateValueOn : NSControlStateValueOff;
  NSTextField* loadNote = [NSTextField labelWithString:@"No idle waits while loading screens are up."];
  self.stunPunch = [NSButton checkboxWithTitle:@"Stun punch on anyone" target:self action:@selector(advancedOptionChanged:)];
  self.stunPunch.state = [d boolForKey:kStunPunchKey] ? NSControlStateValueOn : NSControlStateValueOff;
  self.executions = [NSButton checkboxWithTitle:@"Executions on anyone" target:self action:@selector(advancedOptionChanged:)];
  self.executions.state = [d boolForKey:kExecutionsKey] ? NSControlStateValueOn : NSControlStateValueOff;
  NSTextField* meleeNote = [NSTextField
      wrappingLabelWithString:@"Moves the game keeps for a few missions: sneak up unarmed (or with a pistol), lock on, attack."];
  // Under the episodes' option, only for a game folder with an episode's
  // folder the game will not take (showFolder).
  self.episodesNote = [NSTextField wrappingLabelWithString:@""];
  for (NSTextField* n : @[ aaNote, hdrNote, self.modsNote, meleeNote, self.episodesNote, rayNote ]) n.preferredMaxLayoutWidth = kNoteWidth;
  for (NSTextField* n : @[ shadowNote, reflNote, rayNote, fovNote, loadNote, meleeNote, self.episodesNote ]) {
    n.textColor = NSColor.secondaryLabelColor;
    n.font = [NSFont systemFontOfSize:NSFont.smallSystemFontSize];
  }
  NSMutableArray<NSArray<NSView*>*>* rows = [NSMutableArray arrayWithArray:@[
    @[ [self label:@"Shadows:"], self.shadows ],
    @[ NSGridCell.emptyContentView, shadowNote ],
    @[ [self label:@"Reflections:"], self.reflections ],
    @[ NSGridCell.emptyContentView, reflNote ],
    @[ [self label:@"Ray tracing (experimental):"], self.rayTracing ],
    @[ [self label:@"Ray tracing quality:"], self.rtQuality ],
    @[ NSGridCell.emptyContentView, self.rtDenoiser ],
    @[ NSGridCell.emptyContentView, rayNote ],
    @[ [self label:@"Field of view:"], self.fov ],
    @[ NSGridCell.emptyContentView, fovNote ],
    @[ [self label:@"Loading:"], self.fastLoading ],
    @[ NSGridCell.emptyContentView, loadNote ],
    @[ [self label:@"Combat:"], self.stunPunch ],
    @[ NSGridCell.emptyContentView, self.executions ],
    @[ NSGridCell.emptyContentView, meleeNote ],
  ]];
  self.shaderChoices = [NSMutableArray new];
  for (const ShaderChoice& sc : kShaderChoices) {
    NSPopUpButton* p = [self popup:sc.items
                          selected:std::clamp<NSInteger>([d integerForKey:sc.key], 0, NSInteger(sc.items.count) - 1)];
    [self.shaderChoices addObject:p];  // (not shown: FixShown)
  }
  // The fixes on the Advanced tab, the port's own additions on Extras.
  const NSUInteger headerRowCount = rows.count;
  self.fixes = [NSMutableArray new];
  NSMutableArray<NSArray<NSView*>*>* extraRows = [NSMutableArray new];
  BOOL fixesLabelled = NO;
  for (const Fix& f : kFixes) {
    NSButton* b = [NSButton checkboxWithTitle:f.title target:nil action:nil];
    b.state = [d boolForKey:f.key] ? NSControlStateValueOn : NSControlStateValueOff;
    [self.fixes addObject:b];
    if ([f.key isEqual:kBloomKey]) {
      self.bloom = [self popup:@[@"Off", @"On", @"Use in-game setting (Display)"] selected:BloomSelection(d)];
      self.bloom.target = self;
      self.bloom.action = @selector(advancedOptionChanged:);
      [rows addObject:@[[self label:@"Bloom:"], self.bloom]];
      continue;
    }
    if (f.extra) {
      // The tab's width: longer titles wrap rather than end in "...".
      b.lineBreakMode = NSLineBreakByWordWrapping;
      [b.widthAnchor constraintLessThanOrEqualToConstant:kWindowWidth - 100].active = YES;
      [extraRows addObject:@[ b ]];
      if ([f.key isEqualToString:@"Achievements"]) {
        NSTextField* where = [NSTextField wrappingLabelWithString:
            @"The list and the toast style are on the Achievements tab."];
        where.textColor = NSColor.secondaryLabelColor;
        where.font = [NSFont systemFontOfSize:NSFont.smallSystemFontSize];
        where.preferredMaxLayoutWidth = kNoteWidth;
        [extraRows addObject:@[ where ]];
      }
      if ([f.key isEqualToString:@"Episodes"]) [extraRows addObject:@[ self.episodesNote ]];
    } else if (AdvancedFixShown(f)) {
      b.target = self;
      b.action = @selector(advancedOptionChanged:);
      [rows addObject:@[ fixesLabelled ? NSGridCell.emptyContentView : [self label:@"Fixes:"], b ]];
      fixesLabelled = YES;
    }
  }
  NSGridView* extras = [NSGridView gridViewWithViews:extraRows];
  extras.rowSpacing = 10;
  // The note is indented under its checkbox.
  NSGridCell* noteCell = [extras cellForView:self.episodesNote];
  self.episodesNoteRow = noteCell.row;
  noteCell.xPlacement = NSGridCellPlacementNone;
  noteCell.customPlacementConstraints =
      @[ [self.episodesNote.leadingAnchor constraintEqualToAnchor:extras.leadingAnchor constant:20] ];
  NSGridView* adv = [NSGridView gridViewWithViews:rows];
  self.advGrid = adv;
  adv.rowSpacing = 10;
  adv.columnSpacing = 10;
  [adv columnAtIndex:0].xPlacement = NSGridCellPlacementTrailing;
  adv.rowAlignment = NSGridRowAlignmentFirstBaseline;
  self.denoiser = rays && recomp::gfx::RtDenoiseSupported(MTLCreateSystemDefaultDevice());
  _rayTracingRow = [adv cellForView:self.rayTracing].row;
  _rtQualityRow = [adv cellForView:self.rtQuality].row;
  _rtDenoiserRow = [adv cellForView:self.rtDenoiser].row;
  _rayNoteRow = [adv cellForView:rayNote].row;
  _rayTracingRow.hidden = !rays;
  _rtQualityRow.hidden = !rays;
  _rtDenoiserRow.hidden = !self.denoiser;
  _rayNoteRow.hidden = !rays;
  _advHeaderRows.clear();
  for (NSUInteger r = 0; r < headerRowCount; r++) _advHeaderRows.push_back([adv rowAtIndex:NSInteger(r)]);
  _bloomRow = self.bloom ? [adv cellForView:self.bloom].row : nil;
  _fixRows.assign(std::size(kFixes), nil);
  for (size_t i = 0; i < std::size(kFixes); i++) {
    if (!kFixes[i].extra && ![kFixes[i].key isEqual:kBloomKey] && AdvancedFixShown(kFixes[i]))
      _fixRows[i] = [adv cellForView:self.fixes[i]].row;
  }
  self.generalGrid = grid;
  self.rayTracing.target = self;
  self.rayTracing.action = @selector(rayTracingChanged:);
  [self rayTracingChanged:nil];

  // The Advanced grid scrolls: it outgrows the tab. A pinned filter/reset bar
  // sits above it so players can search the ~100 fixes and revert changes.
  self.fixSearch = [NSSearchField new];
  self.fixSearch.placeholderString = @"Filter fixes…";
  self.fixSearch.delegate = self;
  self.fixSearch.sendsSearchStringImmediately = YES;
  [self.fixSearch.widthAnchor constraintEqualToConstant:210].active = YES;
  self.modifiedOnly = [NSButton checkboxWithTitle:@"Modified only" target:self action:@selector(advancedOptionChanged:)];
  self.fixCountLabel = [NSTextField labelWithString:@""];
  self.fixCountLabel.font = [NSFont systemFontOfSize:NSFont.smallSystemFontSize];
  self.fixCountLabel.textColor = NSColor.secondaryLabelColor;
  self.resetAdvanced = [NSButton buttonWithTitle:@"Reset to Defaults…" target:self action:@selector(resetAdvanced:)];
  NSView* advSpacer = [NSView new];
  [advSpacer setContentHuggingPriority:NSLayoutPriorityDefaultLow forOrientation:NSLayoutConstraintOrientationHorizontal];
  NSStackView* advToolbar = [NSStackView stackViewWithViews:@[
    self.fixSearch, self.modifiedOnly, self.fixCountLabel, advSpacer, self.resetAdvanced,
  ]];
  advToolbar.spacing = 10;
  advToolbar.translatesAutoresizingMaskIntoConstraints = NO;

  NSScrollView* advScroll = [NSScrollView new];
  advScroll.hasVerticalScroller = YES;
  advScroll.drawsBackground = NO;
  advScroll.borderType = NSNoBorder;
  advScroll.translatesAutoresizingMaskIntoConstraints = NO;
  GtaivFlippedView* advDoc = [GtaivFlippedView new];
  adv.translatesAutoresizingMaskIntoConstraints = NO;
  [advDoc addSubview:adv];
  advDoc.translatesAutoresizingMaskIntoConstraints = NO;
  advScroll.documentView = advDoc;
  [NSLayoutConstraint activateConstraints:@[
    [adv.leadingAnchor constraintEqualToAnchor:advDoc.leadingAnchor],
    [adv.topAnchor constraintEqualToAnchor:advDoc.topAnchor],
    [adv.bottomAnchor constraintEqualToAnchor:advDoc.bottomAnchor constant:-14],
    [advDoc.widthAnchor constraintEqualToAnchor:advScroll.contentView.widthAnchor],
  ]];

  NSView* advContainer = [NSView new];
  [advContainer addSubview:advToolbar];
  [advContainer addSubview:advScroll];
  [NSLayoutConstraint activateConstraints:@[
    [advToolbar.leadingAnchor constraintEqualToAnchor:advContainer.leadingAnchor],
    [advToolbar.trailingAnchor constraintEqualToAnchor:advContainer.trailingAnchor constant:-10],
    [advToolbar.topAnchor constraintEqualToAnchor:advContainer.topAnchor],
    [advScroll.leadingAnchor constraintEqualToAnchor:advContainer.leadingAnchor],
    [advScroll.trailingAnchor constraintEqualToAnchor:advContainer.trailingAnchor],
    [advScroll.topAnchor constraintEqualToAnchor:advToolbar.bottomAnchor constant:10],
    [advScroll.bottomAnchor constraintEqualToAnchor:advContainer.bottomAnchor],
  ]];
  [self updateAdvancedFilter];

  self.achievementsTab = [GtaivAchievementsTab new];
  [self.achievementsTab buildWithDefaults:d];
  __weak GtaivAchievementsTab* achievementsPane = self.achievementsTab;
  [NSTimer scheduledTimerWithTimeInterval:1.0 repeats:YES block:^(NSTimer*) {
    [achievementsPane refreshIfChanged];
  }];

  NSGridView* network = [self networkGrid:d];

  auto wrapScroll = [](NSView* inner) -> NSScrollView* {
    NSScrollView* scroll = [NSScrollView new];
    scroll.hasVerticalScroller = YES;
    scroll.drawsBackground = NO;
    scroll.borderType = NSNoBorder;
    scroll.translatesAutoresizingMaskIntoConstraints = NO;
    GtaivFlippedView* doc = [GtaivFlippedView new];
    inner.translatesAutoresizingMaskIntoConstraints = NO;
    [doc addSubview:inner];
    doc.translatesAutoresizingMaskIntoConstraints = NO;
    scroll.documentView = doc;
    [NSLayoutConstraint activateConstraints:@[
      [inner.leadingAnchor constraintEqualToAnchor:doc.leadingAnchor constant:14],
      [inner.trailingAnchor constraintLessThanOrEqualToAnchor:doc.trailingAnchor constant:-14],
      [inner.topAnchor constraintEqualToAnchor:doc.topAnchor constant:14],
      [inner.bottomAnchor constraintEqualToAnchor:doc.bottomAnchor constant:-14],
      [doc.widthAnchor constraintEqualToAnchor:scroll.contentView.widthAnchor],
    ]];
    return scroll;
  };
  NSScrollView* generalScroll = wrapScroll(grid);
  NSScrollView* extrasScroll = wrapScroll(extras);
  NSScrollView* networkScroll = wrapScroll(network);

  self.tabs = [NSTabView new];
  self.tabs.delegate = self;
  [self.tabs setContentHuggingPriority:NSLayoutPriorityDefaultLow
                        forOrientation:NSLayoutConstraintOrientationVertical];
  [self.tabs setContentCompressionResistancePriority:NSLayoutPriorityDefaultLow
                                      forOrientation:NSLayoutConstraintOrientationVertical];
  for (NSArray* tab in @[ @[ @"General", generalScroll ], @[ @"Extras", extrasScroll ],
                          @[ @"Achievements", self.achievementsTab.view ], @[ @"Network", networkScroll ],
                          @[ @"Advanced", advContainer ] ]) {
    NSTabViewItem* item = [[NSTabViewItem alloc] initWithIdentifier:tab[0]];
    item.label = tab[0];
    NSView* page = [NSView new];
    NSView* g = tab[1];
    g.translatesAutoresizingMaskIntoConstraints = NO;
    [page addSubview:g];
    const BOOL inset = (g == advContainer || g == self.achievementsTab.view);
    [NSLayoutConstraint activateConstraints:@[
      [g.leadingAnchor constraintEqualToAnchor:page.leadingAnchor constant:inset ? 14 : 0],
      [g.topAnchor constraintEqualToAnchor:page.topAnchor constant:inset ? 14 : 0],
      [g.trailingAnchor constraintEqualToAnchor:page.trailingAnchor constant:inset ? -4 : 0],
      [g.bottomAnchor constraintEqualToAnchor:page.bottomAnchor constant:inset ? -4 : 0],
    ]];
    item.view = page;
    [self.tabs addTabViewItem:item];
  }

  self.problem = [NSTextField labelWithString:@""];
  self.problem.textColor = NSColor.systemRedColor;

  self.skip = [NSButton checkboxWithTitle:@"Skip this window next time (hold Option at launch to see it again)"
                                   target:nil
                                   action:nil];
  self.skip.state = [d boolForKey:kSkipKey] ? NSControlStateValueOn : NSControlStateValueOff;

  NSButton* quit = [NSButton buttonWithTitle:@"Quit" target:self action:@selector(quit:)];
  quit.keyEquivalent = @"\e";
  self.play = [NSButton buttonWithTitle:@"Play" target:self action:@selector(play:)];
  self.play.keyEquivalent = @"\r";
  NSView* spacer = [NSView new];
  [spacer setContentHuggingPriority:NSLayoutPriorityDefaultLow forOrientation:NSLayoutConstraintOrientationHorizontal];
  NSStackView* buttons = [NSStackView stackViewWithViews:@[ spacer, quit, self.play ]];

  // The shaders being prepared (LpmShaderPreparation), shown when work is
  // running or remaining pipelines can be compiled manually.
  self.preparing = [NSTextField labelWithString:@""];
  self.preparing.textColor = NSColor.secondaryLabelColor;
  self.preparing.font = [NSFont systemFontOfSize:NSFont.smallSystemFontSize];
  self.preparing.lineBreakMode = NSLineBreakByTruncatingTail;
  [self.preparing setContentCompressionResistancePriority:NSLayoutPriorityDefaultLow
                                           forOrientation:NSLayoutConstraintOrientationHorizontal];
  self.shaderProgress = [NSProgressIndicator new];
  self.shaderProgress.indeterminate = NO;
  self.shaderProgress.minValue = 0;
  self.shaderProgress.maxValue = 1;
  self.shaderProgress.controlSize = NSControlSizeSmall;
  [self.shaderProgress.widthAnchor constraintEqualToConstant:140].active = YES;
  self.shaderAction = [NSButton buttonWithTitle:@"Stop" target:self action:@selector(shaderActionClicked:)];
  self.shaderAction.controlSize = NSControlSizeSmall;
  NSView* shaderSpacer = [NSView new];
  [shaderSpacer setContentHuggingPriority:NSLayoutPriorityDefaultLow
                           forOrientation:NSLayoutConstraintOrientationHorizontal];
  self.shaderRow = [NSStackView stackViewWithViews:@[ self.preparing, shaderSpacer, self.shaderProgress, self.shaderAction ]];
  self.shaderRow.alignment = NSLayoutAttributeCenterY;
  self.shaderRow.spacing = 10;
  self.shaderRow.hidden = YES;

  NSStackView* all = [NSStackView
      stackViewWithViews:@[ title, subtitle, self.tabs, self.problem, self.skip, buttons, self.shaderRow ]];
  self.stack = all;
  all.orientation = NSUserInterfaceLayoutOrientationVertical;
  all.alignment = NSLayoutAttributeLeading;
  all.spacing = 12;
  [all setCustomSpacing:4 afterView:title];
  [all setCustomSpacing:14 afterView:subtitle];
  all.edgeInsets = NSEdgeInsetsMake(18, 24, 18, 24);
  all.translatesAutoresizingMaskIntoConstraints = NO;
  NSView* content = self.window.contentView;
  [content addSubview:all];
  [NSLayoutConstraint activateConstraints:@[
    [all.leadingAnchor constraintEqualToAnchor:content.leadingAnchor],
    [all.trailingAnchor constraintEqualToAnchor:content.trailingAnchor],
    [all.topAnchor constraintEqualToAnchor:content.topAnchor],
    [all.bottomAnchor constraintEqualToAnchor:content.bottomAnchor],
    [buttons.widthAnchor constraintEqualToAnchor:all.widthAnchor constant:-48],
    [self.shaderRow.widthAnchor constraintEqualToAnchor:all.widthAnchor constant:-48],
    [self.tabs.widthAnchor constraintEqualToAnchor:all.widthAnchor constant:-48],
    [self.tabs.heightAnchor constraintGreaterThanOrEqualToConstant:280],
    [all.widthAnchor constraintEqualToConstant:kWindowWidth],
    [self.folderField.widthAnchor constraintGreaterThanOrEqualToConstant:300],
  ]];
  [self showFolder];
  [self refreshModsNote];
  [self refreshSaveSyncNote];
  // Fit the General tab's content without ever exceeding the visible screen
  // height so the Play and Quit buttons at the bottom stay reachable on
  // compact laptop displays (tabs scroll smoothly when clamped).
  [self.window layoutIfNeeded];
  const CGFloat chromeH = all.fittingSize.height - self.tabs.frame.size.height;
  const CGFloat desiredContentH = chromeH + grid.fittingSize.height + 68;
  NSScreen* scr = self.window.screen ?: NSScreen.mainScreen;
  const NSRect vis = scr ? scr.visibleFrame : NSMakeRect(0, 0, 1280, 760);
  const CGFloat maxFrameH = std::max<CGFloat>(520, vis.size.height - 48);
  const CGFloat maxContentH =
      [self.window contentRectForFrameRect:NSMakeRect(0, 0, kWindowWidth, maxFrameH)].size.height;
  const CGFloat contentH = std::clamp<CGFloat>(desiredContentH, 500, maxContentH);
  [self.window setContentSize:NSMakeSize(kWindowWidth, contentH)];
  [self.window center];
}

// This Mac's IPv4 addresses for the Network tab: the LAN's first, then a
// VPN's (Tailscale's 100.64.0.0/10, ZeroTier and the like).
static NSString* OwnAddresses() {
  NSMutableArray<NSString*>* lan = [NSMutableArray new];
  NSMutableArray<NSString*>* vpn = [NSMutableArray new];
  ifaddrs* list = nullptr;
  if (getifaddrs(&list) == 0) {
    for (ifaddrs* i = list; i; i = i->ifa_next) {
      if (!i->ifa_addr || i->ifa_addr->sa_family != AF_INET) continue;
      if (!(i->ifa_flags & IFF_UP) || (i->ifa_flags & IFF_LOOPBACK)) continue;
      const in_addr a = reinterpret_cast<sockaddr_in*>(i->ifa_addr)->sin_addr;
      char s[INET_ADDRSTRLEN];
      if (!inet_ntop(AF_INET, &a, s, sizeof s)) continue;
      NSString* addr = @(s);
      const bool cgnat = (ntohl(a.s_addr) & 0xFFC00000u) == 0x64400000u;
      if (cgnat || strncmp(i->ifa_name, "en", 2)) {
        if (cgnat || !strncmp(i->ifa_name, "utun", 4) || !strncmp(i->ifa_name, "zt", 2) ||
            !strncmp(i->ifa_name, "feth", 4))
          if (![vpn containsObject:addr]) [vpn addObject:addr];
      } else if (![lan containsObject:addr]) {
        [lan addObject:addr];
      }
    }
    freeifaddrs(list);
  }
  NSMutableArray<NSString*>* parts = [NSMutableArray new];
  if (lan.count) [parts addObject:[NSString stringWithFormat:@"%@ (this network)", [lan componentsJoinedByString:@", "]]];
  if (vpn.count) [parts addObject:[NSString stringWithFormat:@"%@ (VPN)", [vpn componentsJoinedByString:@", "]]];
  return parts.count ? [parts componentsJoinedByString:@"\n"] : @"No network";
}

// The name the game gives the player when none is set (xlive.cpp's
// PlayerName): the host name, dashes as spaces, 15 letters at most.
static NSString* DefaultPlayerName() {
  char h[256] = {};
  gethostname(h, sizeof h - 1);
  NSString* s = [[@(h) componentsSeparatedByString:@"."] firstObject] ?: @"";
  s = [[s stringByReplacingOccurrencesOfString:@"-" withString:@" "] stringByReplacingOccurrencesOfString:@"_"
                                                                                               withString:@" "];
  if (s.length > 15) s = [s substringToIndex:15];
  s = [s stringByTrimmingCharactersInSet:NSCharacterSet.whitespaceCharacterSet];
  return s.length ? s : @"Player";
}

// The Network tab: the multiplayer name and the hosts to join directly.
- (NSGridView*)networkGrid:(NSUserDefaults*)d {
  self.netLan = [NSButton checkboxWithTitle:@"LAN multiplayer" target:nil action:nil];
  self.netLan.state = [d boolForKey:kNetLanKey] ? NSControlStateValueOn : NSControlStateValueOff;
  self.netName = [NSTextField textFieldWithString:[d stringForKey:kNetNameKey] ?: @""];
  self.netName.placeholderString = DefaultPlayerName();
  self.netHosts = [NSTextField textFieldWithString:[d stringForKey:kNetHostsKey] ?: @""];
  self.netHosts.placeholderString = @"For example 100.101.102.103";
  for (NSTextField* f in @[ self.netName, self.netHosts ])
    [f.widthAnchor constraintEqualToConstant:320].active = YES;
  auto note = [](NSString* text) {
    NSTextField* t = [NSTextField wrappingLabelWithString:text];
    t.textColor = NSColor.secondaryLabelColor;
    t.font = [NSFont systemFontOfSize:NSFont.smallSystemFontSize];
    t.preferredMaxLayoutWidth = kNoteWidth;
    [t.widthAnchor constraintEqualToConstant:kNoteWidth].active = YES;
    return t;
  };
  NSTextField* nameNote = note(@"The name other players see, up to 15 letters. Empty: the one shown, from this Mac's name.");
  NSTextField* hostsNote = note(
      @"On the same Wi-Fi leave this empty: the phone's Multiplayer > Player Match > LAN finds the games "
      @"by itself. For a friend elsewhere, install Tailscale (or ZeroTier) on both Macs, then enter the "
      @"host's address there; separate several with commas. The host leaves it empty.");
  NSTextField* addresses = [NSTextField labelWithString:OwnAddresses()];
  addresses.selectable = YES;
  NSTextField* addrNote = note(@"Give the host's address to the players who join.");
  NSTextField* lanNote = note(@"Off: the game plays as an offline PC and opens no network port. "
                              @"Turn it on on every Mac that plays.");
  NSGridView* g = [NSGridView gridViewWithViews:@[
    @[ NSGridCell.emptyContentView, self.netLan ],
    @[ NSGridCell.emptyContentView, lanNote ],
    @[ [self label:@"Player name:"], self.netName ],
    @[ NSGridCell.emptyContentView, nameNote ],
    @[ [self label:@"Join host:"], self.netHosts ],
    @[ NSGridCell.emptyContentView, hostsNote ],
    @[ [self label:@"This Mac:"], addresses ],
    @[ NSGridCell.emptyContentView, addrNote ],
  ]];
  g.rowSpacing = 10;
  g.columnSpacing = 10;
  [g columnAtIndex:0].xPlacement = NSGridCellPlacementTrailing;
  g.rowAlignment = NSGridRowAlignmentFirstBaseline;
  return g;
}

// Ray tracing on a GPU with MetalFX's denoiser: the denoiser takes the
// anti-aliasing's place (the renderer replaces it), so its choices are off
// and the note says why.
- (void)rayTracingChanged:(id)sender {
  const BOOL rtOn = self.rayTracing.indexOfSelectedItem > 0;
  self.rtQuality.enabled = rtOn;
  self.rtDenoiser.enabled = rtOn && self.denoiser;
  const BOOL replaced = self.denoiser && rtOn && self.rtDenoiser.state == NSControlStateValueOn;
  // MetalFX temporal ray denoiser now upscales too, so keep MetalFX resolution
  // and Dynamic resolution enabled while only Anti-aliasing & Sharpening yield.
  self.antialiasing.enabled = !replaced;
  const NSInteger aa = self.antialiasing.indexOfSelectedItem;
  self.metalfxScale.enabled = replaced || aa == 2 || aa == 4;
  self.drsTarget.enabled = replaced || aa == 2;
  self.sharpening.enabled = !replaced && SharpeningApplies(aa);
  [self.generalGrid cellForView:self.denoiseNote].row.hidden = !replaced;
  if (!_applyingPreset && sender) [self.preset selectItemAtIndex:0];
  if (self.fixSearch) [self updateAdvancedFilter];
}

- (void)generalOptionChanged:(id)sender {
  if (sender == self.frameLimit) {
    self.customLimit.hidden = self.frameLimit.indexOfSelectedItem != kMacCustomLimitIndex;
    if (!self.customLimit.hidden) [self.window makeFirstResponder:self.customLimit];
  }
  if (!_applyingPreset) [self.preset selectItemAtIndex:0];
}

- (void)setFixKey:(NSString*)key state:(BOOL)on {
  for (size_t i = 0; i < std::size(kFixes); i++) {
    if ([kFixes[i].key isEqualToString:key] && i < self.fixes.count) {
      self.fixes[i].state = on ? NSControlStateValueOn : NSControlStateValueOff;
      break;
    }
  }
}

- (void)presetChanged:(id)sender {
  const NSInteger p = self.preset.indexOfSelectedItem;
  if (p <= 0) return;
  _applyingPreset = YES;
  switch (p) {
    case 1:  // Max FPS
      [self.vsync selectItemAtIndex:2];        // Off
      [self.frameLimit selectItemAtIndex:0];   // Off
      self.lowLatency.state = NSControlStateValueOn;
      [self.antialiasing selectItemAtIndex:4]; // SMAA + MetalFX spatial
      [self.metalfxScale selectItemAtIndex:3]; // Performance (50%)
      [self.sharpening selectItemAtIndex:2];   // Medium
      [self.shadows selectItemAtIndex:0];
      [self.reflections selectItemAtIndex:0];
      [self.rayTracing selectItemAtIndex:0];
      [self.rtQuality selectItemAtIndex:0];
      self.rtDenoiser.state = NSControlStateValueOff;
      [self setFixKey:@"ShadowReuse" state:YES];
      [self setFixKey:@"ReflectionCulling" state:YES];
      break;
    case 2:  // Balanced
      [self.vsync selectItemAtIndex:1];        // On
      [self.frameLimit selectItemAtIndex:0];   // Off
      self.lowLatency.state = NSControlStateValueOn;
      [self.antialiasing selectItemAtIndex:3]; // TAA
      [self.metalfxScale selectItemAtIndex:1]; // Quality (67%)
      [self.sharpening selectItemAtIndex:2];   // Medium
      [self.shadows selectItemAtIndex:0];
      [self.reflections selectItemAtIndex:0];
      [self.rayTracing selectItemAtIndex:0];
      [self.rtQuality selectItemAtIndex:1];
      self.rtDenoiser.state = NSControlStateValueOff;
      [self setFixKey:@"ShadowReuse" state:NO];
      [self setFixKey:@"ReflectionCulling" state:NO];
      break;
    case 3:  // Visuals
      [self.vsync selectItemAtIndex:1];        // On
      [self.frameLimit selectItemAtIndex:0];   // Off
      self.lowLatency.state = NSControlStateValueOn;
      [self.antialiasing selectItemAtIndex:2]; // MetalFX temporal
      [self.metalfxScale selectItemAtIndex:0]; // Native (100%)
      [self.sharpening selectItemAtIndex:2];   // Medium
      [self.shadows selectItemAtIndex:1];      // High
      [self.reflections selectItemAtIndex:1];  // High
      [self.rayTracing selectItemAtIndex:0];
      [self.rtQuality selectItemAtIndex:1];
      self.rtDenoiser.state = NSControlStateValueOff;
      [self setFixKey:@"ShadowReuse" state:NO];
      [self setFixKey:@"ReflectionCulling" state:NO];
      break;
    case 4:  // Visuals + Ray Tracing
      [self.vsync selectItemAtIndex:1];        // On
      [self.frameLimit selectItemAtIndex:0];   // Off
      self.lowLatency.state = NSControlStateValueOn;
      [self.antialiasing selectItemAtIndex:2]; // MetalFX temporal
      [self.metalfxScale selectItemAtIndex:1]; // Quality (67%)
      [self.sharpening selectItemAtIndex:2];   // Medium
      [self.shadows selectItemAtIndex:0];
      [self.reflections selectItemAtIndex:0];
      [self.rayTracing selectItemAtIndex:self.raysSupported ? 2 : 0];
      [self.rtQuality selectItemAtIndex:1];    // Balanced
      self.rtDenoiser.state = NSControlStateValueOff;
      [self setFixKey:@"ShadowReuse" state:NO];
      [self setFixKey:@"ReflectionCulling" state:NO];
      break;
    default: break;
  }
  self.customLimit.hidden = self.frameLimit.indexOfSelectedItem != kMacCustomLimitIndex;
  [self antialiasingChanged:nil];
  [self rayTracingChanged:nil];
  [self updateAdvancedFilter];
  _applyingPreset = NO;
}
// Shows or hides the shader preparation strip under the buttons, growing or
// shrinking the window slightly while keeping it strictly inside the screen's
// visible frame so the Play button never goes off-screen.
- (void)setShaderRowHidden:(BOOL)hide {
  if (self.shaderRow.hidden == hide) return;
  self.shaderRow.hidden = hide;
  [self.window layoutIfNeeded];
  NSScreen* scr = self.window.screen ?: NSScreen.mainScreen;
  const NSRect vis = scr ? scr.visibleFrame : NSMakeRect(0, 0, 1280, 760);
  const CGFloat maxFrameH = std::max<CGFloat>(520, vis.size.height - 48);
  NSRect frame = self.window.frame;
  const CGFloat delta = hide ? -30.0 : 30.0;
  NSRect next = frame;
  next.size.height = std::clamp<CGFloat>(frame.size.height + delta, 500, maxFrameH);
  next.origin.y = NSMaxY(frame) - next.size.height;
  if (next.origin.y < vis.origin.y + 8) next.origin.y = vis.origin.y + 8;
  [self.window setFrame:next display:YES];
}

- (void)showFolder {
  self.folderField.stringValue = self.folder.length ? self.folder.stringByAbbreviatingWithTildeInPath : @"Not chosen";
  NSString* problem = FolderProblem(GameFolder(self.folder));
  const bool ok = problem == nil;
  self.problem.stringValue = problem ?: @"";
  self.problem.hidden = ok;
  self.play.enabled = ok;
  NSString* note = EpisodesNote(self.folder);
  self.episodesNote.stringValue = note ?: @"";
  self.episodesNoteRow.hidden = note == nil;
}

- (void)choose:(id)sender {
  NSOpenPanel* panel = [NSOpenPanel openPanel];
  panel.canChooseDirectories = YES;
  panel.canChooseFiles = NO;
  panel.message = @"Choose the folder with GTAIV.exe";
  if (self.folder.length) panel.directoryURL = [NSURL fileURLWithPath:self.folder];
  if ([panel runModal] == NSModalResponseOK) {
    self.folder = panel.URL.path;
    [self showFolder];
  }
}

- (void)play:(id)sender {
  const NSInteger limitIndex = self.frameLimit.indexOfSelectedItem;
  const int limit = MacFrameLimitForMenuIndex(limitIndex, self.customLimit.stringValue);
  if (limitIndex == kMacCustomLimitIndex && !limit) {
    NSAlert* a = [NSAlert new];
    a.messageText = [NSString stringWithFormat:@"The custom frame limit is a whole number from %d to %d.",
                                               kCustomLimitMin, kCustomLimitMax];
    [a runModal];
    [self.window makeFirstResponder:self.customLimit];
    return;
  }
  NSUserDefaults* d = NSUserDefaults.standardUserDefaults;
  [d setObject:self.folder forKey:kFolderKey];
  Store(d, kWindowKey, @(self.display.indexOfSelectedItem == 1));
  Store(d, kOverNotchKey, @(self.overNotch.state == NSControlStateValueOn));
  Store(d, kVsyncKey, @(self.vsync.indexOfSelectedItem));
  Store(d, kFrameLimitKey, @(limit));
  if (limitIndex == kMacCustomLimitIndex) Store(d, kCustomFpsKey, @(limit));
  Store(d, kLowLatencyKey, @(self.lowLatency.state == NSControlStateValueOn));
  [d setObject:LauncherLanguageCode(self.language.indexOfSelectedItem) forKey:kGameLanguageKey];
  Store(d, kAntiAliasingKey, @(self.antialiasing.indexOfSelectedItem));
  Store(d, kMetalFXScaleKey, @(self.metalfxScale.indexOfSelectedItem));
  Store(d, kDrsTargetKey, @(self.drsTarget.indexOfSelectedItem));
  Store(d, kFrameGenKey, @(self.frameGenSupported && self.frameGen.state == NSControlStateValueOn));
  Store(d, kTaaSharpeningKey, @(self.sharpening.indexOfSelectedItem));
  Store(d, kConsoleGammaKey, @(self.consoleGamma.indexOfSelectedItem));
  Store(d, kColourFilterKey, @(self.colourFilter.indexOfSelectedItem));
  Store(d, kHdrKey, @(self.hdr.indexOfSelectedItem));
  Store(d, kHudKey, @(self.hud.state == NSControlStateValueOn));
  Store(d, kSkipIntroKey, @(self.skipIntro.state == NSControlStateValueOn));
  Store(d, kContinueKey, @(self.continueSave.state == NSControlStateValueOn));
  Store(d, kModsKey, @(self.mods.state == NSControlStateValueOn));
  Store(d, kNetLanKey, @(self.netLan.state == NSControlStateValueOn));
  for (NSArray* pair in @[ @[ self.netName, kNetNameKey ], @[ self.netHosts, kNetHostsKey ] ]) {
    NSString* v = [[pair[0] stringValue] stringByTrimmingCharactersInSet:NSCharacterSet.whitespaceAndNewlineCharacterSet];
    if (v.length) [d setObject:v forKey:pair[1]];
    else [d removeObjectForKey:pair[1]];
  }
  Store(d, kShadowsKey, @(self.shadows.indexOfSelectedItem));
  Store(d, kReflectionsKey, @(self.reflections.indexOfSelectedItem));
  Store(d, kRayTracingKey, @(self.rayTracing.indexOfSelectedItem));
  Store(d, kRtQualityKey, @(self.rtQuality.indexOfSelectedItem));
  Store(d, kRtDenoiseKey, @(self.rtDenoiser.state == NSControlStateValueOn));
  Store(d, kFovKey, @(self.fov.indexOfSelectedItem));
  Store(d, kFastLoadingKey, @(self.fastLoading.state == NSControlStateValueOn));
  Store(d, kStunPunchKey, @(self.stunPunch.state == NSControlStateValueOn));
  Store(d, kExecutionsKey, @(self.executions.state == NSControlStateValueOn));
  for (NSUInteger i = 0; i < self.fixes.count; i++)
    if (![kFixes[i].key isEqual:kBloomKey])
      Store(d, kFixes[i].key, @(self.fixes[i].state == NSControlStateValueOn));
  const NSInteger bloom = self.bloom.indexOfSelectedItem;
  Store(d, kBloomInGameKey, @(bloom == 2));
  if (bloom < 2) Store(d, kBloomKey, @(bloom == 1));
  if (self.achievementsTab.style)
    Store(d, kAchievementStyleKey, AchievementStyleKeys()[self.achievementsTab.style.indexOfSelectedItem]);
  if (self.achievementsTab.place)
    Store(d, kAchievementPositionKey, AchievementPositionKeys()[self.achievementsTab.place.indexOfSelectedItem]);
  for (NSUInteger i = 0; i < self.shaderChoices.count; i++)
    Store(d, kShaderChoices[i].key, @(self.shaderChoices[i].indexOfSelectedItem));
  Store(d, kSkipKey, @(self.skip.state == NSControlStateValueOn));
  [d synchronize];
  [self finishWithResponse:NSModalResponseOK];
}

// Sharpening follows TAA and MetalFX only: greyed with the others.
- (void)antialiasingChanged:(id)sender {
  const BOOL replaced = self.denoiser && self.rayTracing && self.rayTracing.indexOfSelectedItem > 0 &&
                        self.rtDenoiser.state == NSControlStateValueOn;
  const NSInteger aa = self.antialiasing.indexOfSelectedItem;
  self.metalfxScale.enabled = replaced || aa == 2 || aa == 4;
  self.drsTarget.enabled = replaced || aa == 2;
  self.sharpening.enabled = !replaced && SharpeningApplies(aa);
  if (!_applyingPreset && sender) [self.preset selectItemAtIndex:0];
}

- (void)tabView:(NSTabView*)tabView didSelectTabViewItem:(NSTabViewItem*)item {
  if ([item.identifier isEqual:@"Achievements"]) [self.achievementsTab reload];
}

- (void)openMods:(id)sender {
  [NSFileManager.defaultManager createDirectoryAtPath:ModsFolder() withIntermediateDirectories:YES
                                           attributes:nil error:nil];
  [NSWorkspace.sharedWorkspace openURL:[NSURL fileURLWithPath:ModsFolder()]];
}

- (void)refreshModsNote {
  const auto entries =
      gtaiv::mods::Resolve(ModsFolder().fileSystemRepresentation, ModsConfigFile().fileSystemRepresentation);
  const auto inspection = gtaiv::mods::Inspect(ModsFolder().fileSystemRepresentation, entries);
  self.modsNote.stringValue = [GtaivModsSheet summaryTextForInspection:inspection];
}

- (void)manageMods:(id)sender {
  self.modsSheet = [GtaivModsSheet new];
  __weak GtaivLauncher* weakSelf = self;
  self.modsSheet.onClose = ^{
    [weakSelf refreshModsNote];
    weakSelf.modsSheet = nil;
  };
  [self.modsSheet presentOnWindow:self.window];
}

// The saves' folder of the profile the game reads (save_paths.h), made if
// the game has not run yet.
- (void)openSaves:(id)sender {
  NSString* saves = [[DataFolder() stringByAppendingPathComponent:@(save_paths::kSavesRel)]
      stringByAppendingPathComponent:@(std::string(save_paths::kGameProfile).c_str())];
  [NSFileManager.defaultManager createDirectoryAtPath:saves withIntermediateDirectories:YES attributes:nil error:nil];
  [NSWorkspace.sharedWorkspace openURL:[NSURL fileURLWithPath:saves]];
}

- (void)revealLog:(id)sender {
  NSString* logPath = gtaiv::diagnostics::LogFilePath();
  if ([NSFileManager.defaultManager fileExistsAtPath:logPath]) {
    [NSWorkspace.sharedWorkspace activateFileViewerSelectingURLs:@[ [NSURL fileURLWithPath:logPath] ]];
  } else {
    [NSWorkspace.sharedWorkspace openURL:[NSURL fileURLWithPath:gtaiv::diagnostics::LogsDirectory()]];
  }
}

- (void)copyDiagnostics:(id)sender {
  NSString* version = [NSBundle.mainBundle objectForInfoDictionaryKey:@"CFBundleShortVersionString"] ?: @"dev";
  NSString* build = [NSBundle.mainBundle objectForInfoDictionaryKey:@"CFBundleVersion"];
  NSString* appVersion = build.length ? [NSString stringWithFormat:@"%@ (%@)", version, build] : version;

  char brand[128] = {};
  size_t brandLen = sizeof brand;
  if (sysctlbyname("machdep.cpu.brand_string", brand, &brandLen, nullptr, 0) != 0) brand[0] = '\0';
  const unsigned long long memGb = NSProcessInfo.processInfo.physicalMemory / (1024ULL * 1024ULL * 1024ULL);
  NSString* hw = brand[0] ? [NSString stringWithFormat:@"%s (%llu GB RAM)", brand, memGb]
                          : [NSString stringWithFormat:@"Apple silicon (%llu GB RAM)", memGb];

  NSString* logPath = gtaiv::diagnostics::LogFilePath();
  NSString* logContent = [NSString stringWithContentsOfFile:logPath encoding:NSUTF8StringEncoding error:nil];

  gtaiv::diagnostics::ReportInput in;
  in.appVersion = appVersion;
  in.osVersion = NSProcessInfo.processInfo.operatingSystemVersionString;
  in.hardware = hw;
  in.gameStatus = HasGame(self.folder) ? @"ready" : (FolderProblem(GameFolder(self.folder)) ?: @"not ready");
  in.modifiedOptions = ModifiedOptionSummaries(NSUserDefaults.standardUserDefaults);
  in.modsSummary = self.modsNote.stringValue;
  in.logTail = gtaiv::diagnostics::TailLines(logContent, 80);
  in.homeDirectory = NSHomeDirectory();

  NSString* report = gtaiv::diagnostics::FormatReport(in);
  NSPasteboard* pb = NSPasteboard.generalPasteboard;
  [pb clearContents];
  [pb setString:report forType:NSPasteboardTypeString];

  self.diagnosticsButton.title = @"Copied";
  __weak NSButton* button = self.diagnosticsButton;
  dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 1500 * NSEC_PER_MSEC), dispatch_get_main_queue(), ^{
    button.title = @"Copy Diagnostics";
  });
}

- (void)controlTextDidChange:(NSNotification*)notification {
  if (notification.object == self.fixSearch) [self updateAdvancedFilter];
}

- (void)advancedOptionChanged:(id)sender {
  if (!_applyingPreset && sender) [self.preset selectItemAtIndex:0];
  [self updateAdvancedFilter];
}

- (void)updateAdvancedFilter {
  NSString* query = self.fixSearch.stringValue ?: @"";
  NSString* trimmed = [query stringByTrimmingCharactersInSet:NSCharacterSet.whitespaceAndNewlineCharacterSet];
  const BOOL onlyMod = self.modifiedOnly.state == NSControlStateValueOn;
  const BOOL filtering = trimmed.length > 0 || onlyMod;

  for (NSGridRow* row : _advHeaderRows) {
    if (row == _rayTracingRow || row == _rtQualityRow || row == _rayNoteRow)
      row.hidden = !self.raysSupported || filtering;
    else if (row == _rtDenoiserRow)
      row.hidden = !self.denoiser || filtering;
    else
      row.hidden = filtering;
  }

  const BOOL bloomModified = self.bloom && self.bloom.indexOfSelectedItem != 1;
  if (_bloomRow) {
    const BOOL bloomMatches =
        !trimmed.length || [@"Bloom" rangeOfString:trimmed options:NSCaseInsensitiveSearch].location != NSNotFound;
    _bloomRow.hidden = !(bloomMatches && (!onlyMod || bloomModified));
  }

  NSFont* normalFont = [NSFont systemFontOfSize:NSFont.systemFontSize];
  NSFont* boldFont = [NSFont boldSystemFontOfSize:NSFont.systemFontSize];
  NSUInteger totalFixes = 0, shownFixes = 0, modifiedFixes = 0;
  for (size_t i = 0; i < std::size(kFixes); i++) {
    NSGridRow* row = _fixRows[i];
    if (!row) continue;
    totalFixes++;
    NSButton* b = self.fixes[i];
    const BOOL isOn = b.state == NSControlStateValueOn;
    const BOOL isMod = isOn != kFixes[i].on;
    b.font = isMod ? boldFont : normalFont;
    if (isMod) modifiedFixes++;
    const BOOL matches = FixMatchesSearch(kFixes[i], query) && (!onlyMod || isMod);
    row.hidden = !matches;
    if (matches) shownFixes++;
  }

  const BOOL anyAdvModified =
      modifiedFixes > 0 || bloomModified || self.shadows.indexOfSelectedItem != 0 ||
      self.reflections.indexOfSelectedItem != 0 || self.rayTracing.indexOfSelectedItem != 0 ||
      self.rtQuality.indexOfSelectedItem != 1 || self.rtDenoiser.state != NSControlStateValueOff ||
      self.fov.indexOfSelectedItem != 0 || self.fastLoading.state != NSControlStateValueOn ||
      self.stunPunch.state != NSControlStateValueOn || self.executions.state != NSControlStateValueOn;
  self.resetAdvanced.enabled = anyAdvModified;

  if (filtering) {
    self.fixCountLabel.stringValue =
        [NSString stringWithFormat:@"%lu of %lu fixes · %lu modified", (unsigned long)shownFixes,
                                   (unsigned long)totalFixes, (unsigned long)modifiedFixes];
  } else if (modifiedFixes > 0) {
    self.fixCountLabel.stringValue =
        [NSString stringWithFormat:@"%lu fixes · %lu modified", (unsigned long)totalFixes,
                                   (unsigned long)modifiedFixes];
  } else {
    self.fixCountLabel.stringValue = [NSString stringWithFormat:@"%lu fixes", (unsigned long)totalFixes];
  }
}

- (void)resetAdvanced:(id)sender {
  NSAlert* alert = [NSAlert new];
  alert.messageText = @"Reset Advanced options and fixes to defaults?";
  alert.informativeText = @"General settings, Extras, Network, Achievements and your game folder are not changed.";
  [alert addButtonWithTitle:@"Reset"];
  [alert addButtonWithTitle:@"Cancel"];
  alert.alertStyle = NSAlertStyleWarning;
  void (^apply)(NSModalResponse) = ^(NSModalResponse response) {
    if (response != NSAlertFirstButtonReturn) return;
    ResetAdvancedDefaults(NSUserDefaults.standardUserDefaults);
    [self.shadows selectItemAtIndex:0];
    [self.reflections selectItemAtIndex:0];
    [self.rayTracing selectItemAtIndex:0];
    [self.rtQuality selectItemAtIndex:1];
    self.rtDenoiser.state = NSControlStateValueOff;
    [self.fov selectItemAtIndex:0];
    self.fastLoading.state = NSControlStateValueOn;
    self.stunPunch.state = NSControlStateValueOn;
    self.executions.state = NSControlStateValueOn;
    if (self.bloom) [self.bloom selectItemAtIndex:1];
    for (size_t i = 0; i < std::size(kFixes); i++) {
      if (!kFixes[i].extra && ![kFixes[i].key isEqual:kBloomKey])
        self.fixes[i].state = kFixes[i].on ? NSControlStateValueOn : NSControlStateValueOff;
    }
    for (size_t i = 0; i < std::size(kShaderChoices); i++)
      [self.shaderChoices[i] selectItemAtIndex:kShaderChoices[i].def];
    self.fixSearch.stringValue = @"";
    self.modifiedOnly.state = NSControlStateValueOff;
    [self rayTracingChanged:nil];
    [self updateAdvancedFilter];
  };
  if (self.window)
    [alert beginSheetModalForWindow:self.window completionHandler:apply];
  else
    apply([alert runModal]);
}

- (void)refreshSaveSyncNote {
  NSString* cloud = ActiveMacCloudDocumentsDir();
  if (cloud.length) {
    NSString* container = cloud.stringByDeletingLastPathComponent.lastPathComponent;
    self.savesSyncNote.stringValue =
        [NSString stringWithFormat:@"iCloud Drive save sync active (%@). Replaced saves are backed up.", container];
  } else {
    self.savesSyncNote.stringValue =
        @"No iCloud Drive container found yet; local device-sync backups go to save-backups.";
  }
}

- (void)openSaveBackups:(id)sender {
  NSString* cloud = ActiveMacCloudDocumentsDir();
  NSString* backups = cloud.length ? [cloud stringByAppendingPathComponent:@"Backups"]
                                   : [DataFolder() stringByAppendingPathComponent:@"save-backups"];
  [NSFileManager.defaultManager createDirectoryAtPath:backups withIntermediateDirectories:YES attributes:nil error:nil];
  [NSWorkspace.sharedWorkspace openURL:[NSURL fileURLWithPath:backups]];
}

// Inspects the Metal shader cache and automatically starts compiling missing
// pipelines once while the launcher is open, with a progress bar and Stop /
// Compile Shaders button.
- (void)startPrewarm {
  self.shaderPrep = [LpmShaderPreparation new];
  __weak GtaivLauncher* weakSelf = self;
  self.shaderPrep.changed = ^{
    [weakSelf updateShaderRow];
  };
  [self.shaderPrep refresh];
}

- (void)updateShaderRow {
  LpmShaderPreparation* prep = self.shaderPrep;
  if (!prep) return;
  if (!self.shaderAutoStarted && !prep.checking && prep.canCompile) {
    self.shaderAutoStarted = YES;
    [prep start];
    return;
  }
  if (prep.running) {
    const auto status = prep.status;
    using Phase = recomp::gfx::PrewarmStatus::Phase;
    if (prep.cancelling) {
      self.preparing.stringValue = prep.note;
    } else if (status.phase == Phase::Shaders && status.functions_total > 0) {
      self.preparing.stringValue =
          [NSString stringWithFormat:@"Preparing shaders… %zu / %zu functions (%zu / %zu pipelines)",
                                     status.functions_done, status.functions_total,
                                     status.pipelines_ready, status.pipelines_total];
    } else if (status.phase == Phase::Saving) {
      self.preparing.stringValue = @"Saving compiled pipelines…";
    } else if (status.pipelines_total > 0) {
      self.preparing.stringValue =
          [NSString stringWithFormat:@"Preparing shaders… %zu / %zu pipelines",
                                     status.pipelines_ready, status.pipelines_total];
    } else {
      self.preparing.stringValue = prep.note;
    }
    self.shaderProgress.hidden = NO;
    self.shaderProgress.doubleValue =
        status.pipelines_total ? double(status.pipelines_ready) / double(status.pipelines_total) : 0.0;
    self.shaderAction.title = prep.cancelling ? @"Stopping…" : @"Stop";
    self.shaderAction.enabled = !prep.cancelling;
    [self setShaderRowHidden:NO];
  } else if (prep.canCompile) {
    self.preparing.stringValue = prep.note;
    self.shaderProgress.hidden = YES;
    self.shaderAction.title = @"Compile Shaders";
    self.shaderAction.enabled = YES;
    [self setShaderRowHidden:NO];
  } else {
    [self setShaderRowHidden:YES];
  }
}

- (void)shaderActionClicked:(id)sender {
  if (!self.shaderPrep) return;
  if (self.shaderPrep.running) [self.shaderPrep cancel];
  else if (self.shaderPrep.canCompile) [self.shaderPrep start];
}

- (void)stopPrewarmAndWait:(NSTimeInterval)timeout {
  if (!self.shaderPrep || !self.shaderPrep.running) return;
  self.play.enabled = NO;
  self.shaderAction.enabled = NO;
  [self.shaderPrep cancel];
  NSDate* deadline = [NSDate dateWithTimeIntervalSinceNow:timeout];
  while (self.shaderPrep.running && deadline.timeIntervalSinceNow > 0) {
    [NSRunLoop.currentRunLoop runMode:NSDefaultRunLoopMode
                           beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.02]];
  }
}

- (void)finishWithResponse:(NSModalResponse)response {
  self.response = response;
  [NSApp stop:nil];
  // Wake run: so it observes stop: even when no more user input arrives.
  [NSApp postEvent:[NSEvent otherEventWithType:NSEventTypeApplicationDefined location:NSZeroPoint
      modifierFlags:0 timestamp:0 windowNumber:0 context:nil subtype:0 data1:0 data2:0] atStart:NO];
}

- (void)quit:(id)sender {
  [self.window orderOut:nil];
  [self finishWithResponse:NSModalResponseCancel];
}

- (NSApplicationTerminateReply)applicationShouldTerminate:(NSApplication*)sender {
  // Accept system quit so logout and shutdown receive a successful reply.
  [self.window orderOut:nil];
  [self.shaderPrep cancel];
  return NSTerminateNow;
}

- (BOOL)windowShouldClose:(NSWindow*)window {
  [self quit:nil];
  return YES;
}

@end

// main.cpp: before anything else. Returns if there is no launcher to show
// (not run from the app bundle, or --no-launcher); otherwise starts the
// game as a new instance of the app and exits, also when the launcher is
// quit or the game could not be started (LaunchFailed).
void RunLauncherIfWanted(int argc, char** argv) {
  for (int i = 1; i < argc; i++)
    if (!std::strcmp(argv[i], "--no-launcher")) return;
  @autoreleasepool {
    if (![NSBundle.mainBundle.bundlePath.pathExtension isEqualToString:@"app"]) return;
    const Args args = ParseArgs(argc, argv);
    NSUserDefaults* d = NSUserDefaults.standardUserDefaults;
    // The older on/off setting, before the defaults are registered (with
    // them, the anti-aliasing always has a value).
    if ([d objectForKey:kMetalFXKey] && ![d objectForKey:kAntiAliasingKey])
      [d setInteger:[d boolForKey:kMetalFXKey] ? 2 : 0 forKey:kAntiAliasingKey];
    RegisterDefaults(d);
    // Earlier versions stored every option on Play, the defaults too, so a
    // default changed later never reached them. Once: the options whose
    // default went from on to off are cleared if on, and every value equal
    // to its default goes (ClearedOnce; the older MetalFX setting too,
    // carried over above). Since then only changes are stored (Store): an
    // option the player never changed follows its default.
    if (![d boolForKey:kChangesOnlyKey]) {
      for (NSString* k in ClearedOnce(d.dictionaryRepresentation, [d volatileDomainForName:NSRegistrationDomain]))
        [d removeObjectForKey:k];
      [d removeObjectForKey:kMetalFXKey];
      [d setBool:YES forKey:kChangesOnlyKey];
    }
    // The folder: given, else the last one, else the repository's run/game
    // next to the build ("out/build/<preset>/Liberty Pro Max.app").
    NSString* folder = args.game_dir ?: [d stringForKey:kFolderKey];
    if (!HasGame(folder)) {
      NSString* repo = [[[NSBundle.mainBundle.bundlePath stringByDeletingLastPathComponent]
          stringByDeletingLastPathComponent] stringByDeletingLastPathComponent];
      NSString* guess = [repo.stringByDeletingLastPathComponent stringByAppendingPathComponent:@"run/game"];
      if (HasGame(guess)) folder = guess;
    }

    const bool option = (NSEvent.modifierFlags & NSEventModifierFlagOption) != 0;
    if ([d boolForKey:kSkipKey] && HasGame(folder) && !option) LaunchFailed(Launch(folder, d, args));

    [NSApplication sharedApplication];
    [NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];
    NSMenu* bar = [NSMenu new];
    NSMenuItem* appItem = [NSMenuItem new];
    [bar addItem:appItem];
    NSMenu* appMenu = [NSMenu new];
    NSMenuItem* quitItem = [appMenu addItemWithTitle:@"Quit Liberty Pro Max" action:@selector(quit:) keyEquivalent:@"q"];
    appItem.submenu = appMenu;
    NSApp.mainMenu = bar;

    GtaivLauncher* l = [GtaivLauncher new];
    NSApp.delegate = l;
    quitItem.target = l;
    l.folder = folder;
    [l build:d];
    // Dev aids: GTAIV_LAUNCHER_SNAPSHOT=file.png draws the window there
    // (unshown) and exits, GTAIV_LAUNCHER_SNAPSHOT_EXTRAS,
    // GTAIV_LAUNCHER_SNAPSHOT_NETWORK and GTAIV_LAUNCHER_SNAPSHOT_ADVANCED
    // its other tabs to their files;
    // GTAIV_LAUNCHER_AUTOPLAY=1 presses Play.
    if (const char* snap = std::getenv("GTAIV_LAUNCHER_SNAPSHOT")) {
      NSView* v = l.window.contentView;
      v.appearance = [NSAppearance appearanceNamed:NSAppearanceNameAqua];
      const std::pair<NSString*, const char*> shots[] = {
          {@"General", snap},
          {@"Extras", std::getenv("GTAIV_LAUNCHER_SNAPSHOT_EXTRAS")},
          {@"Network", std::getenv("GTAIV_LAUNCHER_SNAPSHOT_NETWORK")},
          {@"Advanced", std::getenv("GTAIV_LAUNCHER_SNAPSHOT_ADVANCED")},
      };
      for (const auto& [tab, file] : shots) {
        if (!file) continue;
        [l.tabs selectTabViewItemWithIdentifier:tab];
        [l.window layoutIfNeeded];
        NSBitmapImageRep* rep = [v bitmapImageRepForCachingDisplayInRect:v.bounds];
        NSGraphicsContext* ctx = [NSGraphicsContext graphicsContextWithBitmapImageRep:rep];
        [NSGraphicsContext saveGraphicsState];
        NSGraphicsContext.currentContext = ctx;
        [NSColor.windowBackgroundColor setFill];
        NSRectFill(v.bounds);
        [NSGraphicsContext restoreGraphicsState];
        [v displayRectIgnoringOpacity:v.bounds inContext:ctx];
        [[rep representationUsingType:NSBitmapImageFileTypePNG properties:@{}] writeToFile:@(file) atomically:YES];
      }
      std::exit(0);
    }
    if (const char* a = std::getenv("GTAIV_LAUNCHER_AUTOPLAY"); a && *a == '1')
      LaunchFailed(Launch(l.folder, d, args));
    [l.window makeKeyAndOrderFront:nil];
    [NSApp activateIgnoringOtherApps:YES];
    [l startPrewarm];
    // A modal session suppresses Command-Q and defers system quit Apple events.
    [NSApp run];
    if (l.response != NSModalResponseOK) {
      [l.shaderPrep cancel];
      std::exit(0);
    }
    [l stopPrewarmAndWait:2.0];  // let archive writes drain before launching the game
    [l.window orderOut:nil];
    LaunchFailed(Launch(l.folder, d, args));
  }
}
