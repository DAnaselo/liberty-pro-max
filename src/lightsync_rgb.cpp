// Sample the 1.0.8.0 game's own native handlers after the render-thread wait.
// The host transport owns the socket and never calls into the guest.
#include "lightsync_rgb.h"

#include <algorithm>
#include <chrono>
#include <cstring>
#include <initializer_list>

#include "hook_util.h"
#include "option.h"
#include "script_natives.h"

namespace recomp::gen {
namespace {

using Clock = std::chrono::steady_clock;
constexpr gaddr kEpisode = 0x0112D788;

template <uint32_t Hash>
uint32_t Query(Ctx& c, uint32_t base, std::initializer_list<uint32_t> args = {}) {
  static gaddr handler = 0;
  if (!handler) handler = natives::Find(c, Hash);
  return handler ? natives::Call(c, base, handler, args) : 0;
}

template <uint32_t Hash>
uint32_t Out(Ctx& c, uint32_t base, uint32_t object) {
  Wr32(base + natives::kOut, 0);
  Query<Hash>(c, base, {object, base + natives::kOut});
  return Rd32(base + natives::kOut);
}

int Percent(uint32_t value, uint32_t full, uint32_t floor = 0) {
  if (full <= floor) return -1;
  return int((uint64_t(std::clamp(value, floor, full)) - floor) * 100 / (full - floor));
}

bool ViceCity(Ctx& c, uint32_t base) {
  // The total conversion supplies both of these labels. Text can change
  // when an episode is loaded, so check again occasionally.
  static auto next = Clock::time_point{};
  static bool vice_city = false;
  const auto now = Clock::now();
  if (now < next) return vice_city;
  next = now + std::chrono::seconds(2);
  constexpr uint32_t kText = natives::kOut + 8;
  const auto exists = [&](const char* label) {
    std::memcpy(GPtr(base + kText), label, std::strlen(label) + 1);
    return (Query<0x2A611607>(c, base, {base + kText}) & 0xff) != 0;  // DOES_TEXT_LABEL_EXIST
  };
  vice_city = exists("COL4_17") && exists("ROK3_1");
  return vice_city;
}

lightsync_rgb::State Read(Ctx& c) {
  lightsync_rgb::State state;
  state.episode = Rd32(kEpisode);
  const hook::KeepRegs keep(c);
  if (!CallGuest(c, natives::kFindPlayerPed, {})) return state;
  const uint32_t previous_sp = c.esp;
  c.esp = (previous_sp - natives::kSize) & ~0xfu;
  const uint32_t base = c.esp;
  state.vice_city = state.episode == 0 && ViceCity(c, base);
  const uint32_t id = Query<0x62E319C6>(c, base);                        // GET_PLAYER_ID
  const uint32_t player = Query<0x5996315E>(c, base, {id});              // CONVERT_INT_TO_PLAYERINDEX
  const uint32_t ped = Out<0x511454A9>(c, base, player);                 // GET_PLAYER_CHAR
  if (ped && !(Query<0x6C4568A7>(c, base) & 0xff) &&                     // IS_PAUSE_MENU_ACTIVE
      !uint8_t(CallGuest(c, natives::kCutsceneRunning, {}))) {
    state.wanted = int(std::min(Out<0x12AA6D71>(c, base, player), 6u)); // STORE_WANTED_LEVEL
    const uint32_t car = Out<0x1B067237>(c, base, ped);                  // GET_CAR_CHAR_IS_USING
    state.siren = car && (Query<0x129A1569>(c, base, {car}) & 0xff);     // IS_CAR_SIREN_ON
    const uint32_t health = Out<0x4B6C2256>(c, base, ped);               // GET_CHAR_HEALTH
    const uint32_t full = Out<0x52F27084>(c, base, id);                  // GET_PLAYER_MAX_HEALTH
    state.health = Percent(health, full, 100);
    const uint32_t weapon = Out<0x5AB8289F>(c, base, ped);               // GET_CURRENT_CHAR_WEAPON
    if (weapon) {
      const uint32_t out = base + natives::kOut;
      Wr32(out, 0);
      if (Query<0x612C748F>(c, base, {ped, weapon, out}) & 0xff) {       // GET_AMMO_IN_CLIP
        const uint32_t ammo = Rd32(out);
        Wr32(out, 0);
        Query<0x01794A3C>(c, base, {ped, weapon, out});                 // GET_MAX_AMMO_IN_CLIP
        state.ammo = Percent(ammo, Rd32(out));
      }
    }
  }
  c.esp = previous_sp;
  return state;
}

}  // namespace

void GtaivLightSyncFrame(Ctx& c) {
  static auto next = Clock::time_point{};
  static bool active = false;
  if (!GtaivLightSyncEnabled()) {
    if (active) lightsync_rgb::Submit(false);
    active = false;
    return;
  }
  const auto now = Clock::now();
  if (active && now < next) return;
  active = true;
  next = now + std::chrono::milliseconds(50);
  lightsync_rgb::Submit(true, Read(c));
}

void GtaivLightSyncExit() { lightsync_rgb::Stop(); }

}  // namespace recomp::gen
