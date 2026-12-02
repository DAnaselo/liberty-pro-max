// Gameplay fixes and extras, second round, for 1.0.8.0. The scripts' side was read from the game's own
// script.img (decrypted with the key the executable holds, disassembled
// with the opcode table of its interpreter, 006240F0). Options:
//   GTAIV_OUT_OF_COMMISSION_FIX: the bike-to-helicopter climb in the last
//     mission (finale2: "Out of Commission" and "A Revenger's Tragedy")
//     does not get harder above 30 fps;
//   GTAIV_PHONE_CHEATS (off by default): two phone cheats for Niko: 458-555-0100 the
//     beta's gloves, 288-555-0100 the beta's hair (dialled again: back);
//   GTAIV_ALT_DIALOGUE (off by default): missions play the other variant
//     of their car banter, the one a retry plays;
//   GTAIV_PLAYER_FULL_DAMAGE: Niko takes guns' whole damage, not a third
//     of it (two thirds from explosions, fire and thrown objects; melee is
//     never scaled);
//   GTAIV_SAVE_HEALTH_CAP: a save's health over 200 (a trainer's) loads
//     as 200.

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstdint>
#include <cstring>
#include <initializer_list>
#include <span>
#include <string>
#include <string_view>

#include "guest_string.h"
#include "hook_util.h"
#include "option.h"
#include "seasonal_events.h"
#include "runtime/lifted.h"
#include "runtime/log.h"
#include "runtime/runtime.h"

namespace recomp::gen {

void f_00B51C70_lifted(Ctx& c);
void f_0084D2B0_lifted(Ctx& c);
void f_008B3A30_lifted(Ctx& c);
void f_00B1B350_lifted(Ctx& c);
bool GtaivInstantStopTaxi();  // display_menu.cpp
bool GtaivDisableWardrobeTransition();
bool GtaivAlternativeDialogues();

using namespace hook;

namespace {

// The script virtual machine (rage::scrThread::Run, 006240F0).
constexpr gaddr kCurrentThread = 0x01794FB4;  // the thread running now
constexpr gaddr kGlobals = 0x01794FC0;        // the globals' array
constexpr gaddr kGlobalCount = 0x01794FC4;
constexpr gaddr kFindProgram = 0x00627500;    // esi: program hash; returns it
constexpr gaddr kFindNative = 0x00626AF0;     // esi: native hash; its handler
constexpr gaddr kEpisode = 0x0112D754;        // 0: IV, 1: TLAD, 2: TBoGT

// thread +08 its program's hash, +10 the offset of the instruction it runs
// (set by NATIVE); program +08 the code, +10 its size. At load each
// NATIVE's hash (bytes 3..6: op, arguments, results, hash) is replaced by
// its handler (006252D0).
constexpr uint8_t kOpNative = 0x2D, kOpI2F = 0x25, kOpPushF = 0x2A, kOpJmp = 0x22,
                  kOpCall = 0x2E, kOpEnter = 0x2F, kOpPushS = 0x28, kOpPGlobal = 0x40,
                  kOpIAdd = 0x01, kOpPush0 = 0x60;

struct ScriptCode {
  uint32_t code = 0, size = 0, pc = 0;
  bool Has(uint32_t off, uint32_t n) const { return code && n <= size && off <= size - n; }
  uint8_t U8(uint32_t off) const { return Rd8(code + off); }
  uint16_t U16(uint32_t off) const { return uint16_t(U8(off) | U8(off + 1) << 8); }
  uint32_t U32(uint32_t off) const {
    return uint32_t(U8(off)) | uint32_t(U8(off + 1)) << 8 | uint32_t(U8(off + 2)) << 16 |
           uint32_t(U8(off + 3)) << 24;
  }
  // NATIVE with `in` arguments and `out` results calling `handler` at off.
  bool Native(uint32_t off, uint8_t in, uint8_t out, uint32_t handler) const {
    return Has(off, 7) && U8(off) == kOpNative && U8(off + 1) == in && U8(off + 2) == out &&
           U32(off + 3) == handler;
  }
};

// The code of the script whose native is being called, and where.
ScriptCode CurrentScript(Ctx& c) {
  ScriptCode s;
  const uint32_t thread = Rd32(kCurrentThread);
  if (!thread) return s;
  uint32_t program;
  {
    KeepRegs keep(c);
    c.esi = Rd32(thread + 0x08);
    program = uint32_t(CallGuest(c, kFindProgram, {}));
  }
  if (!program) return s;
  s.code = Rd32(program + 0x08);
  s.size = Rd32(program + 0x10);
  s.pc = Rd32(thread + 0x10);
  return s;
}

// A native's handler, as the scripts' code holds it after loading.
uint32_t NativeHandler(Ctx& c, uint32_t hash) {
  KeepRegs keep(c);
  c.esi = hash;
  return uint32_t(CallGuest(c, kFindNative, {}));
}

enum : uint32_t {
  TIMERA = 0x75706300,
  SETTIMERA = 0x32501B1E,
  GET_HASH_KEY = 0x68FF7165,
  GET_PLAYER_ID = 0x62E319C6,
  CONVERT_INT_TO_PLAYERINDEX = 0x5996315E,
  GET_PLAYER_CHAR = 0x511454A9,
  GET_NUMBER_OF_CHAR_DRAWABLE_VARIATIONS = 0x3C293296,
  GET_CHAR_DRAWABLE_VARIATION = 0x1A1A6D83,
  SET_CHAR_COMPONENT_VARIATION = 0x71A52973,
  PRINT_HELP = 0x71076BBA,
};

}  // namespace

// FusionFix's scripts use GET_NUMBER_OF_INSTANCES_OF_STREAMED_SCRIPT to
// query preferences. Keep the stock result for real script instance counts.
void f_00B1B350(Ctx& c) {
  constexpr std::string_view kWardrobePreference = "PREF_NOWARDROBEFADING";
  const gaddr native = Rd32(c.esp + 4);
  const gaddr name = Rd32(Rd32(native + 8));
  const gaddr result = Rd32(native);
  f_00B1B350_lifted(c);
  if (!name || !result || Rd32(result) || Rd8(name) != 'P') return;
  const auto preference = guest_string::Read(name, kWardrobePreference.size() + 1, Rd8);
  static std::atomic<int> last_taxi_value{-1};
  static std::atomic<int> last_wardrobe_value{-1};
  std::atomic<int>* last_value;
  bool enabled;
  const char* label;
  if (preference == "PREF_STOPTAXI") {
    last_value = &last_taxi_value;
    enabled = GtaivInstantStopTaxi();
    label = "Instant Stop Taxi";
  } else if (preference == kWardrobePreference) {
    last_value = &last_wardrobe_value;
    enabled = GtaivDisableWardrobeTransition();
    label = "Disable Wardrobe Transition";
  } else {
    return;
  }
  Wr32(result, enabled);
  static const bool log = OptionOn("GTAIV_LOAD_LOG", false);
  if (log && last_value->exchange(enabled, std::memory_order_relaxed) != enabled)
    WarnF("gtaiv: script read %s %s\n", label, enabled ? "on" : "off");
}

// --- The climb onto the helicopter in the last mission (Out of
// Commission). finale2.sco's mash: each press adds 1.5 to the
// climb, and while TIMERA > 500 x GET_FRAME_TIME it loses 0.15 and TIMERA
// starts again (at 01CC47 and, for the other ending, 01F284). At 30 fps
// that is once a frame (4.5 a second); the threshold shrinks with the
// frame, so at 120 fps it is still once a frame, 18 a second, and the
// climb can hardly be won. GET_FRAME_TIME's native (00B51C70: its one
// argument points to the float; CTimer::ms_fTimeStep) gives this check at
// least 0.06 s: a loss at most every 30 timer ms, as at 30 fps (the
// timers count exact ms with fixes.cpp's 00625414). Only where the
// script's next instructions are that check (TIMERA; I2F; PUSHF 500.0), so
// an update folder's finale2.sco that is time-based already is left alone.
void f_00B51C70(Ctx& c) {
  static const bool on = OptionOn("GTAIV_OUT_OF_COMMISSION_FIX", true);
  const uint32_t out = Rd32(Rd32(Rd32(c.esp + 4) + 8));
  bool qte = false;
  if (on) {
    static uint32_t timera = 0;
    if (!timera) timera = NativeHandler(c, TIMERA);
    const ScriptCode s = CurrentScript(c);
    const uint32_t p = s.pc;
    qte = timera && s.Has(p, 7) && s.U8(p) == kOpNative && s.U8(p + 1) == 1 && s.U8(p + 2) == 0 &&
          s.Native(p + 7, 0, 1, timera) && s.Has(p + 14, 6) && s.U8(p + 14) == kOpI2F &&
          s.U8(p + 15) == kOpPushF &&
          s.U32(p + 16) == Bits(500.0f);
  }
  f_00B51C70_lifted(c);
  if (qte && out) WrF32(out, std::max(RdF32(out), 0.06f));
}

// --- Phone cheats (the ones that need nothing outside the game's data).
// spcellphonecalling.sco: when a dialled number rang 2 s with nobody
// answering it stops the ringing (006603) and goes on to the cheat check
// (006617), which hashes the number (global 91 + 128 bytes) and compares
// it with the game's cheats. STOP_MOBILE_PHONE_RINGING's native
// (0084D2B0, no arguments) checks the same number there: recognised only
// where the script's next instructions are "PUSH 0; SETTIMERA; JMP" to a
// CALL of a function that starts "ENTER; PUSHS a; PGLOBAL; PUSHS b; IADD;
// GET_HASH_KEY": the number is at global a + b bytes. Niko's components
// (the exe's table at 00F42C90): 4 hand, 7 hair; playerped.rpf has
// hand_001 and hair_001, the beta's. Help text CHEAT1/CHEAT2 ("Cheat
// activated" / "de-activated") is the game's.
namespace {

// Scripts' native call context (results, argument count, arguments) and
// room for the results and a text label, in guest stack below the caller.
constexpr uint32_t kCtx = 0x00, kArgs = 0x60, kOut = 0xA0, kText = 0xC0, kSize = 0xE0;

uint32_t CallNative(Ctx& c, uint32_t base, uint32_t hash, std::initializer_list<uint32_t> args) {
  const uint32_t fn = NativeHandler(c, hash);
  if (!fn) return 0;
  const uint32_t ctx = base + kCtx, stack = base + kArgs;
  std::memset(GPtr(ctx), 0, kOut);
  Wr32(ctx + 0x00, stack);
  Wr32(ctx + 0x04, uint32_t(args.size()));
  Wr32(ctx + 0x08, stack);
  uint32_t i = 0;
  for (uint32_t a : args) Wr32(stack + 4 * i++, a);
  CallGuest(c, fn, {ctx});
  return Rd32(stack);
}

// The dialled number's address when the phone script is at its cheat
// check, else 0.
uint32_t DialledNumber(Ctx& c) {
  static uint32_t settimera = 0, hashkey = 0;
  if (!settimera) settimera = NativeHandler(c, SETTIMERA);
  if (!hashkey) hashkey = NativeHandler(c, GET_HASH_KEY);
  const ScriptCode s = CurrentScript(c);
  const uint32_t p = s.pc;
  if (!settimera || !hashkey || !s.Has(p, 20) || s.U8(p) != kOpNative || s.U8(p + 7) != kOpPush0 ||
      !s.Native(p + 8, 1, 0, settimera) || s.U8(p + 15) != kOpJmp)
    return 0;
  const uint32_t call = s.U32(p + 16);
  if (!s.Has(call, 5) || s.U8(call) != kOpCall) return 0;
  const uint32_t f = s.U32(call + 1);
  if (!s.Has(f, 19) || s.U8(f) != kOpEnter || s.U8(f + 4) != kOpPushS || s.U8(f + 7) != kOpPGlobal ||
      s.U8(f + 8) != kOpPushS || s.U8(f + 11) != kOpIAdd || !s.Native(f + 12, 1, 1, hashkey))
    return 0;
  const uint32_t global = s.U16(f + 5), bytes = s.U16(f + 9);
  const uint32_t globals = Rd32(kGlobals);
  if (!globals || global >= Rd32(kGlobalCount)) return 0;
  return globals + 4 * global + bytes;
}

std::string GuestString(uint32_t va, size_t max) { return guest_string::Read(va, max, Rd8); }

// Niko's component `comp` between drawables 0 and 1, with the game's help
// text.
void ToggleComponent(Ctx& c, uint32_t comp) {
  const uint32_t esp = c.esp;
  c.esp -= kSize;
  const uint32_t base = c.esp;
  {
    KeepRegs keep(c);
    const uint32_t player =
        CallNative(c, base, CONVERT_INT_TO_PLAYERINDEX, {CallNative(c, base, GET_PLAYER_ID, {})});
    Wr32(base + kOut, 0);
    CallNative(c, base, GET_PLAYER_CHAR, {player, base + kOut});
    const uint32_t ped = Rd32(base + kOut);
    if (ped && CallNative(c, base, GET_NUMBER_OF_CHAR_DRAWABLE_VARIATIONS, {ped, comp}) > 1) {
      const bool on = CallNative(c, base, GET_CHAR_DRAWABLE_VARIATION, {ped, comp}) == 0;
      CallNative(c, base, SET_CHAR_COMPONENT_VARIATION, {ped, comp, on ? 1u : 0u, 0});
      std::memcpy(GPtr(base + kText), on ? "CHEAT1" : "CHEAT2", 7);
      CallNative(c, base, PRINT_HELP, {base + kText});
    }
  }
  c.esp = esp;
}

}  // namespace

void f_0084D2B0(Ctx& c) {
  static const bool costumes = OptionOn("GTAIV_PHONE_CHEATS", false);
  const bool niko = costumes && Rd32(kEpisode) == 0;
  const bool seasonal = GtaivSeasonalCheatsEnabled();
  const uint32_t number = niko || seasonal ? DialledNumber(c) : 0;
  f_0084D2B0_lifted(c);
  if (!number) return;
  const std::string dialled = GuestString(number, 16);
  if (niko && dialled == "4585550100") ToggleComponent(c, 4);  // beta gloves
  else if (niko && dialled == "2885550100") ToggleComponent(c, 7);  // beta hair
  else if (seasonal && dialled == "2665550100") GtaivToggleSeasonalEvent(SeasonalEvent::Halloween);
  else if (seasonal && dialled == "7665550100") GtaivToggleSeasonalEvent(SeasonalEvent::Winter);
}

// --- Alternative mission dialogue. Missions can keep a global counter of their car banter: 0
// plays one conversation (..V1) and moves it on, 1 the other (..V2), past
// that Niko listens to the radio; it lives on across retries, so a retry
// hears the other one. Set to 1 as the mission starts, the first attempt
// plays the retry's variant. The counters, from the 1.0.8.0 scripts: a
// global only that mission reads or writes (startup.sco gives most of
// them their first value), whose every read is a test opening code that only starts
// a conversation (or ambient speech), with its labels in pairs ..V1/..V2;
// each checked by hand. START_NEW_SCRIPT (00625880) and
// START_NEW_SCRIPT_WITH_ARGS (00625900) both start scripts through the
// launcher pointer [0108E7B8], before their first instruction. Its static
// value 00625B60 is replaced during game init (008B44C9) by 008B3A30, the
// launcher that runs from then on (cdecl: name, arguments, their size,
// stack size; returns the thread id).
namespace {

struct Counter {
  const char* script;
  uint32_t global;
};

// Mission counter list adapted from FusionFix 5.1.2 (GPL-3.0).
// https://github.com/ThirteenAG/GTAIV.EFLC.FusionFix/blob/v5.1.2/source/altdialogue.ixx
// The indices were checked against the IV, TLAD and TBoGT mission bytecode.
// Array elements begin one slot after the array size.
constexpr Counter kIvCounters[] = {
    {"badman_1", 65020},
    {"bell2", 64953},
    {"bell2", 64954},
    {"bell5", 64968},
    {"bell7", 64939},
    {"bernie1", 64936},
    {"bernie2", 64937},
    {"bernie2", 64938},
    {"bernie3", 65005},
    {"brian_2", 65023},
    {"brian_3", 65025},
    {"brucie4", 64727},
    {"brucie4", 64728},
    {"brucie4", 64729},
    {"brucie4", 64730},
    {"cherise", 64743},
    {"derrick3", 64978},
    {"derrick3", 64979},
    {"eddie1", 64740},
    {"elizabeta2", 64646}, // g_U64645[0], 64645 is the array size
    {"elizabeta2", 64647}, // g_U64645[1]
    {"faustin7", 64731},
    {"finale1a", 64733},
    {"finale1a", 64734},
    {"finale1a", 64735},
    {"finale2", 64969},
    {"finale2", 64970},
    {"finale2", 64971},
    {"finale2", 64972},
    {"francis6", 64932},
    {"gambetti1", 64720},
    {"gambetti1", 64721},
    {"gerry3b", 64941},
    {"hossan_1", 65027},
    {"ivan_1", 65029},
    {"jacob1", 64934},
    {"jacob1", 64935},
    {"jimmy1", 64572},
    {"jimmy1", 64573},
    {"jimmy1", 64574},
    {"manny1", 64567},
    {"manny1", 64568},
    {"marnie1", 64738},
    {"marnie2", 64739},
    {"mel", 64737},
    {"michelle1", 64564},
    {"michelle1", 64565},
    {"packie1", 64940},
    {"packie2", 64718},
    {"packie3", 64965},
    {"packie3", 64966},
    {"pathos2", 64742},
    {"playboy3", 64962},
    {"playboy3", 64963},
    {"ray2", 64955},
    {"ray2", 64956},
    {"ray2", 64957},
    {"roman12", 64964},
    {"roman13", 64623},
    {"roman14", 64624},
    {"roman2", 64975},
    {"roman2", 64976},
    {"roman3", 64717},
    {"roman4", 64960},
    {"roman4", 64961},
    {"roman5", 64716},
    {"roman6", 64763},
    {"roman6", 64762},
    {"roman7", 64724},
    {"roman7", 64725},
    {"sara_1", 65031},
};

constexpr Counter kTladCounters[] = {
    {"ashley1", 38744},
    {"ashley2", 39237},
    {"billy1", 39214},
    {"billy1", 39216},
    {"billy1", 39215},
    {"billy1", 39217},
    {"billy3", 38772},
    {"billy3", 38770},
    {"billy3", 38773},
    {"billy3", 38771},
    {"billy4", 39218},
    {"billy6", 39203},
    {"brian", 39241},
    {"elizabeta3", 38710},
    {"jim1", 39246},
    {"jim1", 39243},
    {"jim1", 39245},
    {"jim5", 39182},
    {"jim5", 39183},
    {"malc1", 39242},
    {"ray1", 39239},
    {"stubbs2", 39233},
};

constexpr Counter kTbogtCounters[] = {
    {"arnaud1", 43696},
    {"arnaud2", 43697},
    {"brother1", 43670},
    {"brother1", 43669},
    {"brother2", 42993},
    {"brother3", 43587},
    {"bulgarin1", 43800},
    {"bulgarin2", 42939},
    {"bulgarin2", 42940},
    {"tony10", 43694},
    {"tony10", 43695},
    {"tony11", 43672},
    {"tony2", 43004},
    {"tony2", 43007},
    {"tony2", 43005},
    {"tony2", 43006},
    {"tony2", 43008},
    {"tony2", 43009},
    {"tony2", 43010},
    {"tony3", 42928},
    {"tony3", 42929},
    {"tony4a", 42937},
    {"tony4b", 42938},
    {"tony6", 43646},
    {"tony6", 43647},
    {"tony6", 43648},
    {"tony7", 42994},
    {"tony7", 42995},
    {"tonym1", 43684},
    {"tonym2", 43685},
    {"tonym3", 43686},
    {"tonym4", 43687},
    {"tonym5", 43688},
    {"tonym6", 43689},
    {"tonym7", 43690},
    {"yusuf2", 42910},
    {"yusuf3", 43668},
    {"yusuf4", 42912}, // g_U42911[0], 42911 is the array size
};

constexpr std::span<const Counter> kCounters[] = {kIvCounters, kTladCounters, kTbogtCounters};

bool SameName(const std::string& a, const char* b) {
  if (a.size() != std::strlen(b)) return false;
  for (size_t i = 0; i < a.size(); ++i)
    if (std::tolower(static_cast<unsigned char>(a[i])) != b[i]) return false;
  return true;
}

}  // namespace

void f_008B3A30(Ctx& c) {
  const uint32_t name = Rd32(c.esp + 4);
  const uint32_t globals = Rd32(kGlobals);
  const uint32_t episode = Rd32(kEpisode);
  if (GtaivAlternativeDialogues() && name && globals && episode < std::size(kCounters)) {
    const std::string script = GuestString(name, 64);
    const uint32_t count = Rd32(kGlobalCount);
    for (const Counter& k : kCounters[episode])
      if (k.global < count && SameName(script, k.script)) Wr32(globals + 4 * k.global, 1);
  }
  f_008B3A30_lifted(c);
}

// --- Damage to the player. CPedDamageCalculator (00BA0000) scales a
// weapon's damage for the player as victim: mulss xmm0, [00DCDF14] (0.33)
// for guns, mulss xmm0, [00DCDF1C] (0.66) for weapon groups 3-5
// (explosions, fire, thrown objects); melee (group 1) branches past both;
// other peds take their ped type's multiplier.
namespace {
bool PlayerFullDamage() {
  static const bool on = OptionOn("GTAIV_PLAYER_FULL_DAMAGE", false);
  return on;
}
}  // namespace
void hook_00BA006A(Ctx& c) { SetLane0(c.xmm[0], Lane0(c.xmm[0]) * (PlayerFullDamage() ? 1.0f : RdF32(0x00DCDF14))); }
void hook_00BA0079(Ctx& c) { SetLane0(c.xmm[0], Lane0(c.xmm[0]) * (PlayerFullDamage() ? 1.0f : RdF32(0x00DCDF1C))); }

// The player's state from a save (00946555: fld [esi+50], the health
// SetHealth gets): no more than the 200 a full bar is.
void hook_00946555(Ctx& c) {
  static const bool on = OptionOn("GTAIV_SAVE_HEALTH_CAP", true);
  const float h = RdF32(c.esi + 0x50);
  x87::LoadF32(c.fpu, Bits(on ? std::min(h, 200.0f) : h));
}

}  // namespace recomp::gen
