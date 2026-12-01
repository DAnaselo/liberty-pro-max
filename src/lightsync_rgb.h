#pragma once

#include <cstdint>

namespace lightsync_rgb {

struct State {
  uint32_t episode = 0;
  bool vice_city = false;
  int wanted = 0;
  bool siren = false;
  int health = -1;  // percent, or -1 outside gameplay
  int ammo = -1;    // percent of the current clip, or -1 without a firearm
};

void Submit(bool enabled, State state = {});
void Stop();

}  // namespace lightsync_rgb
