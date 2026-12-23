// radio_name (src/radio_name.h): the radio station name's two script
// commands give the empty string where the game's handler gives a null
// pointer, and every other pointer as it is.

#include "radio_name.h"

#include <cstdint>
#include <cstdio>
#include <map>

namespace {

int g_failures = 0;

void Expect(bool ok, const char* what, int line) {
  if (ok) return;
  std::fprintf(stderr, "radio_name_test.cpp:%d: FAILED: %s\n", line, what);
  g_failures++;
}
#define EXPECT(x) Expect((x), #x, __LINE__)

// A command's call as the script thread makes it, around a handler that
// gives `name`: what the script gets back.
uint32_t Call(uint32_t name) {
  constexpr uint32_t kStack = 0x1000, kContext = 0x2000, kResult = 0x3000;
  std::map<uint32_t, uint32_t> mem{{kStack + 4, kContext}, {kContext, kResult}, {kResult, 0xCDCDCDCD}};
  int calls = 0;
  radio_name::NeverNull(
      kStack, [&](uint32_t va) { return mem.at(va); }, [&](uint32_t va, uint32_t v) { mem.at(va) = v; },
      [&] {
        calls++;
        mem.at(kResult) = name;
        // The handler's return pops its address; its argument slot is
        // the caller's to reuse.
        mem.at(kStack + 4) = 0;
      });
  EXPECT(calls == 1);
  return mem.at(kResult);
}

}  // namespace

int main() {
  EXPECT(Call(0) == radio_name::kEmptyString);
  EXPECT(Call(0x012345FC) == 0x012345FC);
  EXPECT(Call(1) == 1);
  if (g_failures) return 1;
  std::puts("radio_name: ok");
  return 0;
}
