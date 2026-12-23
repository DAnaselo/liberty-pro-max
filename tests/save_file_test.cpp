// save_file (src/save_file.h): which of the game's save codes are errors,
// how a save is laid out, what its trailer is and what the load's
// comparison is given. The saves here are made up: the layout only, with
// small blocks; of real files only the fixed fields of Live's trailer.
// Built with the address sanitizer where there is one: a read at or past
// the end of a buffer fails the test.

#include "save_file.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace {

int g_failures = 0;

void Expect(bool ok, const char* what, int line) {
  if (ok) return;
  std::fprintf(stderr, "save_file_test.cpp:%d: FAILED: %s\n", line, what);
  g_failures++;
}
#define EXPECT(x) Expect((x), #x, __LINE__)

// ---- the game's error codes -------------------------------------------------

// The game's own table: the key its message is shown from, for each code
// its switch (008597C0) takes straight to a failure message.
struct Key {
  uint32_t code;
  const char* key;
};
constexpr Key kGameKeys[] = {
    {0x07, "SG_DEV_SEL_FAIL"}, {0x08, "SG_DEV_SEL_FAIL"}, {0x09, "SG_DEV_SEL_FAIL"}, {0x0A, "SG_SPCHK_FAILED"},
    {0x0B, "SG_SPCHK_FAILED"}, {0x0C, "SG_SPCHK_FAILED"}, {0x0D, "SG_DEL_FAILED"},   {0x0E, "SG_ENUM_FAILED"},
    {0x0F, "SG_ENUM_FAILED"},  {0x10, "SG_ENUM_FAILED"},  {0x11, "SG_BGNSAVE_FAIL"}, {0x12, "SG_CHKSAVE_FAIL"},
    {0x13, "SG_CHKSAVE_FAIL"}, {0x14, "SG_BGNICON_FAIL"}, {0x15, "SG_CHKICON_FAIL"}, {0x16, "SG_CHKICON_FAIL"},
    {0x17, "PC_BGNCRTR_FAIL"}, {0x18, "PC_CHKCRTR_FAIL"}, {0x19, "SG_CHKCRTR_FAIL"}, {0x1A, "SG_NOT_CREATOR"},
    {0x1B, "PC_BGNLOAD_FAIL"}, {0x1C, "SG_BUFFSIZE_DIF"}, {0x1D, "SG_CHKLOAD_FAIL"}, {0x1E, "SG_CHKLOAD_FAIL"},
    {0x1F, "SG_ALLOC_MEM"},    {0x20, "SG_SAVE_BLOCK"},   {0x2A, "SG_TOOMANYFILES"}, {0x2B, "SG_FILENAME_ERR"},
    {0x2C, "SG_FILENAME_DUP"}, {0x2D, "SG_VERS_ERR"},     {0x2E, "FE_NODLC2"},
};

// Every code up to past the game's last one: the game's key for the
// failures, nothing for the rest (none, sign in, the device gone, the
// questions before a save overwrites or an autoload, the autosave's
// notices 24 to 26, the episodes' notice, and 32, which the game does not
// record through 00857E90).
void TestErrorText() {
  for (uint32_t code = 0; code <= 0x40; code++) {
    const char* want = nullptr;
    for (const Key& k : kGameKeys)
      if (k.code == code) want = k.key;
    const char* got = save_file::ErrorText(code);
    const bool same = want ? got && std::string_view(got) == want : got == nullptr;
    if (!same)
      std::fprintf(stderr, "code %02X: %s, the game's is %s\n", code, got ? got : "none", want ? want : "none");
    EXPECT(same);
  }
  EXPECT(save_file::ErrorText(0x100) == nullptr);
}

// The file is named for the errors of a save being written or read, not
// for the device's, the list's and the names'.
void TestErrorHasFile() {
  using save_file::ErrorHasFile;
  for (uint32_t code = 0x11; code <= 0x20; code++) EXPECT(ErrorHasFile(code));
  EXPECT(ErrorHasFile(0x2E));
  for (uint32_t code = 0x00; code <= 0x10; code++) EXPECT(!ErrorHasFile(code));
  for (uint32_t code = 0x21; code <= 0x2D; code++) EXPECT(!ErrorHasFile(code));
  for (uint32_t code = 0x2F; code <= 0x40; code++) EXPECT(!ErrorHasFile(code));
}

// ---- buffers ----------------------------------------------------------------

// The first n bytes of p in a block of memory of just n bytes.
std::unique_ptr<uint8_t[]> Exact(const uint8_t* p, size_t n) {
  std::unique_ptr<uint8_t[]> m(new uint8_t[n]);
  if (n) std::memcpy(m.get(), p, n);
  return m;
}
uint32_t EndOfFirst(const std::vector<uint8_t>& d, size_t n) {
  return save_file::DataEnd(Exact(d.data(), n).get(), uint32_t(n));
}
uint32_t End(const std::vector<uint8_t>& d) { return EndOfFirst(d, d.size()); }

void Put32(std::vector<uint8_t>& d, size_t at, uint32_t v) {
  for (int i = 0; i < 4; i++) d[at + i] = uint8_t(v >> (8 * i));
}

// ---- a save written out by hand ----------------------------------------------

// The smallest save there is, every block empty, each piece put at its
// offset by hand: 110h of header and name, 32 blocks of 9 bytes
// (110h + 32 * 9 = 230h), the sum at 230h, END at 234h, 238h bytes in all.
constexpr size_t kSmallestSize = 0x238;
constexpr size_t kSmallestSumAt = 0x230;
// Its bytes added up: 39h (the version) + 38h + 02h (the size, 238h) +
// 'S' 'A' 'V' 'E' (303) + 32 * ('B' 'L' 'O' 'C' 'K' (363) + 9).
constexpr uint32_t kSmallestSum = 0x39 + 0x38 + 0x02 + 303 + 32 * (363 + 9);

std::vector<uint8_t> Smallest() {
  std::vector<uint8_t> d(kSmallestSize, 0);
  d[0x000] = 0x39;
  d[0x004] = 0x38;
  d[0x005] = 0x02;
  d[0x00C] = 'S', d[0x00D] = 'A', d[0x00E] = 'V', d[0x00F] = 'E';
  for (size_t at = 0x110; at < 0x230; at += 9) {
    d[at] = 'B', d[at + 1] = 'L', d[at + 2] = 'O', d[at + 3] = 'C', d[at + 4] = 'K';
    d[at + 5] = 9;
  }
  d[kSmallestSumAt] = uint8_t(kSmallestSum), d[kSmallestSumAt + 1] = uint8_t(kSmallestSum >> 8);
  d[0x234] = 'E', d[0x235] = 'N', d[0x236] = 'D';
  return d;
}

void TestSmallestSave() {
  const std::vector<uint8_t> d = Smallest();
  EXPECT(d.size() == kSmallestSize);
  EXPECT(End(d) == kSmallestSize);
  save_file::Blocks blocks;
  EXPECT(save_file::Walk(d.data(), uint32_t(d.size()), blocks));
  for (uint32_t size : blocks.size) EXPECT(size == 9);
  EXPECT(save_file::BodySum(d.data(), kSmallestSize) == kSmallestSum);
  EXPECT(save_file::BodySumMatches(d.data(), kSmallestSize));
  // Each byte of each word it is known by: another letter, and it is no save.
  for (size_t at : {0x00C, 0x00D, 0x00E, 0x00F}) {  // SAVE
    std::vector<uint8_t> bad = d;
    bad[at] ^= 0x20;
    EXPECT(End(bad) == 0);
  }
  for (size_t block : {0x110, 0x119, 0x227}) {  // the first, the second and the last BLOCK
    for (size_t i = 0; i < 5; i++) {
      std::vector<uint8_t> bad = d;
      bad[block + i] ^= 0x20;
      EXPECT(End(bad) == 0);
    }
  }
  for (size_t at : {0x234, 0x235, 0x236, 0x237}) {  // END and its zero
    std::vector<uint8_t> bad = d;
    bad[at] ^= 0x20;
    EXPECT(End(bad) == 0);
  }
  // Cut short by any number of bytes, in memory of just that size: no
  // save, and nothing read past it.
  for (size_t n = 0; n < kSmallestSize; n++) EXPECT(EndOfFirst(d, n) == 0);
  // 31 blocks and 33: END is not where the 33rd block or the 32nd's end is.
  std::vector<uint8_t> fewer = d;
  fewer.erase(fewer.begin() + 0x227, fewer.begin() + 0x230);
  EXPECT(End(fewer) == 0);
  std::vector<uint8_t> more = d;
  more.insert(more.begin() + 0x230, d.begin() + 0x227, d.begin() + 0x230);
  EXPECT(End(more) == 0);
}

// ---- saves with blocks of any size ---------------------------------------------

// A save's data with blocks of these sizes (9 and up each), its sum right.
std::vector<uint8_t> Data(const std::vector<uint32_t>& blocks) {
  std::vector<uint8_t> d(0x110, 0);
  d[0] = 0x39;
  std::memcpy(&d[0xC], "SAVE", 4);
  for (uint32_t size : blocks) {
    const size_t at = d.size();
    d.resize(at + size, 0xAB);
    std::memcpy(&d[at], "BLOCK", 5);
    Put32(d, at + 5, size);
  }
  const size_t at = d.size();
  d.resize(at + 8, 0);
  std::memcpy(&d[at + 4], "END", 4);
  Put32(d, 4, uint32_t(d.size()));
  uint32_t sum = 0;
  for (size_t i = 0; i < at; i++) sum += d[i];
  Put32(d, at, sum);
  return d;
}

// The sizes of a made-up game's 32 blocks: 19 with something in them (20
// bytes and up), the rest empty, as in the game's.
constexpr uint32_t kTenthBlock = 40;        // the size of block 9, the tenth
constexpr uint32_t kTenthBlockOther = 4540;  // and in a save of another version
std::vector<uint32_t> GameBlocks(uint32_t tenth = kTenthBlock) {
  std::vector<uint32_t> b(32, 9);
  for (size_t i = 0; i < 19; i++) b[i] = 20 + uint32_t(i);
  b[9] = tenth;
  return b;
}
// Where the tenth block starts in such a save.
constexpr size_t kTenthBlockAt = 0x110 + 20 + 21 + 22 + 23 + 24 + 25 + 26 + 27 + 28;

// The file: the data, the trailer, and the header's size the whole file's.
std::vector<uint8_t> File(std::vector<uint8_t> data, const std::vector<uint8_t>& trailer) {
  data.insert(data.end(), trailer.begin(), trailer.end());
  Put32(data, 4, uint32_t(data.size()));
  return data;
}

// The 12 plain bytes: a checksum and 8 more.
std::vector<uint8_t> PlainTrailer() { return {0x11, 0x22, 0x33, 0x44, 0xCD, 0xCD, 0xCD, 0xCD, 1, 2, 3, 4}; }

// Live's trailer: 360 bytes with its fixed fields, the rest whatever.
constexpr size_t kSealedSize = 360;
std::vector<uint8_t> SealedTrailer(size_t size = kSealedSize) {
  std::vector<uint8_t> t(size, 0x5A);
  if (size >= 12) {
    Put32(t, 0, 0x128);
    const uint8_t mark[8] = {2, 3, 1, 0, 3, 3, 0, 0};
    std::memcpy(&t[4], mark, 8);
  }
  if (size >= 0x128) Put32(t, 0x124, 12);
  return t;
}

void TestWalk() {
  const std::vector<uint8_t> d = Data(GameBlocks());
  EXPECT(End(d) == d.size());
  save_file::Blocks blocks;
  EXPECT(save_file::Walk(d.data(), uint32_t(d.size()), blocks));
  const std::vector<uint32_t> want = GameBlocks();
  for (size_t i = 0; i < 32; i++) EXPECT(blocks.size[i] == want[i]);
  EXPECT(blocks.end == d.size());
  // With a trailer after it the data ends where it did.
  EXPECT(End(File(d, PlainTrailer())) == d.size());
  EXPECT(End(File(d, SealedTrailer())) == d.size());
  // Cut inside the tenth block, at its start, and with 1 to 8 bytes of a
  // block's first 9 left: no save.
  EXPECT(EndOfFirst(d, kTenthBlockAt + 20) == 0);
  for (size_t left = 0; left < 9; left++) EXPECT(EndOfFirst(d, kTenthBlockAt + left) == 0);
  // Cut 1 to 8 bytes before the end, and in the last blocks.
  for (size_t cut = 1; cut <= 8 + 2 * 9; cut++) EXPECT(EndOfFirst(d, d.size() - cut) == 0);
  // The rest of the save still in memory after n: not looked at. A size
  // that goes past n by 1 to 8 bytes, a block cut 5 bytes in, and n inside
  // the tenth block.
  const size_t last = d.size() - 8 - 9;  // the last block
  for (size_t over = 1; over <= 8; over++) EXPECT(save_file::DataEnd(d.data(), uint32_t(last + 9 - over)) == 0);
  EXPECT(save_file::DataEnd(d.data(), uint32_t(last - 9 + 5)) == 0);
  EXPECT(save_file::DataEnd(d.data(), uint32_t(kTenthBlockAt + 20)) == 0);
  // A block's size that cannot be: past the end by one, far past it, none
  // (the walk stays on that block and finds no END after 32 of it).
  std::vector<uint8_t> bad = d;
  Put32(bad, 0x110 + 5, uint32_t(d.size() - 0x110 + 1));
  EXPECT(End(bad) == 0);
  Put32(bad, 0x110 + 5, 0xFFFFFFF0u);
  EXPECT(End(bad) == 0);
  Put32(bad, 0x110 + 5, 0);
  EXPECT(End(bad) == 0);
  // A size one more or less than the block's: the next BLOCK is not there.
  bad = d;
  Put32(bad, kTenthBlockAt + 5, kTenthBlock + 1);
  EXPECT(End(bad) == 0);
  Put32(bad, kTenthBlockAt + 5, kTenthBlock - 1);
  EXPECT(End(bad) == 0);
  // END with something else than its zero after it, BLOCK with another
  // fifth letter, SAVE with another last one.
  bad = d;
  bad[bad.size() - 1] = 'S';
  EXPECT(End(bad) == 0);
  bad = d;
  bad[kTenthBlockAt + 4] = 'S';
  EXPECT(End(bad) == 0);
  bad = d;
  bad[0xF] = 'D';
  EXPECT(End(bad) == 0);
}

void TestIsCutShort() {
  std::vector<uint8_t> save(100);
  save_file::PutLe32(save.data() + save_file::kSizeAt, 100);
  std::memcpy(save.data() + 0xC, "SAVE", 4);
  EXPECT(!save_file::IsCutShort(save.data(), 100));
  EXPECT(save_file::IsCutShort(save.data(), 99));
  EXPECT(save_file::IsCutShort(save.data(), save_file::kHeaderSize));
  EXPECT(!save_file::IsCutShort(save.data(), 101));  // longer: no sign of a write cut short
  EXPECT(save_file::IsCutShort(nullptr, 0));
  save[0xC] = 0;  // not a save (ControlMap.dat)
  EXPECT(!save_file::IsCutShort(save.data(), 50));
}

// The sum before END: of the bytes before it, with the header's size the
// data's own whatever the file's is.
void TestBodySum() {
  using save_file::BodySumMatches;
  const std::vector<uint8_t> d = Data(GameBlocks());
  const uint32_t end = uint32_t(d.size());
  EXPECT(BodySumMatches(d.data(), end));
  const std::vector<uint8_t> sealed = File(d, SealedTrailer());
  EXPECT(save_file::Le32(sealed.data() + 4) == end + kSealedSize);
  EXPECT(BodySumMatches(sealed.data(), end));
  // One byte other in a block's body, in the name, in the first byte.
  for (size_t at : {kTenthBlockAt + 20, size_t(0x20), size_t(0)}) {
    std::vector<uint8_t> bad = sealed;
    bad[at] ^= 0x01;
    EXPECT(!BodySumMatches(bad.data(), end));
  }
  // The last byte the sum covers, and the first it does not (its own).
  std::vector<uint8_t> bad = sealed;
  bad[end - 9] ^= 0x01;
  EXPECT(!BodySumMatches(bad.data(), end));
  // The stored sum itself other, in each of its bytes.
  for (size_t i = 0; i < 4; i++) {
    bad = sealed;
    bad[end - 8 + i] ^= 0x01;
    EXPECT(!BodySumMatches(bad.data(), end));
  }
  // Two bytes swapped keep a sum: what it cannot tell.
  bad = sealed;
  std::swap(bad[kTenthBlockAt + 20], bad[0x20]);
  EXPECT(BodySumMatches(bad.data(), end));
}

void TestSealedTrailer() {
  using save_file::IsSealedTrailer;
  const std::vector<uint8_t> t = SealedTrailer();
  EXPECT(IsSealedTrailer(Exact(t.data(), t.size()).get(), uint32_t(t.size())));
  // Its size, exactly.
  const size_t not_sealed[] = {0, 4, 11, 12, 13, 0x128, kSealedSize - 1, kSealedSize + 1};
  for (size_t size : not_sealed) {
    const std::vector<uint8_t> other = SealedTrailer(size);
    EXPECT(!IsSealedTrailer(Exact(other.data(), size).get(), uint32_t(size)));
  }
  // Each fixed field: the head's size, each of the 8 bytes after it, the
  // size of what was sealed.
  for (size_t at : {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 0x124, 0x125, 0x126, 0x127}) {
    std::vector<uint8_t> bad = t;
    bad[at] ^= 0x40;
    EXPECT(!IsSealedTrailer(bad.data(), uint32_t(bad.size())));
  }
  // The sealed bytes themselves are anything.
  std::vector<uint8_t> any = t;
  for (size_t at = 0x128; at < kSealedSize; at++) any[at] = uint8_t(at);
  EXPECT(IsSealedTrailer(any.data(), uint32_t(any.size())));
}

save_file::Save ClassifyFile(const std::vector<uint8_t>& file, const std::vector<uint32_t>& game) {
  return save_file::Classify(Exact(file.data(), file.size()).get(), uint32_t(file.size()), game.data());
}

void TestClassify() {
  using save_file::Kind;
  const std::vector<uint32_t> game = GameBlocks();
  const std::vector<uint8_t> d = Data(game);
  // This game's blocks with the 12 plain bytes.
  EXPECT(ClassifyFile(File(d, PlainTrailer()), game).kind == Kind::kPlain);
  // With Live's trailer: sealed, and its sum right.
  save_file::Save s = ClassifyFile(File(d, SealedTrailer()), game);
  EXPECT(s.kind == Kind::kSealed && s.sum_ok);
  // Sealed with a byte other in a block's body: still sealed, its sum wrong.
  std::vector<uint8_t> hit = File(d, SealedTrailer());
  hit[kTenthBlockAt + 20] ^= 0x01;
  s = ClassifyFile(hit, game);
  EXPECT(s.kind == Kind::kSealed && !s.sum_ok);
  // A trailer of any other size: damaged. Around the plain one's size and
  // the sealed one's, none, and a plain one with a byte after it.
  const size_t neither[] = {0, 1, 4, 11, 13, 100, kSealedSize - 1, kSealedSize + 1};
  for (size_t size : neither)
    EXPECT(ClassifyFile(File(d, SealedTrailer(size)), game).kind == Kind::kDamaged);
  std::vector<uint8_t> stray = PlainTrailer();
  stray.push_back(0);
  EXPECT(ClassifyFile(File(d, stray), game).kind == Kind::kDamaged);
  // 360 bytes that are not Live's.
  EXPECT(ClassifyFile(File(d, std::vector<uint8_t>(kSealedSize, 0x5A)), game).kind == Kind::kDamaged);
  // A save of another version: the tenth block larger, the save sound by
  // its own sizes, with any trailer. Which block, and both sizes.
  const std::vector<uint8_t> other = Data(GameBlocks(kTenthBlockOther));
  for (const std::vector<uint8_t>& trailer : {std::vector<uint8_t>(), PlainTrailer(), SealedTrailer()}) {
    s = ClassifyFile(File(other, trailer), game);
    EXPECT(s.kind == Kind::kOtherVersion);
    EXPECT(s.block == 9 && s.block_size == kTenthBlockOther && s.game_block_size == kTenthBlock);
  }
  // The first block that differs is the one named: here the third too.
  std::vector<uint32_t> two = GameBlocks(kTenthBlockOther);
  two[2] += 7;
  s = ClassifyFile(File(Data(two), PlainTrailer()), game);
  EXPECT(s.kind == Kind::kOtherVersion && s.block == 2 && s.block_size == game[2] + 7 && s.game_block_size == game[2]);
  // And the last block.
  std::vector<uint32_t> last = GameBlocks();
  last[31] = 10;
  s = ClassifyFile(File(Data(last), PlainTrailer()), game);
  EXPECT(s.kind == Kind::kOtherVersion && s.block == 31 && s.block_size == 10 && s.game_block_size == 9);
  // This game's save with a hit in what it is laid out by: damaged, not
  // another version. In SAVE, a BLOCK, a block's size, END.
  const std::vector<uint8_t> plain = File(d, PlainTrailer());
  for (size_t at : {size_t(0xC), kTenthBlockAt, kTenthBlockAt + 5, kTenthBlockAt + 6, d.size() - 4}) {
    std::vector<uint8_t> bad = plain;
    bad[at] ^= 0x04;
    EXPECT(ClassifyFile(bad, game).kind == Kind::kDamaged);
  }
  // Cut short, and nothing at all.
  const std::vector<uint8_t> cut(plain.begin(), plain.begin() + kTenthBlockAt + 20);
  EXPECT(ClassifyFile(cut, game).kind == Kind::kDamaged);
  EXPECT(ClassifyFile({}, game).kind == Kind::kDamaged);
}

// What the game's comparison is given, row by row. The checksum and the
// trailer's first 4 bytes here are any two numbers that differ.
void TestDecide() {
  using save_file::Decide;
  using save_file::Kind;
  using save_file::Line;
  constexpr uint32_t kCrc = 0xA2F4AD56, kWord = 0x00000128;
  const auto is = [](save_file::Decision d, uint32_t checksum, Line line) {
    return d.checksum == checksum && d.line == line;
  };
  // The one case the comparison is passed: sealed, the sum right, the
  // switch on. The game is given the trailer's own bytes.
  EXPECT(is(Decide(true, Kind::kSealed, true, kCrc, kWord), kWord, Line::kSealedLoaded));
  // Sealed with the sum wrong: the game's own checksum, refused.
  EXPECT(is(Decide(true, Kind::kSealed, false, kCrc, kWord), kCrc, Line::kSealedDamaged));
  // The switch off: the game's own checksum whatever the sum.
  EXPECT(is(Decide(false, Kind::kSealed, true, kCrc, kWord), kCrc, Line::kSealedSwitchOff));
  EXPECT(is(Decide(false, Kind::kSealed, false, kCrc, kWord), kCrc, Line::kSealedSwitchOff));
  // Every other kind, the switch on or off, the sum's flag either way: the
  // game's own checksum, and why it will not match.
  for (bool on : {true, false}) {
    for (bool sum : {true, false}) {
      EXPECT(is(Decide(on, Kind::kPlain, sum, kCrc, kWord), kCrc, Line::kChecksumWrong));
      EXPECT(is(Decide(on, Kind::kOtherVersion, sum, kCrc, kWord), kCrc, Line::kOtherVersion));
      EXPECT(is(Decide(on, Kind::kDamaged, sum, kCrc, kWord), kCrc, Line::kDamaged));
      // The checksum is the trailer's: the game loads the save, nothing to say.
      EXPECT(is(Decide(on, Kind::kPlain, sum, kCrc, kCrc), kCrc, Line::kNone));
      EXPECT(is(Decide(on, Kind::kOtherVersion, sum, kCrc, kCrc), kCrc, Line::kNone));
      EXPECT(is(Decide(on, Kind::kDamaged, sum, kCrc, kCrc), kCrc, Line::kNone));
    }
    // With the switch off the game is given its checksum in every row.
    for (Kind kind : {Kind::kPlain, Kind::kSealed, Kind::kOtherVersion, Kind::kDamaged})
      for (bool sum : {true, false}) EXPECT(Decide(false, kind, sum, kCrc, on ? kWord : kCrc).checksum == kCrc);
  }
  EXPECT(is(Decide(false, Kind::kSealed, true, kCrc, kCrc), kCrc, Line::kNone));
  EXPECT(is(Decide(true, Kind::kSealed, false, kCrc, kCrc), kCrc, Line::kNone));
}

// ---- a Complete Edition save in this game's layout ----------------------------

// A save's data with blocks of these bodies, its sum right, the header's
// size the data's (File makes it the file's).
std::vector<uint8_t> DataOf(const std::vector<std::vector<uint8_t>>& bodies) {
  std::vector<uint8_t> d(0x110, 0);
  d[0] = 0x39;
  d[8] = 0x77;  // the count of the scripts' globals: any
  std::memcpy(&d[0xC], "SAVE", 4);
  for (size_t i = 0; i < 0x100; i += 2) d[0x10 + i] = uint8_t('a' + i / 2 % 26);
  for (const std::vector<uint8_t>& body : bodies) {
    const size_t at = d.size();
    d.resize(at + 9);
    std::memcpy(&d[at], "BLOCK", 5);
    Put32(d, at + 5, uint32_t(9 + body.size()));
    d.insert(d.end(), body.begin(), body.end());
  }
  const size_t at = d.size();
  d.resize(at + 8, 0);
  std::memcpy(&d[at + 4], "END", 4);
  Put32(d, 4, uint32_t(d.size()));
  uint32_t sum = 0;
  for (size_t i = 0; i < at; i++) sum += d[i];
  Put32(d, at, sum);
  return d;
}

// The three blocks as the two games write them (save_file.h).
constexpr uint32_t kRadarNarrow = 9 + 16 + 150 * (31 + 30 + 39);  // 15025
constexpr uint32_t kRadarWide = 9 + 16 + 150 * (31 + 60 + 39);    // 19525
constexpr uint32_t kStatsRestSize = 5840;
constexpr uint32_t kStats = 9 + 20 * 4 + kStatsRestSize;                // 5929
constexpr uint32_t kStatsMarked = 9 + 12 + 23 * 4 + kStatsRestSize;    // 5953
constexpr uint32_t kRadio = 9 + 3 + 20 * 144 + 3 * 41 + 256;           // 3271
constexpr uint32_t kRadioOther = 9 + 3 + 23 * 144 + 3 * 41 + 256;      // 3703
constexpr uint8_t kMarkers[12] = {0x23, 0x0A, 0x28, 0x02, 0xA7, 0xFB, 0x35, 0x02, 0x59, 0x29, 0x2C, 0x02};

// This made-up game's 32 blocks: the three at their sizes, the scripts
// 200 bytes, the rest small.
std::vector<uint32_t> ConvGameBlocks(uint32_t radar = kRadarNarrow) {
  std::vector<uint32_t> b = GameBlocks();
  b[3] = 200;
  b[9] = radar;
  b[13] = kStats;
  b[16] = kRadio;
  return b;
}

// The blips: 140 saved, the last 10 missing (index -1). Their names in
// UTF-16 (the Complete Edition's), and what is in each wide name's slot
// after its terminator.
constexpr uint32_t kSavedBlips = 140;
const std::u16string kThirty = u"ABCDEFGHIJKLMNOPQRSTUVWXYZabcd";  // no room for a terminator
const std::u16string kTwentyNine = u"ABCDEFGHIJKLMNOPQRSTUVWXYZabc";
std::u16string BlipName(uint32_t r) {
  switch (r) {
    case 1: return kThirty;
    case 2: return kTwentyNine;
    case 3: return u"Pay 'n' Spray";
    case 4: return u"Łódź";  // characters above FFh: their low bytes
    default: return r % 5 == 0 ? u"" : u"Blip " + std::u16string(1, char16_t(u'A' + r % 26));
  }
}
constexpr char16_t kJunk = 0x4A4A;  // 'J' 'J' after the terminator of every third name

std::vector<uint8_t> RadarBody(bool wide) {
  std::vector<uint8_t> b;
  for (uint32_t i = 0; i < 12; i++) b.push_back(uint8_t(0x70 + i));  // 3 words
  b.push_back(uint8_t(kSavedBlips)), b.push_back(0), b.push_back(0), b.push_back(0);
  for (uint32_t r = 0; r < 150; r++) {
    const uint32_t index = r < kSavedBlips ? r * 3 : 0xFFFFFFFFu;
    for (int i = 0; i < 4; i++) b.push_back(uint8_t(index >> (8 * i)));
    for (uint32_t k = 4; k < 31; k++) b.push_back(uint8_t(0xC0 + (r * 31 + k) % 50));
    const std::u16string name = BlipName(r);
    if (wide) {
      for (uint32_t c = 0; c < 30; c++) {
        const char16_t ch = c < name.size() ? name[c] : c > name.size() && r % 3 == 0 ? kJunk : 0;
        b.push_back(uint8_t(ch)), b.push_back(uint8_t(ch >> 8));
      }
    } else {
      // The game's narrow name: low bytes, at most 29 of them, then zeros.
      for (uint32_t c = 0; c < 30; c++) b.push_back(c < 29 && c < name.size() ? uint8_t(name[c]) : 0);
    }
    for (uint32_t k = 0; k < 39; k++) b.push_back(uint8_t(0x60 + (r + k) % 32));
  }
  return b;
}

// Stats: the markers or none, the values, one per station, each 4 bytes
// found nowhere else in the save, then the rest.
uint32_t StationValue(uint32_t k) { return 0x3F5A00E1u | k << 8; }
std::vector<uint8_t> StatsBody(bool markers, uint32_t values) {
  std::vector<uint8_t> b;
  if (markers) b.insert(b.end(), kMarkers, kMarkers + 12);
  for (uint32_t k = 0; k < values; k++)
    for (int i = 0; i < 4; i++) b.push_back(uint8_t(StationValue(k) >> (8 * i)));
  for (uint32_t k = 0; k < kStatsRestSize; k++) b.push_back(uint8_t(k % 199));
  return b;
}

// Radio: 3 bytes, a slot per station each starting with D0h + its number,
// the rest.
std::vector<uint8_t> StationSlot(uint32_t s) {
  std::vector<uint8_t> b = {uint8_t(0xD0 + s), 0x5C};
  for (uint32_t k = 2; k < 144; k++) b.push_back(uint8_t(k + s));
  return b;
}
std::vector<uint8_t> RadioBody(uint32_t stations) {
  std::vector<uint8_t> b = {0x31, 0x32, 0x33};
  for (uint32_t s = 0; s < stations; s++) {
    const std::vector<uint8_t> slot = StationSlot(s);
    b.insert(b.end(), slot.begin(), slot.end());
  }
  for (uint32_t k = 0; k < 3 * 41 + 256; k++) b.push_back(uint8_t(0x90 + k % 7));
  return b;
}

// The bodies of a save with these three blocks; every other block the
// made-up game's size, its bytes its number's. scripts_more: bytes more in
// block 3.
std::vector<std::vector<uint8_t>> Bodies(bool wide, bool markers, uint32_t values, uint32_t stations,
                                         uint32_t scripts_more = 0) {
  const std::vector<uint32_t> game = ConvGameBlocks();
  std::vector<std::vector<uint8_t>> bodies;
  for (uint32_t i = 0; i < 32; i++) {
    if (i == 9) bodies.push_back(RadarBody(wide));
    else if (i == 13) bodies.push_back(StatsBody(markers, values));
    else if (i == 16) bodies.push_back(RadioBody(stations));
    else bodies.emplace_back(game[i] - 9 + (i == 3 ? scripts_more : 0), uint8_t(i * 5 + 1));
  }
  return bodies;
}
std::vector<uint8_t> SaveData(bool wide, bool markers, uint32_t values, uint32_t stations, uint32_t scripts_more = 0) {
  return DataOf(Bodies(wide, markers, values, stations, scripts_more));
}
// As the Complete Edition writes it with the markers, without them, and as
// this game writes it.
std::vector<uint8_t> Complete() { return SaveData(true, true, 23, 23); }
std::vector<uint8_t> CompleteFirst() { return SaveData(true, false, 20, 20); }
std::vector<uint8_t> ThisGame(bool wide = false) { return SaveData(wide, false, 20, 20); }

struct Conversion {
  bool ok;
  std::vector<uint8_t> out;
  save_file::Converted what;
};
Conversion Convert(const std::vector<uint8_t>& file, const std::vector<uint32_t>& game) {
  Conversion c;
  c.ok = save_file::ConvertOtherVersion(Exact(file.data(), file.size()).get(), uint32_t(file.size()), game.data(),
                                        c.out, c.what);
  return c;
}
bool Contains(const std::vector<uint8_t>& d, const uint8_t* p, size_t n) {
  return std::search(d.begin(), d.end(), p, p + n) != d.end();
}
bool Contains(const std::vector<uint8_t>& d, const std::vector<uint8_t>& p) { return Contains(d, p.data(), p.size()); }
std::vector<uint8_t> Word(uint32_t v) { return {uint8_t(v), uint8_t(v >> 8), uint8_t(v >> 16), uint8_t(v >> 24)}; }
// Where block i starts in a save with these block sizes.
size_t BlockAt(const std::vector<uint32_t>& sizes, uint32_t i) {
  size_t at = 0x110;
  for (uint32_t k = 0; k < i; k++) at += sizes[k];
  return at;
}

// A Complete Edition save with the markers: all three blocks converted,
// and the result is byte for byte the save this game writes, with the
// trailer it had.
void TestConvertComplete() {
  using save_file::Kind;
  const std::vector<uint32_t> game = ConvGameBlocks();
  const std::vector<uint8_t> ce = Complete();
  save_file::Blocks blocks;
  EXPECT(save_file::Walk(ce.data(), uint32_t(ce.size()), blocks));
  EXPECT(blocks.size[9] == kRadarWide && blocks.size[13] == kStatsMarked && blocks.size[16] == kRadioOther);
  for (const std::vector<uint8_t>& trailer : {PlainTrailer(), SealedTrailer()}) {
    const std::vector<uint8_t> file = File(ce, trailer);
    // The case is reached: the game would refuse this save, at the Radar.
    const save_file::Save before = ClassifyFile(file, game);
    EXPECT(before.kind == Kind::kOtherVersion && before.block == 9);
    const Conversion c = Convert(file, game);
    EXPECT(c.ok && c.what.radar && c.what.stats && c.what.radio);
    EXPECT(c.out == File(ThisGame(), trailer));
    // What the load checks: this game's blocks, the header's size the
    // file's, the sum the data's, the trailer's bytes the same.
    const uint32_t end = save_file::DataEnd(c.out.data(), uint32_t(c.out.size()));
    EXPECT(end == ThisGame().size());
    EXPECT(save_file::Le32(c.out.data() + 4) == c.out.size());
    EXPECT(save_file::BodySumMatches(c.out.data(), end));
    EXPECT(std::equal(c.out.begin() + end, c.out.end(), trailer.begin(), trailer.end()));
    const save_file::Save after = ClassifyFile(c.out, game);
    EXPECT(after.kind == (trailer.size() == 12 ? Kind::kPlain : Kind::kSealed));
    if (trailer.size() != 12) EXPECT(after.sum_ok);
  }
  // What was dropped is gone, not only what was kept there: the markers,
  // the values and the slots of stations 20 to 22. Each is in the input.
  const Conversion c = Convert(File(ce, PlainTrailer()), game);
  EXPECT(Contains(ce, kMarkers, 12) && !Contains(c.out, kMarkers, 12));
  for (uint32_t k = 0; k < 23; k++) {
    EXPECT(Contains(ce, Word(StationValue(k))));
    EXPECT(Contains(c.out, Word(StationValue(k))) == (k < 20));
    EXPECT(Contains(ce, StationSlot(k)));
    EXPECT(Contains(c.out, StationSlot(k)) == (k < 20));
  }
  // The wide names' junk is in the input and not in the result.
  const uint8_t junk[2] = {0x4A, 0x4A};
  EXPECT(Contains(ce, junk, 2) && !Contains(c.out, junk, 2));
}

// The narrow names, record by record: the low byte of each character to
// the terminator, at most 29, then zeros; missing blips converted alike.
void TestConvertBlipNames() {
  const std::vector<uint32_t> game = ConvGameBlocks();
  const std::vector<uint8_t> ce = Complete();
  const Conversion c = Convert(File(ce, PlainTrailer()), game);
  EXPECT(c.ok);
  if (!c.ok) return;
  const size_t radar = BlockAt(game, 9);
  EXPECT(save_file::Le32(c.out.data() + radar + 5) == kRadarNarrow);
  const auto record = [&](uint32_t r) { return c.out.data() + radar + 9 + 16 + r * 100; };
  const auto name = [&](uint32_t r) { return std::string(reinterpret_cast<const char*>(record(r) + 31), 30); };
  // 30 characters and no terminator: the first 29 and a zero.
  EXPECT(name(1) == std::string("ABCDEFGHIJKLMNOPQRSTUVWXYZabc") + std::string(1, '\0'));
  // 29: all of them.
  EXPECT(name(2) == std::string("ABCDEFGHIJKLMNOPQRSTUVWXYZabc") + std::string(1, '\0'));
  // Junk after the terminator in the input (record 3), none in the name.
  const size_t ce_radar = BlockAt(ConvGameBlocks(kRadarWide), 9);
  const uint8_t* ce_name3 = ce.data() + ce_radar + 9 + 16 + 3 * 130 + 31;
  EXPECT(ce_name3[2 * 14] == 0x4A && ce_name3[2 * 14 + 1] == 0x4A);
  EXPECT(name(3) == std::string("Pay 'n' Spray") + std::string(30 - 13, '\0'));
  // Characters above FFh: their low bytes.
  EXPECT(name(4) == std::string("\x41\xF3\x64\x7A") + std::string(26, '\0'));
  // An empty name: zeros.
  EXPECT(name(10) == std::string(30, '\0'));
  // Missing blips: 10 in the input, still index -1, their records whole.
  uint32_t missing = 0;
  for (uint32_t r = 0; r < 150; r++)
    if (save_file::Le32(ce.data() + ce_radar + 9 + 16 + r * 130) == 0xFFFFFFFFu) missing++;
  EXPECT(missing == 150 - kSavedBlips && missing > 0);
  for (uint32_t r = kSavedBlips; r < 150; r++) {
    EXPECT(save_file::Le32(record(r)) == 0xFFFFFFFFu);
    EXPECT(name(r) == (r % 5 == 0 ? std::string(30, '\0') : std::string("Blip ") + char('A' + r % 26) + std::string(24, '\0')));
  }
  // The bytes around each name are the record's own: its head and tail.
  const std::vector<uint8_t> want = ThisGame();
  EXPECT(std::equal(want.begin() + radar, want.begin() + radar + kRadarNarrow, c.out.begin() + radar));
}

// A Complete Edition save without the markers: the Stats block is this
// game's, as is the Radio block with 20 stations; only the Radar.
void TestConvertCompleteFirst() {
  const std::vector<uint32_t> game = ConvGameBlocks();
  const std::vector<uint8_t> ce = CompleteFirst();
  save_file::Blocks blocks;
  EXPECT(save_file::Walk(ce.data(), uint32_t(ce.size()), blocks));
  EXPECT(blocks.size[9] == kRadarWide && blocks.size[13] == kStats && blocks.size[16] == kRadio);
  EXPECT(ClassifyFile(File(ce, PlainTrailer()), game).kind == save_file::Kind::kOtherVersion);
  const Conversion c = Convert(File(ce, PlainTrailer()), game);
  EXPECT(c.ok && c.what.radar && !c.what.stats && !c.what.radio);
  EXPECT(c.out == File(ThisGame(), PlainTrailer()));
}

// The Japanese game writes the wide names itself: the Radar block is left
// as it is, junk and all; the other two are converted.
void TestConvertJapanese() {
  const std::vector<uint32_t> game = ConvGameBlocks(kRadarWide);
  const std::vector<uint8_t> ce = Complete();
  const save_file::Save before = ClassifyFile(File(ce, PlainTrailer()), game);
  EXPECT(before.kind == save_file::Kind::kOtherVersion && before.block == 13);
  const Conversion c = Convert(File(ce, PlainTrailer()), game);
  EXPECT(c.ok && !c.what.radar && c.what.stats && c.what.radio);
  EXPECT(c.out == File(ThisGame(true), PlainTrailer()));
  const size_t radar = BlockAt(game, 9);
  EXPECT(std::equal(ce.begin() + radar, ce.begin() + radar + kRadarWide, c.out.begin() + radar));
  EXPECT(ClassifyFile(c.out, game).kind == save_file::Kind::kPlain);
}

// Not converted, the caller keeps saying another version: a block other
// than the three of another size, one of the three of a size neither
// game's, Stats without its markers at the marked size, this game's Stats
// too small to hold the values, this game's own save.
void TestConvertRefused() {
  const std::vector<uint32_t> game = ConvGameBlocks();
  const auto refused = [&](const std::vector<uint8_t>& data, const std::vector<uint32_t>& g) {
    const Conversion c = Convert(File(data, PlainTrailer()), g);
    return !c.ok && c.out.empty() && !c.what.radar && !c.what.stats && !c.what.radio;
  };
  const auto block_size = [](const std::vector<uint8_t>& data, uint32_t i) {
    save_file::Blocks blocks;
    return save_file::Walk(data.data(), uint32_t(data.size()), blocks) ? blocks.size[i] : 0;
  };
  // An episode's save, or a script's stack below zero: block 3 larger,
  // the three blocks the Complete Edition's.
  const std::vector<uint8_t> episode = SaveData(true, true, 23, 23, 16);
  EXPECT(ClassifyFile(File(episode, PlainTrailer()), game).block == 3);
  EXPECT(refused(episode, game));
  // Block 0 and block 31 of another size.
  for (uint32_t i : {0u, 31u}) {
    std::vector<uint32_t> g = game;
    g[i] += 4;
    EXPECT(refused(Complete(), g));
  }
  // Radar: the file's wide, and this game's neither narrow nor wide; the
  // file's neither, and this game's narrow; the file's narrow, and this
  // game's wide.
  EXPECT(refused(Complete(), ConvGameBlocks(kRadarNarrow + 100)));
  std::vector<std::vector<uint8_t>> bodies = Bodies(true, true, 23, 23);
  bodies[9].resize(bodies[9].size() + 4, 0x4A);
  const std::vector<uint8_t> radar_other = DataOf(bodies);
  EXPECT(block_size(radar_other, 9) == kRadarWide + 4);
  EXPECT(refused(radar_other, game));
  EXPECT(refused(SaveData(false, true, 23, 23), ConvGameBlocks(kRadarWide)));
  EXPECT(Convert(File(SaveData(false, true, 23, 23), PlainTrailer()), game).ok);  // the Radar refused it
  // Stats: the markers' size with a marker byte other, each one; 24 values.
  for (size_t i = 0; i < 12; i++) {
    std::vector<uint8_t> bad = Complete();
    bad[BlockAt(ConvGameBlocks(kRadarWide), 13) + 9 + i] ^= 0x10;
    // (the sum is not looked at here)
    EXPECT(refused(bad, game));
  }
  EXPECT(refused(SaveData(true, true, 24, 23), game));
  // Stats without the markers: 23 values, and 26, which is the marked
  // size, the first 12 bytes values and not the markers.
  EXPECT(refused(SaveData(false, false, 23, 20), game));
  const std::vector<uint8_t> unmarked = SaveData(true, false, 26, 23);
  EXPECT(block_size(unmarked, 13) == kStatsMarked);
  EXPECT(refused(unmarked, game));
  // This game's Stats smaller than its 20 values (9 + 80 bytes), the
  // file's the markers and 3 values more: nothing is read past the
  // block. At 9 + 80 it is converted, the values all there is.
  for (uint32_t stats : {9u, 9u + 79u, 9u + 80u}) {
    std::vector<uint32_t> g = ConvGameBlocks(kRadarWide);
    g[13] = stats;
    bodies = Bodies(true, true, 23, 20);
    bodies[13].resize(stats - 9 + 12 + 12);
    const std::vector<uint8_t> small = DataOf(bodies);
    EXPECT(block_size(small, 13) == stats + 24);
    if (stats < 9 + 80) {
      EXPECT(refused(small, g));
    } else {
      const Conversion c = Convert(File(small, PlainTrailer()), g);
      EXPECT(c.ok && !c.what.radar && c.what.stats && !c.what.radio);
    }
  }
  // Radio: 22 and 24 stations.
  EXPECT(refused(SaveData(true, true, 23, 22), game));
  EXPECT(refused(SaveData(true, true, 23, 24), game));
  // This game's own save: nothing to change.
  EXPECT(refused(ThisGame(), game));
}

// Cut short, in memory of just that size, or garbled: not converted, and
// nothing read past the end. Cut in the trailer: the data is whole and is
// converted, the trailer carried over as short as it is.
void TestConvertCut() {
  const std::vector<uint32_t> game = ConvGameBlocks();
  const std::vector<uint32_t> ce_sizes = ConvGameBlocks(kRadarWide);
  const std::vector<uint8_t> data = Complete();
  const std::vector<uint8_t> file = File(data, PlainTrailer());
  const size_t radar = BlockAt(ce_sizes, 9), stats = radar + kRadarWide, radio = BlockAt(ce_sizes, 16);
  std::vector<size_t> cuts = {0, 4, 0xF, 0x10F, 0x110, 0x115, radar + 8, radar + 9 + 15, radar + 9 + 16 + 75 * 130 + 40,
                              stats - 1, stats + 9 + 5, radio + 9 + 3 + 21 * 144, data.size() - 9};
  for (size_t back = 1; back <= 8; back++) cuts.push_back(data.size() - back);
  for (size_t n = 0; n < data.size(); n += 997) cuts.push_back(n);
  for (size_t n : cuts) {
    const Conversion c = Convert(std::vector<uint8_t>(file.begin(), file.begin() + n), game);
    EXPECT(!c.ok && c.out.empty());
  }
  const Conversion c = Convert(std::vector<uint8_t>(file.begin(), file.begin() + data.size() + 5), game);
  EXPECT(c.ok && c.out.size() == ThisGame().size() + 5);
  EXPECT(std::equal(c.out.end() - 5, c.out.end(), PlainTrailer().begin()));
  // Garbled: a block's size past the end, a BLOCK, END.
  for (size_t at : {radar + 5, radar + 8, radar, data.size() - 3}) {
    std::vector<uint8_t> bad = file;
    bad[at] ^= 0x40;
    EXPECT(!Convert(bad, game).ok);
  }
}

// ---- loading a Complete Edition save -------------------------------------------

// The load as the game makes it of a file: its data cut at the size this
// game's has, and the 4 bytes after the piece its checksum is set against.
constexpr uint32_t kGameChecksum = 0xA2F4AD56;  // the game's checksum of its piece: any number
constexpr uint32_t kTrailerCrc = 0x44332211;  // the first 4 bytes of PlainTrailer
struct Loaded {
  save_file::OtherVersionLoad load;
  uint32_t game_word;
};
Loaded Load(const std::vector<uint8_t>& file, uint32_t original_checksum, bool sealed_loads = true,
            uint32_t game_data_size = uint32_t(ThisGame().size())) {
  const std::vector<uint32_t> game = ConvGameBlocks();
  const uint32_t game_word = save_file::Le32(file.data() + game_data_size);
  return {save_file::LoadOtherVersion(Exact(file.data(), file.size()).get(), uint32_t(file.size()), game.data(),
                                      game_data_size, sealed_loads, game_word, original_checksum),
          game_word};
}
// Refused after the conversion: the comparison cannot pass, nothing is
// given to the game.
bool Refused(const Loaded& l, save_file::ConvertLine line) {
  return l.load.line == line && l.load.checksum != l.game_word && l.load.data.empty();
}
// Loaded: the comparison passes, and the game's copy becomes this game's
// save, every byte of it, as long as the copy is.
bool LoadedAs(const Loaded& l, save_file::ConvertLine line, const std::vector<uint8_t>& want_file) {
  const size_t size = ThisGame().size();
  return l.load.line == line && l.load.checksum == l.game_word && l.load.data.size() == size &&
         l.load.data_size == size && std::equal(l.load.data.begin(), l.load.data.end(), want_file.begin());
}

// A plain trailer: loaded converted when its checksum is the one of the
// data as read; refused as damaged when not, and the game's own checksum
// or the 4 bytes it compares do not stand in for it.
void TestLoadPlain() {
  using save_file::ConvertLine;
  const std::vector<uint8_t> file = File(Complete(), PlainTrailer());
  // The case is reached: the game takes a piece of the data and 4 bytes
  // from inside it, not the trailer's.
  EXPECT(ClassifyFile(file, ConvGameBlocks()).kind == save_file::Kind::kOtherVersion);
  EXPECT(file.size() > ThisGame().size() + 12);
  const Loaded right = Load(file, kTrailerCrc);
  EXPECT(right.game_word != kTrailerCrc && right.game_word != kGameChecksum);
  EXPECT(LoadedAs(right, ConvertLine::kLoaded, File(ThisGame(), PlainTrailer())));
  EXPECT(right.load.what.radar && right.load.what.stats && right.load.what.radio);
  // What the game held before is not what it is given: the data differs
  // from the piece it took of the file.
  EXPECT(!std::equal(right.load.data.begin(), right.load.data.end(), file.begin()));
  // The checksum wrong by one bit.
  EXPECT(Refused(Load(file, kTrailerCrc ^ 1), ConvertLine::kChecksumWrong));
  // The data's checksum set against the 4 bytes the game compares: still
  // refused.
  EXPECT(Refused(Load(file, right.game_word), ConvertLine::kChecksumWrong));
  // The switch is about sealed saves only.
  EXPECT(LoadedAs(Load(file, kTrailerCrc, false), ConvertLine::kLoaded, File(ThisGame(), PlainTrailer())));
  // A Complete Edition save without the Stats markers: the Radar alone.
  const Loaded first = Load(File(CompleteFirst(), PlainTrailer()), kTrailerCrc);
  EXPECT(LoadedAs(first, ConvertLine::kLoaded, File(ThisGame(), PlainTrailer())));
  EXPECT(first.load.what.radar && !first.load.what.stats && !first.load.what.radio);
}

// A sealed trailer: the checksum cannot be had, whatever it is said to be;
// the sum of the data as read decides, and the switch.
void TestLoadSealed() {
  using save_file::ConvertLine;
  const std::vector<uint8_t> file = File(Complete(), SealedTrailer());
  for (uint32_t crc : {kTrailerCrc, 0u, 0x128u})
    EXPECT(LoadedAs(Load(file, crc), ConvertLine::kSealedLoaded, File(ThisGame(), SealedTrailer())));
  // A byte of block 0 changed: the converted data's own sum is made anew
  // and is right, the file's is not.
  std::vector<uint8_t> bad = file;
  bad[0x110 + 9] ^= 0x01;
  EXPECT(!save_file::BodySumMatches(bad.data(), uint32_t(Complete().size())));
  EXPECT(Refused(Load(bad, kTrailerCrc), ConvertLine::kSealedDamaged));
  std::vector<uint8_t> out;
  save_file::Converted what;
  EXPECT(save_file::ConvertOtherVersion(bad.data(), uint32_t(bad.size()), ConvGameBlocks().data(), out, what));
  EXPECT(save_file::BodySumMatches(out.data(), uint32_t(ThisGame().size())));
  // The switch off: refused, the sum right or wrong.
  EXPECT(Refused(Load(file, kTrailerCrc, false), ConvertLine::kSealedSwitchOff));
  EXPECT(Refused(Load(bad, kTrailerCrc, false), ConvertLine::kSealedSwitchOff));
}

// A trailer that is neither, and data the game's copy is not as long as.
void TestLoadRefused() {
  using save_file::ConvertLine;
  // Cut in the trailer: converted, but its end is not a checksum's.
  std::vector<uint8_t> cut = File(Complete(), PlainTrailer());
  cut.resize(cut.size() - 7);
  EXPECT(Refused(Load(cut, kTrailerCrc), ConvertLine::kDamaged));
  // The game's copy 4 bytes longer or shorter than the converted data.
  const std::vector<uint8_t> file = File(Complete(), PlainTrailer());
  const uint32_t size = uint32_t(ThisGame().size());
  for (uint32_t game_size : {size + 4, size - 4}) {
    const Loaded l = Load(file, kTrailerCrc, true, game_size);
    EXPECT(Refused(l, ConvertLine::kSizeWrong));
    EXPECT(l.load.data_size == size);
  }
}

// Not converted: an episode's save (block 3 larger), a save of a block
// layout no version has. The load then goes on as before the conversion
// was known (hook_0061ED8D): Classify and Decide, which give the game its
// own checksum and the line that names both causes; nothing is given to
// the game's copy.
void TestLoadNotConverted() {
  using save_file::ConvertLine;
  const std::vector<uint8_t> episode = File(SaveData(true, true, 23, 23, 16), PlainTrailer());
  EXPECT(ClassifyFile(episode, ConvGameBlocks()).block == 3);
  const std::vector<uint8_t> other = File(SaveData(true, true, 23, 22), PlainTrailer());
  for (const std::vector<uint8_t>* f : {&episode, &other}) {
    for (bool on : {true, false}) {
      // The data's checksum right or not: it is not looked at.
      for (uint32_t crc : {kTrailerCrc, 0u}) {
        const Loaded l = Load(*f, crc, on);
        EXPECT(l.load.line == ConvertLine::kNotConverted);
        EXPECT(l.load.data.empty());
        const save_file::Save save = ClassifyFile(*f, ConvGameBlocks());
        EXPECT(save.kind == save_file::Kind::kOtherVersion);
        const save_file::Decision d = save_file::Decide(on, save.kind, save.sum_ok, kGameChecksum, l.game_word);
        EXPECT(d.checksum == kGameChecksum && d.line == save_file::Line::kOtherVersion);
      }
    }
  }
}

// The log's list: each block named when it was converted, and only then.
// The Complete Edition is named only when a block only it writes was
// converted: a save whose Radar alone was converted (one of the Complete
// Edition without the markers, or of 1.0.8.0 in Japanese) is not
// attributed to it.
void TestConvertedBlocks() {
  using save_file::ConvertedBlocks;
  for (int m = 0; m < 8; m++) {
    const save_file::Converted what = {bool(m & 1), bool(m & 2), bool(m & 4)};
    const std::string s = ConvertedBlocks(what);
    EXPECT((s.find("blip") != std::string::npos) == bool(m & 1));
    EXPECT((s.find("Radar") == std::string::npos));
    EXPECT((s.find("statistics") != std::string::npos) == bool(m & 2));
    EXPECT((s.find("stations") != std::string::npos) == bool(m & 4));
    EXPECT(save_file::OnlyCompleteEditionWrites(what) == bool(m & 6));
  }
  // A Complete Edition save without the markers and one of 1.0.8.0 in
  // Japanese are the same layout: the Radar alone is converted, and the
  // log cannot tell which it was.
  EXPECT(CompleteFirst() == ThisGame(true));
  const Conversion first = Convert(File(CompleteFirst(), PlainTrailer()), ConvGameBlocks());
  EXPECT(first.ok && first.what.radar && !save_file::OnlyCompleteEditionWrites(first.what));
  EXPECT(save_file::OnlyCompleteEditionWrites(Convert(File(Complete(), PlainTrailer()), ConvGameBlocks()).what));
}

}  // namespace

int main() {
  TestErrorText();
  TestErrorHasFile();
  TestSmallestSave();
  TestWalk();
  TestIsCutShort();
  TestBodySum();
  TestSealedTrailer();
  TestClassify();
  TestDecide();
  TestConvertComplete();
  TestConvertBlipNames();
  TestConvertCompleteFirst();
  TestConvertJapanese();
  TestConvertRefused();
  TestConvertCut();
  TestLoadPlain();
  TestLoadSealed();
  TestLoadRefused();
  TestLoadNotConverted();
  TestConvertedBlocks();
  if (g_failures) {
    std::fprintf(stderr, "%d check(s) failed\n", g_failures);
    return 1;
  }
  std::puts("save_file_test: ok");
  return 0;
}
