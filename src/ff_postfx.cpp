// FusionFix 5.1.2 post-processing pipeline (adapted from source/postfx.ixx and
// source/shaders.ixx SetCommonParticleVarsHook) for GTA IV 1.0.8.0:
//   - Pre-alpha opaque depth copy (PreAlphaDepthCopy) and pre-alpha HDR scene
//     copy (FullScreenTex_temp1) captured at the fog pass before alpha/particles
//   - Raindrop refraction: binds FullScreenTex_temp1 to particle shaders'
//     FrameMap parameter (0069A0C0 -> grcEffect::SetTexture 0040B420)
//   - Sky cloud mask pass into _DEFERRED_GBUFFER_0_ RT1 during DrawSky (00CA227D)
//   - Stipple filter (screen-door LOD/alpha smoothing)
//   - Separated Depth of Field (16-tap disk blur, 4-tap tent filter, CoC blend)
//   - Sun Shafts (SSPrepass -> SSDraw x2 -> SSAdd)
// All stages run only when GTAIV_FF_SHADERS=1 (FfShadersOn()).

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>
#include <utility>

#include "ff_postfx_shaders.h"
#include "hook_util.h"
#include "option.h"
#include "runtime/hle/d3d9_impl.h"
#include "runtime/hlsl/hlsl.h"
#include "runtime/lifted.h"
#include "runtime/log.h"
#include "runtime/runtime.h"

namespace recomp::gen {

bool FfShadersOn();  // update_folder.cpp

namespace {

constexpr gaddr kD3DDevicePtr = 0x010AAAE4;    // underlying IDirect3DDevice9* (d3d9::Device)
constexpr gaddr kViewportPtr = 0x018CADA4;     // rage::grcViewport* current
constexpr gaddr kTexFactoryPtr = 0x018CAD4C;   // rage::grcTextureFactory*
constexpr gaddr kDiffuseRtPtr = 0x01466494;    // _DEFERRED_GBUFFER_0_
constexpr gaddr kCutsceneState = 0x011515D0;   // non-zero while a cutscene runs
constexpr gaddr kMenuActive = 0x010FC63F;      // pause menu active
constexpr gaddr kMenuTab = 0x010FBF24;         // pause menu tab (3: map)

constexpr gaddr kFnDrawPrimitivePostFx = 0x0041AAD0;
constexpr gaddr kFnPostFxDraw = 0x0088C690;
constexpr gaddr kFnDrawSky = 0x00664ED0;
constexpr gaddr kFnGrcEffectSetTexture = 0x0040B420;
constexpr gaddr kFnRenderTargetDescCtor = 0x0040D4B0;
constexpr gaddr kFnRenderTargetEnsureAlloc = 0x00423E70;

bool PreAlphaDepthEnabled() {
  static const bool on = OptionOn("GTAIV_FF_PRE_ALPHA_DEPTH", true);
  return FfShadersOn() && on;
}

bool RaindropRefractionEnabled() {
  static const bool on = OptionOn("GTAIV_FF_RAINDROP_REFRACTION", true);
  return FfShadersOn() && on;
}

bool StippleFilterEnabled() {
  static const bool on = OptionOn("GTAIV_FF_STIPPLE_FILTER", true);
  return FfShadersOn() && on;
}

bool SeparatedDofEnabled() {
  static const bool on = OptionOn("GTAIV_FF_SEPARATED_DOF", true);
  return FfShadersOn() && on;
}

bool DepthOfFieldWanted() {
  static const bool on = OptionOn("GTAIV_DEPTH_OF_FIELD", true);
  return on;
}

bool SunShaftsEnabled() {
  static const bool on = OptionOn("GTAIV_FF_SUN_SHAFTS", true);
  return FfShadersOn() && on;
}

bool LoadLog() {
  static const bool on = OptionOn("GTAIV_LOAD_LOG", false);
  return on;
}

const d3d9::Texture* TextureOfRt(gaddr rt_va) {
  if (!rt_va) return nullptr;
  return com::As<d3d9::Texture>(Rd32(rt_va + 0x34));
}

gfx::ShaderId CompileShader(gfx::Device& renderer, const char* name, const char* src,
                            const char* entry, const char* profile) {
  hlsl::Program prog;
  std::string err;
  if (!hlsl::Compile(src, {}, entry, profile, 0, &prog, &err)) {
    WarnF("gtaiv: ff_postfx: %s compile failed: %s\n", name, err.c_str());
    return 0;
  }
  return renderer.CreateShader(prog);
}

// Create a genuine RAGE grcRenderTargetPC ("FullScreenTex_temp1", A16B16G16R16F)
// so gta_rmptfx_raindrops.fxc can bind it through grcEffect::SetTexture.
gaddr CreateGuestFullScreenTemp1(Ctx& c, uint32_t w, uint32_t h) {
  const gaddr factory = Rd32(kTexFactoryPtr);
  if (!factory) return 0;
  const gaddr vtbl = Rd32(factory);
  const gaddr create_rt = vtbl ? Rd32(vtbl + 0x38) : 0;
  if (!create_rt) return 0;

  hook::KeepRegs keep(c);
  // Reserve space for name string (32B) and grcRenderTargetDesc (0x44B, 16B aligned).
  c.esp -= 0x80;
  const gaddr desc_va = c.esp;
  const gaddr name_va = c.esp + 0x50;
  std::memset(GPtr(desc_va), 0, 0x44);
  static constexpr char kName[] = "FullScreenTex_temp1";
  std::memcpy(GPtr(name_va), kName, sizeof(kName));

  c.ecx = desc_va;
  CallGuest(c, kFnRenderTargetDescCtor, {0});
  // Match 0088E1FA..0088E219 FullScreenCopy descriptor (64-bit A16B16G16R16F).
  Wr8(desc_va + 0x00, 1);
  Wr32(desc_va + 0x04, 0);
  Wr8(desc_va + 0x12, 1);
  Wr32(desc_va + 0x14, 0);
  Wr8(desc_va + 0x24, 0);   // field_24 = false (matching FusionFix CreateEmptyRT)
  Wr32(desc_va + 0x2C, 6);  // GRCFMT_A16B16G16R16F

  c.ecx = factory;
  const gaddr rt = CallGuest(c, create_rt, {name_va, 3, w, h, 64, desc_va});
  c.esp += 0x80;
  if (rt) {
    // grcRenderTargetPC::Create defers D3D9 allocation until EnsureAllocated.
    c.ecx = rt;
    CallGuest(c, kFnRenderTargetEnsureAlloc, {});
  }
  return rt;
}

std::atomic<gaddr> g_temp1_guest_rt{0};

struct Resources {
  const gfx::Device* owner = nullptr;
  gfx::ShaderId vs = 0;
  gfx::ShaderId blit_ps = 0;
  gfx::ShaderId stipple_ps = 0;
  gfx::ShaderId dof_blur_ps = 0;
  gfx::ShaderId dof_tent_ps = 0;
  gfx::ShaderId dof_coc_ps = 0;
  gfx::ShaderId ss_prepass_ps = 0;
  gfx::ShaderId ss_draw_ps = 0;
  gfx::ShaderId ss_add_ps = 0;

  uint32_t width = 0, height = 0;
  gfx::TextureId pre_alpha_depth = 0;
  gfx::TextureId downsample1 = 0;
  gfx::TextureId downsample2 = 0;
  gfx::TextureId temp1_fallback = 0;
  gaddr temp1_rt = 0;
  bool have_pre_alpha_depth = false;
  bool logged_init = false;

  gfx::TextureId Temp1Tex() const {
    if (temp1_rt) {
      if (const auto* t = TextureOfRt(temp1_rt); t && t->tex && t->width == width && t->height == height)
        return t->tex;
    }
    return temp1_fallback;
  }

  bool Prepare(Ctx& c, gfx::Device& renderer, uint32_t w, uint32_t h) {
    if (w == 0 || h == 0) return false;
    if (owner != &renderer) {
      *this = {};
      owner = &renderer;
      g_temp1_guest_rt.store(0, std::memory_order_release);
      using namespace ff_postfx_shader;
      vs = CompileShader(renderer, "kPostFxVS", kPostFxVS, "main", "vs_3_0");
      blit_ps = CompileShader(renderer, "kBlitPS", kBlitPS, "main", "ps_3_0");
      stipple_ps = CompileShader(renderer, "kStippleFilterPS", kStippleFilterPS, "main", "ps_3_0");
      dof_blur_ps = CompileShader(renderer, "kDofBlurPS", kDofBlurPS, "main", "ps_3_0");
      dof_tent_ps = CompileShader(renderer, "kDofTentPS", kDofTentPS, "main", "ps_3_0");
      dof_coc_ps = CompileShader(renderer, "kDofCocPS", kDofCocPS, "main", "ps_3_0");
      ss_prepass_ps = CompileShader(renderer, "SSPrepass", kSunShaftsPS, "SSPrepass", "ps_3_0");
      ss_draw_ps = CompileShader(renderer, "SSDraw", kSunShaftsPS, "SSDraw", "ps_3_0");
      ss_add_ps = CompileShader(renderer, "SSAdd", kSunShaftsPS, "SSAdd", "ps_3_0");
    }
    if (!vs) return false;

    const bool resized = (width != w || height != h);
    if (resized || !pre_alpha_depth || !downsample1 || !downsample2 || !temp1_fallback) {
      if (pre_alpha_depth) renderer.DestroyTexture(pre_alpha_depth);
      if (downsample1) renderer.DestroyTexture(downsample1);
      if (downsample2) renderer.DestroyTexture(downsample2);
      if (temp1_fallback) renderer.DestroyTexture(temp1_fallback);
      width = w;
      height = h;
      have_pre_alpha_depth = false;
      const uint32_t hw = std::max(w / 2, 1u);
      const uint32_t hh = std::max(h / 2, 1u);
      pre_alpha_depth = renderer.CreateTexture(w, h, 1, gfx::Format::R32F, true);
      downsample1 = renderer.CreateTexture(hw, hh, 1, gfx::Format::A16B16G16R16F, true);
      downsample2 = renderer.CreateTexture(hw, hh, 1, gfx::Format::A16B16G16R16F, true);
      temp1_fallback = renderer.CreateTexture(w, h, 1, gfx::Format::A16B16G16R16F, true);
    }

    // Create or refresh the guest FullScreenTex_temp1 RT for raindrop refraction.
    if (RaindropRefractionEnabled()) {
      const auto* cur = TextureOfRt(temp1_rt);
      if (!cur || !cur->tex || cur->width != w || cur->height != h) {
        if (temp1_rt) {
          // Destroy old RAGE RT before recreating (vtable[0] = scalar deleting dtor / Destroy).
          g_temp1_guest_rt.store(0, std::memory_order_release);
          temp1_rt = 0;
        }
        temp1_rt = CreateGuestFullScreenTemp1(c, w, h);
        if (const auto* made = TextureOfRt(temp1_rt); made && made->tex) {
          g_temp1_guest_rt.store(temp1_rt, std::memory_order_release);
        } else {
          temp1_rt = 0;
        }
      }
    }

    if (!logged_init && LoadLog()) {
      logged_init = true;
      WarnF("gtaiv: ff_postfx: ready %ux%u (pre_alpha=%d raindrop=%d(rt=%08X) stipple=%d dof=%d sunshafts=%d)\n",
            w, h, int(PreAlphaDepthEnabled()), int(RaindropRefractionEnabled()), uint32_t(temp1_rt),
            int(StippleFilterEnabled()), int(SeparatedDofEnabled()), int(SunShaftsEnabled()));
    }
    return pre_alpha_depth && downsample1 && downsample2 && Temp1Tex();
  }
};

Resources g_res;

thread_local bool g_in_fog_draw = false;
thread_local bool g_in_postfx_draw = false;
thread_local gaddr g_postfx_obj = 0;

constexpr uint32_t kPostFxStates[][2] = {
    {7, 0},    // D3DRS_ZENABLE = FALSE
    {14, 0},   // D3DRS_ZWRITEENABLE = FALSE
    {15, 0},   // D3DRS_ALPHATESTENABLE = FALSE
    {22, 1},   // D3DRS_CULLMODE = NONE
    {27, 0},   // D3DRS_ALPHABLENDENABLE = FALSE
    {52, 0},   // D3DRS_STENCILENABLE = FALSE
    {152, 0},  // D3DRS_CLIPPLANEENABLE = 0
    {168, 15}, // D3DRS_COLORWRITEENABLE = RGBA
    {174, 0},  // D3DRS_SCISSORTESTENABLE = FALSE
    {194, 0},  // D3DRS_SRGBWRITEENABLE = FALSE
};

void InitSamplers(uint32_t samplers[20][14]) {
  std::memset(samplers, 0, 20 * 14 * sizeof(uint32_t));
  for (int i = 0; i < 16; ++i) {
    samplers[i][1] = 3;  // ADDRESSU = CLAMP
    samplers[i][2] = 3;  // ADDRESSV = CLAMP
    samplers[i][5] = 2;  // MAGFILTER = LINEAR
    samplers[i][6] = 2;  // MINFILTER = LINEAR
    samplers[i][7] = 0;  // MIPFILTER = NONE
  }
  // Depth (s1) and GBuffer2 stipple mask (s0) use point sampling.
  samplers[0][5] = samplers[0][6] = 1;
  samplers[1][5] = samplers[1][6] = 1;
}

void DrawFullScreenPass(gfx::Device& renderer, gfx::TextureId dst, uint32_t dst_w, uint32_t dst_h,
                        gfx::ShaderId vs, gfx::ShaderId ps,
                        const std::array<gfx::TextureId, 20>& textures,
                        const uint32_t samplers[20][14],
                        float vs_f[256][4], const float ps_f[224][4]) {
  vs_f[0][2] = 1.0f / float(std::max(dst_w, 1u));
  vs_f[0][3] = 1.0f / float(std::max(dst_h, 1u));
  const gfx::ColorTarget targets[4]{{dst}, {}, {}, {}};
  renderer.SetRenderTargets(targets, 0);
  const gfx::Viewport viewport{0, 0, dst_w, dst_h, 0, 1};
  constexpr float vertices[][2]{{-1.0f, -1.0f}, {-1.0f, 3.0f}, {3.0f, -1.0f}};
  constexpr gfx::VertexInput input{0, 0, 1};  // FLOAT2, POSITION

  gfx::ShaderDraw draw;
  draw.vs = vs;
  draw.ps = ps;
  draw.prim = 4;  // D3DPT_TRIANGLELIST
  draw.primitives = 1;
  draw.inputs = &input;
  draw.input_count = 1;
  draw.streams[0] = {reinterpret_cast<const uint8_t*>(vertices), sizeof(vertices), sizeof(vertices[0])};
  draw.vertex_count = 3;
  draw.vs_float = vs_f;
  draw.ps_float = ps_f;
  for (int i = 0; i < 20; ++i) draw.textures[i] = textures[i];
  draw.sampler_states = samplers;
  draw.states = kPostFxStates;
  draw.state_count = std::size(kPostFxStates);
  draw.viewport = &viewport;
  renderer.DrawShader(draw);
}

void RunNewFog(Ctx& c) {
  if (auto* device = com::As<d3d9::Device>(Rd32(kD3DDevicePtr)); device && device->gfx) {
    auto& renderer = *device->gfx;
    if (g_res.owner == &renderer && g_res.width > 0 && g_res.height > 0) {
      bool drew_blit = false;
      if (PreAlphaDepthEnabled() && g_res.pre_alpha_depth && g_res.vs && g_res.blit_ps) {
        if (const auto* depth_src = device->textures[0].obj;
            depth_src && depth_src->tex && depth_src->width == g_res.width && depth_src->height == g_res.height) {
          // Sample INTZ depth through Blit_PS into R32F so Metal's reversed-Z
          // depth buffer is un-reversed cleanly into standard D3D9 depth.
          uint32_t samplers[20][14];
          InitSamplers(samplers);
          std::array<gfx::TextureId, 20> tex{};
          tex[0] = depth_src->tex;
          float vs_f[256][4] = {};
          float ps_f[224][4] = {};
          DrawFullScreenPass(renderer, g_res.pre_alpha_depth, g_res.width, g_res.height,
                             g_res.vs, g_res.blit_ps, tex, samplers, vs_f, ps_f);
          g_res.have_pre_alpha_depth = true;
          drew_blit = true;
        }
      }
      if (RaindropRefractionEnabled()) {
        const gfx::TextureId dst_hdr = g_res.Temp1Tex();
        if (const auto* hdr_src = device->textures[1].obj;
            dst_hdr && hdr_src && hdr_src->tex && hdr_src->width == g_res.width && hdr_src->height == g_res.height) {
          const gfx::Rect rect{0, 0, int(g_res.width), int(g_res.height)};
          renderer.StretchRect({hdr_src->tex}, rect, {dst_hdr}, rect, false);
        }
      }
      if (drew_blit) {
        for (const auto& st : kPostFxStates) renderer.SetRenderState(st[0], device->rs[st[0]]);
        d3d9::BindTargets(*device);
        d3d9::SyncState(*device);
      }
    }
  }
  CallGuest(c, kFnDrawPrimitivePostFx, {});
}

void RunNewPostFX(Ctx& c) {
  auto* device = com::As<d3d9::Device>(Rd32(kD3DDevicePtr));
  const gaddr vp = Rd32(kViewportPtr);
  if (!device || !device->gfx || !vp) {
    CallGuest(c, kFnDrawPrimitivePostFx, {});
    return;
  }

  auto* full_tex = device->textures[2].obj;
  if (!full_tex || !full_tex->tex || full_tex->width == 0 || full_tex->height == 0) {
    CallGuest(c, kFnDrawPrimitivePostFx, {});
    return;
  }

  auto& renderer = *device->gfx;
  const uint32_t w = full_tex->width, h = full_tex->height;
  const uint32_t hw = std::max(w / 2, 1u), hh = std::max(h / 2, 1u);
  if (!g_res.Prepare(c, renderer, w, h)) {
    CallGuest(c, kFnDrawPrimitivePostFx, {});
    return;
  }

  const float sx = hook::RdF32(vp + 0x2CC), sy = hook::RdF32(vp + 0x2C8);
  float vs_f[256][4] = {};
  vs_f[0][0] = sx > 0.0f ? sx : 1.0f;
  vs_f[0][1] = sy > 0.0f ? sy : 1.0f;
  std::memcpy(&vs_f[1], GPtr(vp + 0x140), 3 * sizeof(vs_f[0]));

  float ps_f[224][4];
  std::memcpy(ps_f, device->ps_f, sizeof(ps_f));
  // Ensure globalScreenSize (c44) and TexelSize (c76) are valid.
  if (ps_f[44][0] <= 0.0f || ps_f[44][1] <= 0.0f) {
    ps_f[44][0] = float(w);
    ps_f[44][1] = float(h);
    ps_f[44][2] = 1.0f / float(w);
    ps_f[44][3] = 1.0f / float(h);
  }
  if (ps_f[76][0] <= 0.0f || ps_f[76][1] <= 0.0f) {
    ps_f[76][0] = 1.0f / float(w);
    ps_f[76][1] = 1.0f / float(h);
  }
  // Ensure gWorldViewProj (c8..c11) and gViewInverse (c12..c15) are populated for SunShafts.
  if (ps_f[8][0] == 0.0f && ps_f[8][1] == 0.0f && ps_f[9][1] == 0.0f && ps_f[10][2] == 0.0f) {
    std::memcpy(&ps_f[8], device->vs_f[8], 4 * sizeof(ps_f[0]));
  }
  if (ps_f[12][0] == 0.0f && ps_f[13][1] == 0.0f && ps_f[14][2] == 0.0f) {
    std::memcpy(&ps_f[12], GPtr(vp + 0x140), 4 * sizeof(ps_f[0]));
  }

  const gfx::TextureId orig_depth_tex = device->textures[1].obj ? device->textures[1].obj->tex : 0;
  const gfx::TextureId depth_tex =
      (PreAlphaDepthEnabled() && g_res.have_pre_alpha_depth && g_res.pre_alpha_depth)
          ? g_res.pre_alpha_depth
          : orig_depth_tex;
  const gfx::TextureId gbuf2_tex = device->textures[0].obj ? device->textures[0].obj->tex : 0;
  const auto* diffuse_rt = TextureOfRt(Rd32(kDiffuseRtPtr));
  const gfx::TextureId diffuse_tex = diffuse_rt ? diffuse_rt->tex : 0;
  const auto* half_rt = g_postfx_obj ? TextureOfRt(Rd32(g_postfx_obj + 0x18)) : nullptr;
  const gfx::TextureId half_tex = half_rt ? half_rt->tex
      : (device->textures[8].obj ? device->textures[8].obj->tex : 0);

  uint32_t samplers[20][14];
  InitSamplers(samplers);

  gfx::TextureId read_tex = full_tex->tex;
  gfx::TextureId write_tex = g_res.Temp1Tex();
  bool drew_any = false;

  // 1. Stipple filter (screen-door LOD / alpha dither smoothing).
  if (StippleFilterEnabled() && g_res.stipple_ps && write_tex) {
    std::array<gfx::TextureId, 20> tex{};
    tex[0] = gbuf2_tex;
    tex[2] = read_tex;
    DrawFullScreenPass(renderer, write_tex, w, h, g_res.vs, g_res.stipple_ps, tex, samplers, vs_f, ps_f);
    std::swap(read_tex, write_tex);
    drew_any = true;
  }

  // 2. Separated Depth of Field (cutscenes, gameplay DoF, or map menu blur).
  const bool cutscene = Rd32(kCutsceneState) != 0;
  const bool map_blur = Rd8(kMenuActive) != 0 && Rd32(kMenuTab) == 3;
  if (SeparatedDofEnabled() && (DepthOfFieldWanted() || cutscene || map_blur) &&
      g_res.dof_blur_ps && g_res.dof_tent_ps && g_res.dof_coc_ps &&
      half_tex && depth_tex && write_tex) {
    std::array<gfx::TextureId, 20> tex{};
    tex[8] = half_tex;
    DrawFullScreenPass(renderer, g_res.downsample1, hw, hh, g_res.vs, g_res.dof_blur_ps, tex, samplers, vs_f, ps_f);

    tex[8] = g_res.downsample1;
    DrawFullScreenPass(renderer, g_res.downsample2, hw, hh, g_res.vs, g_res.dof_tent_ps, tex, samplers, vs_f, ps_f);

    tex = {};
    tex[1] = depth_tex;
    tex[2] = read_tex;
    tex[8] = g_res.downsample2;
    DrawFullScreenPass(renderer, write_tex, w, h, g_res.vs, g_res.dof_coc_ps, tex, samplers, vs_f, ps_f);
    std::swap(read_tex, write_tex);
    drew_any = true;
  }

  // 3. Sun Shafts (half-res prepass + 2 radial scattering passes + additive composite).
  if (SunShaftsEnabled() && g_res.ss_prepass_ps && g_res.ss_draw_ps && g_res.ss_add_ps &&
      depth_tex && diffuse_tex && write_tex && ps_f[208][0] > 0.0f) {
    std::array<gfx::TextureId, 20> tex{};
    tex[1] = depth_tex;
    tex[2] = read_tex;
    tex[13] = diffuse_tex;
    DrawFullScreenPass(renderer, g_res.downsample1, hw, hh, g_res.vs, g_res.ss_prepass_ps, tex, samplers, vs_f, ps_f);

    tex = {};
    tex[11] = g_res.downsample1;
    DrawFullScreenPass(renderer, g_res.downsample2, hw, hh, g_res.vs, g_res.ss_draw_ps, tex, samplers, vs_f, ps_f);

    tex[11] = g_res.downsample2;
    DrawFullScreenPass(renderer, g_res.downsample1, hw, hh, g_res.vs, g_res.ss_draw_ps, tex, samplers, vs_f, ps_f);

    tex = {};
    tex[2] = read_tex;
    tex[11] = g_res.downsample1;
    DrawFullScreenPass(renderer, write_tex, w, h, g_res.vs, g_res.ss_add_ps, tex, samplers, vs_f, ps_f);
    std::swap(read_tex, write_tex);
    drew_any = true;
  }

  // Copy final result back into FullScreenCopy if ping-pong ended in temp1.
  if (read_tex != full_tex->tex) {
    const gfx::Rect rect{0, 0, int(w), int(h)};
    renderer.StretchRect({read_tex}, rect, {full_tex->tex}, rect, false);
    drew_any = true;
  }

  if (drew_any) {
    for (const auto& st : kPostFxStates) renderer.SetRenderState(st[0], device->rs[st[0]]);
    d3d9::BindTargets(*device);
    d3d9::SyncState(*device);
  }

  // Hand off to the game's original rage_postfx draw, feeding PreAlphaDepthCopy on s1.
  auto* depth_slot = device->textures[1].obj;
  const gfx::TextureId saved_depth_id = depth_slot ? depth_slot->tex : 0;
  const bool swap_depth = depth_slot && PreAlphaDepthEnabled() && g_res.have_pre_alpha_depth && g_res.pre_alpha_depth;
  if (swap_depth) depth_slot->tex = g_res.pre_alpha_depth;
  CallGuest(c, kFnDrawPrimitivePostFx, {});
  if (swap_depth) depth_slot->tex = saved_depth_id;
}

}  // namespace

// Helper for hooking a thiscall/stdcall call site (0088C690, retl $0xC) whose
// 3 stack args are already pushed: pops them first because CallGuest restores
// c.esp to its entry value.
void CallPostFxDraw(Ctx& c) {
  const uint32_t a0 = Rd32(c.esp + 0);
  const uint32_t a1 = Rd32(c.esp + 4);
  const uint32_t a2 = Rd32(c.esp + 8);
  c.esp += 12;
  CallGuest(c, kFnPostFxDraw, {a0, a1, a2});
}

// DrawCallFog (0088C9B0): call 0088C690 (thiscall, 3 args = 12B, ret 0Ch).
void hook_0088C9B0(Ctx& c) {
  if (!FfShadersOn()) {
    CallPostFxDraw(c);
    return;
  }
  g_in_fog_draw = true;
  g_postfx_obj = c.ecx;
  CallPostFxDraw(c);
  g_in_fog_draw = false;
}

// DrawCallPostFX (0088E038): call 0088C690 (thiscall, 3 args = 12B, ret 0Ch).
void hook_0088E038(Ctx& c) {
  if (!FfShadersOn()) {
    CallPostFxDraw(c);
    return;
  }
  g_in_postfx_draw = true;
  g_postfx_obj = c.ecx;
  CallPostFxDraw(c);
  g_in_postfx_draw = false;
}

// DrawPrimitivePostFX (0088C7C7): call 0041AAD0 (0 args).
void hook_0088C7C7(Ctx& c) {
  if (g_in_fog_draw) {
    g_in_fog_draw = false;
    RunNewFog(c);
  } else if (g_in_postfx_draw) {
    g_in_postfx_draw = false;
    RunNewPostFX(c);
  } else {
    CallGuest(c, kFnDrawPrimitivePostFx, {});
  }
}

// DrawSky (00CA227D): call 00664ED0 (thiscall, 6 args = 0x18B, ret 18h).
// Binds _DEFERRED_GBUFFER_0_ as RT1 so gta_atmoscatt_clouds.fxc writes the
// cloud occlusion mask for SunShafts SSPrepass, then restores RT1 and draws.
void hook_00CA227D(Ctx& c) {
  uint32_t args[6];
  for (int i = 0; i < 6; ++i) args[i] = Rd32(c.esp + i * 4);
  const uint32_t sky_this = c.ecx;
  c.esp += 24;

  if (!SunShaftsEnabled()) {
    c.ecx = sky_this;
    c.eax = CallGuest(c, kFnDrawSky, {args[0], args[1], args[2], args[3], args[4], args[5]});
    return;
  }

  const gaddr dev = Rd32(kD3DDevicePtr);
  const gaddr diff_rt = Rd32(kDiffuseRtPtr);
  const gaddr diff_tex = diff_rt ? Rd32(diff_rt + 0x34) : 0;
  if (!dev || !diff_tex) {
    c.ecx = sky_this;
    c.eax = CallGuest(c, kFnDrawSky, {args[0], args[1], args[2], args[3], args[4], args[5]});
    return;
  }

  const gaddr dev_vtbl = Rd32(dev);
  const gaddr tex_vtbl = Rd32(diff_tex);
  const gaddr fn_get_surf = Rd32(tex_vtbl + 4 * 18);   // IDirect3DTexture9::GetSurfaceLevel
  const gaddr fn_set_rt = Rd32(dev_vtbl + 4 * 37);     // IDirect3DDevice9::SetRenderTarget
  const gaddr fn_get_rt = Rd32(dev_vtbl + 4 * 38);     // IDirect3DDevice9::GetRenderTarget
  const gaddr fn_set_ps = Rd32(dev_vtbl + 4 * 107);    // IDirect3DDevice9::SetPixelShader
  const gaddr fn_get_ps = Rd32(dev_vtbl + 4 * 108);    // IDirect3DDevice9::GetPixelShader

  auto com_release = [&](gaddr obj) {
    if (!obj) return;
    const gaddr vt = Rd32(obj);
    if (vt) CallGuest(c, Rd32(vt + 8), {obj});
  };

  c.esp -= 16;
  const gaddr out_surf = c.esp + 0;
  const gaddr out_old_rt = c.esp + 4;
  const gaddr out_ps = c.esp + 8;
  Wr32(out_surf, 0);
  Wr32(out_old_rt, 0);
  Wr32(out_ps, 0);

  CallGuest(c, fn_get_ps, {dev, out_ps});
  CallGuest(c, fn_get_surf, {diff_tex, 0, out_surf});
  const gaddr surf = Rd32(out_surf);
  const gaddr saved_ps = Rd32(out_ps);

  uint32_t ret = 0;
  if (surf) {
    CallGuest(c, fn_get_rt, {dev, 1, out_old_rt});
    const gaddr old_rt1 = Rd32(out_old_rt);
    CallGuest(c, fn_set_rt, {dev, 1, surf});

    c.ecx = sky_this;
    CallGuest(c, kFnDrawSky, {args[0], args[1], args[2], args[3], args[4], args[5]});

    CallGuest(c, fn_set_ps, {dev, saved_ps});
    CallGuest(c, fn_set_rt, {dev, 1, old_rt1});

    c.ecx = sky_this;
    ret = CallGuest(c, kFnDrawSky, {args[0], args[1], args[2], args[3], args[4], args[5]});

    com_release(old_rt1);
    com_release(surf);
  } else {
    c.ecx = sky_this;
    ret = CallGuest(c, kFnDrawSky, {args[0], args[1], args[2], args[3], args[4], args[5]});
  }
  com_release(saved_ps);
  c.esp += 16;
  c.eax = ret;
}

// SetCommonParticleVars (0069A0C0): eax = thisPtr.
// Binds FullScreenTex_temp1 to frameMapVar (+0xA0) for gta_rmptfx_raindrops.fxc.
void f_0069A0C0_lifted(Ctx& c);
void f_0069A0C0(Ctx& c) {
  if (RaindropRefractionEnabled()) {
    const gaddr rt = g_temp1_guest_rt.load(std::memory_order_acquire);
    const gaddr this_ptr = c.eax;
    if (rt && this_ptr) {
      const gaddr shader_fx = Rd32(this_ptr + 0x04);
      const uint32_t frame_map_var = Rd32(this_ptr + 0xA0);
      if (shader_fx && frame_map_var) {
        const gaddr instance_data = shader_fx + 0x14;
        const gaddr effect = Rd32(instance_data + 0x04);
        if (effect) {
          hook::KeepRegs keep(c);
          c.ecx = effect;
          CallGuest(c, kFnGrcEffectSetTexture, {instance_data, frame_map_var, rt});
        }
      }
    }
  }
  f_0069A0C0_lifted(c);
}

}  // namespace recomp::gen
