// SceneDlaa implementation. See scene_dlaa.h and docs/DLAA_INTEGRATION.md.
#ifdef WITH_DLAA

#include "scene_dlaa.h"
#include "gpu_perf.h"
#include "outside_aa.h"                                // phase 81
#include "motion_blur.h"                               // phase 100
#include "dlss_exposure.h"                             // phase 125 (the shader registered here)
#include "shader_cache.h"
#include "game_taa.h"                                  // phase 82: GameTaa::SplitX
#include "log.h"
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <utility>

using Microsoft::WRL::ComPtr;

namespace {

// Scene depth is D32_FLOAT_S8X24_UINT with no SRV bind, so we copy it into an
// R32G8X24_TYPELESS twin and read the depth plane through an
// R32_FLOAT_X8X24_TYPELESS SRV; NGX wants a plain single-channel float
// texture, so this pass flattens it into R32_FLOAT. Values are untouched
// (reversed-Z, 1.0 = near; DLSS gets DepthInverted at feature creation).
// v0.6.4 DLAA area: DepthOut is crop-sized (dispatch = crop), the twin is full-size and read at Origin + id
// (b0). Whole image: Origin 0 and DepthOut = DepthIn size (same as v0.6.3).
// kDepthConvertShader-BEGIN (the build validates this block with fxc)
const char kDepthConvertShader[] = R"(
cbuffer ConvCB : register(b0) {
    uint2 Origin;        // v0.6.4: crop origin in the full-size depth twin (px)
    uint2 ConvPad;
};
Texture2D<float>   DepthIn  : register(t0);
RWTexture2D<float> DepthOut : register(u0);

[numthreads(8, 8, 1)]
void CSMain(uint3 id : SV_DispatchThreadID) {
    uint w, h;
    DepthOut.GetDimensions(w, h);
    if (id.x >= w || id.y >= h) return;
    DepthOut[id.xy] = DepthIn[id.xy + Origin];
}
)";
// kDepthConvertShader-END

// phase 49 GLOW BIAS MASK, the crop step before NGX (SceneDlaa::BiasPrep): Cur = the pass's mask at the crop (the next frame's
// Prev); Out = Strength x max(Cur, last frame's Cur around where this pixel's history comes from: current + mv = previous, the 2x2
// texels around that point) -- a glow that moved on leaves its old pixels in the history; those get the bias too. PrevOk = 0 after
// a history reset / a new crop. Full unbound (the pass had no glow) reads 0.
// kBiasPrepShader-BEGIN (the build validates this block with fxc)
const char kBiasPrepShader[] = R"(
cbuffer BiasCB : register(b0) {
    uint2 Origin;        // crop origin in the full-size pass mask (px)
    uint  PrevOk;        // 1 = Prev holds last frame's crop of this unit (same rect, no reset)
    float Strength;      // dlss_bias_mask / 100
};
Texture2D<float>   Full : register(t0);   // the pass's mask (scene size)
Texture2D<float>   Prev : register(t1);   // last frame's glow crop
Texture2D<float2>  Mv   : register(t2);   // this frame's motion vectors (crop, px)
RWTexture2D<float> Cur  : register(u0);   // this frame's glow crop
RWTexture2D<float> Out  : register(u1);   // the mask NGX reads

[numthreads(8, 8, 1)]
void CSMain(uint3 id : SV_DispatchThreadID) {
    uint w, h;
    Out.GetDimensions(w, h);
    if (id.x >= w || id.y >= h) return;
    float c = Full[id.xy + Origin];
    Cur[id.xy] = c;
    float p = 0.0;
    if (PrevOk != 0u) {
        float2 q = float2(id.xy) + 0.5 + Mv[id.xy];
        int2 b = int2(floor(q - 0.5));
        [unroll] for (int y = 0; y < 2; ++y)
            [unroll] for (int x = 0; x < 2; ++x) {
                int2 t = b + int2(x, y);
                if (t.x >= 0 && t.y >= 0 && t.x < (int)w && t.y < (int)h) p = max(p, Prev[t]);
            }
    }
    Out[id.xy] = saturate(max(c, p) * Strength);
}
)";
// kBiasPrepShader-END

// MV debug view (INSERT key): color = (0.5 + mv.x/16, 0.5 + mv.y/16, cabin ? 1 : 0).
// Gray = no motion. Cabin = depth >= 0.9 (same split as the reprojection pass).
// v0.6.0: blue = 0.5 for ego pixels (world layer, view depth < EgoPixelM -> R_ego). The classification is
// redone here from CameraMv's solve buffer (t2, InvRow3 = Solve[16]) and its dims cbuffer (b0, same layout
// as pass B); both are bound only when the merged MV pass ran this frame, otherwise unbound (reads 0 = no ego).
// v0.6.4: crop-sized like the MV texture; uv / ndc from the crop origin + full size (same cbuffer as pass B).
// v0.7.0: the dispatch covers the OUTPUT texture (Out = m_out, output-rect-sized when upscaling); each output
// pixel reads the render-size MV / depth texel it covers (src = floor((id + 0.5) * render / output)). Without
// upscaling Out and MvTex have the same size, so src == id exactly (v0.6.5 output unchanged).
// v0.9.0 per-object MVs: a world pixel whose stencil upper nibble holds an object id that had its own R this frame is
// tinted MAGENTA; an id whose R was not usable this frame (no / implausible pair: the pixel fell back to the camera R)
// ORANGE. t3 = the depth twin's stencil view, t4 = the per-id R table; both unbound (ObjInfo.x == 0) when off.
// v0.9.0 r2: CYAN = an identity the r2 rules REJECTED in the last readbacks (would have been "moving" under the v0.9.0
// rules: duplicate mesh, untrusted / ambiguous pairing, own truck, incoherent motion). While this view is on, ObjIds
// reserves stencil id 15 for them (ObjInfo.y; real ids 1..14); pass B never uses it (camera R). Stencil + table are then
// bound even when no id is valid (ObjInfo.x == 0, ObjInfo.y != 0).
// v0.9.0 r5: YELLOW = the pixel's depth came from the FORWARD DEPTH (t5, full size, read at src + Origin; unbound = 0): an
// alpha-blended forward draw without depth write (wire, cable, fence, lane paint) is the nearest surface there, so pass B
// reprojected it at its own depth instead of what lies behind it (DepthTex = the merged depth, so f >= d <=> forward won).
// v0.10.0 per-draw MVs (mv_objects = 2, ObjInfo.z = draws; t6 = draw ids, t7 = per-draw R table, both unbound when off):
// v0.10.0 phase 3 colours (the phase-1 "a hue per draw" view was unreadable): MAGENTA = a mover (its own R; a slight hue
// shift per draw so neighbouring moving parts differ; PALE magenta = a mover whose own R moves this pixel <= 0.5 px away
// from where the camera R puts it), static draws the FLAT layer colour (olive world / blue cabin -- the camera R), WHITE = a
// draw without a partner in the previous pass (camera R), GREY = instanced / no-MVP draws (camera R). A pixel whose forward
// depth won (t6 .y, ids ObjInfo.w + 1..ObjInfo.z: a plate, a wire, glass) shows its FORWARD draw's state colour with a
// YELLOW tint; forward depth without a forward id = strong yellow as before. Pixels without an id (sky, instanced draws that
// were not replayed, EQUAL misses) keep the plain MV colours.
// v0.10.0 phase 4 ATTACH: a forward pixel that takes the G-buffer mover's R under it (same rule as pass B: AttachM, InvRow3
// or ~2 %), or whose forward draw was attached per draw (DrawR .w < 0), shows that mover's state colour with an ORANGE tint
// instead of the yellow one -- a plate on a moving bus = strong magenta-orange.
// v0.10.0 phase 5 INHERIT: a draw that was unpaired and took its MATRIX TWIN's R and state (DrawR .w <= -(1 + 4096)) shows the
// twin's state colour with a CYAN tint (a plate on a moving truck = magenta-cyan, on a parked one olive-cyan); a G-buffer draw
// that took a G-buffer mover's R by origin (DrawR .w in (-(1 + 4096), 0)) the mover's colour with an ORANGE tint, like the
// phase-4 forward attach.
// v0.10.0 phase 6 RIGID PARENT: a draw that was unpaired and took the motion of the draw it sits on by the pixel-neighbour vote
// (DrawR .w <= -(1 + 2 * 4096)) shows the parent's state colour with a GREEN tint (a plate on a moving trailer = magenta-green,
// on a parked one olive-green); it wins over the cyan / orange tints of the same draw.
// v0.10.0 phase 14 STATIC REPLAY SKIP (FwdMode.z = 1: the pass's G-buffer replay ran with the mv_replay_static_* gate): a world pixel
// WITHOUT a G-buffer id (and no forward surface over it) is shown in the flat OLIVE of a static draw -- a long-static draw that was
// not re-drawn this frame gets exactly the camera R in pass B, so the road / buildings stay olive whether or not this frame was
// their re-check frame. (Instanced draws that were not replayed and EQUAL misses fall in the same class: also the camera R.)
// kMvDebugShader-BEGIN (the build validates this block with fxc)
const char kMvDebugShader[] = R"(
cbuffer DimsCB : register(b0) {
    float2 Size;
    float  EgoPixelM;
    float  AttachM;      // v0.10.0 phase 4: forward-pixel attach radius (m), 0 = off
    float2 Origin;       // v0.6.4: crop origin in the full image (px)
    float2 FullSize;     // v0.6.4: full image size (px)
    float4 TileXf;       // v0.7.8 (unused here)
    uint4  ObjInfo;      // v0.9.0: x = valid stencil-id mask (0 = per-object MVs off); r2: y = "rejected" id (0 = none)
                         // v0.10.0: z = per-draw record draws (0 = per-draw MVs off); phase 3: w = G-buffer draws
    uint4  FwdMode;      // v0.10.0 phase 9: x = forward depth at 1/2^x size (read at >> x), y = forward ids in FwdIdsH (t8)
                         // v0.10.0 phase 14: z = the static replay gate ran this pass (id-0 world pixels = olive)
};
Texture2D<float2>        MvTex    : register(t0);
Texture2D<float>         DepthTex : register(t1);
StructuredBuffer<float4> Solve    : register(t2);
Texture2D<uint2>         Stencil  : register(t3);
StructuredBuffer<float4> SlotR    : register(t4);
Texture2D<float>         FwdDepth : register(t5);   // v0.9.0 r5: forward depth (full size); unbound = 0 (no tint)
Texture2D<uint2>         DrawIds  : register(t6);   // v0.10.0: draw id per pixel (.x G-buffer, .y forward; full size); unbound = 0
StructuredBuffer<float4> DrawR    : register(t7);   // v0.10.0: [i*5 + r] = R rows, [i*5 + 4] = (state, vpMin, vpMax, dev)
Texture2D<uint>          FwdIdsH  : register(t8);   // v0.10.0 phase 9: 1/2-resolution forward ids (FwdMode.y)
RWTexture2D<float4>      Out      : register(u0);

float3 Hue(uint h) {
    h = h * 2654435761u;
    h ^= h >> 15;
    float f = (float)(h & 1023u) / 1023.0;
    float3 c = saturate(abs(frac(f + float3(0.0, 2.0 / 3.0, 1.0 / 3.0)) * 6.0 - 3.0) - 1.0);
    return lerp(float3(0.5, 0.5, 0.5), c, 0.8);
}

[numthreads(8, 8, 1)]
void CSMain(uint3 id : SV_DispatchThreadID) {
    uint w, h, ow, oh;
    MvTex.GetDimensions(w, h);
    Out.GetDimensions(ow, oh);
    if (id.x >= ow || id.y >= oh) return;
    const uint2 src = min(uint2((float2(id.xy) + 0.5) * (float2(w, h) / float2(ow, oh))), uint2(w - 1, h - 1));
    float2 mv = MvTex[src];
    float  d  = DepthTex[src];
    float  cls = (d >= 0.9) ? 1.0 : 0.0;
    if (d < 0.9 && d >= 0.01 && EgoPixelM > 0.0) {
        float4 ir = Solve[16];
        if (any(ir != 0.0)) {
            float2 uv   = (float2(src) + Origin + 0.5) / FullSize;
            float2 ndc  = float2(uv.x * 2.0 - 1.0, 1.0 - uv.y * 2.0);
            float  z    = saturate((d - 0.01) / 0.89);
            float  iw   = dot(ir, float4(ndc, z, 1.0));
            float  dist = (abs(iw) > 1e-9) ? 1.0 / iw : 1e9;
            if (dist > 0.0 && dist < EgoPixelM) cls = 0.5;
        }
    }
    float4 o = float4(saturate(0.5 + mv.x / 16.0), saturate(0.5 + mv.y / 16.0), cls, 1.0);
    if ((ObjInfo.x != 0u || ObjInfo.y != 0u) && d < 0.9 && d >= 0.01) {
        uint2 full = min(uint2(src + (uint2)Origin), uint2(FullSize) - 1u);
        uint sid = Stencil[full].y >> 4;
        if (sid != 0u && sid == ObjInfo.y)
            o.rgb = lerp(o.rgb, float3(0.0, 1.0, 1.0), 0.65);       // r2: rejected identity (camera R)
        else if (sid != 0u && ((ObjInfo.x >> sid) & 1u) != 0u)
            o.rgb = lerp(o.rgb, (SlotR[64u + sid].x > 0.5) ? float3(1.0, 0.0, 1.0) : float3(1.0, 0.5, 0.0), 0.65);
    }
    bool fwdShown = false;                                            // v0.10.0 phase 3: a forward id coloured this pixel
    if (ObjInfo.z != 0u && d >= 0.01) {                               // v0.10.0 per-draw MVs
        uint2 full = min(uint2(src + (uint2)Origin), uint2(FullSize) - 1u);
        float fq = FwdDepth[full >> FwdMode.x];
        bool fwWin = d < 0.9 && fq >= 0.01 && fq < 0.9 && fq >= d;    // the forward surface is what this pixel shows
        uint2 ids = DrawIds[full];
        if (FwdMode.y != 0u) ids.y = FwdIdsH[full >> FwdMode.x];      // v0.10.0 phase 9
        uint did = fwWin ? ids.y : ids.x;
        bool idOk = fwWin ? (did > ObjInfo.w && did <= ObjInfo.z) : (did != 0u && did <= ObjInfo.w);
        // v0.10.0 phase 4 attach (pass B's rule): the forward pixel shows the G-buffer mover under it
        // (the scene depth under a forward pixel is not available here: pass B's decision is recognised from its result --
        // the pixel's motion vector IS the G-buffer mover's reprojection there)
        bool attached = false;
        if (fwWin && AttachM > 0.0 && ids.x != 0u && ids.x <= ObjInfo.w) {
            float2 uvA  = (float2(full) + 0.5) / FullSize;
            float2 ndcA = float2(uvA.x * 2.0 - 1.0, 1.0 - uvA.y * 2.0);
            uint bg0 = (ids.x - 1u) * 5u;
            float4 gi = DrawR[bg0 + 4u];
            float4 cg = mul(float4x4(DrawR[bg0], DrawR[bg0 + 1u], DrawR[bg0 + 2u], DrawR[bg0 + 3u]),
                            float4(ndcA, saturate((d - gi.y) / max(gi.z - gi.y, 1e-6)), 1.0));
            float2 mvG = float2(0.0, 0.0);
            if (cg.w > 1e-6) mvG = (float2(cg.x / cg.w * 0.5 + 0.5, 0.5 - cg.y / cg.w * 0.5) - uvA) * FullSize;
            if ((uint)(gi.x + 0.5) == 3u && length(mv - mvG) <= 0.05 + max(abs(mvG.x), abs(mvG.y)) / 1024.0) {
                bool keep = false;
                if (idOk) {
                    float4 fi = DrawR[(did - 1u) * 5u + 4u];
                    if ((uint)(fi.x + 0.5) == 3u) {
                        float zf = saturate((d - fi.y) / max(fi.z - fi.y, 1e-6)), zg = saturate((d - gi.y) / max(gi.z - gi.y, 1e-6));
                        uint bf = (did - 1u) * 5u, bg = (ids.x - 1u) * 5u;
                        float4 ca = mul(float4x4(DrawR[bf], DrawR[bf + 1u], DrawR[bf + 2u], DrawR[bf + 3u]), float4(ndcA, zf, 1.0));
                        float4 cb = mul(float4x4(DrawR[bg], DrawR[bg + 1u], DrawR[bg + 2u], DrawR[bg + 3u]), float4(ndcA, zg, 1.0));
                        keep = ca.w > 1e-6 && cb.w > 1e-6 && length((ca.xy / ca.w - cb.xy / cb.w) * FullSize * 0.5) < 0.5;
                    }
                }
                if (!keep) { attached = true; did = ids.x; idOk = true; }
            }
        }
        if (idOk) {
            uint b = (did - 1u) * 5u;
            float4 info = DrawR[b + 4u];
            // phase 5: took its matrix twin's R (CSTwin) -- unless this forward pixel took the mover under it (per pixel)
            bool parentI = info.w < -8192.5 && !attached;               // phase 6: took its rigid parent's R (the vote)
            bool twinI = info.w < -4096.5 && !attached && !parentI;
            bool attI = info.w < 0.0 && !twinI && !parentI;             // attached per draw (CSAttach; phase 5: G-buffer too)
            if (attI) attached = true;
            uint st = (uint)(info.x + 0.5);
            float3 tint = (d >= 0.9) ? float3(0.5, 0.5, 1.0) : float3(0.5, 0.5, 0.0);   // static: the flat layer colour
            float amt = 1.0;
            if (st == 3u) {
                // the mover's own reprojection vs the camera R's at this pixel (same math as pass B)
                float2 uv  = (float2(full) + 0.5) / FullSize;
                float2 ndc = float2(uv.x * 2.0 - 1.0, 1.0 - uv.y * 2.0);
                bool  cab = d >= 0.9;
                float zl  = saturate((d - (cab ? 0.9 : 0.01)) / (cab ? 0.1 : 0.89));
                float zd  = saturate((d - info.y) / max(info.z - info.y, 1e-6));
                uint  lb  = cab ? 4u : 0u;
                float4x4 Rl = float4x4(Solve[lb], Solve[lb + 1u], Solve[lb + 2u], Solve[lb + 3u]);
                float4x4 Rd = float4x4(DrawR[b], DrawR[b + 1u], DrawR[b + 2u], DrawR[b + 3u]);
                float4 cl = mul(Rl, float4(ndc, zl, 1.0));
                float4 cd = mul(Rd, float4(ndc, zd, 1.0));
                float dpx = (cl.w > 1e-6 && cd.w > 1e-6) ? length((cd.xy / cd.w - cl.xy / cl.w) * FullSize * 0.5) : 1e9;
                tint = lerp(float3(1.0, 0.0, 1.0), Hue(did), 0.25);    // magenta, a little hue per draw
                amt = (dpx <= 0.5) ? 0.4 : 0.85;                        // pale: its own R barely differs from the camera's
            } else if (st == 1u) {
                tint = float3(1.0, 1.0, 1.0); amt = 0.7;                // no partner in the previous pass: camera R
            } else if (st >= 4u) {
                tint = float3(0.6, 0.6, 0.6); amt = 0.6;                // instanced / no MVP: camera R
            }
            o.rgb = lerp(o.rgb, tint, amt);
            if (parentI) { o.rgb = lerp(o.rgb, float3(0.0, 1.0, 0.0), 0.35); fwdShown = fwWin; }      // phase 6: rigid parent
            else if (twinI) { o.rgb = lerp(o.rgb, float3(0.0, 1.0, 1.0), 0.35); fwdShown = fwWin; }   // phase 5: matrix twin
            else if (attached) { o.rgb = lerp(o.rgb, float3(1.0, 0.5, 0.0), 0.35); fwdShown = fwWin; } // phase 4 / 5: attached
            else if (fwWin) { o.rgb = lerp(o.rgb, float3(1.0, 1.0, 0.0), 0.3); fwdShown = true; }   // a forward draw's own id
        } else if (FwdMode.z != 0u && !fwWin && d < 0.9 && ids.x == 0u) {
            o.rgb = float3(0.5, 0.5, 0.0);                              // phase 14: not re-drawn (static gate) = the camera R
        }
    }
    if (!fwdShown && d < 0.9 && d >= 0.01) {                          // v0.9.0 r5: forward depth won (world layer)
        uint2 fullF = min(uint2(src + (uint2)Origin), uint2(FullSize) - 1u);
        float f = FwdDepth[fullF >> FwdMode.x];
        // v0.9.0 r11: only a forward depth inside the world range can have won (pass B ignores >= 0.9: an overlay)
        if (f >= 0.01 && f < 0.9 && f >= d) o.rgb = lerp(o.rgb, float3(1.0, 1.0, 0.0), 0.75);
    }
    Out[id.xy] = o;
}
)";
// kMvDebugShader-END

// v0.5.6 sharpen: AMD FidelityFX FSR1 RCAS (robust contrast-adaptive sharpening), compute version.
// Works directly on the gamma-encoded NGX output (R8G8B8A8_UNORM bytes, no linearisation). 5-tap cross;
// the negative lobe is limited by the min/max of the 4 ring taps (no clipping past the ring's range),
// clamped to the RCAS limit 0.25 - 1/16 and scaled by the user strength. One lobe for all channels, from
// a green-weighted luma (0.25 r + 0.5 g + 0.25 b). No noise-removal branch. Alpha = centre tap.
// v0.5.8: the 4 ring taps are taken at centre +- Radius texels (b0) with bilinear filtering through a
// linear-clamp sampler (s0), so a fractional radius averages two neighbours and the supersampled eye image
// is sharpened at a visible width; the centre tap stays an exact Load. Clamp addressing replaces the manual
// edge clamps. Strength + radius come from the constant buffer (b0), never recompiled.
// v0.6.4 DLAA area border blend (Blend = 1 only when the crop is smaller than the image; this pass then ALWAYS
// runs, at Sharpness 0 the lobe is 0 and c = the NGX colour exactly): result = lerp(Orig, sharpened, mask),
// Orig = colorIn (t1, the raw jittered frame = what surrounds the rect). mask = PRODUCT of a per-axis ramp:
// per axis min over its two edges of saturate(distance to that edge / Feather), each axis ramp smoothstep'd;
// an edge that coincides with the image border (EdgeOn = 0) is not feathered (ramp 1). Feather 0 = hard edge.
// Blend = 0: the v0.6.3 pass, same output (Orig unbound, never read).
// phase 57 (perf, two GPU savings, output unchanged): (a) Orig is only loaded where mask < 1 (the Feather band, ~96 px at
// the rect border) instead of for every pixel -- the mask is exactly 1 inside; (b) LDR at Sharpness 0 (the pass runs only
// for the blend) skips the 4 ring taps and the RCAS maths: the lobe is 0 there so c = centre, i.e. saturate(centre) --
// bit-identical. HDR at Sharpness 0 keeps the full path (HdrCompress/HdrExpand round trip is not bit-exact).
// v0.8.0 HDR unit (Mode.x = 1; RGBA16F linear input, values above 1): RCAS's limiters assume 0..1, and sharpening the
// linear value rings hard around highlights. Every tap is first mapped through the REVERSIBLE tonemapper
// c / (1 + max3(c)) (into 0..1, the one AMD recommends for running FSR / RCAS on HDR input), the unchanged RCAS math
// (lobe + 5-tap min/max clamp) runs on those values, and the result is mapped back with c / (1 - max3(c)). No 0..1
// saturate in HDR (the 5-tap clamp already bounds the result); the border blend lerps in linear space. Mode.x = 0:
// exactly the LDR code path of v0.7.x.
// phase 81 OUTSIDE AA (in place): Mode.yz = the offset of the pixel in Orig. 0 = Orig is colorIn (crop-sized, the raw frame) as
// before; the rect origin = Orig is the full-size outside-AA scratch (the unjittered / edge-smoothed value), so the border ramp now
// blends DLAA into the outside-AA picture instead of the raw jittered one.
// kRcasShader-BEGIN (the build validates this block with fxc)
const char kRcasShader[] = R"(
cbuffer RcasCB : register(b0) {
    float  Sharpness;       // 0..2 user strength (phase 104: was 0..1; RCAS lobe scale up to 1, extrapolated above)
    float  Radius;          // v0.5.8 ring-tap radius in texels (1..4), bilinear
    float  Feather;         // v0.6.4 border blend width in px (0 = hard edge)
    float  Blend;           // v0.6.4 1 = blend into Orig at the rect border (area < 100), 0 = off
    float4 EdgeOn;          // v0.6.4 (left, top, right, bottom): 1 = that rect edge is inside the image
    float4 Mode;            // v0.8.0 x: 1 = HDR (linear RGBA16F, sharpen a compressed value), 0 = LDR; phase 81 yz: Orig offset;
                            // phase 101 w: 1 = NIS sharpen instead of RCAS
    float4 Rcas2;           // phase 104 x: halo limit 0..0.5 (share of the 5-tap range the result may overshoot; 0 = v0.5.9 clamp),
                            // y: 1 = brightness-only (the luma change on all channels), zw: unused
};
Texture2D<float4>   Src                : register(t0);
Texture2D<float4>   Orig               : register(t1);   // v0.6.4 colorIn (only read when Blend = 1); phase 81: or the scratch
RWTexture2D<float4> Dst                : register(u0);
SamplerState        LinearClampSampler : register(s0);

static const float kRcasLimit = 0.25 - (1.0 / 16.0);

float Luma(float3 c) { return 0.25 * c.r + 0.5 * c.g + 0.25 * c.b; }
float Max3(float3 c) { return max(c.r, max(c.g, c.b)); }
// v0.8.0 reversible tonemapper (HDR only): linear >= 0 -> [0, 1) and back (exact inverse for max3 >= 0).
// phase 120c (Fable review): Inf is capped first -- Inf / (1 + Inf) = NaN, which SharpEnc's saturate turned into a black pixel
float3 HdrCompress(float3 c) { c = min(c, 65504.0); return c / (1.0 + max(Max3(c), 0.0)); }
float3 HdrExpand(float3 c)   { return c / max(1.0 - max(Max3(c), 0.0), 1.0e-5); }

// phase 101 NIS SHARPEN (issue #34; dlaa.ini sharpen_type = nis, Mode.w = 1): the sharpen-only path of the NVIDIA Image Scaling
// SDK v1.0.3 (NIS_Scaler.h NVSharpen, MIT licence, see THIRD_PARTY.md), ported to this pass. A 5x5 luma window; a 3x3
// edge map picks the edge direction (0 / 90 / 45 / 135 deg), an unsharp mask runs ACROSS that edge only, its strength and limit
// follow the centre luma (less on bright pixels) and a contrast-ratio test damps it near one-sided edges (halo control). The
// result is added to all three channels. Sharpness 0..1 = the SDK's slider (the SDK constants of NVSharpenUpdateConfig, SDR).
// HDR units run it on the same reversibly compressed values as RCAS. Radius is not used (NIS has a fixed 5x5 footprint).
// phase 120 (issue #34 follow-up): the SDK's constants (luma ramp 0.45..0.9, edge threshold 64/1024, limit = f * luma) are for a
// DISPLAY-encoded picture. The HDR unit's compressed values c / (1 + max3) are still linear light (a mid-grey scene pixel ~0.2), so
// NIS saw almost every pixel as dark: full strength everywhere, a halo limit near 0 only on the darkest pixels, edge tests at the
// wrong contrast -- in VR it looked worse than RCAS. The HDR unit now runs NIS on sqrt(compressed) (gamma 2, a display-like
// encoding; compressed is already a Reinhard tone curve) and squares back before the expand. LDR units already hold display
// values (the UNORM twin of the game's sRGB texture keeps the encoded bytes), so LDR is unchanged.
// phase 120b: RCAS (HDR unit) uses the same encoding -- AMD's FSR 1 guidance is RCAS on a perceptual (gamma 2) input; on the
// linear compressed values dark areas got too much lobe and bright areas too little. The HDR guards (no new negative, max3 < 1)
// hold in the encoded space too (encoded values are 0..1, the square keeps max3 < 1).
float3 SharpEnc(float3 c) { return sqrt(saturate(c)); }
float3 SharpDec(float3 c) { return c * c; }
float NisY(float3 c) { return 0.2126 * c.r + 0.7152 * c.g + 0.0722 * c.b; }
static const float kNisDetectRatio = 2.0 * 1127.0 / 1024.0;
static const float kNisDetectThres = 64.0 / 1024.0;
static const float kNisMinContrast = 2.0;
static const float kNisRatioNorm   = 1.0 / (10.0 - 2.0);   // 1 / (max - min contrast ratio)
static const float kNisSharpStartY = 0.45;
static const float kNisSharpScaleY = 1.0 / (0.9 - 0.45);   // 1 / (end - start)
static const float kNisEps         = 1.0 / 255.0;
float NisLti(float y0, float y1, float y2, float y3, float y4) {   // CalcLTIFast: 1 = full USM, 0 = none (one-sided edge)
    const float aCont = max(max(y0, y1), y2) - min(min(y0, y1), y2);
    const float bCont = max(max(y2, y3), y4) - min(min(y2, y3), y4);
    const float ratio = max(aCont, bCont) / (min(aCont, bCont) + kNisEps);
    return 1.0 - saturate((ratio - kNisMinContrast) * kNisRatioNorm);
}
float NisUsm(float y0, float y1, float y2, float y3, float y4, float strength, float limit) {   // EvalUSM
    float u = (-0.6001 * y1 + 1.2002 * y2 - 0.6001 * y3) * strength;
    u = clamp(u, -limit, limit);
    return u * NisLti(y0, y1, y2, y3, y4);
}
// p[y][x] = the luma at (x - 2, y - 2) around the pixel. Returns the luma change for the centre.
float NisSharpenY(float p[5][5], float sharpness) {
    // NVSharpenUpdateConfig (SDR): the slider 0..1 -> -0.5..+0.5
    const float s          = sharpness - 0.5;
    const float maxScale   = s >= 0.0 ? 1.25 : 1.75;
    const float minScale   = s >= 0.0 ? 1.25 : 1.0;
    const float limitScale = s >= 0.0 ? 1.25 : 1.0;
    const float strMin = max(0.0, 0.4 + s * minScale * 1.2);
    const float strMax = 1.6 + s * maxScale * 1.8;
    const float limMin = max(0.1, 0.14 + s * limitScale * 0.32);
    const float limMax = 0.5 + s * limitScale * 0.6;
    // GetDirUSM: strength / limit ramp with the centre luma
    const float scaleY   = 1.0 - saturate((p[2][2] - kNisSharpStartY) * kNisSharpScaleY);
    const float strength = scaleY * (strMax - strMin) + strMin;
    // phase 101c (audit): >= 0 -- an HDR centre can have a slightly negative compressed luma (DLSS output), and clamp(u, -l, l)
    // with l < 0 is undefined in HLSL (the SDK's min / max form happened to return l)
    const float limit    = max((scaleY * (limMax - limMin) + limMin) * p[2][2], 0.0);
    float4 usm;
    usm.x = NisUsm(p[0][2], p[1][2], p[2][2], p[3][2], p[4][2], strength, limit);                          // 0 deg (vertical profile)
    usm.y = NisUsm(p[2][0], p[2][1], p[2][2], p[2][3], p[2][4], strength, limit);                          // 90 deg
    usm.z = NisUsm(p[1][1], lerp(p[2][1], p[1][2], 0.5), p[2][2], lerp(p[3][2], p[2][3], 0.5), p[3][3], strength, limit);   // 45
    usm.w = NisUsm(p[3][1], lerp(p[3][2], p[2][1], 0.5), p[2][2], lerp(p[2][3], p[1][2], 0.5), p[1][3], strength, limit);   // 135
    // GetEdgeMap over the centre 3x3 (rows / cols 1..3)
    const float g0   = abs(p[1][1] + p[1][2] + p[1][3] - p[3][1] - p[3][2] - p[3][3]);
    const float g45  = abs(p[2][1] + p[1][1] + p[1][2] - p[3][2] - p[3][3] - p[2][3]);
    const float g90  = abs(p[1][1] + p[2][1] + p[3][1] - p[1][3] - p[2][3] - p[3][3]);
    const float g135 = abs(p[2][1] + p[3][1] + p[3][2] - p[1][2] - p[1][3] - p[2][3]);
    const float g090Max = max(g0, g90),  g090Min = min(g0, g90);
    const float g45Max  = max(g45, g135), g45Min = min(g45, g135);
    if (g090Max + g45Max <= 0.0) return 0.0;
    const float e090 = min(g090Max / (g090Max + g45Max), 1.0);
    const float e45  = 1.0 - e090;
    const bool  c090 = g090Max > g090Min * kNisDetectRatio && g090Max > kNisDetectThres && g090Max > g45Min;
    const bool  c45  = g45Max > g45Min * kNisDetectRatio && g45Max > kNisDetectThres && g45Max > g090Min;
    const bool  is0  = g090Max == g0;
    const bool  is45 = g45Max == g45;
    const float f090 = (c090 && c45) ? e090 : 1.0;
    const float f45  = (c090 && c45) ? e45 : 1.0;
    const float4 wgt = float4((c090 && is0) ? f090 : 0.0, (c090 && !is0) ? f090 : 0.0,
                              (c45 && is45) ? f45 : 0.0, (c45 && !is45) ? f45 : 0.0);
    return dot(usm, wgt);
}

[numthreads(8, 8, 1)]
void CSMain(uint3 id : SV_DispatchThreadID) {
    uint w, h;
    Src.GetDimensions(w, h);
    if (id.x >= w || id.y >= h) return;
    const int2   p    = int2(id.xy);
    const float2 size = float2(w, h);
    const float2 uv   = (float2(id.xy) + 0.5) / size;
    const bool   hdr  = Mode.x > 0.5;
    //    b
    //  d e f
    //    g
    const float4 e0 = Src.Load(int3(p, 0));
    float3 res;
    // phase 57 (perf): LDR unit at Sharpness 0 (the pass runs only for the border blend): the RCAS lobe is exactly 0,
    // so c = e and the result is saturate(centre) -- skip the 4 ring taps + the limiter maths. Shader-uniform branch
    // (constant buffer). Not taken for HDR: the compress / expand round trip is not bit-exact, so HDR keeps the full path.
    // phase 120c (Fable review): HDR at Sharpness 0 passes the value through too (RCAS ran the encode / decode round trip,
    // which since 120b also zeroed small negatives) -- same as the NIS path below.
    if (Sharpness <= 0.0) {
        res = hdr ? e0.rgb : saturate(e0.rgb);
    } else if (Mode.w > 0.5) {                          // phase 101: NIS sharpen (shader-uniform branch, constant buffer)
        if (Sharpness <= 0.0) {
            res = e0.rgb;                               // HDR at 0 (border blend only): unchanged
        } else {
            float ny[5][5];
            float3 mn5 = 1.0e30, mx5 = -1.0e30;           // HDR: the range of the centre + its 4 cross neighbours
            [unroll] for (int y = 0; y < 5; ++y) {
                [unroll] for (int x = 0; x < 5; ++x) {
                    const int2 q = clamp(p + int2(x - 2, y - 2), int2(0, 0), int2((int)w - 1, (int)h - 1));
                    float3 t = Src.Load(int3(q, 0)).rgb;
                    if (hdr) t = SharpEnc(HdrCompress(t));   // phase 120: display-like values for the SDK constants
                    ny[y][x] = NisY(t);
                    if ((x == 2 && y >= 1 && y <= 3) || (y == 2 && x >= 1 && x <= 3)) { mn5 = min(mn5, t); mx5 = max(mx5, t); }
                }
            }
            const float3 e = hdr ? SharpEnc(HdrCompress(e0.rgb)) : e0.rgb;
            // phase 124: NIS gets HALF the slider (0..2 -> the SDK's 0..1): at 1.2 (crisp) the old min(s, 1) ran NIS at its
            // maximum -- blocky in the user's VR test 2026-11-30. 2 = the SDK maximum; RCAS unchanged.
            float d = NisSharpenY(ny, saturate(Sharpness * 0.5));
            // phase 101c (audit): an Inf / NaN texel (FP16 specular overflow) makes d NaN for every pixel whose 5x5 window holds it
            // (NaN * weight 0 is still NaN) -- a black (LDR) or dark (HDR) 5x5 square. No sharpening there instead.
            if (!(abs(d) < 1.0e30)) d = 0.0;
            // phase 101b (Fable review): HDR anti-overshoot. The expand c / (1 - max3) is very steep near 1, so an unclamped delta on
            // a thin bright feature (lamp, chrome glint at compressed 0.95) became a 26x firefly. Keep the result inside the 5-tap
            // range like RCAS does: max3 stays below 1 (finite expand), no fixed cap (highlights above linear 499 are kept).
            // LDR keeps the SDK behaviour (saturate only).
            // phase 120: the 5-tap clamp runs on the encoded values (all in 0..1, below 1 for finite input), then decode + expand
            res = hdr ? min(HdrExpand(SharpDec(clamp(e + d, mn5, mx5))), 65504.0) : saturate(e + d);
        }
    } else {
        float3 b = Src.SampleLevel(LinearClampSampler, uv + float2(0.0, -Radius) / size, 0).rgb;
        float3 d = Src.SampleLevel(LinearClampSampler, uv + float2(-Radius, 0.0) / size, 0).rgb;
        float3 f = Src.SampleLevel(LinearClampSampler, uv + float2( Radius, 0.0) / size, 0).rgb;
        float3 g = Src.SampleLevel(LinearClampSampler, uv + float2(0.0,  Radius) / size, 0).rgb;
        float4 e = e0;
        if (hdr) {
            e.rgb = SharpEnc(HdrCompress(e0.rgb));   // phase 120b: perceptual (gamma 2) values, like NIS
            b = SharpEnc(HdrCompress(b)); d = SharpEnc(HdrCompress(d)); f = SharpEnc(HdrCompress(f)); g = SharpEnc(HdrCompress(g));
        }
        const float bL = Luma(b), dL = Luma(d), fL = Luma(f), gL = Luma(g);
        const float mn4 = min(min(bL, dL), min(fL, gL));
        const float mx4 = max(max(bL, dL), max(fL, gL));
        // RCAS limiters: the largest negative lobe that keeps the result inside [0,1] given the ring range.
        const float hitMin = mn4 / max(4.0 * mx4, 1.0e-5);
        const float hitMax = (1.0 - mx4) / min(4.0 * mn4 - 4.0, -1.0e-5);
        float lobe = max(-hitMin, hitMax);
        // phase 104: the lobe stays within AMD's limit (the formula breaks below -0.25), so it scales with min(S, 1); above 1
        // the change is extrapolated instead (c = e + S * (c1 - e)). min(S, 1) = S for S <= 1: bit-identical to before.
        lobe = max(-kRcasLimit, min(lobe, 0.0)) * min(Sharpness, 1.0);
        float3 c = (lobe * (b + d + f + g) + e.rgb) / (4.0 * lobe + 1.0);
        if (Sharpness > 1.0) c = e.rgb + Sharpness * (c - e.rgb);   // phase 104 (shader-uniform branch)
        // v0.5.9 anti-ringing: keep the result inside the range of the 5 taps. With a wide Radius a bright
        // lamp in one ring tap pushed the dark pixels around it below zero (black, flickering halos).
        const float3 mn5 = min(e.rgb, min(min(b, d), min(f, g)));
        const float3 mx5 = max(e.rgb, max(max(b, d), max(f, g)));
        if (Rcas2.y > 0.5) {
            // phase 104 BRIGHTNESS-ONLY: the luma change on all three channels (no coloured fringes). The anti-ringing clamp
            // runs on the luma (the 5 taps' luma range +- the halo), not per channel: a per-channel clamp would cut the change on
            // any channel that is flat there (a red sign on black: G and B) and bring the colour fringe back. HDR: the change is
            // also limited so that every channel stays inside the per-channel HDR guard below (finite expand, no new negative).
            const float eL = Luma(e.rgb);
            const float mnL = min(eL, mn4), mxL = max(eL, mx4);
            const float rL = Rcas2.x * (mxL - mnL);
            float dY = clamp(Luma(c), mnL - rL, mxL + rL) - eL;
            if (hdr) {
                const float3 up = max(mx5, 0.5 * (mx5 + 1.0)) - e.rgb, dn = min(mn5, 0.0) - e.rgb;   // up >= 0 >= dn
                dY = clamp(dY, Max3(dn), min(up.r, min(up.g, up.b)));
            }
            c = e.rgb + dY;
        } else if (Rcas2.x > 0.0) {
            // phase 104 HALO LIMIT: measured in VR captures, the tight clamp removed nearly all overshoot -- and the overshoot is
            // what reads as sharpness (Laplacian energy at 1.0 = 0.028 vs 0.030 with DLAA off). Allow h * the 5-tap range past
            // either end. HDR (compressed space): the top stops halfway from mx5 to 1 (max3 stays < 1 = finite expand, at most
            // ~2x the brightest tap's linear value) and the bottom never goes below min(mn5, 0) (no new negative colour).
            const float3 hr = Rcas2.x * (mx5 - mn5);
            float3 lo = mn5 - hr, hi = mx5 + hr;
            if (hdr) { lo = max(lo, min(mn5, 0.0)); hi = min(hi, max(mx5, 0.5 * (mx5 + 1.0))); }
            c = clamp(c, lo, hi);
        } else {
            c = clamp(c, mn5, mx5);
        }
        res = hdr ? min(HdrExpand(SharpDec(c)), 65504.0) : saturate(c);   // v0.8.0 HDR: back to linear (120b: decode first)
    }
    if (Blend > 0.5) {
        float mask = 1.0;
        if (Feather > 0.0) {
            const float2 lo = float2(p) + 0.5;           // distance to the left / top rect edge (px)
            const float2 hi = size - lo;                 // ... to the right / bottom rect edge
            const float rx = min(EdgeOn.x > 0.5 ? saturate(lo.x / Feather) : 1.0,
                                 EdgeOn.z > 0.5 ? saturate(hi.x / Feather) : 1.0);
            const float ry = min(EdgeOn.y > 0.5 ? saturate(lo.y / Feather) : 1.0,
                                 EdgeOn.w > 0.5 ? saturate(hi.y / Feather) : 1.0);
            mask = smoothstep(0.0, 1.0, rx) * smoothstep(0.0, 1.0, ry);
        }
        // phase 57 (perf): the mask is exactly 1 everywhere except the Feather band at the rect border -> read Orig
        // (a full-res load per pixel) only there; lerp(Orig, res, 1) is res.
        if (mask < 1.0) res = lerp(Orig.Load(int3(p + int2(Mode.yz), 0)).rgb, res, mask);
    }
    Dst[id.xy] = float4(res, e0.a);
}
)";
// kRcasShader-END

// v0.7.0 upscale composite: fullscreen triangle from SV_VertexID (no input layout, no vertex buffer). The
// viewport (the output rect inside the game's RT0) clips it to exactly the rect.
// kCompositeVs-BEGIN (the build validates this block with fxc, vs_5_0 / VSMain)
const char kCompositeVs[] = R"(
float4 VSMain(uint id : SV_VertexID) : SV_Position {
    const float2 t = float2((id << 1) & 2, id & 2);          // (0,0) (2,0) (0,2)
    return float4(t.x * 2.0 - 1.0, 1.0 - t.y * 2.0, 0.0, 1.0);
}
)";
// kCompositeVs-END

// v0.7.0 upscale composite PS: one exact Load per output pixel (our texture is viewport-sized, so 1:1). The
// texels are the raw encoded bytes (UNORM view, like the scene texture's bytes); when the game's blit reads
// the scene through an _SRGB SRV, SrgbDecode = 1 linearises them the same way, so the game's own RTV (bound,
// untouched) re-encodes exactly like it does for the game's blit. Alpha = border feather ramp (v0.6.4 rule:
// per axis min over its two edges of saturate(distance / Feather), smoothstep'd, the axes multiplied; an edge
// on the image border (EdgeOn = 0) is not feathered; Blend = 0 or Feather = 0 -> alpha 1).
// Params (t1, Buffer<float4>; no constant-buffer slot is touched): [0] = RT-space origin of the rect (px) and
// its size, [1] = feather x / y (output px), Blend, SrgbDecode, [2] = EdgeOn (left, top, right, bottom).
// phase 82 (game_taa): [3] = the mod's share (alpha multiplier; 1 = as before), the split column in RT px (< 0 = no split: right
// of it alpha 0 = the game's TAA picture stays), the line width (px) and the OVERLAY flag: w = 1 draws only the split line (opaque
// red, centred on the column) and the labels -- DrawSplitOverlay, every frame after the game's blit; [4] = the label cell size (px),
// the labels' top row (RT px), the left / right label lengths; [5] / [6] = the left / right label's glyph codes (GameTaa::PackLabel:
// a 5 x 7 pixel font, D L A S T O F M I X ( ) % 0-9 and space; white on a translucent black box). In the composite itself (w = 0) z is
// the mod's share RIGHT of the split line (game_taa_pair: 0 = TAA, the mix share = Mix).
// kCompositePs-BEGIN (the build validates this block with fxc, ps_5_0 / PSMain)
const char kCompositePs[] = R"(
Texture2D<float4> Src    : register(t0);
Buffer<float4>    Params : register(t1);

float3 SrgbToLinear(float3 c) {
    return (c <= 0.04045) ? c / 12.92 : pow(abs((c + 0.055) / 1.055), 2.4);   // (UNORM texels: never negative)
}

// 5 x 7 glyphs, row by row (bit 4 = left column): 0 space, 1 D, 2 L, 3 A, 4 S, 5 T, 6 O, 7 F, 8 (, 9 ), 10 M, 11 I, 12 X, 13 %,
// 14..23 the digits 0..9
static const uint kGlyph[168] = { 0, 0, 0, 0, 0, 0, 0,          30, 17, 17, 17, 17, 17, 30,   16, 16, 16, 16, 16, 16, 31,
                                  14, 17, 17, 31, 17, 17, 17,   15, 16, 16, 14, 1, 1, 30,     31, 4, 4, 4, 4, 4, 4,
                                  14, 17, 17, 17, 17, 17, 14,   31, 16, 16, 30, 16, 16, 16,   2, 4, 8, 8, 8, 4, 2,
                                  8, 4, 2, 2, 2, 4, 8,          17, 27, 21, 21, 17, 17, 17,   14, 4, 4, 4, 4, 4, 14,
                                  17, 17, 10, 4, 10, 17, 17,    25, 26, 2, 4, 8, 11, 19,      14, 17, 19, 21, 25, 17, 14,
                                  4, 12, 4, 4, 4, 4, 14,        14, 17, 1, 2, 4, 8, 31,       31, 2, 4, 2, 1, 17, 14,
                                  2, 6, 10, 18, 31, 2, 2,       31, 16, 30, 1, 1, 17, 14,     6, 8, 16, 30, 17, 17, 14,
                                  31, 1, 2, 4, 8, 8, 8,         14, 17, 17, 14, 17, 17, 14,   14, 17, 17, 15, 1, 2, 12 };
// the glyph code of character i of a label packed 4 per float-exact part (5 bits each: GameTaa::PackLabel)
uint LabelCode(float3 packed, uint i) {
    const uint part = (uint)(i < 4u ? packed.x : (i < 8u ? packed.y : packed.z));
    return (part >> (5u * (i % 4u))) & 31u;
}
// a label of n glyphs with its top-left at o, cells of s px: 0 = outside, 1 = its box, 2 = a lit glyph pixel
float LabelHit(float2 p, float2 o, float3 packed, uint n, float s) {
    const float2 q = (p - o) / s;
    const float w = (float)n * 6.0 - 1.0;
    if (n == 0u || q.x < -1.0 || q.y < -1.0 || q.x >= w + 1.0 || q.y >= 8.0) return 0.0;
    if (q.x < 0.0 || q.y < 0.0 || q.y >= 7.0) return 1.0;
    const uint gi = (uint)q.x / 6u, cx = (uint)q.x % 6u, cy = (uint)q.y;
    if (gi >= n || cx >= 5u) return 1.0;
    const uint g = min(LabelCode(packed, gi), 23u);
    return ((kGlyph[g * 7u + cy] >> (4u - cx)) & 1u) != 0u ? 2.0 : 1.0;
}

float4 PSMain(float4 pos : SV_Position) : SV_Target {
    const float4 p0 = Params[0];
    const float4 p1 = Params[1];
    const float4 e  = Params[2];
    const float4 m  = Params[3];
    if (m.w > 0.5) {                                         // phase 82 split OVERLAY: the red line + the labels, nothing else
        const float4 l = Params[4], tl = Params[5], tr = Params[6];
        if (abs(pos.x - m.y) < 0.5 * m.z) return float4(1.0, 0.0, 0.0, 1.0);
        const float s = l.x, gap = 4.0 * l.x;
        const uint nl = (uint)l.z, nr = (uint)l.w;
        float h = LabelHit(pos.xy, float2(m.y - gap - ((float)nl * 6.0 - 1.0) * s, l.y), tl.xyz, nl, s);
        if (h == 0.0) h = LabelHit(pos.xy, float2(m.y + gap, l.y), tr.xyz, nr, s);
        if (h > 1.5) return float4(1.0, 1.0, 1.0, 1.0);
        if (h > 0.5) return float4(0.0, 0.0, 0.0, 0.6);
        return float4(0.0, 0.0, 0.0, 0.0);
    }
    const float2 size = p0.zw;
    const int2   ip   = clamp(int2(pos.xy - p0.xy), int2(0, 0), int2(size) - 1);
    float3 c = Src.Load(int3(ip, 0)).rgb;
    if (p1.w > 0.5) c = SrgbToLinear(c);
    float a = 1.0;
    if (p1.z > 0.5) {
        const float2 lo = float2(ip) + 0.5;                  // distance to the left / top rect edge (px)
        const float2 hi = size - lo;                         // ... to the right / bottom rect edge
        float rx = 1.0, ry = 1.0;
        if (p1.x > 0.0) rx = min(e.x > 0.5 ? saturate(lo.x / p1.x) : 1.0, e.z > 0.5 ? saturate(hi.x / p1.x) : 1.0);
        if (p1.y > 0.0) ry = min(e.y > 0.5 ? saturate(lo.y / p1.y) : 1.0, e.w > 0.5 ? saturate(hi.y / p1.y) : 1.0);
        a = smoothstep(0.0, 1.0, rx) * smoothstep(0.0, 1.0, ry);
    }
    // phase 82: the mod's share (game_taa_mix); split: m.x left of the line, m.z right of it (0 = the game's TAA picture stays)
    a *= (m.y >= 0.0 && pos.x >= m.y) ? m.z : m.x;
    return float4(c, a);
}
)";
// kCompositePs-END

// v0.5.6: GPU cost of the per-pass depth snapshot (DepthTwin::Snapshot's CopyResource). One small ring for
// all twins (render thread only), polled non-blocking at the next timed snapshot.
struct SnapTimer {
    struct Q { ComPtr<ID3D11Query> dis, t0, t1; bool inFlight = false; bool stale = false; };
    Q        q[4];
    int      head = 0;
    bool     broken = false;          // query creation failed: timing off for good
    double   msSum = 0.0, msLast = 0.0;
    uint64_t n = 0;

    void Poll(ID3D11DeviceContext* ctx) {
        for (Q& s : q) {
            if (!s.inFlight) continue;
            D3D11_QUERY_DATA_TIMESTAMP_DISJOINT dd{};
            if (ctx->GetData(s.dis.Get(), &dd, sizeof(dd), D3D11_ASYNC_GETDATA_DONOTFLUSH) != S_OK) continue;
            UINT64 a = 0, b = 0;
            const bool got = ctx->GetData(s.t0.Get(), &a, sizeof(a), D3D11_ASYNC_GETDATA_DONOTFLUSH) == S_OK &&
                             ctx->GetData(s.t1.Get(), &b, sizeof(b), D3D11_ASYNC_GETDATA_DONOTFLUSH) == S_OK;
            if (!got) continue;
            s.inFlight = false;
            if (dd.Disjoint || !dd.Frequency) continue;
            if (s.stale) { s.stale = false; continue; }   // v0.5.7: queued before a window reset
            msLast = (double)(b - a) * 1000.0 / (double)dd.Frequency;
            msSum += msLast;
            if (++n % 600 == 0) {
                LogDbg("depth snapshot GPU cost: avg %.2f ms (over the last 600 timed snapshots, last %.2f ms)",
                    msSum / 600.0, msLast);
                msSum = 0.0;
            }
        }
    }
    // v0.5.7: new window (after a live preset / sharpness change); in-flight samples are dropped.
    void ResetWindow() {
        msSum = 0.0; n = 0;
        for (Q& s : q) if (s.inFlight) s.stale = true;
    }
    // Returns the slot to End() after the copy, or -1 (all slots busy / no queries): copy untimed.
    int Begin(ID3D11DeviceContext* ctx) {
        if (broken) return -1;
        Poll(ctx);
        Q& s = q[head];
        if (s.inFlight) return -1;
        if (!s.dis) {
            ComPtr<ID3D11Device> dev;
            ctx->GetDevice(&dev);
            D3D11_QUERY_DESC qd{};
            qd.Query = D3D11_QUERY_TIMESTAMP_DISJOINT;
            if (!dev || FAILED(dev->CreateQuery(&qd, &s.dis))) { broken = true; return -1; }
            qd.Query = D3D11_QUERY_TIMESTAMP;
            if (FAILED(dev->CreateQuery(&qd, &s.t0)) || FAILED(dev->CreateQuery(&qd, &s.t1))) { broken = true; return -1; }
        }
        ctx->Begin(s.dis.Get());
        ctx->End(s.t0.Get());
        return head;
    }
    void End(ID3D11DeviceContext* ctx, int slot) {
        if (slot < 0) return;
        ctx->End(q[slot].t1.Get());
        ctx->End(q[slot].dis.Get());
        q[slot].inFlight = true;
        q[slot].stale = false;
        head = (head + 1) % 4;
    }
};
SnapTimer g_snapTimer;

// Everything the compute stage can carry that we or NGX might disturb.
struct CsState {
    ID3D11ComputeShader*       cs = nullptr;
    ID3D11ClassInstance*       inst[256] = {};
    UINT                       nInst = 256;
    ID3D11ShaderResourceView*  srv[16] = {};
    ID3D11UnorderedAccessView* uav[8] = {};
    ID3D11Buffer*              cb[14] = {};
    ID3D11SamplerState*        smp[16] = {};

    void Save(ID3D11DeviceContext* ctx) {
        ctx->CSGetShader(&cs, inst, &nInst);
        ctx->CSGetShaderResources(0, 16, srv);
        ctx->CSGetUnorderedAccessViews(0, 8, uav);
        ctx->CSGetConstantBuffers(0, 14, cb);
        ctx->CSGetSamplers(0, 16, smp);
    }
    void Restore(ID3D11DeviceContext* ctx) {
        // (UINT)-1 = keep each UAV's current append/consume counter.
        const UINT keep[8] = { (UINT)-1, (UINT)-1, (UINT)-1, (UINT)-1,
                               (UINT)-1, (UINT)-1, (UINT)-1, (UINT)-1 };
        ctx->CSSetShader(cs, inst, nInst);
        ctx->CSSetShaderResources(0, 16, srv);
        ctx->CSSetUnorderedAccessViews(0, 8, uav, keep);
        ctx->CSSetConstantBuffers(0, 14, cb);
        ctx->CSSetSamplers(0, 16, smp);
        if (cs) cs->Release();
        for (UINT i = 0; i < nInst; ++i) if (inst[i]) inst[i]->Release();
        for (auto* p : srv) if (p) p->Release();
        for (auto* p : uav) if (p) p->Release();
        for (auto* p : cb)  if (p) p->Release();
        for (auto* p : smp) if (p) p->Release();
    }
};

// v0.7.0: every piece of graphics-pipeline state the upscale composite draw changes. Saved right before, put
// back right after (refs released), so the game's next draw sees exactly its own state. NOT touched by the
// composite and therefore not saved: vertex / index buffers (null input layout, SV_VertexID only), every
// constant-buffer slot (D3D11.1 offsets would not survive a legacy save/restore -- params come from an SRV),
// samplers (Load only), PS SRV slots 2..127, scissor rects (our RS state has scissor off), render targets /
// DSV / OM UAVs (we draw into the game's own, still-bound RT0), stream-out targets, predication.
struct GfxState {
    static constexpr UINT kInst = 256;
    ID3D11InputLayout*        il = nullptr;
    D3D11_PRIMITIVE_TOPOLOGY  topo = D3D11_PRIMITIVE_TOPOLOGY_UNDEFINED;
    ID3D11VertexShader*       vs = nullptr; ID3D11ClassInstance* vsI[kInst] = {}; UINT vsN = kInst;
    ID3D11HullShader*         hs = nullptr; ID3D11ClassInstance* hsI[kInst] = {}; UINT hsN = kInst;
    ID3D11DomainShader*       ds = nullptr; ID3D11ClassInstance* dsI[kInst] = {}; UINT dsN = kInst;
    ID3D11GeometryShader*     gs = nullptr; ID3D11ClassInstance* gsI[kInst] = {}; UINT gsN = kInst;
    ID3D11PixelShader*        ps = nullptr; ID3D11ClassInstance* psI[kInst] = {}; UINT psN = kInst;
    ID3D11ShaderResourceView* psSrv[2] = {};
    ID3D11RasterizerState*    rs = nullptr;
    D3D11_VIEWPORT            vp[D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE] = {};
    UINT                      vpN = 0;
    ID3D11BlendState*         bs = nullptr; FLOAT bf[4] = {}; UINT sampleMask = 0xffffffffu;
    ID3D11DepthStencilState*  dss = nullptr; UINT stencilRef = 0;

    void Save(ID3D11DeviceContext* ctx) {
        ctx->IAGetInputLayout(&il);
        ctx->IAGetPrimitiveTopology(&topo);
        ctx->VSGetShader(&vs, vsI, &vsN);
        ctx->HSGetShader(&hs, hsI, &hsN);
        ctx->DSGetShader(&ds, dsI, &dsN);
        ctx->GSGetShader(&gs, gsI, &gsN);
        ctx->PSGetShader(&ps, psI, &psN);
        ctx->PSGetShaderResources(0, 2, psSrv);
        ctx->RSGetState(&rs);
        vpN = 0;
        ctx->RSGetViewports(&vpN, nullptr);                  // count first
        if (vpN > D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE)
            vpN = D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE;
        if (vpN) ctx->RSGetViewports(&vpN, vp);
        ctx->OMGetBlendState(&bs, bf, &sampleMask);
        ctx->OMGetDepthStencilState(&dss, &stencilRef);
    }
    template <class T> static void Rel(T*& p) { if (p) { p->Release(); p = nullptr; } }
    static void RelInst(ID3D11ClassInstance** a, UINT n) { for (UINT i = 0; i < n && i < kInst; ++i) Rel(a[i]); }
    void Restore(ID3D11DeviceContext* ctx) {
        ctx->IASetInputLayout(il);
        ctx->IASetPrimitiveTopology(topo);
        ctx->VSSetShader(vs, vsI, vsN);
        ctx->HSSetShader(hs, hsI, hsN);
        ctx->DSSetShader(ds, dsI, dsN);
        ctx->GSSetShader(gs, gsI, gsN);
        ctx->PSSetShader(ps, psI, psN);
        ctx->PSSetShaderResources(0, 2, psSrv);
        ctx->RSSetState(rs);
        ctx->RSSetViewports(vpN, vpN ? vp : nullptr);      // (hooked: passes straight through inside the guard)
        ctx->OMSetBlendState(bs, bf, sampleMask);
        ctx->OMSetDepthStencilState(dss, stencilRef);
        Rel(il);
        Rel(vs); RelInst(vsI, vsN);
        Rel(hs); RelInst(hsI, hsN);
        Rel(ds); RelInst(dsI, dsN);
        Rel(gs); RelInst(gsI, gsN);
        Rel(ps); RelInst(psI, psN);
        Rel(psSrv[0]); Rel(psSrv[1]);
        Rel(rs); Rel(bs); Rel(dss);
    }
};

// v0.7.0: round(a * num / den) in integers (exact, no float drift at 6000+ px).
uint32_t ScaleRound(uint32_t a, uint32_t num, uint32_t den) {
    if (!den) return a;
    return (uint32_t)(((uint64_t)a * (uint64_t)num * 2u + (uint64_t)den) / (2u * (uint64_t)den));
}

HRESULT MakeTex(ID3D11Device* dev, uint32_t w, uint32_t h, DXGI_FORMAT fmt, UINT bind,
                ID3D11Texture2D** out) {
    D3D11_TEXTURE2D_DESC td{};
    td.Width = w; td.Height = h;
    td.MipLevels = 1; td.ArraySize = 1;
    td.Format = fmt;
    td.SampleDesc.Count = 1;
    td.Usage = D3D11_USAGE_DEFAULT;
    td.BindFlags = bind;
    return dev->CreateTexture2D(&td, nullptr, out);
}

// v0.6.4: crop origin on one axis -- centred on `c` (uv), clamped into the image, snapped DOWN to an even pixel
// (stays inside: 0 <= origin <= full - size). size >= full -> 0.
uint32_t RectOrigin(uint32_t full, uint32_t size, float c) {
    if (size >= full) return 0;
    double o = std::floor((double)c * (double)full - 0.5 * (double)size + 0.5);
    if (!(o >= 0.0)) o = 0.0;                                   // also NaN
    if (o > (double)(full - size)) o = (double)(full - size);
    return (uint32_t)o & ~1u;
}

} // namespace

// v0.7.8: see scene_dlaa.h.
void SceneDlaa::RegisterShaders() {
    ShaderCache::Add(ShaderCache::kDepthConvert, kDepthConvertShader, sizeof(kDepthConvertShader) - 1, "depth_convert",
                     "CSMain", "cs_5_0");
    ShaderCache::Add(ShaderCache::kRcas, kRcasShader, sizeof(kRcasShader) - 1, "rcas_sharpen", "CSMain", "cs_5_0");
    ShaderCache::Add(ShaderCache::kCompositeVs, kCompositeVs, sizeof(kCompositeVs) - 1, "composite_vs", "VSMain", "vs_5_0");
    ShaderCache::Add(ShaderCache::kCompositePs, kCompositePs, sizeof(kCompositePs) - 1, "composite_ps", "PSMain", "ps_5_0");
    ShaderCache::Add(ShaderCache::kMvDebug, kMvDebugShader, sizeof(kMvDebugShader) - 1, "mv_debug", "CSMain", "cs_5_0");
    ShaderCache::Add(ShaderCache::kBiasPrep, kBiasPrepShader, sizeof(kBiasPrepShader) - 1, "bias_prep", "CSMain", "cs_5_0");   // phase 49
    // phase 81 outside AA: one block (src/outside_aa.h), two entries
    ShaderCache::Add(ShaderCache::kOutsideAaCs, OutsideAa::kOutsideAaShader, sizeof(OutsideAa::kOutsideAaShader) - 1, "outside_aa_cs",
                     "CSMain", "cs_5_0");
    ShaderCache::Add(ShaderCache::kOutsideAaPs, OutsideAa::kOutsideAaShader, sizeof(OutsideAa::kOutsideAaShader) - 1, "outside_aa_ps",
                     "PSMain", "ps_5_0");
    ShaderCache::Add(ShaderCache::kMotionBlurCs, MotionBlur::kMotionBlurShader, sizeof(MotionBlur::kMotionBlurShader) - 1,
                     "motion_blur", "CSMain", "cs_5_0");   // phase 100
    ShaderCache::Add(ShaderCache::kDlssExposureCs, DlssExposure::kDlssExposureShader, sizeof(DlssExposure::kDlssExposureShader) - 1,
                     "dlss_exposure", "CSMain", "cs_5_0");   // phase 125 (DlaaProcessor creates + runs it, dlaa.cpp)
}

bool SceneDlaa::ShadersReady() { return ShaderCache::Done(); }
bool SceneDlaa::CoreShadersReady() { return ShaderCache::CoreDone(); }   // v0.10.0 phase 17

bool SceneDlaa::PrewarmNgx(ID3D11DeviceContext* ctx) {
    if (!ctx) return false;
    ComPtr<ID3D11Device> dev;
    ctx->GetDevice(&dev);
    if (!dev) return false;
    CsState saved;                                     // NGX may bind compute state while creating the feature
    saved.Save(ctx);
    const bool ok = DlaaProcessor::Prewarm(dev.Get());
    saved.Restore(ctx);
    return ok;
}

void SceneDlaa::CropSize(uint32_t fullW, uint32_t fullH, int area, uint32_t* cw, uint32_t* ch) {
    if (area >= 100) { *cw = fullW; *ch = fullH; return; }
    if (area < 1) area = 1;
    // round(full * area / 100) to the nearest multiple of 8: (full * area + 400) / 800 * 8, at least 8.
    uint32_t w = (uint32_t)(((uint64_t)fullW * (uint64_t)area + 400u) / 800u) * 8u;
    uint32_t h = (uint32_t)(((uint64_t)fullH * (uint64_t)area + 400u) / 800u) * 8u;
    if (w < 8) w = 8;
    if (h < 8) h = 8;
    *cw = w > fullW ? fullW : w;
    *ch = h > fullH ? fullH : h;
}

void SceneDlaa::CropRect(uint32_t fullW, uint32_t fullH, int area, float cu, float cv, uint32_t* x, uint32_t* y, uint32_t* w,
                         uint32_t* h) {
    uint32_t cw = fullW, ch = fullH;
    CropSize(fullW, fullH, area, &cw, &ch);
    if (x) *x = RectOrigin(fullW, cw, cu);
    if (y) *y = RectOrigin(fullH, ch, cv);
    if (w) *w = cw;
    if (h) *h = ch;
}

// v0.10.2: the sizes a Run on a fullW x fullH colour derives (was inline in Run; Prebuild / ReadyFor use the same numbers).
// v0.6.4 DLAA area: crop size from the area (recomputed every Run, cheap; a change rebuilds in Ensure), origin centred on this
// eye's optical centre, clamped into the image, even pixels. Area 100 = whole image, origin (0,0) = the v0.6.3 path. Outside
// the rect the game image stays the raw jittered frame.
// v0.7.0 upscale: only when the output is >= the tonemap in both axes and larger in one (else v0.6.5 path). Output rect = the
// crop mapped into output space: size = round(crop * out / full) per axis (depends on the crop size only, so a rect move never
// rebuilds), origin = round(origin * out / full), clamped so the rect stays inside the output. Area 100 -> (0, 0, outW, outH).
SceneDlaa::RunGeom SceneDlaa::Geometry(uint32_t fullW, uint32_t fullH, uint32_t outW, uint32_t outH, int area) const {
    RunGeom g{};
    g.cw = fullW; g.ch = fullH;
    CropSize(fullW, fullH, area, &g.cw, &g.ch);
    g.rx = RectOrigin(fullW, g.cw, m_cu);
    g.ry = RectOrigin(fullH, g.ch, m_cv);
    g.up = outW && outH && outW >= fullW && outH >= fullH && (outW > fullW || outH > fullH);
    g.ofw = 0; g.ofh = 0; g.ow = g.cw; g.oh = g.ch; g.oxc = g.rx; g.oyc = g.ry;
    if (g.up) {
        g.ofw = outW; g.ofh = outH;
        g.ow = ScaleRound(g.cw, outW, fullW);  if (g.ow > outW) g.ow = outW;
        g.oh = ScaleRound(g.ch, outH, fullH);  if (g.oh > outH) g.oh = outH;
        g.oxc = ScaleRound(g.rx, outW, fullW); if (g.oxc > outW - g.ow) g.oxc = outW - g.ow;
        g.oyc = ScaleRound(g.ry, outH, fullH); if (g.oyc > outH - g.oh) g.oyc = outH - g.oh;
    }
    return g;
}

// v0.10.2: Run's "no build" test (was inline in Run): textures + NGX feature exist for exactly these sizes, the colour kind
// active or parked (v0.10.0 phase 7: a swap of the parked colour set is no build).
bool SceneDlaa::BuiltFor(const RunGeom& g, uint32_t fullW, uint32_t fullH, bool hdr) const {
    return m_ready && g.cw == m_w && g.ch == m_h && fullW == m_fullW && fullH == m_fullH && g.ofw == m_outFullW &&
           g.ofh == m_outFullH && g.ow == m_ow && g.oh == m_oh && (hdr == m_hdr || (m_park.valid && m_park.hdr == hdr));
}

bool SceneDlaa::ReadyFor(uint32_t fullW, uint32_t fullH, bool hdr, int area) const {
    return BuiltFor(Geometry(fullW, fullH, 0, 0, area), fullW, fullH, hdr);
}

// v0.10.2: see scene_dlaa.h. Exactly the Ensure call of Run (same Geometry, outW = outH = 0, the DLAA area in force).
bool SceneDlaa::Prebuild(ID3D11DeviceContext* ctx, uint32_t fullW, uint32_t fullH, bool hdr) {
    m_deferred = false;
    if (!ctx || !fullW || !fullH) return false;
    if (!(m_menuUnit ? ShaderCache::CoreDone() : ShaderCache::Done())) { m_deferred = true; return false; }   // as Run
    const RunGeom g = Geometry(fullW, fullH, 0, 0, s_area);
    if (BuiltFor(g, fullW, fullH, hdr)) return true;
    ComPtr<ID3D11Device> dev;
    ctx->GetDevice(&dev);
    if (!dev) return false;
    CsState saved;                                     // NGX may bind compute state while creating the feature (PrewarmNgx)
    saved.Save(ctx);
    m_budgetBypass = true;                             // the boot screen: several creates in one Present are invisible
    const bool ok = Ensure(dev.Get(), fullW, fullH, g.cw, g.ch, g.rx, g.ry, g.ofw, g.ofh, g.ow, g.oh, hdr);
    m_budgetBypass = false;
    saved.Restore(ctx);
    if (!ok) Shutdown();                               // not "failed at these sizes": the live Run tries once more
    return ok;
}

bool SceneDlaa::Ensure(ID3D11Device* dev, uint32_t fullW, uint32_t fullH, uint32_t w, uint32_t h,
                       uint32_t rx, uint32_t ry, uint32_t outFullW, uint32_t outFullH, uint32_t ow, uint32_t oh, bool hdr) {
    const bool sameSize = w == m_w && h == m_h && fullW == m_fullW && fullH == m_fullH &&
                          outFullW == m_outFullW && outFullH == m_outFullH && ow == m_ow && oh == m_oh;   // v0.7.0
    const bool same = sameSize && hdr == m_hdr;                                                       // v0.8.0
    if (m_ready && same) return true;
    if (m_failed && same) return false;     // already failed at these dims
    // v0.10.0 phase 7: ONLY the colour kind differs (same sizes, no upscaling): the other colour set takes over -- swapped in
    // with its history when it exists, else built while the current one is parked with ITS history. Depth / MV textures and
    // the CameraMv state are shared and stay (no m_cam.Invalidate: the candidates belong to the pass, not to the format).
    if (m_ready && sameSize && !m_up && outFullW == 0) {
        const int k = hdr ? 1 : 0;
        if (m_park.valid && m_park.hdr == hdr) {
            SwapParked();
            static int swapLogs = 0;
            if (++m_swaps <= 2 || swapLogs++ < 6)
                Log("DLAA: eye %d now runs its %s colour set (swapped in with its own history, NGX feature kept; the %s set stays "
                    "alive) -- swap #%llu, no rebuild", m_eye, hdr ? "HDR (RGBA16F)" : "LDR (RGBA8)", hdr ? "LDR" : "HDR",
                    (unsigned long long)m_swaps);
            return true;
        }
        if (m_parkFailed[k]) { m_altFailed = true; return false; }
        if (!m_budgetBypass && !DlaaProcessor::CreateBudgetFree()) { m_deferred = true; return false; }   // (v0.10.2 Prebuild)
        ShutdownParked();                    // (holds nothing here: a parked set of this kind was swapped in above)
        SwapParked();                        // the current set is parked with its history; the active slots are empty
        if (!BuildColourSet(dev, hdr, true)) {
            m_dlaa.Shutdown();
            m_colorIn.Reset(); m_colorInSrv.Reset(); m_out.Reset(); m_outUav.Reset(); m_outSrv.Reset();
            m_sharp.Reset(); m_sharpUav.Reset(); m_sharpSrv.Reset(); m_sharpRes = false;
            SwapParked();                    // the old set back (it keeps running)
            m_parkFailed[k] = true; m_altFailed = true;
            LogErr("DLAA: eye %d could not build its %s colour set next to the %s one -- no retry at these sizes", m_eye,
                hdr ? "HDR" : "LDR", hdr ? "LDR" : "HDR");
            return false;
        }
        m_ready = true;
        ++m_setBuilds;
        return true;
    }
    // v0.7.8: a (re)build creates an NGX feature (~10-40 ms with textures): at most one per Present, so two units
    // never build in the same frame. Nothing is torn down here; the next Present retries.
    // v0.10.2: a mirror-unit pre-build on the boot screen (Prebuild) does not wait for the budget.
    if (!m_budgetBypass && !DlaaProcessor::CreateBudgetFree()) { m_deferred = true; return false; }

    // Dims changed (or first use, or v0.6.4 the DLAA area changed, or v0.7.0 upscale on/off / output size):
    // tear down and rebuild everything.
    m_dlaa.Shutdown();
    ShutdownParked();                      // v0.10.0 phase 7: a size change takes both colour sets
    m_parkFailed[0] = m_parkFailed[1] = false;
    m_cam.Invalidate();                    // candidates belong to the old size
    m_colorIn.Reset(); m_colorInSrv.Reset();
    m_depthTwin.Reset(); m_depthTwinSrv.Reset(); m_depthTwinStencilSrv.Reset();   // own twin is created lazily (EnsureOwnTwin)
    m_depthR32.Reset(); m_depthR32Srv.Reset(); m_depthR32Uav.Reset();
    m_mv.Reset(); m_mvSrv.Reset(); m_mvUav.Reset();
    m_out.Reset(); m_outUav.Reset(); m_outSrv.Reset();
    m_sharp.Reset(); m_sharpUav.Reset(); m_sharpSrv.Reset(); m_sharpRes = false;
    m_compPending = false; m_compSrc = nullptr; m_result = nullptr; m_compDataValid = false;   // v0.7.0
    m_ready = false; m_failed = true;     // flipped to ready only on full success
    m_w = w; m_h = h;
    m_fullW = fullW; m_fullH = fullH;     // v0.6.4
    m_rx = rx; m_ry = ry;
    m_crop = w != fullW || h != fullH;
    m_hdr = hdr;                          // v0.8.0: colour textures RGBA16F + IsHDR feature
    m_up = outFullW != 0;                 // v0.7.0 (the caller passes 0 unless output > render)
    m_outFullW = outFullW; m_outFullH = outFullH;
    m_ow = ow; m_oh = oh;
    m_oxc = m_oyc = 0xFFFFFFFFu;          // v0.7.0: "unknown" -> Run logs the rect pair after every rebuild
    m_resetPending = true;                // v0.6.4: a rebuilt feature starts without history (explicit reset)
    for (GpuQ& q : m_q) q = GpuQ();

    HRESULT hr;
    // Depth-convert compute shader (created once, kept across resizes; v0.7.8 bytecode from ShaderCache).
    if (!m_depthCs) {
        size_t size = 0;
        const void* code = ShaderCache::Code(ShaderCache::kDepthConvert, &size);
        if (!code) {
            LogErr("DLAA: depth shader D3DCompile failed %s", ShaderCache::Error(ShaderCache::kDepthConvert));
            return false;
        }
        hr = dev->CreateComputeShader(code, size, nullptr, &m_depthCs);
        if (FAILED(hr)) { LogErr("DLAA: depth CreateComputeShader hr=0x%lx", hr); return false; }
    }
    if (!m_depthCb) {
        // v0.6.4: rect origin for the convert pass (DYNAMIC, rewritten in DepthConvert when the origin moved).
        const uint32_t cb[4] = { 0, 0, 0, 0 };
        D3D11_BUFFER_DESC bd{};
        bd.ByteWidth = sizeof(cb);
        bd.Usage = D3D11_USAGE_DYNAMIC;
        bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        D3D11_SUBRESOURCE_DATA sd{ cb, 0, 0 };
        hr = dev->CreateBuffer(&bd, &sd, &m_depthCb);
        if (FAILED(hr)) { LogErr("DLAA: depth convert constant buffer create hr=0x%lx", hr); return false; }
        m_depthCbX = m_depthCbY = 0;
    }

    // Flattened R32F depth handed to NGX.
    if (FAILED(hr = MakeTex(dev, w, h, DXGI_FORMAT_R32_FLOAT,
                            D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_UNORDERED_ACCESS, &m_depthR32)) ||
        FAILED(hr = dev->CreateShaderResourceView(m_depthR32.Get(), nullptr, &m_depthR32Srv)) ||
        FAILED(hr = dev->CreateUnorderedAccessView(m_depthR32.Get(), nullptr, &m_depthR32Uav))) {
        LogErr("DLAA: depth R32F create hr=0x%lx", hr); return false;
    }

    // Motion vectors (RG16F): written by CameraMv, or cleared to 0 when MV is off.
    if (FAILED(hr = MakeTex(dev, w, h, DXGI_FORMAT_R16G16_FLOAT,
                            D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_UNORDERED_ACCESS, &m_mv)) ||
        FAILED(hr = dev->CreateShaderResourceView(m_mv.Get(), nullptr, &m_mvSrv)) ||
        FAILED(hr = dev->CreateUnorderedAccessView(m_mv.Get(), nullptr, &m_mvUav))) {
        LogErr("DLAA: MV create hr=0x%lx", hr); return false;
    }

    // v0.10.0 phase 7: colorIn / m_out / m_sharp + the NGX feature = the colour set (BuildColourSet, also used to build the
    // second set of the other kind next to a parked one).
    if (!BuildColourSet(dev, hdr, false)) return false;
    m_ready = true; m_failed = false;
    return true;
}

// v0.10.0 phase 7: the colour-kind part of Ensure for the current sizes (m_w x m_h, output m_ow x m_oh) into the active slots.
// keepsOther = a set of the other kind is parked next to it (log tag only).
bool SceneDlaa::BuildColourSet(ID3D11Device* dev, bool hdr, bool keepsOther) {
    HRESULT hr;
    const uint32_t w = m_w, h = m_h, ow = m_ow, oh = m_oh, rx = m_rx, ry = m_ry, fullW = m_fullW, fullH = m_fullH;
    const uint32_t outFullW = m_outFullW, outFullH = m_outFullH;
    m_hdr = hdr;                          // v0.8.0: colour textures RGBA16F + IsHDR feature
    m_resetPending = true;                // a new feature starts without history (explicit reset)
    // colorIn: UNORM twin of the SRGB tonemap texture (same typeless group,
    // CopyResource preserves the gamma-encoded bytes).
    // v0.8.0 HDR unit: every colour texture (colorIn, m_out, m_sharp) is R16G16B16A16_FLOAT, the game's own HDR scene
    // format (CopyResource in / out stays a plain same-format copy; NGX, RCAS and the composite read / write float4).
    const DXGI_FORMAT colorFmt = hdr ? DXGI_FORMAT_R16G16B16A16_FLOAT : DXGI_FORMAT_R8G8B8A8_UNORM;
    if (FAILED(hr = MakeTex(dev, w, h, colorFmt, D3D11_BIND_SHADER_RESOURCE, &m_colorIn)) ||
        FAILED(hr = dev->CreateShaderResourceView(m_colorIn.Get(), nullptr, &m_colorInSrv))) {
        LogErr("DLAA: colorIn create hr=0x%lx", hr); return false;
    }

    // Output (UAV, written by NGX), copied back over the game texture. v0.5.6: with sharpening it is also
    // the RCAS input (SRV) and m_sharp is what gets copied back. v0.5.7: SRV always (sharpness is live).
    // v0.7.0: OUTPUT-rect-sized (ow x oh; = w x h without upscale). It stays R8G8B8A8_UNORM (NGX creates its
    // own UAV on it); the composite reads it through the UNORM SRV and decodes sRGB in the PS when needed.
    if (FAILED(hr = MakeTex(dev, ow, oh, colorFmt,
                            D3D11_BIND_UNORDERED_ACCESS | D3D11_BIND_SHADER_RESOURCE, &m_out)) ||
        FAILED(hr = dev->CreateUnorderedAccessView(m_out.Get(), nullptr, &m_outUav))) {
        LogErr("DLAA: output create hr=0x%lx", hr); return false;
    }
    // v0.7.0: the upscale composite reads it. phase 82 (game TAA test 2): a native-size unit needs it too -- SetCompositeOut draws the
    // result with the same composite; without these SRVs (made only when upscaling before) no game_taa mix / split was ever drawn
    if (FAILED(hr = dev->CreateShaderResourceView(m_out.Get(), nullptr, &m_outSrv))) {
        LogErr("DLAA: output SRV create hr=0x%lx", hr); return false;
    }

    // v0.5.6 sharpen target + shader. v0.5.7: created even at sharpness 0 (Shift+PageUp can raise it live);
    // the pass itself is skipped while the strength is 0. A failure here only disables sharpening.
    // v0.7.0 upscale: output-rect-sized, + SRV (composite source); RCAS runs at output res (radius in output
    // texels) and never blends (the composite does the border feather).
    hr = S_OK;
    if (EnsureSharpen(dev) &&
        (m_outSrv || SUCCEEDED(hr = dev->CreateShaderResourceView(m_out.Get(), nullptr, &m_outSrv))) &&
        SUCCEEDED(hr = MakeTex(dev, ow, oh, colorFmt, D3D11_BIND_UNORDERED_ACCESS | D3D11_BIND_SHADER_RESOURCE, &m_sharp)) &&
        SUCCEEDED(hr = dev->CreateUnorderedAccessView(m_sharp.Get(), nullptr, &m_sharpUav)) &&
        SUCCEEDED(hr = dev->CreateShaderResourceView(m_sharp.Get(), nullptr, &m_sharpSrv))) {   // phase 82: always (composite source)
        m_sharpRes = true;
        if (m_up)
            Log("DLAA: sharpen (RCAS) ready for eye %d -- strength %.2f r=%.1f output px%s, %ux%u target created "
                "(upscale: runs at output res; the DLAA area border feather is done by the composite)", m_eye,
                s_sharpness, s_sharpRadius, s_sharpness > 0.0f ? "" : " (pass skipped while 0)", ow, oh);
        else if (m_crop)
            Log("DLAA: sharpen (RCAS) ready for eye %d -- strength %.2f r=%.1f px, %ux%u target created; DLAA area "
                "border blend over %d px (pass always runs while area < 100)", m_eye, s_sharpness, s_sharpRadius,
                w, h, s_feather);
        else
            Log("DLAA: sharpen (RCAS) ready for eye %d -- strength %.2f r=%.1f px%s, %ux%u target created", m_eye,
                s_sharpness, s_sharpRadius,
                s_sharpness > 0.0f ? "" : " (pass skipped while 0; Shift+PageUp raises it)", w, h);
    } else {
        LogErr("DLAA: sharpen setup failed hr=0x%lx for eye %d -- sharpening OFF (DLAA continues)%s", (unsigned long)hr,
            m_eye, (m_crop && !m_up) ? "; DLAA area border blend OFF too (hard rect edge)" : "");
        m_sharp.Reset(); m_sharpUav.Reset(); m_sharpSrv.Reset();   // (m_outSrv stays: the composite source; phase 82: always)
    }

    // Reversed-Z scene depth -> create the feature with DepthInverted from the start.
    // v0.7.0: render w x h -> output ow x oh (equal = DLAA).
    // v0.8.0: an HDR unit sets IsHDR unless dlaa.ini dlss_hdr = 0 (then the float values go in as display-referred).
    const bool ngxHdr = hdr && s_hdrLinear;
    if (!m_dlaa.Init(dev, w, h, ow, oh, /*depthInverted=*/true, ngxHdr)) {
        LogErr("DLAA: NGX init FAILED for eye %d %ux%u -> %ux%u%s (see preceding DLAA lines for the reason)", m_eye, w, h,
            ow, oh, hdr ? (ngxHdr ? " [HDR unit: RGBA16F colour, IsHDR=1]" : " [HDR unit: RGBA16F colour, IsHDR=0 (dlss_hdr=0)]") : "");
        return false;
    }
    // v0.8.0: HDR units append their colour format / IsHDR state (the LDR lines are unchanged).
    const char* const hdrTag = !hdr ? (keepsOther ? ", LDR: RGBA8 colour (second colour set: the HDR set stays alive)" : "")
                                    : (ngxHdr ? (keepsOther ? ", HDR: RGBA16F colour, IsHDR=1 (second colour set: the LDR set stays alive)"
                                                            : ", HDR: RGBA16F colour, IsHDR=1")
                                              : ", HDR: RGBA16F colour, IsHDR=0 (dlaa.ini dlss_hdr=0)");
    if (m_up)
        Log("DLAA: NGX feature created for eye %d -- DLSS %s upscale: render %ux%u at rect origin (%u,%u) of %ux%u -> "
            "output %ux%u of %ux%u (area=%d%%), textures created, depthInverted=1, MVLowRes=1%s", m_eye,
            m_dlaa.QualityName(), w, h, rx, ry, fullW, fullH, ow, oh, outFullW, outFullH, s_area, hdrTag);
    else
        Log("DLAA: NGX feature created for eye %d -- %ux%u at rect origin (%u,%u) of %ux%u (area=%d%%), textures "
            "created, depthInverted=1%s", m_eye, w, h, rx, ry, fullW, fullH, s_area, hdrTag);
    return true;
}

// v0.10.0 phase 7: active colour set <-> parked colour set. Sizes, depth / MV textures, CameraMv, timing stay.
void SceneDlaa::SwapParked() {
    std::swap(m_dlaa, m_park.dlaa);                   // plain members (raw NGX handles, no destructor): a swap is a move
    m_colorIn.Swap(m_park.colorIn); m_colorInSrv.Swap(m_park.colorInSrv);
    m_out.Swap(m_park.out); m_outUav.Swap(m_park.outUav); m_outSrv.Swap(m_park.outSrv);
    m_sharp.Swap(m_park.sharp); m_sharpUav.Swap(m_park.sharpUav); m_sharpSrv.Swap(m_park.sharpSrv);
    std::swap(m_sharpRes, m_park.sharpRes);
    std::swap(m_hdr, m_park.hdr);
    std::swap(m_resetPending, m_park.resetPending);
    std::swap(m_lastRunSerial, m_park.lastRun);
    const bool v = m_park.valid;
    m_park.valid = m_ready;
    m_ready = v;
    m_compPending = false; m_compSrc = nullptr; m_result = nullptr; m_compDataValid = false;   // pointed into the old set
}

void SceneDlaa::ShutdownParked() {
    m_park.dlaa.Shutdown();
    m_park.colorIn.Reset(); m_park.colorInSrv.Reset();
    m_park.out.Reset(); m_park.outUav.Reset(); m_park.outSrv.Reset();
    m_park.sharp.Reset(); m_park.sharpUav.Reset(); m_park.sharpSrv.Reset();
    m_park.sharpRes = false; m_park.hdr = false; m_park.valid = false; m_park.resetPending = false; m_park.lastRun = 0;
}

uint64_t SceneDlaa::KindIdleRuns(bool hdr) const {
    if (m_ready && m_hdr == hdr) return m_runSerial - m_lastRunSerial;
    if (m_park.valid && m_park.hdr == hdr) return m_runSerial - m_park.lastRun;
    return UINT64_MAX;
}

// v0.10.0 phase 7: see scene_dlaa.h. Borrows m_depthR32 / m_mv of the last successful Run (same pass, same jitter).
bool SceneDlaa::Warm(ID3D11DeviceContext* ctx, ID3D11Texture2D* colour, float jitterX, float jitterY) {
    m_deferred = false;
    if (!ctx || !colour || !m_ready || !m_warmable || m_up || !ShaderCache::Done()) return false;
    D3D11_TEXTURE2D_DESC td{};
    colour->GetDesc(&td);
    const bool hdr = IsHdrFormat(td.Format);
    if (!hdr && td.Format != DXGI_FORMAT_R8G8B8A8_TYPELESS && td.Format != DXGI_FORMAT_R8G8B8A8_UNORM &&
        td.Format != DXGI_FORMAT_R8G8B8A8_UNORM_SRGB) return false;
    if (hdr == m_hdr || td.Width != m_fullW || td.Height != m_fullH) return false;
    const int k = hdr ? 1 : 0;
    if (!(m_park.valid && m_park.hdr == hdr)) {
        if (m_parkFailed[k]) return false;
        if (!DlaaProcessor::CreateBudgetFree()) { m_deferred = true; return false; }
        ComPtr<ID3D11Device> dev;
        ctx->GetDevice(&dev);
        if (!dev) return false;
        ShutdownParked();
        SwapParked();                                  // the active set parked for a moment, the active slots empty
        const bool built = BuildColourSet(dev.Get(), hdr, true);
        if (!built) {
            m_dlaa.Shutdown();
            m_colorIn.Reset(); m_colorInSrv.Reset(); m_out.Reset(); m_outUav.Reset(); m_outSrv.Reset();
            m_sharp.Reset(); m_sharpUav.Reset(); m_sharpSrv.Reset(); m_sharpRes = false;
            m_parkFailed[k] = true;
            LogErr("DLAA: eye %d could not build its %s colour set for the warm-up -- no retry at these sizes", m_eye,
                hdr ? "HDR" : "LDR");
        } else {
            ++m_setBuilds;
        }
        m_ready = built;
        SwapParked();                                  // the active set back; the new set (if built) is the parked one
        if (!built) return false;
    }
    CsState saved;
    saved.Save(ctx);
    const int pq = GpuPerf::Begin(ctx, GpuPerf::kCopyIn);   // v0.10.0 phase 8
    if (m_crop) {
        const D3D11_BOX box{ m_rx, m_ry, 0, m_rx + m_w, m_ry + m_h, 1 };
        ctx->CopySubresourceRegion(m_park.colorIn.Get(), 0, 0, 0, 0, colour, 0, &box);
    } else {
        ctx->CopyResource(m_park.colorIn.Get(), colour);
    }
    const int nq = GpuPerf::Next(ctx, pq, GpuPerf::kNgx);
    DlaaFrameParams p;
    p.jitterX = jitterX;
    p.jitterY = jitterY;
    p.mvJittered = m_mvJittered;                       // phase 82
    p.reset = m_park.resetPending;
    p.depthInverted = true;
    m_park.resetPending = false;
    const bool ok = m_park.dlaa.Evaluate(ctx, m_park.colorInSrv.Get(), m_depthR32Srv.Get(), m_mvSrv.Get(),
                                         m_park.outUav.Get(), p);
    GpuPerf::End(ctx, nq);
    saved.Restore(ctx);
    ++m_runSerial;
    if (ok) { m_park.lastRun = m_runSerial; ++m_warms; }
    return ok;
}

// v0.7.0: composite VS + PS (compiled once), its states and the params buffer. A failure is logged once and
// the upscale result is then never drawn (the eye keeps the game's bilinear stretch of the raw frame).
bool SceneDlaa::EnsureComposite(ID3D11Device* dev) {
    if (m_compVs && m_compPs && m_compBlend && m_compRs && m_compDss && m_compParamsSrv) return true;
    if (m_compTried) return false;
    m_compTried = true;
    HRESULT hr;
    // v0.7.8: bytecode from ShaderCache (Run only gets here once its warm-up is done).
    size_t vsSize = 0, psSize = 0;
    const void* vsCode = ShaderCache::Code(ShaderCache::kCompositeVs, &vsSize);
    const void* psCode = ShaderCache::Code(ShaderCache::kCompositePs, &psSize);
    if (!vsCode) {
        LogErr("DLAA: composite VS D3DCompile failed %s", ShaderCache::Error(ShaderCache::kCompositeVs));
        return false;
    }
    if (FAILED(hr = dev->CreateVertexShader(vsCode, vsSize, nullptr, &m_compVs))) {
        LogErr("DLAA: composite CreateVertexShader hr=0x%lx", hr); return false;
    }
    if (!psCode) {
        LogErr("DLAA: composite PS D3DCompile failed %s", ShaderCache::Error(ShaderCache::kCompositePs));
        return false;
    }
    if (FAILED(hr = dev->CreatePixelShader(psCode, psSize, nullptr, &m_compPs))) {
        LogErr("DLAA: composite CreatePixelShader hr=0x%lx", hr); return false;
    }
    // RT0: out = src * a + dst * (1 - a) on RGB (a = 1 -> exactly src); alpha channel NOT written (the eye RT's
    // alpha stays what the game's blit wrote). RT1..7 (if the game had more bound): nothing written.
    D3D11_BLEND_DESC bd{};
    bd.AlphaToCoverageEnable  = FALSE;
    bd.IndependentBlendEnable = TRUE;
    bd.RenderTarget[0].BlendEnable    = TRUE;
    bd.RenderTarget[0].SrcBlend       = D3D11_BLEND_SRC_ALPHA;
    bd.RenderTarget[0].DestBlend      = D3D11_BLEND_INV_SRC_ALPHA;
    bd.RenderTarget[0].BlendOp        = D3D11_BLEND_OP_ADD;
    bd.RenderTarget[0].SrcBlendAlpha  = D3D11_BLEND_ZERO;
    bd.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_ONE;
    bd.RenderTarget[0].BlendOpAlpha   = D3D11_BLEND_OP_ADD;
    bd.RenderTarget[0].RenderTargetWriteMask =
        D3D11_COLOR_WRITE_ENABLE_RED | D3D11_COLOR_WRITE_ENABLE_GREEN | D3D11_COLOR_WRITE_ENABLE_BLUE;
    for (int i = 1; i < 8; ++i) {
        bd.RenderTarget[i].BlendEnable    = FALSE;
        bd.RenderTarget[i].SrcBlend       = D3D11_BLEND_ONE;
        bd.RenderTarget[i].DestBlend      = D3D11_BLEND_ZERO;
        bd.RenderTarget[i].BlendOp        = D3D11_BLEND_OP_ADD;
        bd.RenderTarget[i].SrcBlendAlpha  = D3D11_BLEND_ONE;
        bd.RenderTarget[i].DestBlendAlpha = D3D11_BLEND_ZERO;
        bd.RenderTarget[i].BlendOpAlpha   = D3D11_BLEND_OP_ADD;
        bd.RenderTarget[i].RenderTargetWriteMask = 0;
    }
    if (FAILED(hr = dev->CreateBlendState(&bd, &m_compBlend))) { LogErr("DLAA: composite CreateBlendState hr=0x%lx", hr); return false; }
    D3D11_RASTERIZER_DESC rd{};
    rd.FillMode = D3D11_FILL_SOLID;
    rd.CullMode = D3D11_CULL_NONE;
    rd.FrontCounterClockwise = FALSE;
    rd.DepthClipEnable = TRUE;
    rd.ScissorEnable = FALSE;
    rd.MultisampleEnable = FALSE;
    rd.AntialiasedLineEnable = FALSE;
    if (FAILED(hr = dev->CreateRasterizerState(&rd, &m_compRs))) { LogErr("DLAA: composite CreateRasterizerState hr=0x%lx", hr); return false; }
    D3D11_DEPTH_STENCIL_DESC dd{};
    dd.DepthEnable = FALSE;
    dd.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
    dd.DepthFunc = D3D11_COMPARISON_ALWAYS;
    dd.StencilEnable = FALSE;
    dd.StencilReadMask = D3D11_DEFAULT_STENCIL_READ_MASK;
    dd.StencilWriteMask = D3D11_DEFAULT_STENCIL_WRITE_MASK;
    dd.FrontFace.StencilFailOp = dd.FrontFace.StencilDepthFailOp = dd.FrontFace.StencilPassOp = D3D11_STENCIL_OP_KEEP;
    dd.FrontFace.StencilFunc = D3D11_COMPARISON_ALWAYS;
    dd.BackFace = dd.FrontFace;
    if (FAILED(hr = dev->CreateDepthStencilState(&dd, &m_compDss))) { LogErr("DLAA: composite CreateDepthStencilState hr=0x%lx", hr); return false; }
    // Params: 3 x float4 in a DYNAMIC buffer read through a Buffer<float4> SRV (t1).
    D3D11_BUFFER_DESC pb{};
    pb.ByteWidth = sizeof(m_compData);
    pb.Usage = D3D11_USAGE_DYNAMIC;
    pb.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    pb.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    if (FAILED(hr = dev->CreateBuffer(&pb, nullptr, &m_compParams))) { LogErr("DLAA: composite params buffer hr=0x%lx", hr); return false; }
    D3D11_SHADER_RESOURCE_VIEW_DESC sd{};
    sd.Format = DXGI_FORMAT_R32G32B32A32_FLOAT;
    sd.ViewDimension = D3D11_SRV_DIMENSION_BUFFER;
    sd.Buffer.FirstElement = 0;
    sd.Buffer.NumElements = (UINT)(sizeof(m_compData) / 16);
    if (FAILED(hr = dev->CreateShaderResourceView(m_compParams.Get(), &sd, &m_compParamsSrv))) {
        LogErr("DLAA: composite params SRV hr=0x%lx", hr); return false;
    }
    m_compDataValid = false;
    Log("DLAA: upscale composite ready for eye %d (VS + PS, alpha-blend feather, RGB write mask)", m_eye);
    return true;
}

bool SceneDlaa::EnsureDebugCs(ID3D11Device* dev) {
    if (m_mvDbgCs) return true;
    if (m_mvDbgTried) return false;
    m_mvDbgTried = true;
    size_t size = 0;                                   // v0.7.8: bytecode from ShaderCache
    const void* code = ShaderCache::Code(ShaderCache::kMvDebug, &size);
    if (!code) {
        LogErr("DLAA: MV debug shader D3DCompile failed %s", ShaderCache::Error(ShaderCache::kMvDebug));
        return false;
    }
    HRESULT hr = dev->CreateComputeShader(code, size, nullptr, &m_mvDbgCs);
    if (FAILED(hr)) { LogErr("DLAA: MV debug CreateComputeShader hr=0x%lx", hr); return false; }
    return true;
}

// v0.5.6: RCAS compute shader (compiled once, kept across resizes) + its constant buffer (strength).
float SceneDlaa::s_sharpness = 0.4f;     // dlaa.ini sharpness (default 0.4; 0 = off)
float SceneDlaa::s_sharpRadius = 1.5f;   // v0.5.8 dlaa.ini sharp_radius (default 1.5; clamp 1..4)
int   SceneDlaa::s_sharpType = SceneDlaa::kSharpRcas;   // phase 101 dlaa.ini sharpen_type (rcas / nis)
int   SceneDlaa::s_sharpHalo = 0;        // phase 104 dlaa.ini sharp_halo (0..50 %, default 0 = the v0.5.9 clamp)
bool  SceneDlaa::s_sharpLuma = false;    // phase 104 dlaa.ini sharp_luma (default 0 = per channel)
int   SceneDlaa::s_biasPct = 100;         // phase 49 dlaa.ini dlss_bias_mask (default 100 %; 0 = off)
int   SceneDlaa::s_area = 100;           // v0.6.4 dlaa.ini dlaa_area (default 100 = whole image; clamp kAreaMin (10)..100)
bool     SceneDlaa::s_moveKeep = false;     // phase 117: dlaa_area_gaze -- a rect move keeps the history (SetMoveKeep)
uint32_t SceneDlaa::s_rectMoves = 0;     // phase 91: every unit's rect moves (RectMoves)
int   SceneDlaa::s_feather = 96;         // v0.6.4 dlaa.ini dlaa_area_feather (default 96 px; clamp 0..512)
bool  SceneDlaa::s_hdrLinear = true;     // v0.8.0 dlaa.ini dlss_hdr (default 1 = IsHDR for HDR units)
int   SceneDlaa::s_oaaMode = 2;          // phase 81 dlaa.ini outside_aa (default 2 = unjitter + edge AA; 0 = off)
int   SceneDlaa::s_oaaSignX = 1;         // phase 81: jitter_sign_x / _y (inject.cpp keeps them in step, default +1)
int   SceneDlaa::s_oaaSignY = 1;
int   SceneDlaa::s_mbPct = 0;            // phase 100 dlaa.ini motion_blur (0 = off)
bool  SceneDlaa::s_mbShow = false;       // phase 100b dlaa.ini motion_blur_show (pink test view)

bool SceneDlaa::EnsureSharpen(ID3D11Device* dev) {
    HRESULT hr;
    if (!m_sharpCs) {
        size_t size = 0;                               // v0.7.8: bytecode from ShaderCache
        const void* code = ShaderCache::Code(ShaderCache::kRcas, &size);
        if (!code) {
            LogErr("DLAA: RCAS shader D3DCompile failed %s", ShaderCache::Error(ShaderCache::kRcas));
            return false;
        }
        hr = dev->CreateComputeShader(code, size, nullptr, &m_sharpCs);
        if (FAILED(hr)) { LogErr("DLAA: RCAS CreateComputeShader hr=0x%lx", hr); return false; }
    }
    if (!m_sharpCb) {
        // v0.5.7: DYNAMIC (was immutable) -- the strength changes live; Run re-uploads it (Map WRITE_DISCARD)
        // whenever s_sharpness differs from what this eye last wrote (m_sharpCbVal). v0.5.8: radius too.
        // v0.6.4: 32 bytes (+ feather, blend, edge flags); Run re-uploads whenever any of the 8 floats changed.
        // v0.8.0: + float4 Mode (HDR flag), written by Run before the first dispatch like every other field.
        // phase 104: + float4 Rcas2 (halo limit, brightness-only), 64 bytes.
        const float cb[kSharpCbFloats] = { s_sharpness, s_sharpRadius, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                                           0.0f, 0.0f, 0.0f, 0.0f,
                                           (float)s_sharpHalo / 100.0f, s_sharpLuma ? 1.0f : 0.0f, 0.0f, 0.0f };
        D3D11_BUFFER_DESC bd{};
        bd.ByteWidth = sizeof(cb);
        bd.Usage = D3D11_USAGE_DYNAMIC;
        bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        D3D11_SUBRESOURCE_DATA sd{ cb, 0, 0 };
        hr = dev->CreateBuffer(&bd, &sd, &m_sharpCb);
        if (FAILED(hr)) { LogErr("DLAA: RCAS constant buffer create hr=0x%lx", hr); return false; }
        memcpy(m_sharpCbData, cb, sizeof(cb));
        m_sharpCbValid = true;
    }
    if (!m_sharpSampler) {
        // v0.5.8: bilinear ring taps with clamp addressing (replaces the shader's manual edge clamps).
        D3D11_SAMPLER_DESC sd{};
        sd.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
        sd.AddressU = sd.AddressV = sd.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
        sd.ComparisonFunc = D3D11_COMPARISON_NEVER;
        sd.MinLOD = 0.0f; sd.MaxLOD = D3D11_FLOAT32_MAX;
        hr = dev->CreateSamplerState(&sd, &m_sharpSampler);
        if (FAILED(hr)) { LogErr("DLAA: RCAS sampler create hr=0x%lx", hr); return false; }
    }
    return true;
}

// v0.5.7: depth twin -> flattened R32F (m_depthR32) for NGX. Used whenever the merged MV pass did not run.
// v0.6.4: the twin is read at the rect origin (b0, rewritten only when the origin moved).
void SceneDlaa::DepthConvert(ID3D11DeviceContext* ctx, ID3D11ShaderResourceView* twinSrv) {
    if (m_depthCbX != m_rx || m_depthCbY != m_ry) {
        D3D11_MAPPED_SUBRESOURCE mp{};
        if (SUCCEEDED(ctx->Map(m_depthCb.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mp))) {
            const uint32_t cb[4] = { m_rx, m_ry, 0, 0 };
            memcpy(mp.pData, cb, sizeof(cb));
            ctx->Unmap(m_depthCb.Get(), 0);
            m_depthCbX = m_rx; m_depthCbY = m_ry;
        } else {
            static int warned = 0;                     // stale origin this frame (depth off by the move), retried next
            if (warned++ < 5) LogErr("DLAA: depth convert constant buffer Map failed on eye %d", m_eye);
        }
    }
    ctx->CSSetShader(m_depthCs.Get(), nullptr, 0);
    ID3D11ShaderResourceView*  srv = twinSrv;
    ID3D11UnorderedAccessView* uav = m_depthR32Uav.Get();
    ID3D11Buffer*              cb  = m_depthCb.Get();  // b0 (CsState saves CB slots 0..13)
    const UINT keep = (UINT)-1;
    ctx->CSSetConstantBuffers(0, 1, &cb);
    ctx->CSSetShaderResources(0, 1, &srv);
    ctx->CSSetUnorderedAccessViews(0, 1, &uav, &keep);
    ctx->Dispatch((m_w + 7) / 8, (m_h + 7) / 8, 1);
    // Unbind so NGX can read the R32F texture as an SRV (no SRV+UAV overlap).
    ID3D11ShaderResourceView*  nullSrv = nullptr;
    ID3D11UnorderedAccessView* nullUav = nullptr;
    ctx->CSSetShaderResources(0, 1, &nullSrv);
    ctx->CSSetUnorderedAccessViews(0, 1, &nullUav, &keep);
}

// phase 49: see scene_dlaa.h (SetBiasStrength). Inside Run, compute state saved by the caller; after the MV pass, before NGX.
ID3D11ShaderResourceView* SceneDlaa::BiasPrep(ID3D11Device* dev, ID3D11DeviceContext* ctx, ID3D11ShaderResourceView* passMask,
                                              bool reset) {
    const bool had = passMask != nullptr;
    if (s_biasPct <= 0 || m_biasFailed || (!had && !m_biasPrevHad)) {   // off / nothing glowed this frame or the last
        m_biasPrevHad = false;
        m_biasPrevOk = false;
        return nullptr;
    }
    HRESULT hr = S_OK;
    if (!m_biasCs) {
        size_t size = 0;
        const void* code = ShaderCache::Code(ShaderCache::kBiasPrep, &size);
        if (!code || FAILED(hr = dev->CreateComputeShader(code, size, nullptr, &m_biasCs))) {
            m_biasFailed = true;
            LogErr("DLSS bias mask: crop shader unavailable on eye %d (%s, hr=0x%lx) -- no glow bias on this unit", m_eye,
                ShaderCache::Error(ShaderCache::kBiasPrep), (unsigned long)hr);
            return nullptr;
        }
    }
    if (!m_biasCb) {
        D3D11_BUFFER_DESC bd{};
        bd.ByteWidth = 16;
        bd.Usage = D3D11_USAGE_DYNAMIC;
        bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        if (FAILED(hr = dev->CreateBuffer(&bd, nullptr, &m_biasCb))) {
            m_biasFailed = true;
            LogErr("DLSS bias mask: constant buffer create hr=0x%lx on eye %d -- no glow bias on this unit", (unsigned long)hr, m_eye);
            return nullptr;
        }
    }
    if (!m_biasOut || m_biasW != m_w || m_biasH != m_h) {   // crop size (= render size of the DLSS input)
        m_biasOut.Reset(); m_biasOutSrv.Reset(); m_biasOutUav.Reset();
        for (int k = 0; k < 2; ++k) { m_biasCur[k].Reset(); m_biasCurSrv[k].Reset(); m_biasCurUav[k].Reset(); }
        m_biasW = m_biasH = 0;
        m_biasPrevOk = false;
        const UINT bind = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_UNORDERED_ACCESS;
        bool ok = SUCCEEDED(hr = MakeTex(dev, m_w, m_h, DXGI_FORMAT_R8_UNORM, bind, &m_biasOut)) &&
                  SUCCEEDED(hr = dev->CreateShaderResourceView(m_biasOut.Get(), nullptr, &m_biasOutSrv)) &&
                  SUCCEEDED(hr = dev->CreateUnorderedAccessView(m_biasOut.Get(), nullptr, &m_biasOutUav));
        for (int k = 0; k < 2 && ok; ++k)
            ok = SUCCEEDED(hr = MakeTex(dev, m_w, m_h, DXGI_FORMAT_R8_UNORM, bind, &m_biasCur[k])) &&
                 SUCCEEDED(hr = dev->CreateShaderResourceView(m_biasCur[k].Get(), nullptr, &m_biasCurSrv[k])) &&
                 SUCCEEDED(hr = dev->CreateUnorderedAccessView(m_biasCur[k].Get(), nullptr, &m_biasCurUav[k]));
        if (!ok) {
            m_biasFailed = true;
            LogErr("DLSS bias mask: crop textures create hr=0x%lx (%ux%u, eye %d) -- no glow bias on this unit", (unsigned long)hr,
                m_w, m_h, m_eye);
            BiasShutdown();
            m_biasFailed = true;
            return nullptr;
        }
        m_biasW = m_w; m_biasH = m_h;
    }
    const bool prevOk = m_biasPrevOk && !reset;
    D3D11_MAPPED_SUBRESOURCE mp{};
    if (FAILED(ctx->Map(m_biasCb.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mp))) return nullptr;
    struct { uint32_t x, y, prevOk; float strength; } cb = { m_rx, m_ry, prevOk ? 1u : 0u, (float)s_biasPct / 100.0f };
    memcpy(mp.pData, &cb, sizeof(cb));
    ctx->Unmap(m_biasCb.Get(), 0);
    const int cur = m_biasIdx;
    GpuPerfScope gp(ctx, GpuPerf::kBias);
    ID3D11Buffer* b0 = m_biasCb.Get();
    ID3D11ShaderResourceView* srv[3] = { passMask, m_biasCurSrv[1 - cur].Get(), m_mvSrv.Get() };
    ID3D11UnorderedAccessView* uav[2] = { m_biasCurUav[cur].Get(), m_biasOutUav.Get() };
    const UINT keep[2] = { (UINT)-1, (UINT)-1 };
    ctx->CSSetShader(m_biasCs.Get(), nullptr, 0);
    ctx->CSSetConstantBuffers(0, 1, &b0);
    ctx->CSSetShaderResources(0, 3, srv);
    ctx->CSSetUnorderedAccessViews(0, 2, uav, keep);
    ctx->Dispatch((m_w + 7) / 8, (m_h + 7) / 8, 1);
    ID3D11ShaderResourceView*  nullSrv[3] = {};
    ID3D11UnorderedAccessView* nullUav[2] = {};
    ctx->CSSetShaderResources(0, 3, nullSrv);              // NGX reads the mask / MVs as SRVs next
    ctx->CSSetUnorderedAccessViews(0, 2, nullUav, keep);
    m_biasIdx = 1 - cur;
    m_biasPrevOk = true;
    m_biasPrevHad = had;
    ++m_biasRuns;
    return m_biasOutSrv.Get();
}

void SceneDlaa::BiasShutdown() {
    m_biasCs.Reset(); m_biasCb.Reset();
    m_biasOut.Reset(); m_biasOutSrv.Reset(); m_biasOutUav.Reset();
    for (int k = 0; k < 2; ++k) { m_biasCur[k].Reset(); m_biasCurSrv[k].Reset(); m_biasCurUav[k].Reset(); }
    m_biasW = m_biasH = 0;
    m_biasIdx = 0;
    m_biasPrevOk = m_biasPrevHad = false;
    m_biasFailed = false;
}

// v0.5.7: see scene_dlaa.h. Render thread (called from Present, never inside Run).
void SceneDlaa::ResetTiming() {
    m_msSum = 0.0;
    for (double& s : m_stSum) s = 0.0;
    m_msN = 0;
    m_msWindow = 240;
    m_msSkip = kTimingWarmup;
    for (GpuQ& q : m_q) if (q.inFlight) q.keep = false;   // measured the old preset / strength
}

void SceneDlaa::ResetSnapTiming() { g_snapTimer.ResetWindow(); }

// Own depth twin: only needed for the live-depth fallback (no per-pass snapshot), so created on first use.
// v0.6.4: always FULL size (a CopyResource of the scene depth), whatever the DLAA area.
bool SceneDlaa::EnsureOwnTwin(ID3D11Device* dev) {
    if (m_depthTwin) return true;
    D3D11_SHADER_RESOURCE_VIEW_DESC sd{};
    sd.Format = DXGI_FORMAT_R32_FLOAT_X8X24_TYPELESS;
    sd.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
    sd.Texture2D.MipLevels = 1;
    HRESULT hr;
    if (FAILED(hr = MakeTex(dev, m_fullW, m_fullH, DXGI_FORMAT_R32G8X24_TYPELESS, D3D11_BIND_SHADER_RESOURCE, &m_depthTwin)) ||
        FAILED(hr = dev->CreateShaderResourceView(m_depthTwin.Get(), &sd, &m_depthTwinSrv))) {
        LogErr("DLAA: own depth twin create hr=0x%lx", (unsigned long)hr);
        m_depthTwin.Reset(); m_depthTwinSrv.Reset();
        return false;
    }
    sd.Format = DXGI_FORMAT_X32_TYPELESS_G8X24_UINT;   // v0.9.0 stencil object ids (optional: null = per-object MVs off)
    if (FAILED(dev->CreateShaderResourceView(m_depthTwin.Get(), &sd, &m_depthTwinStencilSrv))) m_depthTwinStencilSrv.Reset();
    return true;
}

// ---- v0.10.0 phase 8 slot pool (see DepthTwin::ReleaseToPool) ----
namespace {
constexpr int kPoolN = 8;
// phase 121 (issue #41): a multi-screen rig whose screens render at two scene sizes (2568x1440 + 2560x1440) hands the pool both
// sizes every frame. Before, a lookup DROPPED every entry of another size (right for a resolution change), so the passes of the
// two sizes destroyed each other's textures and every pass re-created its depth twin / forward depth / ids / bias mask. With
// mixed sizes (inject.cpp: a near-size scene view was accepted, DepthTwin::SetPoolMixedSizes) an entry of another size is SKIPPED
// and only dropped after kPoolMissMax skips (a real resolution change still frees the old size, ~1-2 s later). Off = as before.
// phase 121b (issue #41 review): in mixed mode a lookup scans the WHOLE pool (not only up to its match), so every entry of another
// size counts a miss per lookup -- an entry behind the match used to never age. A real size change switches mixed mode off
// (inject.cpp InspectDepth): the old sizes are then dropped at the next lookups, as before phase 121.
constexpr uint32_t kPoolMissMax = 240;
bool g_poolMixed = false;
// true = keep the mismatching entry (counts the skip); false = drop it (as before phase 121)
bool PoolKeep(uint32_t& miss) { return g_poolMixed && ++miss <= kPoolMissMax; }
struct PoolDepth { ComPtr<ID3D11Texture2D> tex; ComPtr<ID3D11ShaderResourceView> srv, stencilSrv; uint32_t w = 0, h = 0;
                   uint32_t miss = 0; };   // phase 121: lookups that skipped it (mixed sizes)
struct PoolFwd { ComPtr<ID3D11Texture2D> tex; ComPtr<ID3D11DepthStencilView> dsv; ComPtr<ID3D11ShaderResourceView> srv;
                 uint32_t w = 0, h = 0;
                 uint32_t miss = 0;                      // phase 121
                 uint32_t shift = 0;                     // v0.10.0 phase 9: + the 1/2-size forward-id target and dummy RT0
                 ComPtr<ID3D11Texture2D> idTex, dummyTex; ComPtr<ID3D11RenderTargetView> idRtv, dummyRtv;
                 ComPtr<ID3D11ShaderResourceView> idSrv; };
struct PoolIds { ComPtr<ID3D11Texture2D> tex; ComPtr<ID3D11RenderTargetView> rtv; ComPtr<ID3D11ShaderResourceView> srv;
                 uint32_t w = 0, h = 0; bool twoCh = false; uint32_t miss = 0; };   // phase 121: + miss
struct PoolBias { ComPtr<ID3D11Texture2D> tex; ComPtr<ID3D11RenderTargetView> rtv; ComPtr<ID3D11ShaderResourceView> srv;   // phase 49
                  uint32_t w = 0, h = 0; uint32_t miss = 0; };   // phase 121: + miss
PoolDepth g_poolDepth[kPoolN];
PoolFwd   g_poolFwd[kPoolN];
PoolIds   g_poolIds[kPoolN];
PoolBias  g_poolBias[kPoolN];                    // phase 49: the glow bias masks (R8, counted in the MB figure only)
// alive = created and not destroyed (in a slot or in the pool); MB = their memory
int      g_aliveDepth = 0, g_aliveFwd = 0, g_aliveIds = 0;
double   g_aliveMb = 0.0;
uint64_t g_poolCreated = 0, g_poolReused = 0;
double TexMb(uint32_t w, uint32_t h, uint32_t bpp) { return (double)w * (double)h * (double)bpp / (1024.0 * 1024.0); }
uint32_t FwdBpp(uint32_t shift) { return shift ? 7u : 5u; }   // v0.10.0 phase 9: D32 + (R16 ids + R8 dummy at 1/2 size)
                                                               // (phase 10: the R8 dummy RT0 exists at full size too: 5)
}  // namespace

void DepthTwin::ReleaseToPool() {
    if (!pooled) return;
    if (tex) {
        for (PoolDepth& p : g_poolDepth) if (!p.tex) {
            p.tex = std::move(tex); p.srv = std::move(srv); p.stencilSrv = std::move(stencilSrv); p.w = w; p.h = h;
            break;
        }
        if (tex) { --g_aliveDepth; g_aliveMb -= TexMb(w, h, 8); }   // pool full: destroyed
        Shutdown();
    }
    if (fwdTex) {
        for (PoolFwd& p : g_poolFwd) if (!p.tex) {
            p.tex = std::move(fwdTex); p.dsv = std::move(fwdDsv); p.srv = std::move(fwdSrv); p.w = fwdW; p.h = fwdH;
            p.shift = fwdShift; p.idTex = std::move(fwdIdTex); p.idRtv = std::move(fwdIdRtv); p.idSrv = std::move(fwdIdSrv);
            p.dummyTex = std::move(fwdDummyTex); p.dummyRtv = std::move(fwdDummyRtv);
            break;
        }
        if (fwdTex) { --g_aliveFwd; g_aliveMb -= TexMb(fwdW, fwdH, FwdBpp(fwdShift)); }
        FwdShutdown();
    }
    if (idTex) {
        for (PoolIds& p : g_poolIds) if (!p.tex) {
            p.tex = std::move(idTex); p.rtv = std::move(idRtv); p.srv = std::move(idSrv); p.w = idW; p.h = idH; p.twoCh = idTwoCh;
            break;
        }
        if (idTex) { --g_aliveIds; g_aliveMb -= TexMb(idW, idH, idTwoCh ? 4 : 2); }
        IdsShutdown();
    }
    if (biasTex) {                                       // phase 49
        for (PoolBias& p : g_poolBias) if (!p.tex) {
            p.tex = std::move(biasTex); p.rtv = std::move(biasRtv); p.srv = std::move(biasSrv); p.w = biasW; p.h = biasH;
            break;
        }
        if (biasTex) g_aliveMb -= TexMb(biasW, biasH, 1);
        BiasShutdown();
    }
}

DepthTwin::PoolStats DepthTwin::GetPoolStats() {
    PoolStats st{};
    st.depthAlive = g_aliveDepth; st.fwdAlive = g_aliveFwd; st.idAlive = g_aliveIds; st.mbAlive = g_aliveMb;
    for (const PoolDepth& p : g_poolDepth) if (p.tex) ++st.depthPooled;
    for (const PoolFwd& p : g_poolFwd) if (p.tex) ++st.fwdPooled;
    for (const PoolIds& p : g_poolIds) if (p.tex) ++st.idPooled;
    st.created = g_poolCreated; st.reused = g_poolReused;
    return st;
}

void DepthTwin::SetPoolMixedSizes(bool on) { g_poolMixed = on; }   // phase 121 (issue #41)

void DepthTwin::PoolShutdown() {
    for (PoolDepth& p : g_poolDepth) { if (p.tex) { --g_aliveDepth; g_aliveMb -= TexMb(p.w, p.h, 8); } p = PoolDepth(); }
    for (PoolFwd& p : g_poolFwd) { if (p.tex) { --g_aliveFwd; g_aliveMb -= TexMb(p.w, p.h, FwdBpp(p.shift)); } p = PoolFwd(); }
    for (PoolIds& p : g_poolIds) { if (p.tex) { --g_aliveIds; g_aliveMb -= TexMb(p.w, p.h, p.twoCh ? 4 : 2); } p = PoolIds(); }
    for (PoolBias& p : g_poolBias) { if (p.tex) g_aliveMb -= TexMb(p.w, p.h, 1); p = PoolBias(); }   // phase 49
}

bool DepthTwin::Snapshot(ID3D11DeviceContext* ctx, ID3D11Texture2D* depth, bool timing) {
    if (!ctx || !depth) return false;
    D3D11_TEXTURE2D_DESC td{};
    depth->GetDesc(&td);
    if (!tex && pooled) {                                // v0.10.0 phase 8: a pooled twin of this size first
        for (PoolDepth& p : g_poolDepth) {
            if (!p.tex) continue;
            if (p.w != td.Width || p.h != td.Height) {
                if (PoolKeep(p.miss)) continue;          // phase 121: the other live scene size
                --g_aliveDepth; g_aliveMb -= TexMb(p.w, p.h, 8); p = PoolDepth(); continue;
            }
            if (tex) continue;                           // phase 121b: taken already (mixed: the scan goes on to age the rest)
            tex = std::move(p.tex); srv = std::move(p.srv); stencilSrv = std::move(p.stencilSrv); w = p.w; h = p.h;
            p = PoolDepth();
            ++g_poolReused;
            if (!g_poolMixed) break;                     // phase 121b: mixed sizes -- scan on, every other-size entry counts a miss
        }
    }
    if (!tex || w != td.Width || h != td.Height) {
        if (tex && pooled) { --g_aliveDepth; g_aliveMb -= TexMb(w, h, 8); }
        Shutdown();
        ComPtr<ID3D11Device> dev;
        ctx->GetDevice(&dev);
        if (!dev) return false;
        D3D11_SHADER_RESOURCE_VIEW_DESC sd{};
        sd.Format = DXGI_FORMAT_R32_FLOAT_X8X24_TYPELESS;
        sd.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
        sd.Texture2D.MipLevels = 1;
        HRESULT hr;
        if (FAILED(hr = MakeTex(dev.Get(), td.Width, td.Height, DXGI_FORMAT_R32G8X24_TYPELESS,
                                D3D11_BIND_SHADER_RESOURCE, &tex)) ||
            FAILED(hr = dev->CreateShaderResourceView(tex.Get(), &sd, &srv))) {
            LogErr("DLAA: pass depth twin create hr=0x%lx (%ux%u)", (unsigned long)hr, td.Width, td.Height);
            Shutdown();
            return false;
        }
        sd.Format = DXGI_FORMAT_X32_TYPELESS_G8X24_UINT;   // v0.9.0 stencil object ids (the copy carries the stencil plane)
        if (FAILED(dev->CreateShaderResourceView(tex.Get(), &sd, &stencilSrv))) stencilSrv.Reset();
        w = td.Width; h = td.Height;
        if (pooled) { ++g_aliveDepth; g_aliveMb += TexMb(w, h, 8); ++g_poolCreated; }   // v0.10.0 phase 8 (pool statistics)
    }
    const int tq = timing ? g_snapTimer.Begin(ctx) : -1;   // v0.5.6: GPU cost of this copy
    ctx->CopyResource(tex.Get(), depth);               // same typeless group, never bound as SRV+DSV at once
    g_snapTimer.End(ctx, tq);
    valid = true;
    return true;
}

// v0.9.0 r5: the pass's forward-depth target (see DepthTwin). R32_TYPELESS so it is both a D32_FLOAT DSV (the re-draws)
// and an R32_FLOAT SRV (pass B, debug view); never bound as both at once (DSV during the forward pass, SRV at the blit).
bool DepthTwin::EnsureFwd(ID3D11Device* dev, uint32_t sw, uint32_t sh, uint32_t shift) {
    // v0.10.0 phase 9: the target is the scene size at 1/2^shift (rounded up)
    shift = shift ? 1u : 0u;
    const uint32_t fw = (sw + (1u << shift) - 1u) >> shift, fh = (sh + (1u << shift) - 1u) >> shift;
    if (!fwdTex && pooled) {                             // v0.10.0 phase 8: a pooled target of this size first
        for (PoolFwd& p : g_poolFwd) {
            if (!p.tex) continue;
            if (p.w != fw || p.h != fh || p.shift != shift) {
                if ((p.w != fw || p.h != fh) && PoolKeep(p.miss)) continue;   // phase 121: the other live scene size
                --g_aliveFwd; g_aliveMb -= TexMb(p.w, p.h, FwdBpp(p.shift)); p = PoolFwd(); continue;
            }
            if (fwdTex) continue;                        // phase 121b: taken already
            fwdTex = std::move(p.tex); fwdDsv = std::move(p.dsv); fwdSrv = std::move(p.srv); fwdW = p.w; fwdH = p.h;
            fwdShift = p.shift; fwdIdTex = std::move(p.idTex); fwdIdRtv = std::move(p.idRtv); fwdIdSrv = std::move(p.idSrv);
            fwdDummyTex = std::move(p.dummyTex); fwdDummyRtv = std::move(p.dummyRtv);
            p = PoolFwd();
            ++g_poolReused;
            if (!g_poolMixed) break;                     // phase 121b: mixed sizes -- scan on, every other-size entry counts a miss
        }
    }
    if (fwdTex && fwdDsv && fwdSrv && fwdW == fw && fwdH == fh && fwdShift == shift && fwdDummyRtv &&
        (!shift || (fwdIdRtv && fwdIdSrv))) return true;
    if (fwdTex && pooled) { --g_aliveFwd; g_aliveMb -= TexMb(fwdW, fwdH, FwdBpp(fwdShift)); }
    FwdShutdown();
    if (!dev || !fw || !fh) return false;
    HRESULT hr;
    D3D11_DEPTH_STENCIL_VIEW_DESC dd{};
    dd.Format = DXGI_FORMAT_D32_FLOAT;
    dd.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2D;
    D3D11_SHADER_RESOURCE_VIEW_DESC sd{};
    sd.Format = DXGI_FORMAT_R32_FLOAT;
    sd.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
    sd.Texture2D.MipLevels = 1;
    if (FAILED(hr = MakeTex(dev, fw, fh, DXGI_FORMAT_R32_TYPELESS, D3D11_BIND_DEPTH_STENCIL | D3D11_BIND_SHADER_RESOURCE,
                            &fwdTex)) ||
        FAILED(hr = dev->CreateDepthStencilView(fwdTex.Get(), &dd, &fwdDsv)) ||
        FAILED(hr = dev->CreateShaderResourceView(fwdTex.Get(), &sd, &fwdSrv)) ||
        // v0.10.0 phase 10: the R8 dummy RT0 at every resolution (the batched re-draw at the pass end binds it; the game's
        // forward colour is no longer the RT0 of the re-draw)
        FAILED(hr = MakeTex(dev, fw, fh, DXGI_FORMAT_R8_UNORM, D3D11_BIND_RENDER_TARGET, &fwdDummyTex)) ||
        FAILED(hr = dev->CreateRenderTargetView(fwdDummyTex.Get(), nullptr, &fwdDummyRtv)) ||
        (shift && (FAILED(hr = MakeTex(dev, fw, fh, DXGI_FORMAT_R16_UINT, D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE,
                                       &fwdIdTex)) ||
                   FAILED(hr = dev->CreateRenderTargetView(fwdIdTex.Get(), nullptr, &fwdIdRtv)) ||
                   FAILED(hr = dev->CreateShaderResourceView(fwdIdTex.Get(), nullptr, &fwdIdSrv))))) {
        LogErr("MV forward depth: target create hr=0x%lx (%ux%u%s) -- no forward depth for this pass slot", (unsigned long)hr, fw, fh,
            shift ? ", 1/2 resolution" : "");
        FwdShutdown();
        return false;
    }
    fwdW = fw; fwdH = fh; fwdShift = shift;
    if (pooled) { ++g_aliveFwd; g_aliveMb += TexMb(fw, fh, FwdBpp(shift)); ++g_poolCreated; }   // v0.10.0 phase 8 (pool statistics)
    return true;
}

// v0.10.0: the pass's draw-id target (see DepthTwin). R16_UINT: RTV for the G-buffer replay, SRV for pass B / the debug
// view; never bound as both at once (RTV inside the G-buffer leave, SRV at the blit).
// v0.10.0 phase 3: R16G16_UINT (twoCh) while forward ids are live: RED = the G-buffer id, GREEN = the forward id.
bool DepthTwin::EnsureIds(ID3D11Device* dev, uint32_t iw, uint32_t ih, bool twoCh) {
    if (!idTex && pooled) {                              // v0.10.0 phase 8: a pooled target of this size / format first
        for (PoolIds& p : g_poolIds) {
            if (!p.tex) continue;
            if (p.w != iw || p.h != ih) {
                if (PoolKeep(p.miss)) continue;          // phase 121: the other live scene size
                --g_aliveIds; g_aliveMb -= TexMb(p.w, p.h, p.twoCh ? 4 : 2); p = PoolIds(); continue;
            }
            if (p.twoCh != twoCh) continue;              // the other format may still be wanted (kept)
            if (idTex) continue;                         // phase 121b: taken already
            idTex = std::move(p.tex); idRtv = std::move(p.rtv); idSrv = std::move(p.srv); idW = p.w; idH = p.h;
            idTwoCh = p.twoCh;
            p = PoolIds();
            ++g_poolReused;
            if (!g_poolMixed) break;                     // phase 121b: mixed sizes -- scan on, every other-size entry counts a miss
        }
    }
    if (idTex && idRtv && idSrv && idW == iw && idH == ih && idTwoCh == twoCh) return true;
    if (idTex && pooled) { --g_aliveIds; g_aliveMb -= TexMb(idW, idH, idTwoCh ? 4 : 2); }
    IdsShutdown();
    if (!dev || !iw || !ih) return false;
    HRESULT hr;
    if (FAILED(hr = MakeTex(dev, iw, ih, twoCh ? DXGI_FORMAT_R16G16_UINT : DXGI_FORMAT_R16_UINT,
                            D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE, &idTex)) ||
        FAILED(hr = dev->CreateRenderTargetView(idTex.Get(), nullptr, &idRtv)) ||
        FAILED(hr = dev->CreateShaderResourceView(idTex.Get(), nullptr, &idSrv))) {
        LogErr("MV draw-ids: draw-id target create hr=0x%lx (%ux%u) -- no per-draw motion vectors for this pass slot",
            (unsigned long)hr, iw, ih);
        IdsShutdown();
        return false;
    }
    idW = iw; idH = ih;
    idTwoCh = twoCh;
    if (pooled) { ++g_aliveIds; g_aliveMb += TexMb(iw, ih, twoCh ? 4 : 2); ++g_poolCreated; }   // v0.10.0 phase 8 (pool statistics)
    return true;
}

// phase 49: the pass's glow bias mask (see DepthTwin). R8_UNORM: RTV for the share pass at the pass end, SRV for Run's crop step;
// never bound as both at once.
bool DepthTwin::EnsureBias(ID3D11Device* dev, uint32_t bw, uint32_t bh) {
    if (!biasTex && pooled) {                            // a pooled mask of this size first (as the other slot textures)
        for (PoolBias& p : g_poolBias) {
            if (!p.tex) continue;
            if (p.w != bw || p.h != bh) {
                if (PoolKeep(p.miss)) continue;          // phase 121: the other live scene size
                g_aliveMb -= TexMb(p.w, p.h, 1); p = PoolBias(); continue;
            }
            if (biasTex) continue;                       // phase 121b: taken already
            biasTex = std::move(p.tex); biasRtv = std::move(p.rtv); biasSrv = std::move(p.srv); biasW = p.w; biasH = p.h;
            p = PoolBias();
            ++g_poolReused;
            if (!g_poolMixed) break;                     // phase 121b: mixed sizes -- scan on, every other-size entry counts a miss
        }
    }
    if (biasTex && biasRtv && biasSrv && biasW == bw && biasH == bh) return true;
    if (biasTex && pooled) g_aliveMb -= TexMb(biasW, biasH, 1);
    const bool open = biasOpen;
    BiasShutdown();
    biasOpen = open;
    if (!dev || !bw || !bh) return false;
    HRESULT hr;
    if (FAILED(hr = MakeTex(dev, bw, bh, DXGI_FORMAT_R8_UNORM, D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE, &biasTex)) ||
        FAILED(hr = dev->CreateRenderTargetView(biasTex.Get(), nullptr, &biasRtv)) ||
        FAILED(hr = dev->CreateShaderResourceView(biasTex.Get(), nullptr, &biasSrv))) {
        LogErr("DLSS bias mask: mask create hr=0x%lx (%ux%u) -- no glow bias for this pass slot", (unsigned long)hr, bw, bh);
        BiasShutdown();
        return false;
    }
    biasW = bw; biasH = bh;
    if (pooled) { g_aliveMb += TexMb(bw, bh, 1); ++g_poolCreated; }
    return true;
}

// ---- GPU timing (optional, non-blocking) ----------------------------------------------
// v0.5.6: kStamps timestamps per Run (stage boundaries), all read with DONOTFLUSH; a slot is only
// evaluated once every query in it has landed.
void SceneDlaa::GpuPoll(ID3D11DeviceContext* ctx) {
    for (GpuQ& q : m_q) {
        if (!q.inFlight) continue;
        D3D11_QUERY_DATA_TIMESTAMP_DISJOINT dd{};
        if (ctx->GetData(q.dis.Get(), &dd, sizeof(dd), D3D11_ASYNC_GETDATA_DONOTFLUSH) != S_OK) continue;
        UINT64 ts[kStamps] = {};
        bool got = true;
        for (int i = 0; i < kStamps && got; ++i)
            got = ctx->GetData(q.t[i].Get(), &ts[i], sizeof(ts[i]), D3D11_ASYNC_GETDATA_DONOTFLUSH) == S_OK;
        UINT64 tc = 0;                                 // v0.7.0: start of the composite draw (split slots)
        if (got && q.split)
            got = ctx->GetData(q.tc.Get(), &tc, sizeof(tc), D3D11_ASYNC_GETDATA_DONOTFLUSH) == S_OK;
        if (!got) continue;
        q.inFlight = false;
        if (!q.keep || dd.Disjoint || !dd.Frequency) continue;
        if (m_msSkip > 0) { --m_msSkip; continue; }    // v0.5.7: warm-up after a preset / sharpness change
        const double toMs = 1000.0 / (double)dd.Frequency;
        if (!q.split) {
            for (int i = 0; i < kStamps - 1; ++i)
                m_stSum[i] += ts[i + 1] >= ts[i] ? (double)(ts[i + 1] - ts[i]) * toMs : 0.0;
            m_msSum += ts[kStamps - 1] >= ts[0] ? (double)(ts[kStamps - 1] - ts[0]) * toMs : 0.0;
        } else {
            // v0.7.0: the last stage = our composite only (tc .. t[6]); the game's blit Draw between t[5] and tc
            // is not ours and is left out of the stage and of the total.
            for (int i = 0; i < kStamps - 2; ++i)
                m_stSum[i] += ts[i + 1] >= ts[i] ? (double)(ts[i + 1] - ts[i]) * toMs : 0.0;
            const double comp = ts[kStamps - 1] >= tc ? (double)(ts[kStamps - 1] - tc) * toMs : 0.0;
            m_stSum[kStamps - 2] += comp;
            m_msSum += (ts[kStamps - 2] >= ts[0] ? (double)(ts[kStamps - 2] - ts[0]) * toMs : 0.0) + comp;
        }
        if (++m_msN >= m_msWindow) {
            const double nW = (double)m_msN;
            char up[64];                               // v0.7.0 tag: up=WxH->WxH / up=off
            if (m_up) snprintf(up, sizeof(up), "%ux%u->%ux%u", m_fullW, m_fullH, m_outFullW, m_outFullH);
            else      snprintf(up, sizeof(up), "off");
            // v0.10.0 phase 15: area= / rect= = what this unit really ran on (a preview unit on the flat route runs on the whole
            // picture whatever dlaa_area says: area=100, no rect=), preset= = what it really uses (menu / truck-preview units,
            // eye tag >= 10, always use E; the tag used to show the world preset for them)
            char rect[48];
            if (m_crop) snprintf(rect, sizeof(rect), " rect=%ux%u of %ux%u", m_w, m_h, m_fullW, m_fullH);
            else        rect[0] = 0;
            LogDbg("DLAA GPU cost eye %d: total %.2f ms | copy-in %.2f | depth %.2f | mv %.2f | ngx %.2f | sharpen %.2f | %s %.2f (avg over %llu) [preset=%s sharp=%.1f r=%.1f area=%d up=%s%s]",
                m_eye, m_msSum / nW, m_stSum[0] / nW, m_stSum[1] / nW, m_stSum[2] / nW,
                m_stSum[3] / nW, m_stSum[4] / nW, m_up ? "composite" : "copy-back", m_stSum[5] / nW, (unsigned long long)m_msN,
                m_eye >= 10 ? "E" : DlssPresetName(), (double)s_sharpness, (double)s_sharpRadius,
                m_crop ? (int)s_area : 100, up, rect);
            m_msSum = 0.0;
            for (double& s : m_stSum) s = 0.0;
            m_msN = 0;
            m_msWindow = 600;                          // back to the regular cadence after a 240 window
        }
    }
}

void SceneDlaa::GpuBegin(ID3D11Device* dev, ID3D11DeviceContext* ctx) {
    m_qCur = -1;
    GpuQ& q = m_q[m_qHead];
    if (q.inFlight) return;                            // all slots busy: skip this frame
    if (!q.dis) {
        D3D11_QUERY_DESC qd{};
        qd.Query = D3D11_QUERY_TIMESTAMP_DISJOINT;
        if (FAILED(dev->CreateQuery(&qd, &q.dis))) { m_timing = false; return; }
        qd.Query = D3D11_QUERY_TIMESTAMP;
        for (auto& t : q.t)
            if (FAILED(dev->CreateQuery(&qd, &t))) { q = GpuQ(); m_timing = false; return; }
        if (FAILED(dev->CreateQuery(&qd, &q.tc))) { q = GpuQ(); m_timing = false; return; }   // v0.7.0
    }
    q.split = false;
    ctx->Begin(q.dis.Get());
    ctx->End(q.t[0].Get());
    m_qCur = m_qHead;
    m_qNext = 1;
}

void SceneDlaa::GpuMark(ID3D11DeviceContext* ctx, int stamp) {
    if (m_qCur < 0 || stamp < m_qNext || stamp >= kStamps) return;
    GpuQ& q = m_q[m_qCur];
    while (m_qNext < stamp) ctx->End(q.t[m_qNext++].Get());   // (never skipped in practice; keeps the order)
    ctx->End(q.t[m_qNext++].Get());
}

void SceneDlaa::GpuEnd(ID3D11DeviceContext* ctx, bool keep) {
    if (m_qCur < 0) return;
    GpuQ& q = m_q[m_qCur];
    while (m_qNext < kStamps) ctx->End(q.t[m_qNext++].Get());  // aborted Run: end the rest so the slot can land
    ctx->End(q.dis.Get());
    q.inFlight = true;
    q.keep = keep;
    m_qHead = (m_qHead + 1) % 4;
    m_qCur = -1;
}

bool SceneDlaa::Run(ID3D11DeviceContext* ctx, ID3D11Texture2D* tonemap, ID3D11Texture2D* sceneDepth,
                    DepthTwin* depthTwin, const CandidateRecord* cand, float jitterX, float jitterY, bool reset, bool useMv, bool mvDebug, bool candBad,
                    uint32_t outW, uint32_t outH, const ObjRecord* objs, const DrawIdRecord* didRec,
                    const DrawIdRecord* didFwdRec) {
    CpuProf::Block cpb(CpuProf::kBDlaaRun);            // phase 31 CPU profiler (cpu_prof.h)
    if (m_compPending) CancelComposite(ctx);           // v0.7.0: never left open (Composite always follows Run)
    m_dlaa.PresetMvJittered(m_mvJittered);             // phase 82: a set built now gets the flag at its creation
    m_park.dlaa.PresetMvJittered(m_mvJittered);
    m_oaaArmed = false;                                // phase 81: armed again below for this Run's composite
    m_deferred = false;
    m_altFailed = false;                               // v0.10.0 phase 7
    m_warmable = false;                                // v0.10.0 phase 7: set again by a successful Run below
    // v0.7.8: warm-up running (callers gate first). v0.10.0 phase 17: a menu unit only needs the core group.
    if (!(m_menuUnit ? ShaderCache::CoreDone() : ShaderCache::Done())) { m_deferred = true; return false; }
    D3D11_TEXTURE2D_DESC td{};
    tonemap->GetDesc(&td);
    // v0.8.0: the colour format decides the unit kind. R8G8B8A8 family = LDR (the v0.7.x path, unchanged), RGBA16F =
    // HDR unit. Anything else is not something the callers hand in; refused (once logged) instead of a format-mismatched
    // CopyResource that would silently do nothing.
    const bool hdr = IsHdrFormat(td.Format);
    if (!hdr && td.Format != DXGI_FORMAT_R8G8B8A8_TYPELESS && td.Format != DXGI_FORMAT_R8G8B8A8_UNORM &&
        td.Format != DXGI_FORMAT_R8G8B8A8_UNORM_SRGB) {
        if (!m_badFmtLogged) {
            m_badFmtLogged = true;
            LogWarn("DLAA: eye %d colour texture %ux%u fmt=%d is neither R8G8B8A8 nor R16G16B16A16_FLOAT -- not processed",
                m_eye, td.Width, td.Height, (int)td.Format);
        }
        return false;
    }

    // v0.6.4 DLAA area crop + v0.7.0 upscale output rect (v0.10.2: computed in Geometry, shared with Prebuild / ReadyFor)
    const RunGeom g = Geometry(td.Width, td.Height, outW, outH, s_area);
    const uint32_t cw = g.cw, ch = g.ch, rx = g.rx, ry = g.ry;
    const uint32_t ofw = g.ofw, ofh = g.ofh, ow = g.ow, oh = g.oh, oxc = g.oxc, oyc = g.oyc;
    const bool up = g.up;

    ComPtr<ID3D11Device> dev;
    ctx->GetDevice(&dev);
    // v0.7.8: a Run that (re)builds the unit is timed and logged (proof that no build costs more than its textures +
    // its own NGX feature any more: shaders come from ShaderCache, NGX is pre-warmed).
    // v0.10.0 phase 7: a swap of the parked colour set is no build
    const bool building = !BuiltFor(g, td.Width, td.Height, hdr);
    LARGE_INTEGER runT0{}, ensT1{};
    if (building) QueryPerformanceCounter(&runT0);
    if (!dev || !Ensure(dev.Get(), td.Width, td.Height, cw, ch, rx, ry, ofw, ofh, ow, oh, hdr)) return false;
    if (building) QueryPerformanceCounter(&ensT1);
    if (up && (oxc != m_oxc || oyc != m_oyc)) {
        static int outLogs = 0;                        // v0.7.0: both rects, once per change (cap)
        if (outLogs++ < 40)
            Log("DLAA upscale rect: eye %d render (%u,%u) %ux%u of %ux%u -> output (%u,%u) %ux%u of %ux%u", m_eye,
                rx, ry, cw, ch, td.Width, td.Height, oxc, oyc, ow, oh, outW, outH);
    }
    m_oxc = oxc; m_oyc = oyc;                          // (an output move follows the render rect move below)
    float mvBiasX = 0.0f, mvBiasY = 0.0f;              // phase 117: the rect move the MVs carry (0 = none)
    // phase 117 (dlaa_area_gaze, SetMoveKeep): a moved rect of the same size whose old and new windows still overlap by at least
    // half on each axis KEEPS the history -- this Run's MVs get the origin delta added (CameraMv::SetMvBias), so NGX finds last
    // frame's pixels where they really are in the old window. Only with the MVs this Run (useMv) and not on the menu units; a
    // larger jump, a resize or no MVs resets as before.
    const bool moved = rx != m_rx || ry != m_ry;
    const int dxMove = (int)rx - (int)m_rx, dyMove = (int)ry - (int)m_ry;
    if (moved && s_moveKeep && useMv && !m_menuUnit && !building && (uint32_t)std::abs(dxMove) * 2u <= m_w &&
        (uint32_t)std::abs(dyMove) * 2u <= m_h) {
        mvBiasX = (float)dxMove;
        mvBiasY = (float)dyMove;
        m_rx = rx; m_ry = ry;
        ++m_keptMoves;
        if (!m_menuUnit) ++s_rectMoves;                // phase 91: the Mix scissor draws full for a frame
        m_park.resetPending = true;                    // the parked set's history is not carried
    } else if (moved) {
        // The optical centre was (re-)adopted: same crop size, new origin. DLSS history belongs to the old
        // pixel window -> treated like a resize for the history (reset), textures / feature kept.
        static int moveLogs = 0;                       // both eyes; a stable headset logs 1 move per eye
        if (moveLogs++ < 100)
            Log("DLAA area: eye %d rect moved (%u,%u) -> (%u,%u), %ux%u of %ux%u, centre uv=(%.3f, %.3f) -- history reset",
                m_eye, m_rx, m_ry, rx, ry, m_w, m_h, m_fullW, m_fullH, (double)m_cu, (double)m_cv);
        m_rx = rx; m_ry = ry;
        m_resetPending = true;
        m_park.resetPending = true;                    // v0.10.0 phase 7: the parked set's history is for the old window too
        if (!m_menuUnit) ++s_rectMoves;                // phase 91: the Mix scissor draws full for a frame (inject.cpp TaaScissorBox)
    }
    if (m_resetPending) { reset = true; m_resetPending = false; }

    if (m_timing) { GpuPoll(ctx); GpuBegin(dev.Get(), ctx); }

    CsState saved;
    saved.Save(ctx);

    // a. color in (SRGB -> UNORM twin, bytes preserved). v0.6.4: only the rect when the area is < 100.
    int perfTok = GpuPerf::Begin(ctx, GpuPerf::kCopyIn);   // v0.10.0 phase 8: one timer per stage (gpu_perf.h)
    if (m_crop) {
        const D3D11_BOX box{ m_rx, m_ry, 0, m_rx + m_w, m_ry + m_h, 1 };
        ctx->CopySubresourceRegion(m_colorIn.Get(), 0, 0, 0, 0, tonemap, 0, &box);
    } else {
        ctx->CopyResource(m_colorIn.Get(), tonemap);
    }
    GpuPerf::End(ctx, perfTok);
    if (m_timing) GpuMark(ctx, 1);                     // after copy-in

    // b. depth -> typeless twin (the R32F flatten happens in c. when the merged MV pass runs, else here)
    // v0.6.4: the twin is full-size; the convert / MV pass reads it at the rect origin.
    ID3D11ShaderResourceView* twinSrv = nullptr;
    ID3D11ShaderResourceView* stencilSrv = nullptr;    // v0.9.0: the same twin's stencil view (object ids)
    ID3D11ShaderResourceView* fwdSrv = nullptr;        // v0.9.0 r5: the pass's forward depth (only with its own snapshot)
    ID3D11ShaderResourceView* didSrv = nullptr;        // v0.10.0: the pass's draw ids (only with its own snapshot)
    const DrawIdRecord* didFwd = nullptr;              // v0.10.0 phase 3: the pass's forward ids (GREEN channel)
    uint32_t fwdShiftRun = 0;                          // v0.10.0 phase 9: the forward depth's resolution shift
    ID3D11ShaderResourceView* fwdIdSrv = nullptr;      // v0.10.0 phase 9: the 1/2-size forward ids (fwdShiftRun 1)
    ID3D11ShaderResourceView* biasMaskSrv = nullptr;   // phase 49: the pass's glow bias mask (only with its own snapshot)
    if (depthTwin && depthTwin->valid && depthTwin->srv && depthTwin->w == m_fullW && depthTwin->h == m_fullH) {
        twinSrv = depthTwin->srv.Get();                // the pass's pre-clear snapshot
        stencilSrv = depthTwin->stencilSrv.Get();
        // v0.10.0 phase 9: a forward depth at 1/2^fwdShift of the scene (its own size = the scene's rounded up)
        const uint32_t fsh = depthTwin->fwdShift, fadd = (1u << fsh) - 1u;
        if (depthTwin->fwdValid && depthTwin->fwdSrv && depthTwin->fwdW == ((m_fullW + fadd) >> fsh) &&
            depthTwin->fwdH == ((m_fullH + fadd) >> fsh)) {
            fwdSrv = depthTwin->fwdSrv.Get();
            fwdShiftRun = fsh;
        }
        if (didRec && depthTwin->idValid && depthTwin->idSrv && depthTwin->idW == m_fullW && depthTwin->idH == m_fullH)
            didSrv = depthTwin->idSrv.Get();
        if (depthTwin->biasValid && depthTwin->biasSrv && depthTwin->biasW == m_fullW && depthTwin->biasH == m_fullH)
            biasMaskSrv = depthTwin->biasSrv.Get();     // phase 49
        // forward ids: the GREEN channel of a two-channel id target (full resolution) or the 1/2-size forward-id target
        if (didFwdRec && didSrv && fwdSrv && depthTwin->fwdIdValid &&
            (fwdShiftRun ? depthTwin->fwdIdSrv != nullptr : depthTwin->idTwoCh)) {
            didFwd = didFwdRec;
            if (fwdShiftRun) fwdIdSrv = depthTwin->fwdIdSrv.Get();
        }
    } else if (sceneDepth && EnsureOwnTwin(dev.Get())) {
        GpuPerfScope gp(ctx, GpuPerf::kSnap);
        ctx->CopyResource(m_depthTwin.Get(), sceneDepth);
        twinSrv = m_depthTwinSrv.Get();
        stencilSrv = m_depthTwinStencilSrv.Get();
    }
    // snapshot (+ r5 forward depth, v0.10.0 draw ids) consumed
    if (depthTwin) { depthTwin->valid = false; depthTwin->fwdValid = false; depthTwin->idValid = false; depthTwin->fwdIdValid = false; }
    if (depthTwin) depthTwin->biasValid = false;       // phase 49 (consumed like the snapshot)
    m_fwdSrvRun = fwdSrv;                              // v0.9.0 r5: the debug view below tints its pixels (no ref)
    if (!twinSrv) { saved.Restore(ctx); if (m_timing) GpuEnd(ctx, /*keep=*/false); return false; }
    const UINT keep = (UINT)-1;
    ID3D11ShaderResourceView*  nullSrv = nullptr;
    ID3D11UnorderedAccessView* nullUav = nullptr;

    // c. motion vectors: camera reprojection (per depth layer), or zeros.
    // v0.5.7: with MVs the reprojection pass also flattens the twin into m_depthR32 (one pass instead of two).
    // m_depthR32 is ALWAYS rewritten from this frame's twin before NGX: by the merged pass when Generate
    // returns true, otherwise by DepthConvert -- MV off (HOME), no `cand`, CameraMv init failed, or any
    // Generate failure (it only fails before dispatching anything, see motion_vectors.h).
    // GPU stamps: merged path -> stamp 2 right after stamp 1 (depth ~0 ms), "mv" = merged pass (+ the
    // fallback convert if Generate failed); old path -> depth = convert pass, mv = clear / commit only.
    bool mvDone = false;
    bool still = false;                                // v0.10.0 phase 17: still-camera fallback this frame (menu units)
    if (useMv && cand && m_cam.Init(dev.Get())) {
        if (m_timing) GpuMark(ctx, 2);                 // (merged) nothing between stamps 1 and 2
        CameraMv::FrameStats fs;
        // v0.10.0 phase 17: no candidate in this frame's record (not even initialised: no draw was sampled yet)
        const bool noCand = !cand->Ready() || cand->Count(0) + cand->Count(1) == 0;
        {
            CpuProf::Block cpbMv(CpuProf::kBMvGen);    // phase 31 CPU profiler
            m_cam.SetMvBias(mvBiasX, mvBiasY);         // phase 117: the kept rect move (0, 0 = none)
            mvDone = m_cam.Generate(ctx, m_w, m_h, m_rx, m_ry, m_fullW, m_fullH, *cand, twinSrv,
                                    m_depthR32Uav.Get(), m_mvUav.Get(), &fs, candBad, objs, objs ? stencilSrv : nullptr,
                                    fwdSrv, didRec, didSrv, didFwd, fwdShiftRun, fwdIdSrv);
        }
        if (!mvDone) { GpuPerfScope gp(ctx, GpuPerf::kConvert); DepthConvert(ctx, twinSrv); }   // Generate wrote nothing: depth must not stay stale
        // v0.10.0 phase 17 STILL-CAMERA FALLBACK (menu units, see SetMenuUnit): no candidates -> Generate either wrote
        // nothing (record not initialised: the MV texture is cleared to 0 below) or solved with 0 pairs (pass A writes
        // R = identity) -- both = a still camera. The history is kept. While the fallback is active a world miss with
        // candidates (no previous record to pair with yet) keeps it as well; a solve with pairs ends it.
        still = m_menuUnit && (noCand || (m_stillActive && (!mvDone || (fs.worldMiss && !fs.missHeld))));
        if (!still) {
            // No world pair = scene change / first frame / camera cut: history is unusable.
            // v0.6.1: a bad record (and the first good one after it) reuses the last good R: fs.worldMiss is false
            // there, so no reset is forced (an incomplete candidate record is not a camera cut).
            // v0.9.0 r9: nor a world miss that CameraMv answered with the last good camera R (fs.missHeld, within
            // mv_objects_hold frames in a row): round 7 had one per ~340 frames while driving, each a whole-picture
            // re-accumulation (aliasing / shimmer flash on trees and fences); only a miss beyond that budget resets.
            if (mvDone && fs.worldMiss && !fs.missHeld) reset = true;
            if (!mvDone) reset = true;
        }
    } else {
        { GpuPerfScope gp(ctx, GpuPerf::kConvert); DepthConvert(ctx, twinSrv); }
        if (m_timing) GpuMark(ctx, 2);                 // after depth convert
        if (m_cam.Ready() && cand)
            m_cam.Commit(ctx, *cand);       // keep the eye's candidate history rolling
    }
    if (!mvDone) {
        GpuPerfScope gp(ctx, GpuPerf::kConvert);
        const float zero[4] = { 0, 0, 0, 0 };
        ctx->ClearUnorderedAccessViewFloat(m_mvUav.Get(), zero);
    }
    if (!mvDone && (mvBiasX != 0.0f || mvBiasY != 0.0f)) reset = true;   // phase 117: a kept rect move needs its MVs (none = reset)
    m_stillActive = still;                             // v0.10.0 phase 17
    if (still) ++m_stillFrames;
    if (m_timing) GpuMark(ctx, 3);                     // after MV

    // c2. phase 49 glow bias mask: the pass's mask at the crop + last frame's glow pixels along the MVs (null = no mask)
    ID3D11ShaderResourceView* const biasNgx = BiasPrep(dev.Get(), ctx, biasMaskSrv, reset);

    // d. evaluate: injected viewport jitter, depth is reversed-Z
    DlaaFrameParams p;
    p.jitterX = jitterX;
    p.jitterY = jitterY;
    p.reset = reset;
    p.depthInverted = true;
    p.mvJittered = m_mvJittered;                       // phase 82: the game's projection jitter is in the reprojected MVs
    perfTok = GpuPerf::Begin(ctx, GpuPerf::kNgx);
    const bool ok = m_dlaa.Evaluate(ctx, m_colorInSrv.Get(), m_depthR32Srv.Get(),
                                    m_mvSrv.Get(), m_outUav.Get(), p, biasNgx);
    GpuPerf::End(ctx, perfTok);
    ++m_runSerial;                                     // v0.10.0 phase 7: this set evaluated (KindIdleRuns; a failed
    if (ok) m_lastRunSerial = m_runSerial;             // evaluate does not count as keeping its history going)
    if (m_timing) GpuMark(ctx, 4);                     // after NGX evaluate

    // d0. phase 81 OUTSIDE AA, in place (src/outside_aa.h): the CS reads the game's colour NOW -- before the copy-back below puts
    // the DLAA result into the rect -- and writes the unjittered (+ edge-smoothed) outside into the full-size scratch m_oaaTex.
    // RCAS's border blend then takes its raw side from there (Mode.yz = the rect origin, t1 = the scratch) and the 4 outer bands
    // are copied back next to the rect: the seam is mask * DLAA + (1 - mask) * outside AA. Upscale: Composite draws the bands
    // instead (OaaArm below). Not at area 100 (no crop), not after a failed evaluate (the frame stays untouched).
    // COST: one CS over the image (interior threads return at once) + the outer-band copies, GpuPerf "outside-aa".
    // phase 82: not with SetCompositeOut (nothing goes back into `tonemap`; outside the rect the game's own picture stays)
    const bool oaaIn = ok && m_crop && !m_up && !m_compOut && OaaInPlace(dev.Get(), ctx, tonemap, td.Format, jitterX, jitterY);

    // d1. v0.5.6 RCAS sharpen: m_out -> m_sharp (skipped entirely when sharpness is 0 / setup failed).
    // v0.5.7: strength is live; re-upload the constant buffer when it changed since this eye last wrote it.
    // v0.5.8: radius is live too, so re-upload when either the strength or the radius changed.
    // v0.6.4 DLAA area: with a crop the pass ALWAYS runs (also at sharpness 0: lobe 0 = NGX colour unchanged) and
    // blends into colorIn over the border (edges on the image border are not feathered). Whole image: the CB
    // carries feather/blend/edges = 0 and the pass is skipped at sharpness 0, exactly as before.
    // v0.7.0 upscale: m_out / m_sharp are output-sized, colorIn is not -> never blend here (the composite
    // feathers against the game's own stretched frame); the pass runs only for sharpening (skipped at 0).
    const float sharpNow  = m_noSharpen ? 0.0f : s_sharpness;   // v0.8.1: SetNoSharpen = as at sharpness 0
    const float radiusNow = s_sharpRadius;
    const bool  blend     = m_crop && !m_up && !m_compOut;   // phase 82: the composite feathers instead
    const float cbNow[kSharpCbFloats] = {
        sharpNow, radiusNow, blend ? (float)s_feather : 0.0f, blend ? 1.0f : 0.0f,
        (blend && m_rx > 0) ? 1.0f : 0.0f,                       // left edge inside the image
        (blend && m_ry > 0) ? 1.0f : 0.0f,                       // top
        (blend && m_rx + m_w < m_fullW) ? 1.0f : 0.0f,           // right
        (blend && m_ry + m_h < m_fullH) ? 1.0f : 0.0f,           // bottom
        m_hdr ? 1.0f : 0.0f,                                     // v0.8.0 Mode: HDR unit (compressed-value RCAS)
        oaaIn ? (float)m_rx : 0.0f, oaaIn ? (float)m_ry : 0.0f,  // phase 81: Orig = the outside-AA scratch at the rect origin
        s_sharpType == kSharpNis ? 1.0f : 0.0f,                  // phase 101: Mode.w = NIS sharpen
        (float)s_sharpHalo / 100.0f, s_sharpLuma ? 1.0f : 0.0f,  // phase 104: Rcas2.x halo limit, .y brightness-only
        0.0f, 0.0f };
    bool sharpOn = m_sharpRes && (sharpNow > 0.0f || blend);
    if (ok && sharpOn && (!m_sharpCbValid || memcmp(cbNow, m_sharpCbData, sizeof(cbNow)) != 0)) {
        D3D11_MAPPED_SUBRESOURCE mp{};
        if (SUCCEEDED(ctx->Map(m_sharpCb.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mp))) {
            memcpy(mp.pData, cbNow, sizeof(cbNow));
            ctx->Unmap(m_sharpCb.Get(), 0);
            memcpy(m_sharpCbData, cbNow, sizeof(cbNow));
            m_sharpCbValid = true;
        } else {
            sharpOn = false;                           // stale strength/radius in the CB: skip this frame, retry next
            static int warned = 0;
            if (warned++ < 5) LogErr("DLAA: RCAS constant buffer Map failed on eye %d -- frame not sharpened", m_eye);
        }
    }
    const bool sharpened = ok && sharpOn;
    m_lastMvDone = mvDone; m_lastReset = reset; m_lastSharpened = sharpened;   // v0.7.8 preview capture (log only)
    if (sharpened) {
        // UAVs first: NGX may have left m_out's UAV bound, and an SRV of a resource still bound as a UAV
        // would be silently nulled by the runtime. Clearing all 8 slots (CsState restores them) avoids that.
        ID3D11UnorderedAccessView* suav[8] = { m_sharpUav.Get() };
        const UINT skeep[8] = { (UINT)-1, (UINT)-1, (UINT)-1, (UINT)-1, (UINT)-1, (UINT)-1, (UINT)-1, (UINT)-1 };
        // v0.6.4: t1 = colorIn (border blend) only with a crop; whole image binds t0 alone as before.
        // phase 81: t1 = the outside-AA scratch when it ran this Run (full size; the CB's Mode.yz = the rect origin)
        ID3D11ShaderResourceView*  ssrv[2] = { m_outSrv.Get(), oaaIn ? m_oaaSrv.Get() : m_colorInSrv.Get() };
        const UINT                 nSrv = blend ? 2u : 1u;
        ID3D11ShaderResourceView*  snull[2] = {};
        ID3D11Buffer*              scb  = m_sharpCb.Get();          // b0 (CsState saves CB slots 0..13)
        ID3D11SamplerState*        ssmp = m_sharpSampler.Get();     // s0, bilinear clamp (CsState saves s0..15)
        ctx->CSSetShader(m_sharpCs.Get(), nullptr, 0);
        ctx->CSSetUnorderedAccessViews(0, 8, suav, skeep);
        ctx->CSSetShaderResources(0, nSrv, ssrv);
        ctx->CSSetConstantBuffers(0, 1, &scb);
        ctx->CSSetSamplers(0, 1, &ssmp);
        GpuPerfScope gp(ctx, GpuPerf::kRcas);
        ctx->Dispatch((m_ow + 7) / 8, (m_oh + 7) / 8, 1);   // v0.7.0: output rect (= m_w x m_h without upscale)
        ID3D11SamplerState* nullSmp = nullptr;
        ctx->CSSetShaderResources(0, nSrv, snull);
        ctx->CSSetUnorderedAccessViews(0, 1, &nullUav, &keep);
        ctx->CSSetSamplers(0, 1, &nullSmp);
    }
    // d1b. phase 100 MOTION BLUR (src/motion_blur.h): the result smeared along this Run's motion vectors into m_mbTex, which goes
    // back / is composited instead. Only on a unit the caller allows (the flat main view), with real motion vectors this frame,
    // not on a history reset (a camera cut: the vectors are not motion), not with the MV debug view.
    const bool blurred = ok && m_mbOk && s_mbPct > 0 && mvDone && !reset && !mvDebug &&
                         MbRun(dev.Get(), ctx, sharpened ? m_sharpSrv.Get() : m_outSrv.Get(),
                               m_hdr ? DXGI_FORMAT_R16G16B16A16_FLOAT : DXGI_FORMAT_R8G8B8A8_UNORM);
    if (m_timing) GpuMark(ctx, 5);                     // after sharpen (phase 100: + motion blur)

    if (ok) {
        ID3D11Texture2D* res = blurred ? m_mbTex.Get() : (sharpened ? m_sharp.Get() : m_out.Get());
        m_result = res;                                // v0.7.0: ResultTex() (self-test / snapshot)
        if (m_up || m_compOut) {
            // v0.7.0 upscale: nothing goes back into the tonemap; Composite() draws `res` into the eye RT after
            // the game's blit. Composite needs the SRV + its shaders; without them the result is dropped.
            // phase 82: the same for a native-size Run with SetCompositeOut (the game's TAA picture is the background)
            m_compSrc = blurred ? m_mbSrv.Get() : (sharpened ? m_sharpSrv.Get() : m_outSrv.Get());
            m_compPending = m_compSrc != nullptr && EnsureComposite(dev.Get());
            // phase 81: the outside is drawn by Composite (from the game's blit SRV0, before the DLSS result) -- arm it
            // phase 82: not with SetCompositeOut (the outside is the game's TAA picture: already anti-aliased, never re-shifted)
            if (m_compPending && m_crop && m_up && !m_compOut) OaaArm(dev.Get(), tonemap, jitterX, jitterY);
        } else {
            {
                // UNORM -> SRGB twin, bytes preserved. v0.6.4: crop -> into the rect only.
                GpuPerfScope gp(ctx, GpuPerf::kCopyOut);
                if (m_crop) ctx->CopySubresourceRegion(tonemap, 0, m_rx, m_ry, 0, res, 0, nullptr);
                else        ctx->CopyResource(tonemap, res);
            }
            if (oaaIn) OaaCopyBack(ctx, tonemap);       // phase 81: the 4 outer bands next to the rect
        }
        ++m_frames;
    } else if (m_evalFails++ < 20) {
        LogErr("DLAA: Evaluate failed (#%llu), game frame left untouched",
            (unsigned long long)m_evalFails);
    }
    // After copy-back (MV debug view below is not timed per stage). v0.7.0: with a pending composite, stamp 6
    // is taken by Composite() after our draw (stage "composite").
    if (m_timing && !m_compPending) GpuMark(ctx, 6);

    // d2. MV debug view: overwrite the blit source with the MV visualization.
    // v0.7.0 upscale: written into m_out (output-sized, scaled from the render-size MV / depth) and drawn by the
    // composite instead of the DLSS result (also when Evaluate failed).
    if (mvDebug && EnsureDebugCs(dev.Get())) {
        GpuPerfScope gp(ctx, GpuPerf::kDbgView);           // v0.10.0 phase 8
        // v0.6.0: t2 = solve buffer, b0 = CameraMv dims cbuffer (EgoPixelM) -- only when pass B ran this frame.
        // v0.9.0: t3 = stencil view, t4 = per-id R table (object ids) -- only while that frame had valid ids.
        const bool objDbg = mvDone && (m_cam.ObjMask() != 0 || m_cam.ObjDebugSlot() != 0);   // r2: + rejected (cyan)
        // v0.9.0 r5: t5 = the pass's forward depth (yellow) -- only when pass B merged it this frame (it needs b0 too).
        // v0.10.0: t6 = the draw ids, t7 = the per-draw R table -- only when pass B used them this frame (ObjInfo.z).
        // v0.10.0 phase 9: t8 = the 1/2-resolution forward ids (the dims cbuffer's FwdMode says how to read t5 / t8)
        ID3D11ShaderResourceView*  dsrv[9] = { m_mvSrv.Get(), m_depthR32Srv.Get(), mvDone ? m_cam.SolveSrv() : nullptr,
                                               objDbg ? m_cam.ObjStencilSrv() : nullptr, objDbg ? m_cam.ObjSlotSrv() : nullptr,
                                               mvDone ? m_fwdSrvRun : nullptr, mvDone ? m_cam.DidIdSrv() : nullptr,
                                               mvDone ? m_cam.DidRSrv() : nullptr, mvDone ? m_cam.FwdIdSrv() : nullptr };
        ID3D11Buffer*              dcb = mvDone ? m_cam.DimsCb() : nullptr;
        ID3D11UnorderedAccessView* duav = m_outUav.Get();
        ID3D11ShaderResourceView*  dnull[9] = {};
        ctx->CSSetShader(m_mvDbgCs.Get(), nullptr, 0);
        ctx->CSSetShaderResources(0, 9, dsrv);
        ctx->CSSetConstantBuffers(0, 1, &dcb);
        ctx->CSSetUnorderedAccessViews(0, 1, &duav, &keep);
        ctx->Dispatch((m_ow + 7) / 8, (m_oh + 7) / 8, 1);  // v0.7.0: output rect (= m_w x m_h without upscale)
        ctx->CSSetShaderResources(0, 9, dnull);
        ctx->CSSetUnorderedAccessViews(0, 1, &nullUav, &keep);
        if (m_up || m_compOut) {
            // v0.7.0: the composite draws the visualization; a failed Evaluate left stamp 6 already taken.
            m_result = m_out.Get();
            m_compSrc = m_outSrv.Get();
            if (!m_compPending && m_compSrc && EnsureComposite(dev.Get())) {
                m_compPending = true;
                if (m_timing) GpuEnd(ctx);             // stamp 6 was taken above: close this slot as before
            }
        } else if (m_crop) ctx->CopySubresourceRegion(tonemap, 0, m_rx, m_ry, 0, m_out.Get(), 0, nullptr);   // v0.6.4: rect only
        else        ctx->CopyResource(tonemap, m_out.Get());
    }

    // e. put the compute stage back exactly as the game had it
    saved.Restore(ctx);
    // v0.7.0: a pending composite keeps the timing slot open (Composite / CancelComposite close it).
    if (m_timing && !m_compPending) GpuEnd(ctx);
    if (building) {                                    // v0.7.8 build cost (CPU wall time on the render thread)
        static int buildLogs = 0;
        if (buildLogs++ < 40) {
            LARGE_INTEGER t{}, f{};
            QueryPerformanceCounter(&t);
            QueryPerformanceFrequency(&f);
            const double toMs = f.QuadPart > 0 ? 1000.0 / (double)f.QuadPart : 0.0;
            Log("DLAA: eye %d unit built in this Run: %.1f ms (textures + NGX feature %.1f ms, MV init + first eval %.1f ms), ok=%d",
                m_eye, (double)(t.QuadPart - runT0.QuadPart) * toMs, (double)(ensT1.QuadPart - runT0.QuadPart) * toMs,
                (double)(t.QuadPart - ensT1.QuadPart) * toMs, (int)ok);
        }
    }
    m_warmable = ok && !m_up;                          // v0.10.0 phase 7: Warm may borrow this pass's MV / depth
    return ok;
}

// v0.7.0: see scene_dlaa.h. Runs after the game's blit Draw (render thread, inside the caller's re-entrancy
// guard). Graphics state only; the compute stage is not touched. The game's OM binding (RT0 = eye RT) is used
// as is -- never rebound -- so nothing about the eye RT's bind flags / view formats matters here.
bool SceneDlaa::Composite(ID3D11DeviceContext* ctx, uint32_t vpX, uint32_t vpY, bool srgbDecode) {
    if (!m_compPending) return false;
    m_compPending = false;
    if (!m_compSrc || !m_compVs || !m_compPs || !m_compParamsSrv) { if (m_timing) GpuEnd(ctx, false); return false; }
    // v0.8.0 HDR unit: our texels are linear RGBA16F and RT0 is the game's float output target -- never an sRGB decode
    // (an HDR blit's SRV0 view is RGBA16F, so the caller passes false anyway; this only makes it explicit).
    if (m_hdr) srgbDecode = false;

    // Params: RT-space rect origin + size, feather (output px per axis), blend, sRGB decode, edge flags.
    // Feather: dlaa_area_feather is in render px; scaled per axis to output px (same image fraction as DLAA).
    // Edges: the rect edge is feathered only when it lies inside the output image (v0.6.4 rule).
    // phase 82: a native-size composite (SetCompositeOut) has no output size of its own: the output IS the render size
    const uint32_t ofw = m_up ? m_outFullW : m_fullW, ofh = m_up ? m_outFullH : m_fullH;
    const bool blend = m_crop;
    const float fx = blend ? (float)s_feather * (float)ofw / (float)m_fullW : 0.0f;
    const float fy = blend ? (float)s_feather * (float)ofh / (float)m_fullH : 0.0f;
    const float data[28] = {
        (float)(vpX + m_oxc), (float)(vpY + m_oyc), (float)m_ow, (float)m_oh,
        fx, fy, blend ? 1.0f : 0.0f, srgbDecode ? 1.0f : 0.0f,
        (blend && m_oxc > 0) ? 1.0f : 0.0f,                       // left edge inside the image
        (blend && m_oyc > 0) ? 1.0f : 0.0f,                       // top
        (blend && m_oxc + m_ow < ofw) ? 1.0f : 0.0f,              // right
        (blend && m_oyc + m_oh < ofh) ? 1.0f : 0.0f,              // bottom
        m_mixShare,                                               // phase 82: the mod's share (1 = as before)
        m_mixSplit ? GameTaa::SplitXc((float)vpX, (float)ofw, m_splitPct, m_cu) : -1.0f,   //   split column (RT px; VR: from the optical centre) / none
        m_mixRight, 0.0f,                                         //   the share right of it; (the line + labels: DrawSplitOverlay)
        0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
    if (!m_compDataValid || memcmp(data, m_compData, sizeof(data)) != 0) {
        D3D11_MAPPED_SUBRESOURCE mp{};
        if (FAILED(ctx->Map(m_compParams.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mp))) {
            static int warned = 0;
            if (warned++ < 5) LogErr("DLAA: composite params Map failed on eye %d -- frame keeps the game's stretch", m_eye);
            if (m_timing) GpuEnd(ctx, false);
            return false;
        }
        memcpy(mp.pData, data, sizeof(data));
        ctx->Unmap(m_compParams.Get(), 0);
        memcpy(m_compData, data, sizeof(data));
        m_compDataValid = true;
    }

    if (m_timing && m_qCur >= 0) {                     // composite stage starts here (after the game's blit)
        GpuQ& q = m_q[m_qCur];
        ctx->End(q.tc.Get());
        q.split = true;
    }

    GfxState saved;
    saved.Save(ctx);

    // phase 81 OUTSIDE AA (upscale): the bands outside the rect's interior first, alpha 1, from the game's blit SRV0 (saved.psSrv[0],
    // the texture Run was handed, its view = the game's own decode); the DLSS draw below blends over them with the feather.
    if (m_oaaArmed) {
        const bool oe[4] = { m_oxc > 0, m_oyc > 0, m_oxc + m_ow < m_outFullW, m_oyc + m_oh < m_outFullH };
        OaaDrawBands(ctx, saved.psSrv[0], vpX, vpY, fx, fy, oe);
    }

    D3D11_VIEWPORT vp{};
    vp.TopLeftX = (float)(vpX + m_oxc);
    vp.TopLeftY = (float)(vpY + m_oyc);
    vp.Width    = (float)m_ow;
    vp.Height   = (float)m_oh;
    vp.MinDepth = 0.0f;
    vp.MaxDepth = 1.0f;
    ID3D11ShaderResourceView* srv[2] = { m_compSrc, m_compParamsSrv.Get() };
    const FLOAT blendFactor[4] = { 0.0f, 0.0f, 0.0f, 0.0f };   // unused (no BLEND_FACTOR in the state)

    ctx->IASetInputLayout(nullptr);
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    ctx->VSSetShader(m_compVs.Get(), nullptr, 0);
    ctx->HSSetShader(nullptr, nullptr, 0);
    ctx->DSSetShader(nullptr, nullptr, 0);
    ctx->GSSetShader(nullptr, nullptr, 0);
    ctx->PSSetShader(m_compPs.Get(), nullptr, 0);
    ctx->PSSetShaderResources(0, 2, srv);
    ctx->RSSetState(m_compRs.Get());
    ctx->RSSetViewports(1, &vp);                       // (hooked: passes straight through inside the guard)
    ctx->OMSetBlendState(m_compBlend.Get(), blendFactor, 0xffffffffu);
    ctx->OMSetDepthStencilState(m_compDss.Get(), 0);
    const int pq = GpuPerf::Begin(ctx, GpuPerf::kCopyOut);   // v0.10.0 phase 8: the upscale composite = the copy-back stage
    ctx->Draw(3, 0);                                   // (hooked: passes straight through inside the guard)
    GpuPerf::End(ctx, pq);

    saved.Restore(ctx);

    if (m_timing && m_qCur >= 0) { GpuMark(ctx, kStamps - 1); GpuEnd(ctx); }   // stage "composite" ends
    static bool logged[2] = {};
    const int le = m_eye == 1 ? 1 : 0;
    if (!logged[le]) {
        logged[le] = true;
        Log("DLAA upscale composite: eye %d first draw -- %ux%u at RT (%u,%u), feather %.1f x %.1f px%s, sRGB decode %d%s",
            m_eye, m_ow, m_oh, vpX + m_oxc, vpY + m_oyc, (double)fx, (double)fy, blend ? "" : " (area 100: alpha 1)",
            (int)srgbDecode, m_hdr ? " (HDR: linear RGBA16F into the game's float output target)" : "");
    }
    return true;
}

// phase 82: the split line + labels alone over the bound RT0 (the HDR path: after the game's tonemap, into its 8-bit target), viewport
// (x0, y0, w, h). Needs the composite shaders (a composite ran before). Inside the caller's re-entrancy guard.
bool SceneDlaa::DrawSplitOverlay(ID3D11DeviceContext* ctx, uint32_t x0, uint32_t y0, uint32_t w, uint32_t h, int pct,
                                 const char* left, const char* right) {
    // (the column: the same rule as the composite's cut -- pct from this unit's optical centre m_cu; 0.5 in flat)
    if (!w || !h) return false;
    {
        Microsoft::WRL::ComPtr<ID3D11Device> dev;
        ctx->GetDevice(&dev);
        if (!dev || !EnsureComposite(dev.Get())) return false;
    }
    const GameTaa::Label ll = GameTaa::PackLabel(left), lr = GameTaa::PackLabel(right);
    const float cell = LabelCell(h);
    const float data[28] = { (float)x0, (float)y0, (float)w, (float)h, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                             0.0f, GameTaa::SplitXc((float)x0, (float)w, pct, m_cu), GameTaa::SplitLineWidth(h), 1.0f,
                             cell, (float)y0 + 3.0f * cell, (float)ll.n, (float)lr.n,
                             (float)ll.p[0], (float)ll.p[1], (float)ll.p[2], 0.0f, (float)lr.p[0], (float)lr.p[1], (float)lr.p[2], 0.0f };
    if (!m_compDataValid || memcmp(data, m_compData, sizeof(data)) != 0) {
        D3D11_MAPPED_SUBRESOURCE mp{};
        if (FAILED(ctx->Map(m_compParams.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mp))) return false;
        memcpy(mp.pData, data, sizeof(data));
        ctx->Unmap(m_compParams.Get(), 0);
        memcpy(m_compData, data, sizeof(data));
        m_compDataValid = true;
    }
    GfxState saved;
    saved.Save(ctx);
    D3D11_VIEWPORT vp{ (float)x0, (float)y0, (float)w, (float)h, 0.0f, 1.0f };
    ID3D11ShaderResourceView* srv[2] = { nullptr, m_compParamsSrv.Get() };
    const FLOAT bf[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
    ctx->IASetInputLayout(nullptr);
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    ctx->VSSetShader(m_compVs.Get(), nullptr, 0);
    ctx->HSSetShader(nullptr, nullptr, 0);
    ctx->DSSetShader(nullptr, nullptr, 0);
    ctx->GSSetShader(nullptr, nullptr, 0);
    ctx->PSSetShader(m_compPs.Get(), nullptr, 0);
    ctx->PSSetShaderResources(0, 2, srv);
    ctx->RSSetState(m_compRs.Get());
    ctx->RSSetViewports(1, &vp);
    ctx->OMSetBlendState(m_compBlend.Get(), bf, 0xffffffffu);
    ctx->OMSetDepthStencilState(m_compDss.Get(), 0);
    ctx->Draw(3, 0);
    saved.Restore(ctx);
    return true;
}

// phase 82: the pending composite into `dst` (the game's tonemap INPUT on the HDR path) through our own RTV -- see scene_dlaa.h.
bool SceneDlaa::CompositeInto(ID3D11DeviceContext* ctx, ID3D11Texture2D* dst) {
    if (!m_compPending) return false;
    if (!dst) { CancelComposite(ctx); return false; }
    if (dst != m_intoTex || !m_intoRtv) {
        m_intoRtv.Reset();
        m_intoTex = nullptr;
        Microsoft::WRL::ComPtr<ID3D11Device> dev;
        ctx->GetDevice(&dev);
        D3D11_TEXTURE2D_DESC dd{};
        dst->GetDesc(&dd);
        // phase 90c: an LDR target (the game's blit source, VR test 2026-11-01) -- a TYPELESS one gets an _SRGB view, so like the
        // post-blit composite the mix blends in linear: the composite decodes its bytes and the RTV re-encodes them
        D3D11_RENDER_TARGET_VIEW_DESC rd{};
        rd.Format = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB; rd.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2D; rd.Texture2D.MipSlice = 0;
        const bool typeless = dd.Format == DXGI_FORMAT_R8G8B8A8_TYPELESS;
        const HRESULT hr = dev ? dev->CreateRenderTargetView(dst, typeless ? &rd : nullptr, &m_intoRtv) : E_FAIL;
        if (FAILED(hr) || !m_intoRtv) {
            static int warned = 0;
            if (warned++ < 3)
                LogErr("DLAA (phase 82): no render target view on the game's tonemap input (%ux%u fmt=%d, bind 0x%x) hr=0x%lx -- the "
                    "mix is not drawn this frame", dd.Width, dd.Height, (int)dd.Format, dd.BindFlags, hr);
            m_intoRtv.Reset();
            CancelComposite(ctx);
            return false;
        }
        m_intoTex = dst;
        m_intoSrgb = typeless || dd.Format == DXGI_FORMAT_R8G8B8A8_UNORM_SRGB || dd.Format == DXGI_FORMAT_B8G8R8A8_UNORM_SRGB;
    }
    ID3D11RenderTargetView*   rtv[D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT] = {};
    ID3D11DepthStencilView*   dsv = nullptr;
    ID3D11ShaderResourceView* srv[8] = {};
    ctx->OMGetRenderTargets(D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT, rtv, &dsv);
    ctx->PSGetShaderResources(0, 8, srv);                // before our bind: binding dst as a target unbinds it as an input
    ID3D11RenderTargetView* ours = m_intoRtv.Get();
    ctx->OMSetRenderTargets(1, &ours, nullptr);
    const bool ok = Composite(ctx, 0, 0, m_intoSrgb);
    ctx->OMSetRenderTargets(D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT, rtv, dsv);
    ctx->PSSetShaderResources(0, 8, srv);
    for (auto*& r : rtv) if (r) { r->Release(); r = nullptr; }
    if (dsv) dsv->Release();
    for (auto*& s : srv) if (s) { s->Release(); s = nullptr; }
    return ok;
}

void SceneDlaa::CancelComposite(ID3D11DeviceContext* ctx) {
    m_oaaArmed = false;                                // phase 81: no composite, no outside bands either
    if (!m_compPending) return;
    m_compPending = false;
    if (m_timing) GpuEnd(ctx, /*keep=*/false);
}

// ---- phase 81 OUTSIDE AA (see scene_dlaa.h and src/outside_aa.h) -------------------------------------------------------------
static_assert(OutsideAa::kParamFloats == 20, "SceneDlaa::m_oaaData holds OutsideAa::kParamFloats floats");

bool SceneDlaa::OaaCommon(ID3D11Device* dev) {
    if (m_oaaParamsSrv && m_oaaSampler) return true;
    if (m_oaaCommonTried) return false;
    m_oaaCommonTried = true;
    HRESULT hr;
    D3D11_BUFFER_DESC pb{};
    pb.ByteWidth = sizeof(m_oaaData);
    pb.Usage = D3D11_USAGE_DYNAMIC;
    pb.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    pb.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    if (FAILED(hr = dev->CreateBuffer(&pb, nullptr, &m_oaaParams))) {
        LogErr("outside AA (phase 81): params buffer hr=0x%lx", hr); return false;
    }
    D3D11_SHADER_RESOURCE_VIEW_DESC sd{};
    sd.Format = DXGI_FORMAT_R32G32B32A32_FLOAT;
    sd.ViewDimension = D3D11_SRV_DIMENSION_BUFFER;
    sd.Buffer.FirstElement = 0;
    sd.Buffer.NumElements = (UINT)(sizeof(m_oaaData) / 16);
    if (FAILED(hr = dev->CreateShaderResourceView(m_oaaParams.Get(), &sd, &m_oaaParamsSrv))) {
        LogErr("outside AA (phase 81): params SRV hr=0x%lx", hr); return false;
    }
    D3D11_SAMPLER_DESC smp{};
    smp.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    smp.AddressU = smp.AddressV = smp.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    smp.ComparisonFunc = D3D11_COMPARISON_NEVER;
    smp.MinLOD = 0.0f; smp.MaxLOD = D3D11_FLOAT32_MAX;
    if (FAILED(hr = dev->CreateSamplerState(&smp, &m_oaaSampler))) {
        LogErr("outside AA (phase 81): sampler hr=0x%lx", hr); return false;
    }
    m_oaaDataValid = false;
    return true;
}

bool SceneDlaa::OaaUpload(ID3D11DeviceContext* ctx, const float* p) {
    if (m_oaaDataValid && memcmp(p, m_oaaData, sizeof(m_oaaData)) == 0) return true;
    D3D11_MAPPED_SUBRESOURCE mp{};
    if (FAILED(ctx->Map(m_oaaParams.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mp))) {
        static int warned = 0;
        if (warned++ < 5) LogErr("outside AA (phase 81): params Map failed on eye %d -- outside left raw this frame", m_eye);
        return false;
    }
    memcpy(mp.pData, p, sizeof(m_oaaData));
    ctx->Unmap(m_oaaParams.Get(), 0);
    memcpy(m_oaaData, p, sizeof(m_oaaData));
    m_oaaDataValid = true;
    return true;
}

// phase 93: the visibility mask of this eye's OpenXR view (scene_dlaa.h SetVisibleMask)
void SceneDlaa::SetVisibleMask(const float* t, uint32_t tris, uint64_t key) {
    if (!t || !tris || !key) {
        if (m_visKey) { m_visKey = 0; m_clipInN[0] = m_clipInN[1] = -1; }
        return;
    }
    if (key == m_visKey) return;
    m_visTri.assign(t, t + 6 * (size_t)tris);
    m_visTris = tris;
    m_visKey = key;
    m_visBuiltKey = 0;
    m_clipInN[0] = m_clipInN[1] = -1;
}

// phase 93: the bands clipped to the visible area (outside_aa.h SplitClip). No mask: the bands themselves (picture as before).
// The per-row table is built once per (mask, image size) -- one pass over the rows x triangles (~1-3 ms at 2900 rows, logged);
// the clip itself is cached per caller and recomputed only when its bands move (the rect follows dlaa_area / the optical centre).
int SceneDlaa::OaaClip(int which, uint32_t w, uint32_t h, const OutsideAa::Box* b, int n, OutsideAa::Box* out) {
    which &= 1;
    if (!m_visKey) {
        for (int i = 0; i < n; ++i) out[i] = b[i];
        return n;
    }
    // phase 93 review: keyed on the size the rows were BUILT for (a failed build leaves m_vis empty = w 0, which re-ran this every blit)
    if (m_visBuiltKey != m_visKey || m_visBuiltW != w || m_visBuiltH != h) {
        {
            LARGE_INTEGER t0{}, t1{}, fq{};
            QueryPerformanceCounter(&t0);
            const bool ok = OutsideAa::BuildVisRows(m_visTri.data(), m_visTris, w, h, OutsideAa::kClipMarginPx, &m_vis);
            QueryPerformanceCounter(&t1);
            QueryPerformanceFrequency(&fq);
            m_visBuiltKey = m_visKey;
            m_visBuiltW = w; m_visBuiltH = h;
            m_visBuildFailed = !ok;
            if (!ok) m_vis = OutsideAa::VisRows();
            Log("outside AA (phase 93): eye %d visibility clip %s for %ux%u -- %u of %u rows show something, %u hidden triangles, "
                "%u px margin (built in %.2f ms)", m_eye, ok ? "ready" : "NOT usable (bands drawn whole)", w, h, m_vis.visRows, h,
                m_visTris, (unsigned)OutsideAa::kClipMarginPx,
                fq.QuadPart ? (double)(t1.QuadPart - t0.QuadPart) * 1000.0 / (double)fq.QuadPart : 0.0);
        }
        m_clipInN[0] = m_clipInN[1] = -1;
    }
    if (m_clipInN[which] != n || m_clipInW[which] != w || m_clipInH[which] != h ||
        memcmp(m_clipIn[which], b, sizeof(OutsideAa::Box) * (size_t)n) != 0) {
        m_clipInN[which] = n; m_clipInW[which] = w; m_clipInH[which] = h;
        memcpy(m_clipIn[which], b, sizeof(OutsideAa::Box) * (size_t)n);
        m_clipArea[which] = m_clipKept[which] = 0;
        m_clipOutN[which] = OutsideAa::SplitClip(m_vis, b, n, m_clipOut[which], &m_clipArea[which], &m_clipKept[which]);
    }
    const int m = m_clipOutN[which];
    for (int i = 0; i < m; ++i) out[i] = m_clipOut[which][i];
    if (which == 0) {                                    // the log: the computed / drawn bands only
        m_oaaAreaWin += m_clipArea[0];
        m_oaaKeptWin += m_clipKept[0];
        if (++m_oaaClipRuns >= 600) {
            LogDbg("outside AA (phase 93): eye %d visible-area clip -- %.1f %% of the band pixels skipped over the last %llu runs "
                "(%.2f of %.2f Mpx per run kept, %d boxes; the lens corners the headset never shows)", m_eye,
                m_oaaAreaWin ? 100.0 * (double)(m_oaaAreaWin - m_oaaKeptWin) / (double)m_oaaAreaWin : 0.0,
                (unsigned long long)m_oaaClipRuns, (double)m_oaaKeptWin / (double)m_oaaClipRuns / 1.0e6,
                (double)m_oaaAreaWin / (double)m_oaaClipRuns / 1.0e6, m);
            m_oaaAreaWin = m_oaaKeptWin = m_oaaClipRuns = 0;
        }
    }
    return m;
}

void SceneDlaa::OaaFirstLog(const char* what, uint32_t bands, int luma, float sx, float sy) {
    const bool up = m_up;
    Log("outside AA (phase 81): eye %d first outside-AA draw (%s) -- outside_aa=%d (%s), rect (%u,%u) %ux%u of %ux%u %s px, %u "
        "band(s) around it, shift (%+.4f, %+.4f) render px (= NGX jitter x jitter sign %+d / %+d), source %s",
        m_eye, what, s_oaaMode, s_oaaMode >= 2 ? "unjitter + edge AA" : "unjitter", up ? m_oxc : m_rx, up ? m_oyc : m_ry,
        up ? m_ow : m_w, up ? m_oh : m_h, up ? m_outFullW : m_fullW, up ? m_outFullH : m_fullH, up ? "output" : "render", bands,
        (double)sx, (double)sy, s_oaaSignX, s_oaaSignY,
        luma == 2 ? "RGBA16F (HDR, compressed luma)" : (luma == 1 ? "R8G8B8A8 _SRGB view (linear, sqrt luma)" : "R8G8B8A8 encoded"));
}

bool SceneDlaa::OaaInPlace(ID3D11Device* dev, ID3D11DeviceContext* ctx, ID3D11Texture2D* tonemap, DXGI_FORMAT fmt, float jitterX,
                           float jitterY) {
    // off, or the jitter is off / held (inject.cpp hands (0, 0) then: the raw frame does not move, nothing to undo)
    if (s_oaaMode <= 0 || (jitterX == 0.0f && jitterY == 0.0f)) return false;
    if (!m_oaaCs) {
        if (m_oaaCsTried || !ShaderCache::Ready(ShaderCache::kOutsideAaCs)) return false;   // not compiled yet: next Run
        m_oaaCsTried = true;
        size_t sz = 0;
        const void* code = ShaderCache::Code(ShaderCache::kOutsideAaCs, &sz);
        HRESULT hr = E_FAIL;
        if (!code || FAILED(hr = dev->CreateComputeShader(code, sz, nullptr, &m_oaaCs))) {
            LogErr("outside AA (phase 81): CS unavailable on eye %d (hr=0x%lx) %s -- outside left raw", m_eye, hr,
                ShaderCache::Error(ShaderCache::kOutsideAaCs));
            return false;
        }
    }
    if (!OaaCommon(dev)) return false;
    // The colour must not be bound for OUTPUT right now: the runtime would null our SRV of it (a black outside). The blit-stage
    // units read it as the blit's SRV0 (fine); a caller holding it as a render target is skipped (counted, logged once).
    {
        ID3D11RenderTargetView* rtv[D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT] = {};
        ctx->OMGetRenderTargets(D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT, rtv, nullptr);
        bool bound = false;
        for (ID3D11RenderTargetView* v : rtv) {
            if (!v) continue;
            ID3D11Resource* r = nullptr;
            v->GetResource(&r);
            if (r && (void*)r == (void*)tonemap) bound = true;
            if (r) r->Release();
            v->Release();
        }
        if (bound) {
            if (m_oaaSkipBound++ == 0)
                LogWarn("outside AA (phase 81): eye %d colour texture is bound as a render target at its DLAA Run -- outside left "
                        "raw for this unit while that lasts", m_eye);
            return false;
        }
    }
    // SRV of the game's colour, cached per texture. TYPELESS / UNORM: the encoded bytes (like colorIn, copy-compatible); an
    // _SRGB-only texture: its _SRGB view (linear) and the CS re-encodes; RGBA16F: as is.
    if (m_oaaSrcTex != tonemap || !m_oaaSrcSrv) {
        m_oaaSrcSrv.Reset();
        m_oaaSrcTex = nullptr;
        D3D11_TEXTURE2D_DESC td{};
        tonemap->GetDesc(&td);
        D3D11_SHADER_RESOURCE_VIEW_DESC sd{};
        sd.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
        sd.Texture2D.MostDetailedMip = 0;
        sd.Texture2D.MipLevels = 1;
        int luma = 0;
        bool enc = false;
        if (fmt == DXGI_FORMAT_R16G16B16A16_FLOAT)       { sd.Format = fmt; luma = 2; }
        else if (fmt == DXGI_FORMAT_R8G8B8A8_UNORM_SRGB) { sd.Format = fmt; luma = 1; enc = true; }
        else                                             { sd.Format = DXGI_FORMAT_R8G8B8A8_UNORM; }
        HRESULT hr = E_INVALIDARG;
        if (!(td.BindFlags & D3D11_BIND_SHADER_RESOURCE) || td.ArraySize != 1 || td.SampleDesc.Count != 1 ||
            FAILED(hr = dev->CreateShaderResourceView(tonemap, &sd, &m_oaaSrcSrv))) {
            m_oaaSrcSrv.Reset();
            if (m_oaaSkipSrc++ == 0)
                LogWarn("outside AA (phase 81): eye %d cannot read its colour texture (%ux%u fmt=%d bind=0x%x array=%u samples=%u, "
                        "hr=0x%lx) -- outside left raw", m_eye, td.Width, td.Height, (int)td.Format, td.BindFlags, td.ArraySize,
                        td.SampleDesc.Count, hr);
            return false;
        }
        m_oaaSrcTex = tonemap;
        m_oaaSrcLuma = luma;
        m_oaaSrcEncode = enc;
    }
    // The full-size scratch (the unit's colour format: 4 B/px LDR, 8 B/px HDR = 92 / 185 MB at 4136x5848). Its interior is never
    // written or read; only the bands and the inner feather band (RCAS's raw side) are.
    const DXGI_FORMAT sf = m_hdr ? DXGI_FORMAT_R16G16B16A16_FLOAT : DXGI_FORMAT_R8G8B8A8_UNORM;
    if (!m_oaaTex || m_oaaW != m_fullW || m_oaaH != m_fullH || m_oaaFmt != sf) {
        if (m_oaaTexFailed && m_oaaW == m_fullW && m_oaaH == m_fullH && m_oaaFmt == sf) return false;
        m_oaaTex.Reset(); m_oaaUav.Reset(); m_oaaSrv.Reset();
        m_oaaW = m_fullW; m_oaaH = m_fullH; m_oaaFmt = sf; m_oaaTexFailed = false;
        HRESULT hr;
        if (FAILED(hr = MakeTex(dev, m_fullW, m_fullH, sf, D3D11_BIND_UNORDERED_ACCESS | D3D11_BIND_SHADER_RESOURCE, &m_oaaTex)) ||
            FAILED(hr = dev->CreateUnorderedAccessView(m_oaaTex.Get(), nullptr, &m_oaaUav)) ||
            FAILED(hr = dev->CreateShaderResourceView(m_oaaTex.Get(), nullptr, &m_oaaSrv))) {
            m_oaaTex.Reset(); m_oaaUav.Reset(); m_oaaSrv.Reset();
            m_oaaTexFailed = true;
            LogErr("outside AA (phase 81): eye %d scratch %ux%u create hr=0x%lx -- outside left raw at this size", m_eye, m_fullW,
                m_fullH, hr);
            return false;
        }
        Log("outside AA (phase 81): eye %d in-place scratch %ux%u %s created (%.0f MB)", m_eye, m_fullW, m_fullH,
            m_hdr ? "RGBA16F" : "RGBA8", (double)m_fullW * (double)m_fullH * (m_hdr ? 8.0 : 4.0) / (1024.0 * 1024.0));
        // phase 93: zeroed once -- with the visibility clip, scratch pixels in the hidden lens corners are never computed, yet the
        // copy-back's clipped boxes and RCAS's feather read can still reach some of them: they must hold finite values (never shown)
        const FLOAT zero[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
        ctx->ClearUnorderedAccessViewFloat(m_oaaUav.Get(), zero);
    }
    // Params. The feather is the one RCAS blends with -- only when its resources exist (m_sharpRes); else the copy-back is a hard
    // edge and the interior is the whole rect.
    const bool edges[4] = { m_rx > 0, m_ry > 0, m_rx + m_w < m_fullW, m_ry + m_h < m_fullH };
    const float f = m_sharpRes ? (float)s_feather : 0.0f;
    const OutsideAa::Box rect{ (int32_t)m_rx, (int32_t)m_ry, (int32_t)(m_rx + m_w), (int32_t)(m_ry + m_h) };
    const OutsideAa::Box in = OutsideAa::Interior(rect, f, f, edges);
    const float sx = OutsideAa::ShiftFromNgx(jitterX, s_oaaSignX), sy = OutsideAa::ShiftFromNgx(jitterY, s_oaaSignY);
    float p[OutsideAa::kParamFloats];
    OutsideAa::FillParams(p, in, m_fullW, m_fullH, m_fullW, m_fullH, sx, sy, s_oaaMode, m_oaaSrcLuma, m_oaaSrcEncode, 0.0f, 0.0f);
    // phase 93: only the bands' visible part is computed -- one dispatch over the union box of the clipped bands (Params[4].zw =
    // its origin). Without a mask: the whole image from (0, 0) as before (the CS skips the interior itself).
    UINT gx = (m_fullW + 7) / 8, gy = (m_fullH + 7) / 8;
    if (m_visKey) {
        OutsideAa::Box bands[4], clip[4 * OutsideAa::kClipStrips];
        const int nb = OutsideAa::Bands(m_fullW, m_fullH, in, bands);
        const int nc = OaaClip(0, m_fullW, m_fullH, bands, nb, clip);
        const OutsideAa::Box u = OutsideAa::UnionBox(clip, nc);
        if (OutsideAa::Empty(u)) { gx = gy = 0; }
        else {
            p[18] = (float)u.x0; p[19] = (float)u.y0;
            gx = (UINT)(u.x1 - u.x0 + 7) / 8; gy = (UINT)(u.y1 - u.y0 + 7) / 8;
        }
    }
    if (!OaaUpload(ctx, p)) return false;
    // UAVs first (all 8 slots: NGX may have left one bound; CsState restores the game's), then the SRVs -- as the RCAS pass does
    ID3D11UnorderedAccessView* uav[8] = { m_oaaUav.Get() };
    const UINT keep[8] = { (UINT)-1, (UINT)-1, (UINT)-1, (UINT)-1, (UINT)-1, (UINT)-1, (UINT)-1, (UINT)-1 };
    ID3D11ShaderResourceView* srv[2] = { m_oaaSrcSrv.Get(), m_oaaParamsSrv.Get() };
    ID3D11SamplerState* smp = m_oaaSampler.Get();
    ctx->CSSetShader(m_oaaCs.Get(), nullptr, 0);
    ctx->CSSetUnorderedAccessViews(0, 8, uav, keep);
    ctx->CSSetShaderResources(0, 2, srv);
    ctx->CSSetSamplers(0, 1, &smp);
    if (gx && gy) {
        GpuPerfScope gp(ctx, GpuPerf::kOutsideAa);
        ctx->Dispatch(gx, gy, 1);
    }
    ID3D11ShaderResourceView* ns[2] = {};
    ID3D11UnorderedAccessView* nu = nullptr;
    ID3D11SamplerState* nsmp = nullptr;
    ctx->CSSetShaderResources(0, 2, ns);                 // (the colour is written by the copy-back next: never left bound)
    ctx->CSSetUnorderedAccessViews(0, 1, &nu, keep);
    ctx->CSSetSamplers(0, 1, &nsmp);
    ++m_oaaRuns;
    if (!m_oaaLogged[0]) {
        m_oaaLogged[0] = true;
        OutsideAa::Box b[4];
        OaaFirstLog("in place", (uint32_t)OutsideAa::OuterBands(m_fullW, m_fullH, rect, b), m_oaaSrcLuma, sx, sy);
    }
    return true;
}

void SceneDlaa::OaaCopyBack(ID3D11DeviceContext* ctx, ID3D11Texture2D* tonemap) {
    const OutsideAa::Box rect{ (int32_t)m_rx, (int32_t)m_ry, (int32_t)(m_rx + m_w), (int32_t)(m_ry + m_h) };
    OutsideAa::Box ob[4], b[4 * OutsideAa::kClipStrips];
    const int nob = OutsideAa::OuterBands(m_fullW, m_fullH, rect, ob);
    const int n = OaaClip(1, m_fullW, m_fullH, ob, nob, b);   // phase 93: the visible part only (no mask: the 4 bands)
    GpuPerfScope gp(ctx, GpuPerf::kOutsideAa);
    for (int i = 0; i < n; ++i) {
        const D3D11_BOX box{ (UINT)b[i].x0, (UINT)b[i].y0, 0, (UINT)b[i].x1, (UINT)b[i].y1, 1 };
        ctx->CopySubresourceRegion(tonemap, 0, (UINT)b[i].x0, (UINT)b[i].y0, 0, m_oaaTex.Get(), 0, &box);   // bytes preserved
    }
}

void SceneDlaa::OaaArm(ID3D11Device* dev, ID3D11Texture2D* tonemap, float jitterX, float jitterY) {
    m_oaaArmed = false;
    if (s_oaaMode <= 0 || (jitterX == 0.0f && jitterY == 0.0f)) return;
    if (!m_oaaPs) {
        if (m_oaaPsTried || !ShaderCache::Ready(ShaderCache::kOutsideAaPs)) return;
        m_oaaPsTried = true;
        size_t sz = 0;
        const void* code = ShaderCache::Code(ShaderCache::kOutsideAaPs, &sz);
        HRESULT hr = E_FAIL;
        if (!code || FAILED(hr = dev->CreatePixelShader(code, sz, nullptr, &m_oaaPs))) {
            LogErr("outside AA (phase 81): PS unavailable on eye %d (hr=0x%lx) %s -- outside left as the game's stretch", m_eye, hr,
                ShaderCache::Error(ShaderCache::kOutsideAaPs));
            return;
        }
    }
    if (!OaaCommon(dev)) return;
    m_oaaRunTex = tonemap;                               // identity only: Composite checks the blit's SRV0 against it
    m_oaaSx = OutsideAa::ShiftFromNgx(jitterX, s_oaaSignX);   // RENDER px (FillParams turns it into render uv)
    m_oaaSy = OutsideAa::ShiftFromNgx(jitterY, s_oaaSignY);
    m_oaaArmed = true;
}

// Inside Composite (after its GfxState save, before its own draw): one Draw(3) per band, viewport = the band in RT space. The
// composite's VS / blend (alpha 1 = replace, RGB only) / rasterizer / depth state are reused; PS sampler 0 is saved here (GfxState
// does not save samplers: the composite itself only Loads). PS SRV 0..1, viewports, shaders: GfxState restores them.
void SceneDlaa::OaaDrawBands(ID3D11DeviceContext* ctx, ID3D11ShaderResourceView* gameSrv0, uint32_t vpX, uint32_t vpY, float fx,
                             float fy, const bool edges[4]) {
    m_oaaArmed = false;
    ID3D11Resource* r = nullptr;
    if (gameSrv0) gameSrv0->GetResource(&r);
    const bool same = r && (void*)r == (void*)m_oaaRunTex;
    if (r) r->Release();
    if (!same) {
        if (m_oaaSkipSrc++ == 0)
            LogWarn("outside AA (phase 81): eye %d the blit's SRV0 is not the texture DLSS ran on -- outside left as the game's "
                    "stretch (logged once)", m_eye);
        return;
    }
    D3D11_SHADER_RESOURCE_VIEW_DESC sd{};
    gameSrv0->GetDesc(&sd);
    const bool srgb = sd.Format == DXGI_FORMAT_R8G8B8A8_UNORM_SRGB || sd.Format == DXGI_FORMAT_B8G8R8A8_UNORM_SRGB;
    const int luma = m_hdr ? 2 : (srgb ? 1 : 0);
    const OutsideAa::Box rect{ (int32_t)m_oxc, (int32_t)m_oyc, (int32_t)(m_oxc + m_ow), (int32_t)(m_oyc + m_oh) };
    const OutsideAa::Box in = OutsideAa::Interior(rect, fx, fy, edges);
    OutsideAa::Box bands[4], b[4 * OutsideAa::kClipStrips];
    const int nb = OutsideAa::Bands(m_outFullW, m_outFullH, in, bands);
    const int n = OaaClip(0, m_outFullW, m_outFullH, bands, nb, b);   // phase 93: the visible part only (no mask: the bands)
    if (n <= 0) return;
    float p[OutsideAa::kParamFloats];
    OutsideAa::FillParams(p, in, m_outFullW, m_outFullH, m_fullW, m_fullH, m_oaaSx, m_oaaSy, s_oaaMode, luma, false, (float)vpX,
                          (float)vpY);
    if (!OaaUpload(ctx, p)) return;
    ID3D11SamplerState* oldSmp = nullptr;
    ctx->PSGetSamplers(0, 1, &oldSmp);
    ID3D11ShaderResourceView* srv[2] = { gameSrv0, m_oaaParamsSrv.Get() };
    ID3D11SamplerState* smp = m_oaaSampler.Get();
    const FLOAT bf[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
    ctx->IASetInputLayout(nullptr);
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    ctx->VSSetShader(m_compVs.Get(), nullptr, 0);
    ctx->HSSetShader(nullptr, nullptr, 0);
    ctx->DSSetShader(nullptr, nullptr, 0);
    ctx->GSSetShader(nullptr, nullptr, 0);
    ctx->PSSetShader(m_oaaPs.Get(), nullptr, 0);
    ctx->PSSetShaderResources(0, 2, srv);
    ctx->PSSetSamplers(0, 1, &smp);
    ctx->RSSetState(m_compRs.Get());
    ctx->OMSetBlendState(m_compBlend.Get(), bf, 0xffffffffu);
    ctx->OMSetDepthStencilState(m_compDss.Get(), 0);
    {
        GpuPerfScope gp(ctx, GpuPerf::kOutsideAa);
        for (int i = 0; i < n; ++i) {
            D3D11_VIEWPORT vp{};
            vp.TopLeftX = (float)vpX + (float)b[i].x0;
            vp.TopLeftY = (float)vpY + (float)b[i].y0;
            vp.Width    = (float)(b[i].x1 - b[i].x0);
            vp.Height   = (float)(b[i].y1 - b[i].y0);
            vp.MinDepth = 0.0f;
            vp.MaxDepth = 1.0f;
            ctx->RSSetViewports(1, &vp);                   // (hooked: passes straight through inside the guard)
            ctx->Draw(3, 0);                               // (hooked: passes straight through inside the guard)
        }
    }
    ctx->PSSetSamplers(0, 1, &oldSmp);
    if (oldSmp) oldSmp->Release();
    ++m_oaaRuns;
    if (!m_oaaLogged[1]) {
        m_oaaLogged[1] = true;
        OaaFirstLog("upscale, drawn over the game's stretch", (uint32_t)n, luma, m_oaaSx, m_oaaSy);
    }
}

void SceneDlaa::OaaShutdown() {
    m_oaaCs.Reset(); m_oaaPs.Reset(); m_oaaParams.Reset(); m_oaaParamsSrv.Reset(); m_oaaSampler.Reset();
    m_oaaTex.Reset(); m_oaaUav.Reset(); m_oaaSrv.Reset(); m_oaaW = m_oaaH = 0; m_oaaFmt = DXGI_FORMAT_UNKNOWN;
    m_oaaSrcSrv.Reset(); m_oaaSrcTex = nullptr; m_oaaRunTex = nullptr; m_oaaArmed = false; m_oaaDataValid = false;
    m_oaaCsTried = m_oaaPsTried = m_oaaCommonTried = m_oaaTexFailed = false;
}

// ---- phase 100 MOTION BLUR (see scene_dlaa.h and src/motion_blur.h) -----------------------------------------------------------
static_assert(MotionBlur::kCbFloats == 12, "SceneDlaa::m_mbData holds MotionBlur::kCbFloats floats");
bool SceneDlaa::MbRun(ID3D11Device* dev, ID3D11DeviceContext* ctx, ID3D11ShaderResourceView* src, DXGI_FORMAT fmt) {
    if (!src || !m_mvSrv || !m_ow || !m_oh) return false;
    if (!m_mbCs) {
        if (m_mbCsTried || !ShaderCache::Ready(ShaderCache::kMotionBlurCs)) return false;   // not compiled yet: next Run
        m_mbCsTried = true;
        size_t sz = 0;
        const void* code = ShaderCache::Code(ShaderCache::kMotionBlurCs, &sz);
        HRESULT hr = E_FAIL;
        if (!code || FAILED(hr = dev->CreateComputeShader(code, sz, nullptr, &m_mbCs))) {
            LogErr("motion blur (phase 100): CS unavailable on eye %d (hr=0x%lx) %s -- no blur", m_eye, hr,
                ShaderCache::Error(ShaderCache::kMotionBlurCs));
            return false;
        }
        D3D11_BUFFER_DESC bd{};
        bd.ByteWidth = sizeof(m_mbData);
        bd.Usage = D3D11_USAGE_DYNAMIC;
        bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        if (FAILED(hr = dev->CreateBuffer(&bd, nullptr, &m_mbCb))) {
            m_mbCs.Reset();
            LogErr("motion blur (phase 100): constant buffer create hr=0x%lx on eye %d -- no blur", hr, m_eye);
            return false;
        }
    }
    // the scratch: the result's size and format (4 B/px LDR, 8 B/px HDR)
    if (!m_mbTex || m_mbW != m_ow || m_mbH != m_oh || m_mbFmt != fmt) {
        if (m_mbTexFailed && m_mbW == m_ow && m_mbH == m_oh && m_mbFmt == fmt) return false;
        m_mbTex.Reset(); m_mbUav.Reset(); m_mbSrv.Reset();
        m_mbW = m_ow; m_mbH = m_oh; m_mbFmt = fmt; m_mbTexFailed = false;
        HRESULT hr;
        if (FAILED(hr = MakeTex(dev, m_ow, m_oh, fmt, D3D11_BIND_UNORDERED_ACCESS | D3D11_BIND_SHADER_RESOURCE, &m_mbTex)) ||
            FAILED(hr = dev->CreateUnorderedAccessView(m_mbTex.Get(), nullptr, &m_mbUav)) ||
            FAILED(hr = dev->CreateShaderResourceView(m_mbTex.Get(), nullptr, &m_mbSrv))) {
            m_mbTex.Reset(); m_mbUav.Reset(); m_mbSrv.Reset();
            m_mbTexFailed = true;
            LogErr("motion blur (phase 100): eye %d scratch %ux%u create hr=0x%lx -- no blur at this size", m_eye, m_ow, m_oh, hr);
            return false;
        }
        Log("motion blur (phase 100): eye %d scratch %ux%u %s created (%.0f MB)", m_eye, m_ow, m_oh,
            fmt == DXGI_FORMAT_R16G16B16A16_FLOAT ? "RGBA16F" : "RGBA8",
            (double)m_ow * (double)m_oh * (fmt == DXGI_FORMAT_R16G16B16A16_FLOAT ? 8.0 : 4.0) / (1024.0 * 1024.0));
    }
    float cb[MotionBlur::kCbFloats];
    MotionBlur::FillCb(cb, m_ow, m_oh, m_w, m_h, s_mbPct, s_mbShow);
    if (!m_mbDataValid || memcmp(cb, m_mbData, sizeof(cb)) != 0) {
        D3D11_MAPPED_SUBRESOURCE mp{};
        if (FAILED(ctx->Map(m_mbCb.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mp))) return false;   // stale CB: skip this frame
        memcpy(mp.pData, cb, sizeof(cb));
        ctx->Unmap(m_mbCb.Get(), 0);
        memcpy(m_mbData, cb, sizeof(cb));
        m_mbDataValid = true;
    }
    // UAVs first (all 8 slots, CsState restores them): RCAS's / NGX's UAV of the source must be gone before its SRV is bound
    ID3D11UnorderedAccessView* uav[8] = { m_mbUav.Get() };
    const UINT keep8[8] = { (UINT)-1, (UINT)-1, (UINT)-1, (UINT)-1, (UINT)-1, (UINT)-1, (UINT)-1, (UINT)-1 };
    ID3D11ShaderResourceView* srv[2] = { src, m_mvSrv.Get() };
    ID3D11ShaderResourceView* snull[2] = {};
    ID3D11Buffer* b = m_mbCb.Get();
    ctx->CSSetShader(m_mbCs.Get(), nullptr, 0);
    ctx->CSSetUnorderedAccessViews(0, 8, uav, keep8);
    ctx->CSSetShaderResources(0, 2, srv);
    ctx->CSSetConstantBuffers(0, 1, &b);
    {
        GpuPerfScope gp(ctx, GpuPerf::kMotionBlur);
        ctx->Dispatch((m_ow + 7) / 8, (m_oh + 7) / 8, 1);
    }
    ID3D11UnorderedAccessView* nullUav = nullptr;
    const UINT keep = (UINT)-1;
    ctx->CSSetShaderResources(0, 2, snull);
    ctx->CSSetUnorderedAccessViews(0, 1, &nullUav, &keep);
    ++m_mbRuns;
    if (!m_mbLogged) {
        m_mbLogged = true;
        Log("motion blur (phase 100): eye %d first blurred frame -- motion_blur=%d %%, result %ux%u, motion vectors %ux%u, max smear "
            "%.0f px, %s", m_eye, s_mbPct, m_ow, m_oh, m_w, m_h, (double)MotionBlur::MaxLen(m_ow), m_up ? "DLSS upscale" : "native");
    }
    return true;
}

void SceneDlaa::MbShutdown() {
    m_mbCs.Reset(); m_mbCb.Reset(); m_mbTex.Reset(); m_mbUav.Reset(); m_mbSrv.Reset();
    m_mbW = m_mbH = 0; m_mbFmt = DXGI_FORMAT_UNKNOWN; m_mbDataValid = false; m_mbCsTried = false; m_mbTexFailed = false;
}

void SceneDlaa::Shutdown() {
    m_dlaa.Shutdown();
    m_cam.Shutdown();
    BiasShutdown();                                    // phase 49
    OaaShutdown();                                     // phase 81
    MbShutdown();                                      // phase 100
    m_mvDbgCs.Reset(); m_mvDbgTried = false;
    m_sharp.Reset(); m_sharpUav.Reset(); m_sharpSrv.Reset(); m_outSrv.Reset(); m_sharpRes = false;
    m_sharpCs.Reset(); m_sharpCb.Reset(); m_sharpSampler.Reset(); m_sharpCbValid = false;
    m_depthCb.Reset(); m_depthCbX = m_depthCbY = 0;
    m_compVs.Reset(); m_compPs.Reset(); m_compBlend.Reset(); m_compRs.Reset(); m_compDss.Reset();   // v0.7.0
    m_compParams.Reset(); m_compParamsSrv.Reset(); m_compTried = false; m_compPending = false;
    m_intoRtv.Reset(); m_intoTex = nullptr;                // phase 82
    m_compSrc = nullptr; m_result = nullptr; m_compDataValid = false;
    for (GpuQ& q : m_q) q = GpuQ();
    m_qHead = 0; m_qCur = -1; m_qNext = 0;
    m_depthTwin.Reset(); m_depthTwinSrv.Reset(); m_depthTwinStencilSrv.Reset();
    m_ready = false; m_failed = false; m_w = m_h = 0;
    m_fullW = m_fullH = 0; m_rx = m_ry = 0; m_crop = false; m_resetPending = false;
    m_hdr = false;                                     // v0.8.0
    m_up = false; m_outFullW = m_outFullH = 0; m_ow = m_oh = 0; m_oxc = m_oyc = 0;
    ShutdownParked();                                  // v0.10.0 phase 7
    m_parkFailed[0] = m_parkFailed[1] = false; m_altFailed = false; m_warmable = false;
}

#endif // WITH_DLAA
