// launcher_diagnostics_test.mm: unit tests for src/launcher_diagnostics.h
// (home-directory redaction, log tailing, and report formatting).

#include "launcher_diagnostics.h"

#include <cstdio>

namespace {

int g_failures = 0;

void Expect(bool ok, const char* what, int line) {
  if (ok) return;
  std::fprintf(stderr, "launcher_diagnostics_test.mm:%d: FAILED: %s\n", line, what);
  g_failures++;
}
#define EXPECT(x) Expect((x), #x, __LINE__)

void TestRedactHomePath() {
  using gtaiv::diagnostics::RedactHomePath;
  EXPECT([RedactHomePath(@"/Users/alice/Library/Logs/gtaiv.log", @"/Users/alice")
      isEqualToString:@"~/Library/Logs/gtaiv.log"]);
  EXPECT([RedactHomePath(@"/Users/alice/Games/GTAIV", @"/Users/alice/") isEqualToString:@"~/Games/GTAIV"]);
  EXPECT([RedactHomePath(@"/Applications/Liberty Pro Max.app", @"/Users/alice")
      isEqualToString:@"/Applications/Liberty Pro Max.app"]);
  EXPECT([RedactHomePath(@"/tmp/x", @"/") isEqualToString:@"/tmp/x"]);
  EXPECT([RedactHomePath(@"", @"/Users/alice") isEqualToString:@""]);
}

void TestTailLines() {
  using gtaiv::diagnostics::TailLines;
  EXPECT([TailLines(@"a\nb\nc\nd\n\n", 2) isEqualToString:@"c\nd"]);
  EXPECT([TailLines(@"only one", 5) isEqualToString:@"only one"]);
  EXPECT([TailLines(@"a\nb", 0) isEqualToString:@""]);
  EXPECT([TailLines(@"", 10) isEqualToString:@""]);
}

void TestFormatReport() {
  gtaiv::diagnostics::ReportInput in;
  in.appVersion = @"0.9 (42)";
  in.osVersion = @"Version 15.3";
  in.hardware = @"Apple M3 Pro (18 GB RAM)";
  in.gameStatus = @"ready";
  in.modsSummary = @"2 mods active · 1 file conflict";
  in.modifiedOptions = @[ @"AntiAliasing = 1", @"FrameLimit = 2" ];
  in.logTail = @"line 1: /Users/secretuser/GTAIV/pc\nline 2: ok";
  in.homeDirectory = @"/Users/secretuser";

  NSString* report = gtaiv::diagnostics::FormatReport(in);
  EXPECT([report containsString:@"App: 0.9 (42)"]);
  EXPECT([report containsString:@"macOS: Version 15.3"]);
  EXPECT([report containsString:@"Hardware: Apple M3 Pro (18 GB RAM)"]);
  EXPECT([report containsString:@"Modified options (2):"]);
  EXPECT([report containsString:@"  AntiAliasing = 1"]);
  EXPECT([report containsString:@"line 1: ~/GTAIV/pc"]);
  EXPECT(![report containsString:@"secretuser"]);
}

}  // namespace

int main() {
  @autoreleasepool {
    TestRedactHomePath();
    TestTailLines();
    TestFormatReport();
  }
  if (g_failures) {
    std::fprintf(stderr, "%d failure(s)\n", g_failures);
    return 1;
  }
  return 0;
}
