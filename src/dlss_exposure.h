// DlssExposure -- phase 125 (issue #42 test switch): an exposure value for NGX computed on the GPU, per DLSS unit, every frame.
//
// WHY: with dlaa_pre_tonemap = 1 the HDR DLAA unit gets the game's LINEAR RGBA16F scene. Its NGX feature is created with IsHDR +
// AutoExposure and no exposure input. At night the scene values are tiny (log-average luma ~1.4e-4; the game's own tonemap later
// multiplies by ~1300) and the DLSS output of bright emissive text (the Cascadia screen dash) comes out ~30 % dimmer / thinner than
// its input (issue #42, measured on user captures; sharpening ruled out). dlaa.ini dlss_exposure = 1 (key_dlss_exposure,
// Ctrl+Shift+F8, live) creates the HDR units WITHOUT AutoExposure and hands NGX this value instead (A/B test).
// WHAT: DLSS Programming Guide 3.9: "the value which when multiplied to the input color values brings middle gray to an expected
// level", sent in a 1x1 texture (pInExposureTexture / NVSDK_NGX_Parameter_ExposureTexture, first channel read) so it never needs a
// CPU round trip. The guide's basic formula is MidGray / (AverageLuma * (1 - MidGray)); this uses the same key as the capture
// tool's BugReport::AutoExposure ("HDR colour shown with auto exposure x1320 (log-average luma -> 0.18)"):
//   exposure = 0.18 / exp(mean(log(1e-4 + luma)))     luma = Rec.709 dot of the linear colour
// over a grid of at most 64 x 64 point samples (cell centres) of the unit's OWN colour input (its render sub-rect: the DLAA-area
// crop, the mirror, the eye), skipping luma <= 0 / NaN / Inf; clamped to 1e-3 .. 1e4; no usable sample (all black) = last frame's
// value unchanged (1.0 when there is none). Smoothed in LOG space toward the new value (kAlpha per evaluate, ~10 evaluates to settle); a
// reset (camera cut / new feature) snaps to it.
// COST: one 16 x 16 thread group, <= 4096 loads, per HDR unit per evaluate -- only while dlss_exposure = 1. Mode 0 runs nothing.
// The CPU reference below mirrors the shader exactly (tests/dlss_exposure_test.cpp checks the HLSL against it on WARP).
#pragma once

#include <cmath>
#include <cstdint>

namespace DlssExposure {

constexpr float    kMidGray = 0.18f;
constexpr float    kEps     = 1.0e-4f;   // as BugReport::AutoExposure (log(1e-4 + luma))
constexpr float    kMin     = 1.0e-3f;   // clamp of the exposure
constexpr float    kMax     = 1.0e4f;
constexpr float    kAlpha   = 0.1f;      // log-space step toward this frame's value per evaluate
constexpr uint32_t kGrid    = 64;        // at most kGrid x kGrid samples
constexpr uint32_t kThreads = 16;        // numthreads(16, 16, 1), one group

// sample position of grid cell i of `cells` over `size` texels (the cell centre)
inline uint32_t SamplePos(uint32_t i, uint32_t cells, uint32_t size) { return (uint32_t)(((uint64_t)i * 2u + 1u) * size / ((uint64_t)cells * 2u)); }
inline uint32_t Cells(uint32_t size) { return size < kGrid ? size : kGrid; }
inline float Luma(float r, float g, float b) { return r * 0.2126f + g * 0.7152f + b * 0.0722f; }
inline bool  Usable(float l) { return l > 0.0f && l < 1.0e30f; }
inline float Clamp(float e) { return e < kMin ? kMin : (e > kMax ? kMax : e); }
inline bool  Valid(float e) { return e >= kMin && e <= kMax; }   // false for NaN / 0 (= no previous value)
// this frame's value from the log sum over n usable samples (n == 0: keep `prev`, or 1 when prev is not valid)
inline float FromLogSum(float s, float n, float prev) {
    if (!(n > 0.0f)) return Valid(prev) ? prev : 1.0f;
    return Clamp(kMidGray / std::exp(s / n));
}
inline float Smooth(float prev, float now, bool snap) {
    if (snap || !Valid(prev)) return now;
    return Clamp(std::exp(std::log(prev) + (std::log(now) - std::log(prev)) * kAlpha));
}
// CPU reference of one dispatch: rgba = w x h RGBA floats (row pitch = w * 4 floats), area = the sampled top-left aw x ah
inline float Reference(const float* rgba, uint32_t w, uint32_t aw, uint32_t ah, float prev, bool snap) {
    const uint32_t gx = Cells(aw), gy = Cells(ah);
    double s = 0.0; float n = 0.0f;
    for (uint32_t y = 0; y < gy; ++y)
        for (uint32_t x = 0; x < gx; ++x) {
            const float* p = rgba + ((size_t)SamplePos(y, gy, ah) * w + SamplePos(x, gx, aw)) * 4;
            const float l = Luma(p[0], p[1], p[2]);
            if (Usable(l)) { s += std::log((double)kEps + (double)l); n += 1.0f; }
        }
    if (!(n > 0.0f)) return FromLogSum(0.0f, 0.0f, prev);           // nothing usable: last value as it is (no smoothing step)
    return Smooth(prev, FromLogSum((float)s, n, prev), snap);
}

// The constant buffer (b0), one uint4: x, y = the sampled area (the unit's render sub-rect, from texel 0,0), z = 1: snap (no
// smoothing: a reset / the feature's first evaluate), w unused.
// kDlssExposureShader-BEGIN (the build validates this block with fxc: cs_5_0 / CSMain)
inline constexpr char kDlssExposureShader[] = R"(
cbuffer P : register(b0) { uint4 Dim; };
Texture2D<float4>  Src  : register(t0);     // the NGX colour input (linear HDR)
RWTexture2D<float> Expo : register(u0);     // 1x1 R32_FLOAT: last evaluate's exposure in, this evaluate's out (NGX reads it)
groupshared float gS[256];
groupshared float gN[256];

static const float kMidGray = 0.18;
static const float kEps     = 1.0e-4;
static const float kMin     = 1.0e-3;
static const float kMax     = 1.0e4;
static const float kAlpha   = 0.1;
static const uint  kGrid    = 64;

uint Pos(uint i, uint cells, uint size) { return ((i * 2u + 1u) * size) / (cells * 2u); }
bool Valid(float e) { return e >= kMin && e <= kMax; }

[numthreads(16, 16, 1)]
void CSMain(uint3 t : SV_GroupThreadID, uint gi : SV_GroupIndex) {
    uint tw, th;
    Src.GetDimensions(tw, th);
    const uint aw = min(Dim.x, tw), ah = min(Dim.y, th);
    const uint gx = min(aw, kGrid), gy = min(ah, kGrid);
    float s = 0.0, n = 0.0;
    [loop] for (uint y = t.y; y < gy; y += 16u) {
        [loop] for (uint x = t.x; x < gx; x += 16u) {
            const float3 c = Src.Load(int3(Pos(x, gx, aw), Pos(y, gy, ah), 0)).rgb;
            const float  l = dot(c, float3(0.2126, 0.7152, 0.0722));
            if (l > 0.0 && l < 1.0e30) { s += log(kEps + l); n += 1.0; }   // NaN fails both tests, +Inf the second
        }
    }
    gS[gi] = s;
    gN[gi] = n;
    GroupMemoryBarrierWithGroupSync();
    [unroll] for (uint k = 128u; k > 0u; k >>= 1u) {
        if (gi < k) { gS[gi] += gS[gi + k]; gN[gi] += gN[gi + k]; }
        GroupMemoryBarrierWithGroupSync();
    }
    if (gi != 0u) return;
    const float prev = Expo[uint2(0, 0)];
    float now;
    if (gN[0] > 0.0) now = clamp(kMidGray / exp(gS[0] / gN[0]), kMin, kMax);
    else             now = Valid(prev) ? prev : 1.0;
    float e = now;
    if (Dim.z == 0u && Valid(prev) && gN[0] > 0.0) e = clamp(exp(lerp(log(prev), log(now), kAlpha)), kMin, kMax);
    Expo[uint2(0, 0)] = e;
}
)";
// kDlssExposureShader-END

}  // namespace DlssExposure
