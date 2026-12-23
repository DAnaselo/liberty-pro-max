// Steam achievements for the PC game (Games for Windows - LIVE build).
//
// The game reports each unlock to Live (XUserWriteAchievements) with a script
// index 1-65; x86recomp hands it to the port's achievement handler
// (achievement_runtime.cpp). This module turns that index into the matching
// Steam achievement of Grand Theft Auto IV: The Complete Edition (app 12210)
// and tells the running Steam client, so the unlock lands on the player's own
// Steam account. It talks to the client's steamclient.dylib directly (no
// Steamworks SDK library is needed). Mac only.
//
// Off unless GTAIV_STEAM_ACHIEVEMENTS=1 (the launcher's Extras tab).
#pragma once

#include <cstdint>

namespace gtaiv::steam_ach {

// Whether the player turned the Steam sync on.
bool Enabled();

// Connects to the Steam client in a background thread (once). Safe to call
// from any thread, any number of times.
void EnsureStarted();

// The game unlocked the achievement with this script index.
void OnUnlock(uint32_t gfwl_id);

}  // namespace gtaiv::steam_ach
