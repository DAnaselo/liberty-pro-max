// What the port's own code knows of a save file and of the game's save
// errors, for the hooks in saves.cpp. Plain C++: tests/save_file_test.cpp
// checks it.
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

namespace save_file {

// The game's save and load errors that go through 00857E90: the code it
// stores for its message (in [00F348D8]) and the text key the message is
// shown from (the switch in 008597C0). Null for the codes that are no
// error: none, the questions (overwrite, autosave, sign in) and the states
// of the storage device.
constexpr const char* ErrorText(uint32_t code) {
  switch (code) {
    case 0x07: case 0x08: case 0x09: return "SG_DEV_SEL_FAIL";
    case 0x0A: case 0x0B: case 0x0C: return "SG_SPCHK_FAILED";
    case 0x0D: return "SG_DEL_FAILED";
    case 0x0E: case 0x0F: case 0x10: return "SG_ENUM_FAILED";
    case 0x11: return "SG_BGNSAVE_FAIL";
    case 0x12: case 0x13: return "SG_CHKSAVE_FAIL";
    case 0x14: return "SG_BGNICON_FAIL";
    case 0x15: case 0x16: return "SG_CHKICON_FAIL";
    case 0x17: return "PC_BGNCRTR_FAIL";
    case 0x18: return "PC_CHKCRTR_FAIL";
    case 0x19: return "SG_CHKCRTR_FAIL";
    case 0x1A: return "SG_NOT_CREATOR";
    case 0x1B: return "PC_BGNLOAD_FAIL";  // the file was not read, or its checksum is not its data's
    case 0x1C: return "SG_BUFFSIZE_DIF";
    case 0x1D: case 0x1E: return "SG_CHKLOAD_FAIL";  // the data is not laid out as this game's
    case 0x1F: return "SG_ALLOC_MEM";
    case 0x20: return "SG_SAVE_BLOCK";
    case 0x2A: return "SG_TOOMANYFILES";
    case 0x2B: return "SG_FILENAME_ERR";
    case 0x2C: return "SG_FILENAME_DUP";
    case 0x2D: return "SG_VERS_ERR";
    case 0x2E: return "FE_NODLC2";  // the save needs downloadable content that is not there (FE_NODLC3 in an autoload)
    default: return nullptr;
  }
}

// Whether an error is about the one save file being written or read (the
// name 00857C70 last made is that file's), not about the device, the list
// of saves or their names.
constexpr bool ErrorHasFile(uint32_t code) { return (code >= 0x11 && code <= 0x20) || code == 0x2E; }

// A save file, as the game writes it (0085AE30) and reads it (0085B080):
//   +000  version, the file's size, the count of the scripts' globals
//         ([01794FC4], written by 0085AE99), "SAVE" (4 bytes each); the
//         read (0085B1B4) refuses a save whose count is not the one at
//         [011D0378], which 00857980 copies from [01794FC4], unless byte
//         [011D5DF9] is set (0085B1AC)
//   +010  the name the menu shows, 100h bytes of UTF-16
//   +110  32 blocks: "BLOCK", the block's size (4 bytes, these 9 counted),
//         its body
//         the sum of every byte before it (4 bytes), "END" and a zero
// That is the data. After it comes a trailer with the data's checksum
// (0061EB10): Games for Windows Live seals 12 bytes for the game, the
// checksum (a CRC-32 of the data after its first 10h bytes) and 8 unused
// ones.
constexpr uint32_t kHeaderSize = 0x10;
constexpr uint32_t kSizeAt = 4;  // the file's size, in the header
constexpr uint32_t kNameSize = 0x100;
constexpr uint32_t kBlocks = 32;
constexpr uint32_t kBlockHeadSize = 9;
constexpr uint32_t kEndSize = 8;  // the sum, "END" and its zero
// The trailer where sealing is a plain copy (this port, and the Live
// replacements on PC): the 12 bytes themselves.
constexpr uint32_t kPlainTrailerSize = 12;
// The trailer the real Live makes of those 12 bytes, as far as it is the
// same in every save seen: 360 bytes; the size of its head, 128h, in its
// first 4 bytes; 8 fixed bytes after them; at 124h the size of what was
// sealed, 12; then 40h bytes only Live can open.
constexpr uint32_t kSealedTrailerSize = 360;
constexpr uint32_t kSealedHeadSize = 0x128;
constexpr uint8_t kSealedMark[8] = {0x02, 0x03, 0x01, 0x00, 0x03, 0x03, 0x00, 0x00};
constexpr uint32_t kSealedMarkAt = 4;
constexpr uint32_t kSealedPlainSizeAt = 0x124;

// 4 bytes of a file, low byte first.
inline uint32_t Le32(const uint8_t* p) {
  return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24;
}

// Whether a file is a save whose writing was cut short (the game or the
// machine stopped, the disk full): the game empties the old one and fills it
// again, so it is empty or shorter than its header says. head: the file's
// first bytes, as many of kHeaderSize as it has.
inline bool IsCutShort(const uint8_t* head, uint64_t file_size) {
  return file_size == 0 ||
         (file_size >= kHeaderSize && std::memcmp(head + 0xC, "SAVE", 4) == 0 && file_size < Le32(head + kSizeAt));
}

// The blocks of the save in p[0..n): each one's size, and where the data
// ends, counted from p: just after "END" and its zero. False when the
// bytes are not laid out as a save's within n. Nothing at or past p + n is
// read.
struct Blocks {
  uint32_t size[kBlocks];
  uint32_t end;
};
inline bool Walk(const uint8_t* p, uint32_t n, Blocks& blocks) {
  uint32_t at = kHeaderSize + kNameSize;
  if (n < at || std::memcmp(p + 0xC, "SAVE", 4) != 0) return false;
  for (uint32_t i = 0; i < kBlocks; i++) {
    if (n - at < kBlockHeadSize || std::memcmp(p + at, "BLOCK", 5) != 0) return false;
    const uint32_t size = Le32(p + at + 5);
    if (size > n - at) return false;
    blocks.size[i] = size;
    at += size;
  }
  if (n - at < kEndSize || std::memcmp(p + at + 4, "END", 4) != 0) return false;
  blocks.end = at + kEndSize;
  return true;
}

// Where the data of the save in p[0..n) ends, 0 when it is not a save's.
inline uint32_t DataEnd(const uint8_t* p, uint32_t n) {
  Blocks blocks;
  return Walk(p, n, blocks) ? blocks.end : 0;
}

// The sum the game writes before "END" (00857510): of every byte of the
// data before the sum itself. The header's size is then still the data's
// own (0085AE30); the trailer's is added to it after (0061EB10). The game
// reads the sum back and does nothing with it (0085B080). end: where the
// data ends (Walk).
inline uint32_t BodySum(const uint8_t* p, uint32_t end) {
  uint32_t sum = 0;
  for (uint32_t i = 0; i < end - kEndSize; i++)
    sum += i >= kSizeAt && i < kSizeAt + 4 ? uint8_t(end >> (8 * (i - kSizeAt))) : p[i];
  return sum;
}
inline bool BodySumMatches(const uint8_t* p, uint32_t end) { return Le32(p + end - kEndSize) == BodySum(p, end); }

// Whether a trailer is one the real Live made (the constants above).
inline bool IsSealedTrailer(const uint8_t* t, uint32_t size) {
  return size == kSealedTrailerSize && Le32(t) == kSealedHeadSize &&
         std::memcmp(t + kSealedMarkAt, kSealedMark, sizeof kSealedMark) == 0 &&
         Le32(t + kSealedPlainSizeAt) == kPlainTrailerSize;
}

// What a save file is to the load. The game reads the whole file, takes
// as data the size its own saves' data has now (0085B4A0 works out each
// block's size before the read) and as trailer the rest, unseals the
// trailer and refuses the save unless its first 4 bytes are the data's
// checksum (0061EC60).
enum class Kind {
  // This game's blocks and the 12 plain bytes: the game's comparison tells
  // a sound save from a damaged one.
  kPlain,
  // This game's blocks and Live's sealed trailer: the checksum cannot be
  // had. What is left to check is the data's own sum (Save::sum_ok).
  kSealed,
  // A save, but one of its blocks is not the size this game's is: made by
  // another version of the game (the Complete Edition's saves have larger
  // blocks), or block 3 grown by a script thread whose stack was below zero
  // when it was written. The game cannot read it.
  kOtherVersion,
  // Anything else: not laid out as a save, or with a trailer that is
  // neither of the two.
  kDamaged,
};
struct Save {
  Kind kind;
  bool sum_ok = false;  // kSealed: the data's sum is its bytes'
  // kOtherVersion: the first block of another size (0 the first), its size
  // in the file and in this game.
  uint32_t block = 0, block_size = 0, game_block_size = 0;
};

// file: the whole file, n bytes. game_blocks: the kBlocks sizes this
// game's blocks have.
inline Save Classify(const uint8_t* file, uint32_t n, const uint32_t* game_blocks) {
  Blocks blocks;
  if (!Walk(file, n, blocks)) return {Kind::kDamaged};
  for (uint32_t i = 0; i < kBlocks; i++)
    if (blocks.size[i] != game_blocks[i]) return {Kind::kOtherVersion, false, i, blocks.size[i], game_blocks[i]};
  const uint32_t trailer_size = n - blocks.end;
  if (trailer_size == kPlainTrailerSize) return {Kind::kPlain};
  if (IsSealedTrailer(file + blocks.end, trailer_size)) return {Kind::kSealed, BodySumMatches(file, blocks.end)};
  return {Kind::kDamaged};
}

// ---- a Complete Edition save in this game's layout ----------------------------
//
// The Complete Edition (1.2.0.x) writes the same 32 blocks (its table at
// 01031B20 names them as 00F34850 does here), three of them larger:
//
//   Block 9, Radar (008703A0 here, 009083C0 there): 3 words and the count
//     of blips saved, then 150 records (96h), a missing one written with
//     index -1. A record: 31 bytes (index, flag, 2, 10h, 4, 4), the name,
//     39 bytes (2, six times 4, 1, 4 and 8). The name is 60 bytes of UTF-16
//     there, always (00908512); here 30 narrow bytes, unless the game is
//     the Japanese one (byte 011FB728 'j' or 011FB72B set), which writes
//     the 60 (008702A5). The narrow name is the low byte of each character
//     up to the terminator, then a zero (00873B70); the game first cuts the
//     name to 29 characters (008702BC), and on the read sets byte 29 to
//     zero itself (008721AC) and widens the rest (00873B40). The bytes
//     after that zero are whatever the game's buffer held.
//   Block 13, Stats (008D9F40 here, 009F8520 there): first one 4-byte
//     value per radio station, 20 here (00893E83, written by 00893E60) and
//     23 there (009394D0), written by 0093B130 after three marker words.
//     The rest is the same.
//     Its read (00939728) takes the markers to mean 23 values and 23
//     stations in the radio block (00946AE0 with 17h); without them, 20
//     values and 20 stations (14h): this game's layout, which a Complete
//     Edition save without the markers has.
//   Block 16, Radio (007D7D70 here, 00946810 there): 3 bytes, a slot of
//     144 bytes for each station (3 times 1 + 40 bytes, then 1 + 20), 3
//     times 1 + 40 bytes, 100h bytes. 20 slots here (007D7F4A), as many as
//     the count 009467B0 sets there.
//
// The extra stations come after this game's 20 in both blocks: dropping
// them, the markers and the wide names gives this game's layout. Any other
// block of another size is not a version's difference this code knows:
// above all block 3, the scripts, which is larger in a save of an episode
// or one written with a script thread's stack below zero.
constexpr uint32_t kRadarBlock = 9;
constexpr uint32_t kStatsBlock = 13;
constexpr uint32_t kRadioBlock = 16;

constexpr uint32_t kRadarHeadSize = 16;
constexpr uint32_t kBlips = 150;
constexpr uint32_t kBlipHeadSize = 31;  // before the name
constexpr uint32_t kBlipTailSize = 39;  // after it
constexpr uint32_t kBlipNameWide = 60;
constexpr uint32_t kBlipNameNarrow = 30;
constexpr uint32_t kBlipNameMax = 29;  // characters kept in the narrow name
constexpr uint32_t RadarBlockSize(uint32_t name_size) {
  return kBlockHeadSize + kRadarHeadSize + kBlips * (kBlipHeadSize + name_size + kBlipTailSize);
}

// The three words 0093B130 writes before the values (and 00939728 compares
// with those at 00E87DD0).
constexpr uint8_t kStatsMark[12] = {0x23, 0x0A, 0x28, 0x02, 0xA7, 0xFB, 0x35, 0x02, 0x59, 0x29, 0x2C, 0x02};
// The radio stations: one value each in Stats, one slot each in Radio.
constexpr uint32_t kStations = 20;       // 00893E83, 007D7F4A
constexpr uint32_t kStationsOther = 23;  // 009394D0 there

constexpr uint32_t kRadioHeadSize = 3;
constexpr uint32_t kStationSize = 3 * (1 + 40) + 1 + 20;
constexpr uint32_t kRadioTailSize = 3 * (1 + 40) + 0x100;
constexpr uint32_t RadioBlockSize(uint32_t stations) {
  return kBlockHeadSize + kRadioHeadSize + stations * kStationSize + kRadioTailSize;
}

// Which blocks ConvertOtherVersion changed. stats: the Stats block had the
// markers; without them it is already this game's.
struct Converted {
  bool radar = false, stats = false, radio = false;
};

inline void PutLe32(uint8_t* p, uint32_t v) {
  for (int i = 0; i < 4; i++) p[i] = uint8_t(v >> (8 * i));
}

// The save in file[0..n), written by the Complete Edition, as this game
// would have written it: into out, true when it could be made. False, out
// empty, when the file is not laid out as a save, when a block other than
// these three is not the size this game's is, when one of these three is
// of a size neither this game's nor the Complete Edition's, or when no
// block needs a change. game_blocks: the kBlocks sizes this game's blocks
// have (the target: the Japanese game's Radar block is the wide one).
//
// The header's size is the new file's (0061EB10 adds the trailer's to the
// data's), the sum before END is of the new data (BodySum), the trailer is
// carried over as it is. Its checksum is therefore still the one of the
// file as read. Nothing at or past file + n is read.
inline bool ConvertOtherVersion(const uint8_t* file, uint32_t n, const uint32_t* game_blocks, std::vector<uint8_t>& out,
                                Converted& what) {
  out.clear();
  what = {};
  Blocks blocks;
  if (!Walk(file, n, blocks)) return false;
  for (uint32_t i = 0, at = kHeaderSize + kNameSize; i < kBlocks; at += blocks.size[i++]) {
    const uint32_t size = blocks.size[i], game = game_blocks[i];
    if (size == game) continue;
    if (i == kRadarBlock && size == RadarBlockSize(kBlipNameWide) && game == RadarBlockSize(kBlipNameNarrow))
      what.radar = true;
    else if (i == kStatsBlock && size == game + sizeof kStatsMark + 4 * (kStationsOther - kStations) &&
             game >= kBlockHeadSize + 4 * kStations &&
             std::memcmp(file + at + kBlockHeadSize, kStatsMark, sizeof kStatsMark) == 0)
      what.stats = true;
    else if (i == kRadioBlock && size == RadioBlockSize(kStationsOther) && game == RadioBlockSize(kStations))
      what.radio = true;
    else {
      what = {};
      return false;
    }
  }
  if (!what.radar && !what.stats && !what.radio) return false;

  out.reserve(n);
  out.insert(out.end(), file, file + kHeaderSize + kNameSize);
  uint32_t at = kHeaderSize + kNameSize;
  const auto copy = [&](uint32_t from, uint32_t count) { out.insert(out.end(), file + from, file + from + count); };
  const auto head = [&](uint32_t size) {
    copy(at, 5);  // BLOCK
    out.resize(out.size() + 4);
    PutLe32(out.data() + out.size() - 4, size);
  };
  for (uint32_t i = 0; i < kBlocks; i++) {
    const uint32_t size = blocks.size[i];
    const uint32_t body = at + kBlockHeadSize;
    if (i == kRadarBlock && what.radar) {
      head(game_blocks[i]);
      copy(body, kRadarHeadSize);
      for (uint32_t r = 0; r < kBlips; r++) {
        const uint32_t rec = body + kRadarHeadSize + r * (kBlipHeadSize + kBlipNameWide + kBlipTailSize);
        copy(rec, kBlipHeadSize);
        const uint8_t* wide = file + rec + kBlipHeadSize;
        uint8_t name[kBlipNameNarrow] = {};
        for (uint32_t c = 0; c < kBlipNameMax && (wide[2 * c] | wide[2 * c + 1]); c++) name[c] = wide[2 * c];
        out.insert(out.end(), name, name + kBlipNameNarrow);
        copy(rec + kBlipHeadSize + kBlipNameWide, kBlipTailSize);
      }
    } else if (i == kStatsBlock && what.stats) {
      head(game_blocks[i]);
      const uint32_t values = body + sizeof kStatsMark;
      copy(values, 4 * kStations);
      const uint32_t rest = values + 4 * kStationsOther;
      copy(rest, at + size - rest);
    } else if (i == kRadioBlock && what.radio) {
      head(game_blocks[i]);
      copy(body, kRadioHeadSize + kStations * kStationSize);
      copy(body + kRadioHeadSize + kStationsOther * kStationSize, kRadioTailSize);
    } else {
      copy(at, size);
    }
    at += size;
  }
  copy(at, kEndSize);  // the sum, rewritten below, END and its zero
  const uint32_t end = uint32_t(out.size());
  copy(blocks.end, n - blocks.end);  // the trailer
  PutLe32(out.data() + kSizeAt, uint32_t(out.size()));
  PutLe32(out.data() + end - kEndSize, BodySum(out.data(), end));
  return true;
}

// What the load's comparison is given, and what the log is told.
enum class Line {
  kNone,
  kSealedLoaded,     // sealed, its sum right: loaded without the comparison
  kSealedSwitchOff,  // sealed, and the switch is off
  kSealedDamaged,    // sealed, its sum wrong
  kChecksumWrong,    // plain, the checksum is not the data's
  kOtherVersion,
  kDamaged,
};
struct Decision {
  uint32_t checksum;  // what the game compares with the trailer's first 4 bytes
  Line line;
};

// sealed_loads: the switch. checksum: the data's, as the game worked it
// out. trailer_word: the trailer's first 4 bytes. The game is given its
// own checksum in every case but one, a sealed save with the right sum
// and the switch on: there the trailer's own bytes, so that the save
// loads. In every other case the game's comparison decides as it always
// did; the log is told why when it refuses.
constexpr Decision Decide(bool sealed_loads, Kind kind, bool sum_ok, uint32_t checksum, uint32_t trailer_word) {
  if (sealed_loads && kind == Kind::kSealed && sum_ok) return {trailer_word, Line::kSealedLoaded};
  if (checksum == trailer_word) return {checksum, Line::kNone};
  switch (kind) {
    case Kind::kPlain: return {checksum, Line::kChecksumWrong};
    case Kind::kSealed:
      if (!sealed_loads) return {checksum, Line::kSealedSwitchOff};
      return {checksum, Line::kSealedDamaged};
    case Kind::kOtherVersion: return {checksum, Line::kOtherVersion};
    case Kind::kDamaged: break;
  }
  return {checksum, Line::kDamaged};
}

// ---- loading a Complete Edition save -----------------------------------------
//
// The load reads the whole file, but splits it at the size this game's data
// has: what it takes for the data is the start of the Complete Edition's,
// and what it unseals as the trailer is the rest of that data and the real
// trailer. The comparison then sets the checksum of the first piece against
// 4 bytes from the middle of the save, and the save is refused.
//
// The save converted (ConvertOtherVersion) is this game's, and its data is
// as long as the piece the game took: it is given to the game in place of
// that piece, and the comparison is passed. Whether the save is sound is
// checked first on the file as read, as for a save of this game: the
// checksum in a plain trailer is of the Complete Edition's data, so it is
// set against that data's checksum (original_checksum: the game's function
// over that data after its first 10h bytes); a sealed trailer's cannot be
// had, the data's own sum is checked instead.

// The ways a converted save ends. The first two load.
enum class ConvertLine {
  kNotConverted,  // not converted: the load goes on as for any other save (Classify, Decide)
  kLoaded,        // a plain trailer, its checksum the data's
  kSealedLoaded,  // sealed by Live, its sum right
  kSizeWrong,     // converted, but its data is not as long as the game's
  kChecksumWrong, // a plain trailer, its checksum not the data's
  kSealedSwitchOff,
  kSealedDamaged,  // sealed by Live, its sum wrong
  kDamaged,        // a trailer that is neither of the two
};

struct OtherVersionLoad {
  ConvertLine line = ConvertLine::kNotConverted;
  uint32_t checksum = 0;  // what the game compares with game_word (every line but kNotConverted)
  Converted what;         // the blocks converted (every line but kNotConverted)
  uint32_t data_size = 0;     // the converted data's size (every line but kNotConverted)
  std::vector<uint8_t> data;  // the first two lines: what the game's copy of the data becomes, every byte of it
};

// file: the whole file, n bytes, as read. game_blocks: the kBlocks sizes this
// game's blocks have. game_data_size: the size of the game's copy of the
// data. game_word: the 4 bytes the game sets its checksum of that copy
// against. original_checksum: see above (any value when the file is not
// laid out as a save).
//
// Refused after the conversion, the game is given a checksum that is not
// game_word, whatever its own was (the checksum field): the comparison fails, the game's copy of
// the data is left as it is, and the game shows its message.
inline OtherVersionLoad LoadOtherVersion(const uint8_t* file, uint32_t n, const uint32_t* game_blocks,
                                         uint32_t game_data_size, bool sealed_loads, uint32_t game_word,
                                         uint32_t original_checksum) {
  OtherVersionLoad load;
  std::vector<uint8_t> out;
  if (!ConvertOtherVersion(file, n, game_blocks, out, load.what)) return load;
  load.data_size = DataEnd(out.data(), uint32_t(out.size()));
  load.checksum = ~game_word;
  const uint32_t end = DataEnd(file, n);  // the file as read: its data and its trailer
  const uint8_t* const trailer = file + end;
  const uint32_t trailer_size = n - end;
  if (trailer_size == kPlainTrailerSize) {
    if (original_checksum != Le32(trailer)) {
      load.line = ConvertLine::kChecksumWrong;
      return load;
    }
    load.line = ConvertLine::kLoaded;
  } else if (IsSealedTrailer(trailer, trailer_size)) {
    if (!sealed_loads) {
      load.line = ConvertLine::kSealedSwitchOff;
      return load;
    }
    if (!BodySumMatches(file, end)) {
      load.line = ConvertLine::kSealedDamaged;
      return load;
    }
    load.line = ConvertLine::kSealedLoaded;
  } else {
    load.line = ConvertLine::kDamaged;
    return load;
  }
  if (load.data_size != game_data_size) {
    load.line = ConvertLine::kSizeWrong;
    return load;
  }
  load.checksum = game_word;
  load.data.assign(out.begin(), out.begin() + load.data_size);
  return load;
}

// The converted blocks, for the log: "map blip names, radio statistics,
// radio stations", or as many of them as were converted.
inline std::string ConvertedBlocks(const Converted& what) {
  std::string s;
  for (const auto& [on, name] : {std::pair{what.radar, "map blip names"}, std::pair{what.stats, "radio statistics"},
                                 std::pair{what.radio, "radio stations"}})
    if (on) s += (s.empty() ? "" : ", ") + std::string(name);
  return s;
}

// Whether a block only the Complete Edition writes was converted: its Stats
// block with the markers, its Radio block with 23 stations. The wide blip
// names alone are also what 1.0.8.0 writes in Japanese.
inline bool OnlyCompleteEditionWrites(const Converted& what) { return what.stats || what.radio; }

}  // namespace save_file
