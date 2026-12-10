// Optional raw mouse input (GTAIV_RAW_INPUT, off by default).
//
// Stock GTA IV 1.0.8.0 quantizes DirectInput mouse deltas through an 8-bit XOR
// ioValue byte with a 1/255 deadzone and 127.5 clamp in f_008A9E10. When
// enabled, these hooks read diMouseAxisX/Y (0x017945D0 / 0x017945C0) directly
// for camera look, aiming, script GET_MOUSE_INPUT, sniper scope, and first-
// person vehicle look. Menu cursor handling stays on the port's native SDL
// relative-cursor path.
//
// Based on GTAIV.EFLC.FusionFix 5.1.2 (GPL-3.0, ThirteenAG and contributors,
// source/rawinput.ixx).

#include "raw_input.h"

#include <bit>
#include <cstdint>

#include "hook_util.h"
#include "option.h"
#include "runtime/lifted.h"
#include "runtime/runtime.h"
#include "runtime/x87.h"

namespace recomp::gen {

using namespace hook;

void f_008A9E10_lifted(Ctx& c);
void f_008AA190_lifted(Ctx& c);

namespace {

constexpr gaddr kCamPointers = 0x00F488E8;        // [kCamPointers + 0xC] -> pGameCam
constexpr gaddr kPrefInvertMouse = 0x010FC0D0;    // mPrefs[6]  PREF_INVERT_MOUSE
constexpr gaddr kPrefMouseSens = 0x010FC2E0;      // mPrefs[138] PREF_MOUSE_SENSITIVITY
constexpr gaddr kDiMouseAxisX = 0x017945D0;       // DirectInput lX
constexpr gaddr kDiMouseAxisY = 0x017945C0;       // DirectInput lY

bool RawInputOn() {
  static const bool on = OptionOn("GTAIV_RAW_INPUT", false);
  return on;
}

int32_t DiX() { return int32_t(Rd32(kDiMouseAxisX)); }
int32_t DiY() { return int32_t(Rd32(kDiMouseAxisY)); }
bool InvertMouse() { return Rd32(kPrefInvertMouse) != 0; }
float StockMouseSens() { return gtaiv::RawMouseSensitivity(int32_t(Rd32(kPrefMouseSens))); }

void PushF64(Ctx& c, double v) { x87::LoadF64(c.fpu, std::bit_cast<uint64_t>(v)); }

bool PlayerCamBlocked() {
  const uint32_t cam = Rd32(kCamPointers + 0xC);
  return cam != 0 && (Rd8(cam + 0x1C4) & 8u) != 0;
}

}  // namespace

// GetMouseAxisData(pInput, requestedAxis) -> st(0) double (cdecl).
void f_008A9E10(Ctx& c) {
  if (!RawInputOn()) return f_008A9E10_lifted(c);
  const int32_t axis = int32_t(Rd32(c.esp + 8));
  PushF64(c, gtaiv::RawMouseAxis(DiX(), DiY(), axis));
  c.esp += 4;
}

// GetMouseAxisValue_PlayerCam(pInput, requestedAxis) -> eax int32 (cdecl).
void f_008AA190(Ctx& c) {
  if (!RawInputOn()) return f_008AA190_lifted(c);
  const int32_t axis = int32_t(Rd32(c.esp + 8));
  c.eax = uint32_t(gtaiv::RawMouseAxisValue(DiX(), DiY(), axis, PlayerCamBlocked()));
  c.esp += 4;
}

// CCamAimWeapon X mouse axis call (00A9BFC0: call 0x008A9E10).
void hook_00A9BFC0(Ctx& c) {
  if (!RawInputOn()) {
    CallGuest(c, 0x008A9E10, {});
    return;
  }
  const int32_t axis = int32_t(Rd32(c.esp + 4));
  PushF64(c, gtaiv::RawMouseAxis2(DiX(), DiY(), axis, InvertMouse()));
}

// CCamAimWeapon Y mouse axis call (00A9BFD8: call 0x008A9F00).
void hook_00A9BFD8(Ctx& c) {
  if (!RawInputOn()) {
    CallGuest(c, 0x008A9F00, {});
    return;
  }
  const int32_t axis = int32_t(Rd32(c.esp + 4));
  PushF64(c, gtaiv::RawMouseAxis2(DiX(), DiY(), axis, InvertMouse()));
}

// Script GET_MOUSE_INPUT X call (00B4D263: call 0x008AA190).
void hook_00B4D263(Ctx& c) {
  if (!RawInputOn()) {
    CallGuest(c, 0x008AA190, {});
    return;
  }
  const int32_t axis = int32_t(Rd32(c.esp + 4));
  c.eax = uint32_t(gtaiv::RawMouseAxisValue(DiX(), DiY(), axis, false));
}

// Script GET_MOUSE_INPUT Y call (00B4D28A: call 0x008AA190).
void hook_00B4D28A(Ctx& c) {
  if (!RawInputOn()) {
    CallGuest(c, 0x008AA190, {});
    return;
  }
  const int32_t axis = int32_t(Rd32(c.esp + 4));
  c.eax = uint32_t(gtaiv::RawMouseAxisValue(DiX(), DiY(), axis, false));
}

// CCamFpsWeapon (sniper scope): 00A822EA movss xmm0, dword ptr [esi+0x144].
void hook_00A822EA(Ctx& c) {
  if (RawInputOn()) {
    static float s_default_fov = 0.0f;
    const float fov_zoomed = RdF32(c.esi + 0x60);
    float yaw = RdF32(c.esi + 0x148);
    float pitch = RdF32(c.esi + 0x144);
    gtaiv::ApplyRawSniperDelta(yaw, pitch, DiX(), DiY(), fov_zoomed, s_default_fov, StockMouseSens(), InvertMouse());
    WrF32(c.esi + 0x148, yaw);
    WrF32(c.esi + 0x144, pitch);
  }
  LoadSs(c.xmm[0], RdF32(c.esi + 0x144));
}

// CCamFollowVehicle first-person (hood) camera: 00A7DD38 movss xmm0, dword ptr [edi+0x1B0].
void hook_00A7DD38(Ctx& c) {
  if (RawInputOn()) {
    float yaw = RdF32(c.edi + 0x1B4);
    float pitch = RdF32(c.edi + 0x1B0);
    gtaiv::ApplyRawVehicleFpvDelta(yaw, pitch, DiX(), DiY(), StockMouseSens(), InvertMouse());
    WrF32(c.edi + 0x1B4, yaw);
    WrF32(c.edi + 0x1B0, pitch);
  }
  LoadSs(c.xmm[0], RdF32(c.edi + 0x1B0));
}

}  // namespace recomp::gen
