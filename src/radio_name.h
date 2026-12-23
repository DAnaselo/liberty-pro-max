// The station name the radio's script commands give (src/fixes.cpp has
// why). Plain C++, nothing of the runtime's: tests/radio_name_test.cpp
// calls it with its own memory.
#pragma once

#include <cstdint>

namespace radio_name {

// An empty string of the game's own, in GTAIV.exe's read-only data (its
// C runtime passes it as "").
constexpr uint32_t kEmptyString = 0x00E0C844;

// Runs a command's handler (cdecl, one argument: its context, whose first
// word points to where the result goes) and makes a null result the empty
// string. esp is the guest stack pointer at the handler's entry, the
// context at esp + 4; read32 and write32 reach guest memory.
template <class Rd32, class Wr32, class Original>
void NeverNull(uint32_t esp, Rd32&& read32, Wr32&& write32, Original&& original) {
  const uint32_t context = read32(esp + 4);
  original();
  const uint32_t result = read32(context);
  if (!read32(result)) write32(result, kEmptyString);
}

}  // namespace radio_name
