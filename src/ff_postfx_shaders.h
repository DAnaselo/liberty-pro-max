#pragma once

// Post-processing shaders adapted from FusionFix v5.1.2:
//   - stipple_filter.asm
//   - dof_blur.asm, dof_tent.asm, dof_coc.asm
//   - SunShafts_PS.hlsl (SSPrepass, SSDraw, SSAdd)
// Compiled at runtime through x86recomp's HLSL -> GLSL -> MSL pipeline.

namespace recomp::gen::ff_postfx_shader {

// Full-screen triangle vertex shader matching rage_postfxVS0's outputs:
//   rayScale.xy: frustum ray scales (sx, sy); rayScale.zw: (1/dst_w, 1/dst_h)
//                to cancel x86recomp's D3D9 half-pixel vertex shift on Metal
//   v0 (TEXCOORD0): exact pixel-center UV in [0, 1] for any target size
//   v1 (TEXCOORD1): viewray such that -viewray points forward along the ray
inline constexpr char kPostFxVS[] = R"hlsl(
float4 rayScale : register(c0);
float4 viewX : register(c1);
float4 viewY : register(c2);
float4 viewZ : register(c3);

struct VS_OUT {
    float4 position : POSITION;
    float2 texcoord : TEXCOORD0;
    float3 viewray : TEXCOORD1;
};

VS_OUT main(float2 xy : POSITION) {
    VS_OUT o;
    o.position = float4(xy.x - rayScale.z, xy.y + rayScale.w, 0.0, 1.0);
    o.texcoord = xy * float2(0.5, -0.5) + 0.5;
    o.viewray = viewZ.xyz - xy.x * rayScale.x * viewX.xyz - xy.y * rayScale.y * viewY.xyz;
    return o;
}
)hlsl";

// Simple fullscreen blit shader (Blit_PS.asm) used to sample INTZ depth into
// an R32F PreAlphaDepthCopy render target.
inline constexpr char kBlitPS[] = R"hlsl(
sampler2D SrcSampler : register(s0);

struct PS_IN {
    float2 uv : TEXCOORD0;
};

float4 main(PS_IN i) : COLOR {
    return tex2D(SrcSampler, i.uv);
}
)hlsl";

// Stipple filter + custom GBuffer2 alpha stipple mask (stipple_filter.asm).
inline constexpr char kStippleFilterPS[] = R"hlsl(
float4 TexelSize : register(c76);
float4 FusionPS223 : register(c223);
sampler2D GBufferTextureSampler2 : register(s0);
sampler2D HDRSampler : register(s2);

struct PS_IN {
    float2 uv : TEXCOORD0;
};

float4 main(PS_IN i) : COLOR {
    float3 center = tex2D(HDRSampler, i.uv).xyz;
    float3 n0 = tex2D(HDRSampler, i.uv + TexelSize.xy * float2(-0.5, -1.5)).xyz;
    float3 n1 = tex2D(HDRSampler, i.uv + TexelSize.xy * float2( 1.5, -0.5)).xyz;
    float3 n2 = tex2D(HDRSampler, i.uv + TexelSize.xy * float2( 0.5,  1.5)).xyz;
    float3 n3 = tex2D(HDRSampler, i.uv + TexelSize.xy * float2(-1.5,  0.5)).xyz;

    float3 lumaW = float3(0.212500006, 0.715399981, 0.0720999986);
    float lc = dot(center, lumaW);
    float4 ln = float4(dot(n0, lumaW), dot(n1, lumaW), dot(n2, lumaW), dot(n3, lumaW));
    float mean = dot(ln, float4(0.25, 0.25, 0.25, 0.25));
    float4 d = ln - mean;
    float neighVar = dot(d, d);
    float dc = lc - mean;
    float mask = (dc * dc - neighVar >= 0.0) ? 1.0 : 0.0;

    if (abs(FusionPS223.z) > 0.0) {
        float4 m;
        m.x = tex2D(GBufferTextureSampler2, i.uv).w;
        m.y = tex2Dlod(GBufferTextureSampler2, float4(i.uv + TexelSize.xy, 0.0, 0.0)).w;
        m.z = tex2Dlod(GBufferTextureSampler2, float4(i.uv + float2(TexelSize.x, 0.0), 0.0, 0.0)).w;
        m.w = tex2Dlod(GBufferTextureSampler2, float4(i.uv + float2(0.0, TexelSize.y), 0.0, 0.0)).w;
        mask *= saturate(dot(m, float4(1.0, 1.0, 1.0, 1.0)));
    }

    float3 avg = (n0 + n1 + n2 + n3) * 0.25;
    return float4(lerp(center, avg, mask), 1.0);
}
)hlsl";

// Separated Depth of Field: 16-tap Unity disk bokeh blur pass (dof_blur.asm).
inline constexpr char kDofBlurPS[] = R"hlsl(
float4 globalScreenSize : register(c44);
sampler2D DOFBlurSampler : register(s8);

struct PS_IN {
    float2 uv : TEXCOORD0;
};

float4 main(PS_IN i) : COLOR {
    float2 scale = globalScreenSize.y * globalScreenSize.zw * 0.0027777;
    float2 uv = i.uv;

    float3 s0  = tex2D(DOFBlurSampler, uv).xyz;
    float3 s1  = tex2D(DOFBlurSampler, uv + scale * float2( 0.16855472,  0.51875810)).xyz;
    float3 s2  = tex2D(DOFBlurSampler, uv + scale * float2(-0.44128203,  0.32061010)).xyz;
    float3 s3  = tex2D(DOFBlurSampler, uv + scale * float2(-0.44128197, -0.32061020)).xyz;
    float3 s4  = tex2D(DOFBlurSampler, uv + scale * float2( 0.16855480, -0.51875810)).xyz;
    float3 s5  = tex2D(DOFBlurSampler, uv + scale * float2( 1.00000000,  0.00000000)).xyz;
    float3 s6  = tex2D(DOFBlurSampler, uv + scale * float2( 0.80901700,  0.58778524)).xyz;
    float3 s7  = tex2D(DOFBlurSampler, uv + scale * float2( 0.30901697,  0.95105654)).xyz;
    float3 s8  = tex2D(DOFBlurSampler, uv + scale * float2(-0.30901703,  0.95105650)).xyz;
    float3 s9  = tex2D(DOFBlurSampler, uv + scale * float2(-0.80901706,  0.58778520)).xyz;
    float3 s10 = tex2D(DOFBlurSampler, uv + scale * float2(-1.00000000,  0.00000000)).xyz;
    float3 s11 = tex2D(DOFBlurSampler, uv + scale * float2(-0.80901694, -0.58778536)).xyz;
    float3 s12 = tex2D(DOFBlurSampler, uv + scale * float2(-0.30901664, -0.95105660)).xyz;
    float3 s13 = tex2D(DOFBlurSampler, uv + scale * float2( 0.30901712, -0.95105650)).xyz;
    float3 s14 = tex2D(DOFBlurSampler, uv + scale * float2( 0.80901694, -0.58778530)).xyz;
    float3 s15 = tex2D(DOFBlurSampler, uv + scale * float2( 0.54545456,  0.00000000)).xyz;

    float3 avg = (s0 + s1 + s2 + s3 + s4 + s5 + s6 + s7 +
                  s8 + s9 + s10 + s11 + s12 + s13 + s14 + s15) * 0.0625;

    float3 boost =
        max(s0 - avg, 0.0) + max(s1 - avg, 0.0) + max(s2 - avg, 0.0) + max(s3 - avg, 0.0) +
        max(s4 - avg, 0.0) + max(s5 - avg, 0.0) + max(s6 - avg, 0.0) + max(s7 - avg, 0.0) +
        max(s8 - avg, 0.0) + max(s9 - avg, 0.0) + max(s10 - avg, 0.0) + max(s11 - avg, 0.0) +
        max(s12 - avg, 0.0) + max(s13 - avg, 0.0) + max(s14 - avg, 0.0) + max(s15 - avg, 0.0);

    return float4(avg + boost * 0.0625, 1.0);
}
)hlsl";

// Separated Depth of Field: 4-tap tent filter pass (dof_tent.asm).
inline constexpr char kDofTentPS[] = R"hlsl(
float4 globalScreenSize : register(c44);
sampler2D DOFBlurSampler : register(s8);

struct PS_IN {
    float2 uv : TEXCOORD0;
};

float4 main(PS_IN i) : COLOR {
    float2 r = saturate((globalScreenSize.y * 0.000694444 - 0.5) * globalScreenSize.zw);
    float2 uv = i.uv;

    float3 c0 = tex2D(DOFBlurSampler, uv + float2( r.x,  r.y)).xyz;
    float3 c1 = tex2D(DOFBlurSampler, uv + float2(-r.x,  r.y)).xyz;
    float3 c2 = tex2D(DOFBlurSampler, uv + float2( r.x, -r.y)).xyz;
    float3 c3 = tex2D(DOFBlurSampler, uv + float2(-r.x, -r.y)).xyz;

    float3 avg = (c0 + c1 + c2 + c3) * 0.25;
    float3 boost = max(c0 - avg, 0.0) + max(c1 - avg, 0.0) +
                   max(c2 - avg, 0.0) + max(c3 - avg, 0.0);
    return float4(avg + boost * 0.25, 1.0);
}
)hlsl";

// Separated Depth of Field: Circle of Confusion composite pass (dof_coc.asm).
inline constexpr char kDofCocPS[] = R"hlsl(
float4 dofDist : register(c78);
float4 dofBlur : register(c79);
float4 FusionPS209 : register(c209);
float4 FusionPS210 : register(c210);
float4 FusionPS221 : register(c221);
sampler2D GBufferTextureSampler3 : register(s1);
sampler2D HDRSampler : register(s2);
sampler2D DOFBlurSampler : register(s8);

struct PS_IN {
    float2 uv : TEXCOORD0;
    float3 viewray : TEXCOORD1;
};

float4 main(PS_IN i) : COLOR {
    float rawDepth = tex2D(GBufferTextureSampler3, i.uv).x;
    float dist = pow(abs(FusionPS209.z), rawDepth) * FusionPS209.w;

    if (abs(FusionPS210.y) > 0.0) {
        float3 v = i.viewray * -dist + 1e-6;
        dist = sqrt(dot(v, v));
    }

    float3 sharp = tex2D(HDRSampler, i.uv).xyz;
    float3 blurred = tex2D(DOFBlurSampler, i.uv).xyz;

    float nearDelta = max((-dist + dofDist.w) - 0.5 * dofDist.y, 0.0);
    float farDelta  = max(( dist - dofDist.w) - 0.5 * dofDist.y, 0.0);

    float nearT = nearDelta / max(dofDist.x, 1e-6);
    float nearCoc = min(dofBlur.x, lerp(dofBlur.y, dofBlur.x, nearT));

    float farT = farDelta / max(dofDist.z, 1e-6);
    float farCoc = min(dofBlur.z, lerp(dofBlur.y, dofBlur.z, farT));

    float coc = max(nearCoc, farCoc);
    float weight = coc * coc;

    float3 base = (abs(FusionPS221.z) > 0.0) ? blurred : sharp;
    return float4(lerp(base, blurred, weight), 1.0);
}
)hlsl";

// Sun Shafts (SunShafts_PS.hlsl): SSPrepass, SSDraw, SSAdd.
inline constexpr char kSunShaftsPS[] = R"hlsl(
#define NUM_SAMPLES 24
#define Intensity        FusionPS208.x
#define Density          FusionPS208.y
#define Decay            FusionPS208.z
#define VolumetricFog    FusionPS210.y
#define SunDirection     float4(FusionPS216.xyz, 0.0)
#define AspectRatio      (globalScreenSize.x * globalScreenSize.wz)
#define CameraPos        gViewInverse[3].xyz
#define LogDepthParams   FusionPS209

uniform row_major float4x4 gWorldViewProj : register(c8);
uniform row_major float4x4 gViewInverse   : register(c12);
uniform float4 globalScreenSize           : register(c44);
sampler2D GBufferTextureSampler3          : register(s1);
sampler2D HDRSampler                      : register(s2);

uniform float4 FusionPS208                : register(c208);
uniform float4 FusionPS209                : register(c209);
uniform float4 FusionPS210                : register(c210);
uniform float4 FusionPS216                : register(c216);
sampler2D pHDRDownsampleTex               : register(s11);
sampler2D DiffuseTex                      : register(s13);

struct PS_IN {
    float2 texcoord : TEXCOORD0;
    float3 viewray : TEXCOORD1;
};

float DecodeLogDepth(float depth) {
    return pow(abs(LogDepthParams.z), depth) * LogDepthParams.w;
}

float2 getScreenLightPos() {
    float4 pos = mul(SunDirection, gWorldViewProj);
    pos.xy = float2(pos.x, -pos.y) / pos.w;
    return pos.xy * 0.5 + 0.5;
}

float SunMask(float3 viewray, float depth) {
    float3 viewdir = normalize(DecodeLogDepth(depth) * -viewray);
    float mask = dot(viewdir, SunDirection.xyz);
    return mask >= 0.996 ? 1.0 : 0.0;
}

float SkyMask(float depth) {
    if (VolumetricFog == 1.0)
        return saturate(depth * 10.0 - 9.0);
    else
        return depth == 1.0 ? 1.0 : 0.0;
}

float EdgeFade(float2 uv) {
    float2 rectangle = min(uv, 1.0 - uv) * AspectRatio;
    return saturate(32.0 * min(rectangle.x, rectangle.y));
}

float HorizonFade() {
    float azimuth = smoothstep(0.0, 0.209101, SunDirection.z);
    float altitude = 1.0 - exp2(-0.01 * max(CameraPos.z, 0.0));
    return max(azimuth, altitude);
}

float4 SSPrepass(PS_IN i) : COLOR {
    float2 uv = i.texcoord.xy;
    float3 color = tex2D(HDRSampler, uv).xyz;
    float depth = tex2D(GBufferTextureSampler3, uv).x;

    color *= SkyMask(depth);
    color *= SunMask(i.viewray.xyz, depth);
    color *= EdgeFade(uv);
    color *= Intensity;

    float clouds = tex2D(DiffuseTex, uv).x;
    color *= clouds;
    color *= (VolumetricFog == 1.0) ? HorizonFade() : 1.0;

    return float4(color, 1.0);
}

float4 SSDraw(PS_IN i) : COLOR {
    float2 uv = i.texcoord.xy;
    float2 deltaTexCoord = (uv - getScreenLightPos()) * ((1.0 / NUM_SAMPLES) * Density);
    float3 color = tex2D(pHDRDownsampleTex, uv).xyz;
    float illuminationDecay = 1.0;
    for (int k = 0; k < NUM_SAMPLES; k++) {
        uv -= deltaTexCoord;
        float3 s = tex2D(pHDRDownsampleTex, uv).xyz;
        s *= illuminationDecay;
        color += s;
        illuminationDecay *= Decay;
    }
    return float4(color, 1.0);
}

float4 SSAdd(PS_IN i) : COLOR {
    return tex2D(HDRSampler, i.texcoord) + tex2D(pHDRDownsampleTex, i.texcoord);
}
)hlsl";

}  // namespace recomp::gen::ff_postfx_shader
