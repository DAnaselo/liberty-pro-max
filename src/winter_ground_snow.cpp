// Draw snow onto the 1.0.8.0 scene buffers before deferred lighting.
#include <array>
#include <cstring>
#include <fstream>
#include <vector>

#include "hook_util.h"
#include "option.h"
#include "runtime/hle/d3d9_impl.h"
#include "runtime/hle/kernel32_state.h"
#include "runtime/hlsl/hlsl.h"
#include "runtime/log.h"
#include "seasonal_events.h"
#include "winter_ground_snow_shaders.h"

namespace recomp::gen {

bool FfShadersOn();  // update_folder.cpp

namespace {

constexpr gaddr kDevice = 0x010AAAE4;
constexpr gaddr kViewport = 0x018CADA4;
constexpr gaddr kDiffuse = 0x01466494, kNormal = 0x01466498, kSurface = 0x0146649C;
constexpr gaddr kDepth = 0x014664A0, kStencil = 0x014664AC;

const d3d9::Texture* SceneTexture(gaddr slot) {
  const auto target = Rd32(slot);
  // grcRenderTargetPC's texture accessor (00423FC0) reads +34h.
  return target ? com::As<d3d9::Texture>(Rd32(target + 0x34)) : nullptr;
}

gfx::TextureId LoadTexture(gfx::Device& renderer) {
  const auto path = HostPath(Game().guest_dir + "\\pc\\textures\\fusionfix-ground-snow.dds");
  constexpr int kSize = 512, kLevels = 10;
  constexpr size_t kDataSize = 1398100;
  std::ifstream file(path, std::ios::binary);
  std::array<uint32_t, 32> header{};
  if (!file.read(reinterpret_cast<char*>(header.data()), sizeof header) ||
      header[0] != 0x20534444 || header[1] != 124 || header[3] != kSize ||
      header[4] != kSize || header[7] != kLevels || header[19] != 32 ||
      header[21] != 0 || header[22] != 32 || header[23] != 0x00FF0000 ||
      header[24] != 0x0000FF00 || header[25] != 0x000000FF || header[26] != 0xFF000000) {
    WarnF("gtaiv: winter ground snow: missing or unsupported FusionFix snow texture\n");
    return 0;
  }
  std::vector<uint8_t> pixels(kDataSize);
  if (!file.read(reinterpret_cast<char*>(pixels.data()), pixels.size()) || file.peek() != EOF) return 0;
  const auto texture = renderer.CreateTexture(kSize, kSize, kLevels, gfx::Format::A8R8G8B8, false);
  if (!texture) return 0;
  size_t offset = 0;
  for (int level = 0, size = kSize; level < kLevels; ++level, size /= 2) {
    renderer.UpdateTexture(texture, level, {0, 0, size, size}, pixels.data() + offset, size * 4);
    offset += size * size * 4;
  }
  return texture;
}

gfx::ShaderId Compile(gfx::Device& renderer, const char* source, const char* profile) {
  hlsl::Program program;
  std::string errors;
  if (!hlsl::Compile(source, {}, "main", profile, 0, &program, &errors)) {
    WarnF("gtaiv: winter ground snow: %s\n", errors.c_str());
    return 0;
  }
  return renderer.CreateShader(program);
}

struct Resources {
  const gfx::Device* owner = nullptr;
  gfx::TextureId texture = 0, normal_copy = 0, surface_copy = 0;
  gfx::ShaderId vs = 0, ps = 0;
  gfx::TextureId normal = 0, surface = 0;

  bool Prepare(gfx::Device& renderer, const d3d9::Texture& n, const d3d9::Texture& s) {
    if (owner != &renderer) {
      *this = {};
      owner = &renderer;
      texture = LoadTexture(renderer);
      if (texture) {
        vs = Compile(renderer, winter_shader::kVertex, "vs_3_0");
        ps = Compile(renderer, winter_shader::kPixel, "ps_3_0");
      }
    }
    if (!texture || !vs || !ps) return false;
    if (normal != n.tex || surface != s.tex) {
      if (normal_copy) renderer.DestroyTexture(normal_copy);
      if (surface_copy) renderer.DestroyTexture(surface_copy);
      normal = n.tex;
      surface = s.tex;
      normal_copy = renderer.CreateTexture(n.width, n.height, 1, n.fmt, true);
      surface_copy = renderer.CreateTexture(s.width, s.height, 1, s.fmt, true);
    }
    return normal_copy && surface_copy;
  }
};

void DrawSnow() {
  auto* device = com::As<d3d9::Device>(Rd32(kDevice));
  const auto vp = Rd32(kViewport);
  if (!device || !device->gfx || !vp) return;
  const auto* diffuse = SceneTexture(kDiffuse);
  const auto* normal = SceneTexture(kNormal);
  const auto* surface = SceneTexture(kSurface);
  const auto* depth = SceneTexture(kDepth);
  const auto* stencil = SceneTexture(kStencil);
  if (!diffuse || !normal || !surface || !depth || !stencil) return;
  for (const auto* buffer : {diffuse, normal, surface, depth, stencil})
    if (!buffer->tex || buffer->width != diffuse->width || buffer->height != diffuse->height) return;

  const float near = hook::RdF32(vp + 0x2C0), far = hook::RdF32(vp + 0x2C4);
  const float sx = hook::RdF32(vp + 0x2CC), sy = hook::RdF32(vp + 0x2C8);
  if (!(near > 0 && far > near && sx > 0 && sy > 0)) return;
  auto& renderer = *device->gfx;
  static Resources resources;
  if (!resources.Prepare(renderer, *normal, *surface)) return;

  const gfx::Rect rect{0, 0, int(diffuse->width), int(diffuse->height)};
  renderer.StretchRect({normal->tex}, rect, {resources.normal_copy}, rect, false);
  renderer.StretchRect({surface->tex}, rect, {resources.surface_copy}, rect, false);
  const gfx::ColorTarget targets[4]{{diffuse->tex}, {normal->tex}, {surface->tex}, {}};
  renderer.SetRenderTargets(targets, 0);

  const gfx::Viewport viewport{0, 0, diffuse->width, diffuse->height, 0, 1};
  const uint32_t states[][2] = {
    {7, 0}, {14, 0}, {15, 0},  // depth, depth writes, alpha test
    {22, 1}, {52, 0}, {152, 0}, {174, 0}, {194, 0},  // cull, stencil, clip, scissor, sRGB
    {19, 5}, {20, 6}, {27, 1}, {171, 1}, {206, 0},  // SrcAlpha / InvSrcAlpha
    {168, 7}, {190, 7}, {191, 7},  // preserve the G-buffer's packed alpha channels
  };
  uint32_t samplers[20][14] = {};
  for (uint32_t i = 0; i < 5; ++i) {
    samplers[i][1] = samplers[i][2] = i == 4 ? 1 : 3;  // wrap snow, clamp scene buffers
    samplers[i][5] = samplers[i][6] = 1;  // point
    samplers[i][7] = i == 4 ? 1 : 0;  // snow texture mip levels
  }
  float vs[256][4] = {{sx, sy, 0, 0}};
  // grcViewport's ViewInverse, uploaded with the other transforms by 00414050.
  std::memcpy(&vs[1], GPtr(vp + 0x140), 3 * sizeof vs[0]);
  float ps[224][4] = {{(near - far) / (far * near), 1.0f / near, near, far}};
  std::memcpy(&ps[1], GPtr(vp + 0x170), 3 * sizeof(float));  // camera position
  ps[1][3] = FfShadersOn() ? 1.0f : 0.0f;

  constexpr float vertices[][2]{{-1, -1}, {-1, 3}, {3, -1}};
  constexpr gfx::VertexInput input{0, 0, 1};  // FLOAT2, POSITION
  gfx::ShaderDraw draw;
  draw.vs = resources.vs;
  draw.ps = resources.ps;
  draw.prim = 4;  // triangle list
  draw.primitives = 1;
  draw.inputs = &input;
  draw.input_count = 1;
  draw.streams[0] = {reinterpret_cast<const uint8_t*>(vertices), sizeof vertices, sizeof vertices[0]};
  draw.vertex_count = 3;
  draw.vs_float = vs;
  draw.ps_float = ps;
  draw.textures[0] = resources.normal_copy;
  draw.textures[1] = resources.surface_copy;
  draw.textures[2] = stencil->tex;
  draw.textures[3] = depth->tex;
  draw.textures[4] = resources.texture;
  draw.sampler_states = samplers;
  draw.states = states;
  draw.state_count = std::size(states);
  draw.viewport = &viewport;
  renderer.DrawShader(draw);

  for (const auto& state : states) renderer.SetRenderState(state[0], device->rs[state[0]]);
  d3d9::BindTargets(*device);
  d3d9::SyncState(*device);
}

}  // namespace

void f_00A955B0_lifted(Ctx& c);
void f_00A955B0(Ctx& c) {
  // The LightsToScreen list builder (00CA3430) queues this callback before
  // binding the scene textures and drawing lights on the render thread.
  static const bool enabled = OptionOn("GTAIV_WINTER_GROUND_SNOW", true);
  if (enabled && GtaivSeasonalEvent() == SeasonalEvent::Winter) DrawSnow();
  f_00A955B0_lifted(c);
}

}  // namespace recomp::gen
