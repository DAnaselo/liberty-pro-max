// FusionFix's local winter light shafts in GTA IV 1.0.8.0.
#include <algorithm>
#include <array>
#include <cmath>

#include "hook_util.h"
#include "option.h"
#include "rt_lights.h"
#include "seasonal_events.h"

namespace recomp::gen {
namespace {

constexpr gaddr kRootCamera = 0x00F488EC;
constexpr gaddr kCameraPosition = 0x40;  // GET_CAM_POS (00849790) reads these coordinates
constexpr gaddr kViewDistance = 0x011F82C8;  // the multiplier 00476AAD writes from the slider
constexpr gaddr kOldWeather = 0x01311D88, kNewWeather = 0x01311D3C, kWeatherBlend = 0x01311D70;

struct Volume {
  float intensity, scale;
};

constexpr std::array<Volume, 8> kWeatherVolumes{{
    {0.0f, 0.0f},    // extra sunny
    {0.0f, 0.0f},    // sunny
    {1.1f, 0.1f},    // sunny and windy
    {1.15f, 0.15f},  // cloudy
    {1.25f, 0.25f},  // rain
    {1.2f, 0.2f},    // drizzle
    {1.4f, 0.4f},    // fog
    {1.3f, 0.3f},    // lightning
}};

Volume ForWeather(uint32_t weather) {
  return weather < kWeatherVolumes.size() ? kWeatherVolumes[weather] : Volume{};
}

}  // namespace

// The frame list's append and replace branches (00A2DA71 and 00A2DAB7)
// both copy here. The original light stays in the world; 00A30150 tests
// the copied record's shaft flag and reads its intensity and scale.
void GtaivWinterLightVolume(gaddr light) {
  namespace lights = gtaiv_rt_lights;
  static const bool enabled = OptionOn("GTAIV_WINTER_LIGHT_VOLUMES", true);
  if (!enabled || GtaivSeasonalEvent() != SeasonalEvent::Winter) return;
  if (Rd32(light + lights::kType) != lights::kTypeSpot) return;
  const uint32_t flags = Rd32(light + lights::kFlags);
  // Existing shafts, fill lights, traffic and vehicle lights, and cutscene lights.
  constexpr uint32_t excluded = lights::kFlagShaft | lights::kFlagFiller | lights::kFlagClassOne |
                                lights::kFlagHeadlights | 0x200;
  const float radius = hook::RdF32(light + lights::kRadius);
  if ((flags & excluded) || !(radius >= 8.0f && radius <= 20.0f)) return;

  const Volume old = ForWeather(Rd32(kOldWeather));
  const Volume next = ForWeather(Rd32(kNewWeather));
  if (old.intensity == 0.0f && next.intensity == 0.0f) return;
  const gaddr camera = Rd32(kRootCamera);
  const float view = hook::RdF32(kViewDistance);
  const float blend = hook::RdF32(kWeatherBlend);
  if (!camera || !(view > 0.0f) || !std::isfinite(view) || !std::isfinite(blend)) return;

  const gaddr pos = light + lights::kPosition, eye = camera + kCameraPosition;
  const float dx = hook::RdF32(pos) - hook::RdF32(eye);
  const float dy = hook::RdF32(pos + 4) - hook::RdF32(eye + 4);
  const float dz = hook::RdF32(pos + 8) - hook::RdF32(eye + 8);
  const float distance = std::sqrt(dx * dx + dy * dy + dz * dz);
  if (!std::isfinite(distance)) return;
  const float t = std::clamp((distance / view - 30.0f) / 75.0f, 0.0f, 1.0f);
  const float fade = 1.0f - t * t * (3.0f - 2.0f * t);
  const float weather = std::clamp(blend, 0.0f, 1.0f);
  Wr32(light + lights::kFlags, flags | lights::kFlagShaft);
  hook::WrF32(light + lights::kVolumeIntensity, 4.0f * std::lerp(old.intensity, next.intensity, weather) * fade);
  hook::WrF32(light + lights::kVolumeScale, std::lerp(old.scale, next.scale, weather));
}

}  // namespace recomp::gen
