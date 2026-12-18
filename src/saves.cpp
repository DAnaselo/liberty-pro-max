// The game's saves: what the port adds to loading them.
//
//   Always on: the save and load errors the game records through 00857E90
//     are also lines in the log, with the code and, for the errors about
//     one save, its file name. The game itself only shows a message ("Load
//     failed. Please check your hard drive and try again." for most of
//     them) and writes nothing.
//   GTAIV_SAVE_LIVE_CHECKSUM (on by default): a save made with the real
//     Games for Windows Live can be loaded. Its checksum is sealed by Live
//     and cannot be read here, so the game's comparison of the checksum
//     with the data is passed when the save's own sum of its data is
//     right. Off: the game's own behaviour, such a save is refused.
//   Always on: a save of the Complete Edition loads. Some of its blocks
//     are larger than this game's; the load is given the save as this game
//     would have written it (save_file.h, ConvertOtherVersion), once the
//     file as read has been checked as any other save is. The file itself
//     is not changed.
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include "guest_string.h"
#include "option.h"
#include "runtime/lifted.h"
#include "runtime/log.h"
#include "runtime/runtime.h"
#include "save_file.h"

namespace recomp::gen {

void f_00857E90_lifted(Ctx& c);

namespace {

// The file name of the save in use, "SGTA4" and the slot's two digits
// (00857C70 writes it for the slot being read or written).
constexpr gaddr kSaveFileName = 0x011D0380;
constexpr size_t kSaveFileNameMax = 15;  // twice what "SGTA4" and two digits take

std::string SaveFileName() {
  return guest_string::Read(kSaveFileName, kSaveFileNameMax, [](uint32_t va) { return Rd8(va); });
}

// The checksum of a save's data (a CRC-32): ecx the bytes, cdecl (the
// value to start from, their count).
constexpr gaddr kChecksum = 0x00466AE0;
// The sizes of this game's 32 blocks, worked out before a load's read
// (0085B4A0 fills the load's record at 011D02E0; the sizes are at +10h,
// where 0085B080 compares each block's with them).
constexpr gaddr kLoadBlockSizes = 0x011D02F0;
// A longer trailer than any save's is not looked at: the file is not one.
constexpr uint32_t kTrailerMax = 1u << 20;

}  // namespace

// cdecl (code): where the game records a save or load error, for the
// message 008597C0 then shows. The questions and device states it also
// records are no errors and are not logged (save_file::ErrorText).
void f_00857E90(Ctx& c) {
  const uint32_t code = Rd32(c.esp + 4);
  if (const char* text = save_file::ErrorText(code)) {
    if (save_file::ErrorHasFile(code))
      WarnF("gtaiv: save: the game's error %02X (%s), file %s\n", code, text, SaveFileName().c_str());
    else
      WarnF("gtaiv: save: the game's error %02X (%s)\n", code, text);
  }
  f_00857E90_lifted(c);
}

namespace {

// A save another version made, at the load's comparison (hook_0061ED8D):
// converted to this game's layout when it is the Complete Edition's
// (save_file.h, LoadOtherVersion). file: the whole file, as read; data
// and data_size: the game's copy of the data's first bytes (as many as
// this game's data has) and their count; trailer: the rest of the file,
// as unsealed; checksum: the game's of the copy. False, nothing done, when
// the save is not one this code converts: the caller goes on as for any
// other save. Otherwise c.eax is set for the comparison and the reason
// logged; the file on disk is never written.
bool OtherVersion(Ctx& c, const std::vector<uint8_t>& file, const uint32_t* game_blocks, uint32_t data,
                  uint32_t data_size, uint32_t trailer, bool sealed_loads, uint32_t checksum, const char* f) {
  const uint32_t n = uint32_t(file.size());
  const uint32_t game_word = Rd32(trailer);
  // The checksum of the data as read, after its first 10h bytes, with the
  // game's own function: from the game's checksum on through the trailer's
  // bytes that are still data, or anew over the copy when that data is
  // shorter.
  uint32_t original_checksum = 0;
  if (const uint32_t end = save_file::DataEnd(file.data(), n)) {
    if (end >= data_size) {
      c.ecx = trailer;
      original_checksum = uint32_t(CallGuest(c, kChecksum, {checksum, end - data_size}));
    } else {
      c.ecx = data + save_file::kHeaderSize;
      original_checksum = uint32_t(CallGuest(c, kChecksum, {0, end - save_file::kHeaderSize}));
    }
  }
  const save_file::OtherVersionLoad load = save_file::LoadOtherVersion(file.data(), n, game_blocks, data_size,
                                                                       sealed_loads, game_word, original_checksum);
  if (load.line == save_file::ConvertLine::kNotConverted) return false;
  c.eax = load.checksum;
  const std::string blocks = save_file::ConvertedBlocks(load.what);
  const char* const b = blocks.c_str();
  // The wide blip names alone are also what 1.0.8.0 writes in Japanese.
  const char* const by = save_file::OnlyCompleteEditionWrites(load.what) ? "the Complete Edition"
                                                                         : "another version or language of the game";
  switch (load.line) {
    case save_file::ConvertLine::kNotConverted:
      break;
    case save_file::ConvertLine::kLoaded:
      std::memcpy(GPtr(data), load.data.data(), data_size);
      WarnF("gtaiv: save: %s: made by %s (%s converted to 1.0.8.0's layout; the file is not changed): loaded\n", f,
            by, b);
      break;
    case save_file::ConvertLine::kSealedLoaded:
      std::memcpy(GPtr(data), load.data.data(), data_size);
      WarnF("gtaiv: save: %s: made by %s (%s converted to 1.0.8.0's layout; the file is not changed); sealed by "
            "Games for Windows Live, its checksum cannot be read and its own sum is right: loaded\n",
            f, by, b);
      break;
    case save_file::ConvertLine::kSizeWrong:
      WarnF("gtaiv: save: %s: made by %s (%s converted to 1.0.8.0's layout), but its data is then %u bytes, %u in "
            "1.0.8.0: not loaded\n",
            f, by, b, load.data_size, data_size);
      break;
    case save_file::ConvertLine::kChecksumWrong:
      WarnF("gtaiv: save: %s: made by %s, damaged or edited (its checksum is not its data's): not loaded\n", f, by);
      break;
    case save_file::ConvertLine::kSealedSwitchOff:
      WarnF("gtaiv: save: %s: made by %s; sealed by Games for Windows Live, its checksum cannot be read "
            "(GTAIV_SAVE_LIVE_CHECKSUM is off): not loaded\n", f, by);
      break;
    case save_file::ConvertLine::kSealedDamaged:
      WarnF("gtaiv: save: %s: made by %s, damaged (sealed by Games for Windows Live, and its own sum is not its "
            "data's): not loaded\n", f, by);
      break;
    case save_file::ConvertLine::kDamaged:
      WarnF("gtaiv: save: %s: made by %s, damaged (its end is not a checksum's): not loaded\n", f, by);
      break;
  }
  return true;
}

}  // namespace

// The load's comparison of a save's checksum (0061EC60). Replaced: call
// 00466AE0, the checksum of the data after its first 10h bytes, which the
// game then compares with the first 4 bytes of the unsealed trailer. Here
// ecx is those bytes of the data, ebx their count, esi the trailer's size
// in the file and edi the unsealed trailer, which the runtime's Live gives
// back as it is in the file. What the file is and what the game is then
// given to compare: save_file.h (Classify, Decide, LoadOtherVersion). The
// game's copy of the data is ecx - 10h, ebx + 10h bytes: the buffer
// 0061F062 copies out once the comparison passed.
void hook_0061ED8D(Ctx& c) {
  static const bool sealed_loads = OptionOn("GTAIV_SAVE_LIVE_CHECKSUM", true);
  const uint32_t data = c.ecx - save_file::kHeaderSize, data_size = c.ebx + save_file::kHeaderSize;
  const uint32_t trailer = c.edi, trailer_size = c.esi;
  const uint32_t checksum = uint32_t(CallGuest(c, kChecksum, {0, c.ebx}));
  c.eax = checksum;
  if (trailer_size > kTrailerMax) return;
  // The file again, from the two pieces the game has made of it.
  std::vector<uint8_t> file(size_t(data_size) + trailer_size);
  std::memcpy(file.data(), GPtr(data), data_size);
  if (trailer_size) std::memcpy(file.data() + data_size, GPtr(trailer), trailer_size);
  uint32_t game_blocks[save_file::kBlocks];
  for (uint32_t i = 0; i < save_file::kBlocks; i++) game_blocks[i] = Rd32(kLoadBlockSizes + 4 * i);
  const save_file::Save save = save_file::Classify(file.data(), uint32_t(file.size()), game_blocks);
  const std::string name = SaveFileName();
  const char* const f = name.c_str();
  if (save.kind == save_file::Kind::kOtherVersion &&
      OtherVersion(c, file, game_blocks, data, data_size, trailer, sealed_loads, checksum, f))
    return;
  const save_file::Decision d = save_file::Decide(sealed_loads, save.kind, save.sum_ok, checksum, Rd32(trailer));
  c.eax = d.checksum;
  switch (d.line) {
    case save_file::Line::kNone:
      break;
    case save_file::Line::kSealedLoaded:
      WarnF("gtaiv: save: %s: sealed by Games for Windows Live, its checksum cannot be read and its own sum is "
            "right: loaded\n", f);
      break;
    case save_file::Line::kSealedSwitchOff:
      WarnF("gtaiv: save: %s: sealed by Games for Windows Live, its checksum cannot be read "
            "(GTAIV_SAVE_LIVE_CHECKSUM is off): not loaded\n", f);
      break;
    case save_file::Line::kSealedDamaged:
      WarnF("gtaiv: save: %s: damaged (sealed by Games for Windows Live, and its own sum is not its data's): not "
            "loaded\n", f);
      break;
    case save_file::Line::kChecksumWrong:
      WarnF("gtaiv: save: %s: damaged or edited (its checksum is not its data's): not loaded\n", f);
      break;
    case save_file::Line::kOtherVersion:
      // Larger blocks come from another version of the game (the Complete
      // Edition's), or, for block 3 (the scripts), from a script thread
      // whose stack was below zero when the save was written.
      WarnF("gtaiv: save: %s: block %u is %u bytes, %u in 1.0.8.0: made by another version of the game or "
            "written with a damaged script: not loaded\n", f, save.block, save.block_size, save.game_block_size);
      break;
    case save_file::Line::kDamaged:
      WarnF("gtaiv: save: %s: damaged (not laid out as a save, or its end is not a checksum's): not loaded\n", f);
      break;
  }
}

}  // namespace recomp::gen
