#pragma once

// Adapted from FusionFix v5.1.2 source/resources/snow/snow.ps and snow.vs.
// Copyright (c) 2024 akifle47
// TextureNoTile algorithm copyright (c) 2015 Inigo Quilez
//
// Permission is hereby granted, free of charge, to any person obtaining a copy
// of this software and associated documentation files (the "Software"), to deal
// in the Software without restriction, including without limitation the rights
// to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
// copies of the Software, and to permit persons to whom the Software is
// furnished to do so, subject to the following conditions:
//
// The above copyright notice and this permission notice shall be included in all
// copies or substantial portions of the Software.
//
// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
// IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
// FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
// AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
// LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
// OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
// SOFTWARE.

namespace recomp::gen::winter_shader {

inline constexpr char kVertex[] = R"hlsl(
float4 rayScale : register(c0);
float4 viewX : register(c1);
float4 viewY : register(c2);
float4 viewZ : register(c3);

struct Quad {
    float4 position : POSITION;
    float2 uv : TEXCOORD0;
    float3 ray : TEXCOORD1;
};

Quad main(float2 xy : POSITION) {
    Quad output;
    output.position = float4(xy, 0, 1);
    output.uv = xy * float2(0.5, -0.5) + 0.5;
    output.ray = xy.x * rayScale.x * viewX.xyz + xy.y * rayScale.y * viewY.xyz - viewZ.xyz;
    return output;
}
)hlsl";

inline constexpr char kPixel[] = R"hlsl(
sampler2D normals : register(s0);
sampler2D surface : register(s1);
sampler2D classes : register(s2);
sampler2D depth : register(s3);
sampler2D snow : register(s4);

// x and y convert projected 1.0.8.0 depth to reciprocal eye depth.
// z and w are the near and far planes, used for FusionFix logarithmic depth.
float4 projection : register(c0);
float4 eye : register(c1);

float4 hashCell(float2 cell) {
    return frac(sin(float4(1.0 + dot(cell, float2(37,17)),
                           2.0 + dot(cell, float2(11,47)),
                           3.0 + dot(cell, float2(41,29)),
                           4.0 + dot(cell, float2(23,31)))) * 103.0);
}

float tile(float2 uv, float2 cell, float2 dx, float2 dy) {
    float4 random = hashCell(cell);
    float2 mirror = sign(random.zw - 0.5);
    return tex2Dgrad(snow, uv * mirror + random.xy, dx * mirror, dy * mirror).a;
}

float coverage(float2 uv) {
    float2 cell = floor(uv);
    float2 weight = smoothstep(0.25, 0.75, frac(uv));
    float2 dx = ddx(uv), dy = ddy(uv);
    float a = lerp(tile(uv, cell, dx, dy), tile(uv, cell + float2(1,0), dx, dy), weight.x);
    float b = lerp(tile(uv, cell + float2(0,1), dx, dy), tile(uv, cell + float2(1,1), dx, dy), weight.x);
    // Full winter uses the descending interval between the two FusionFix thresholds.
    float t = saturate((0.9999974 - lerp(a, b, weight.y)) / 0.0000174);
    return t * t * (3 - 2 * t);
}

struct GBuffer {
    float4 diffuse : COLOR0;
    float4 normal : COLOR1;
    float4 material : COLOR2;
};

GBuffer main(float2 uv : TEXCOORD0, float3 ray : TEXCOORD1) {
    float d = tex2D(depth, uv).r;
    float distance = eye.w > 0
        ? pow(projection.w / projection.z, d) * projection.z
        : 1.0 / (d * projection.x + projection.y);
    float2 world = (eye.xyz + ray * distance).xy;
    float3 normal = tex2D(normals, uv).xyz;
    float stencil = floor(tex2D(classes, uv).r * 255.0 + 0.5);
    float object = (stencil == 0 || stencil == 4 || stencil == 128) ? 1 : 0;
    float tree = stencil == 3 ? 1 : 0;
    float ao = tex2D(surface, uv).z;
    float mask = saturate(dot(float3(0.001425, -0.00771, 0.996), normal * 2 - 1)) * object * ao;
    float amount = d < 0.9999999 ? coverage(world * 2) : 0;
    float3 detail = tex2D(snow, world * 0.7).xyz;
    detail.xy = (detail.xy - 0.5) * 0.53 + 0.5;
    float3 low = 2 * normal * detail;
    float3 high = 1 - 2 * (1 - normal) * (1 - detail);
    float3 snowNormal = lerp(low, high, step(0.5, normal));

    GBuffer output;
    output.diffuse = float4(0.87, 0.87, 0.87, amount * saturate(mask + tree));
    output.normal = float4(snowNormal, amount * mask);
    output.material = float4(0.001, 0.1, 1, amount * mask);
    return output;
}
)hlsl";

}  // namespace recomp::gen::winter_shader
