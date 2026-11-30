// SceneDlaa -- the per-frame DLAA step for the pre-UI tonemap output (v0.4.2). v0.5.0: one instance
// per VR eye (own NGX feature, textures, CameraMv); NGX init/shutdown itself is shared (dlaa.cpp).
// Owns the private textures (color in, depth twin + R32F depth, motion vectors,
// output) and the CameraMv reprojection (zero MVs when disabled), the depth-convert compute shader, and a DlaaProcessor; runs the
// whole thing inside a save/restore of the compute-stage state so the game's
// next draw never sees our bindings. Compiled only when WITH_DLAA=1.
// v0.5.6: per-stage GPU timestamps, dlss_preset plumbing, optional RCAS sharpen pass after NGX.
// v0.5.7: live preset / sharpness, timing window reset on change, depth convert merged into the MV pass.
// v0.6.4: DLAA AREA. The whole pipeline (copy-in, depth + MV, NGX, sharpen, copy-back) runs on a centred rect
// of the image (dlaa_area % of width and of height, centred on the eye's optical centre); colorIn / R32F depth /
// MV / out / sharp and the NGX feature are CROP-sized, the depth twins stay full-size. At area < 100 the RCAS
// pass always runs and blends the result into the raw frame over a dlaa_area_feather px border.
// OUTSIDE the rect the image is the raw jittered frame (no AA there).
// v0.7.0: DLSS UPSCALING. Run(..., outW, outH) with an output (the game's blit viewport / RT) larger than the
// tonemap in at least one axis: colorIn / R32F depth / MV stay render-size (crop-sized), m_out / m_sharp and
// the NGX target are OUTPUT-size (the crop rect mapped into output space), nothing is copied back over the
// tonemap. After the game's own blit Draw (which bilinear-stretches the raw frame into the eye RT) the caller
// runs Composite(): our VS/PS draws the result into the still-bound RT0 with the feather ramp as alpha.
// outW = outH = 0 (or equal to the tonemap) = the v0.6.5 path, unchanged.
// v0.8.0: HDR. The unit's colour format follows the texture handed to Run: R8G8B8A8 family = the LDR path exactly as
// before; R16G16B16A16_FLOAT (the game's HDR pipeline, Windows HDR on) = an "HDR unit": colorIn / m_out / m_sharp are
// RGBA16F, NGX gets IsHDR (unless dlaa.ini dlss_hdr = 0), RCAS sharpens a reversibly compressed value (no 0..1
// clamp). A change of that state rebuilds the unit (textures + NGX feature) at its next Run, like a size change.
// v0.10.0 phase 7: TWO COLOUR SETS. A change of ONLY that state (same sizes, no upscaling) no longer rebuilds: the colour
// textures + NGX feature of the other kind are PARKED (m_park) with their history and swapped back in when Run is handed
// that kind again (eye 0 in flat DLAA mode: the pre-tonemap HDR unit at the scene depth discard / forward leave and the
// post-tonemap LDR unit at the blit). Depth, motion vectors and the CameraMv state are shared by both sets (they belong to the
// pass, not to the colour format) and are NOT invalidated by a swap. Only a size / area / upscale change rebuilds (both sets
// go). Warm() evaluates the parked set on the same pass's MV / depth without touching the game's texture (a coming stage
// switch then needs no history reset); KindIdleRuns() tells the caller how stale a set's history is.
// phase 81 OUTSIDE AA (dlaa.ini outside_aa, src/outside_aa.h): at dlaa_area < 100 the pixels outside the rect (the complement of
// the feather ramp) are no longer the raw jittered frame -- they are resampled at the pass's jitter shift (unjitter, Catmull-Rom)
// and, at 2, edge-smoothed (FXAA console). In place: a CS writes a full-size scratch before the copy-back, RCAS's border blend
// reads its "raw" side from it, the 4 outer bands are copied back. Upscale: Composite() first draws the bands into RT0 from the
// game's blit SRV0, then the DLSS result as before. Nothing runs at area 100, with outside_aa 0, or when the jitter is (0, 0).
// phase 100 MOTION BLUR (dlaa.ini motion_blur, src/motion_blur.h, issue #33): after RCAS the result is smeared along this Run's
// motion vectors into m_mbTex, which then goes back / is composited instead. Only on a unit the caller allows (SetMotionBlurOk:
// the flat main view), never on a reset / MV-less / debug-view Run.
#pragma once
#ifdef WITH_DLAA

#include <d3d11.h>
#include <wrl/client.h>
#include <vector>
#include "outside_aa.h"                               // phase 93: OutsideAa::VisRows / Box (the visible-area clip)
#include <cstdint>
#include "dlaa.h"
#include "motion_vectors.h"

// A per-pass copy of the scene depth (v0.5.4): R32G8X24_TYPELESS + depth-plane SRV at scene dims, created lazily.
// The pass FIFO slots own one each; SceneDlaa::Run converts it directly (no own copy).
struct DepthTwin {
    Microsoft::WRL::ComPtr<ID3D11Texture2D>          tex;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> srv;   // R32_FLOAT_X8X24_TYPELESS
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> stencilSrv;   // v0.9.0: X32_TYPELESS_G8X24_UINT (stencil object ids)
    uint32_t w = 0, h = 0;
    bool     valid = false;                                 // holds a snapshot not yet consumed
    // Copies `depth` (the live scene depth) into the twin NOW (before the game clears / discards it).
    // v0.5.6: `timing` = wrap the copy in a GPU timestamp pair (shared ring, non-blocking readback), logged
    // as "depth snapshot GPU cost" every 600 timed snapshots.
    bool Snapshot(ID3D11DeviceContext* ctx, ID3D11Texture2D* depth, bool timing = false);
    void Shutdown() { stencilSrv.Reset(); srv.Reset(); tex.Reset(); w = h = 0; valid = false; }

    // ---- v0.9.0 r5 FORWARD DEPTH of the same pass (inject.cpp FwdDepth*): the forward pass's alpha-blended draws write no
    // scene depth (RenderDoc: 188 of 190 forward draws), so the twin holds the depth BEHIND them (the sky behind a wire).
    // inject.cpp re-draws the qualifying ones into fwdDsv (depth write on, alpha-to-coverage, colour write mask 0) and
    // SceneDlaa::Run hands fwdSrv to pass B, which uses max(twin, forward). Own size / lifetime (Shutdown above keeps it).
    Microsoft::WRL::ComPtr<ID3D11Texture2D>          fwdTex;   // R32_TYPELESS at the scene depth's size (single-sample only)
    Microsoft::WRL::ComPtr<ID3D11DepthStencilView>   fwdDsv;   // D32_FLOAT
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> fwdSrv;   // R32_FLOAT
    uint32_t fwdW = 0, fwdH = 0;
    bool     fwdValid = false;      // cleared + written during this pass's forward phase, not yet consumed by Run
    uint32_t fwdDraws = 0;          // re-drawn draws of this pass (stats)
    // v0.10.0 phase 9 (dlaa.ini mv_fwd_depth_res 2): the forward targets at 1/2^fwdShift of the scene in x and y (fwdW x fwdH =
    // the rounded-up size); the forward re-draw / replay scale their viewport (DrawIdRecord::ScaleViewport) and pass B / the vote
    // read pixel >> fwdShift. With fwdShift 1 the forward ids have their OWN R16_UINT target of that size (fwdIdTex: an RTV
    // must match the DSV's size, so they cannot live in the GREEN channel of the full-size id target) and the re-draw binds a
    // same-size R8_UNORM dummy RT0 (fwdDummy: alpha-to-coverage reads the pixel shader's output 0, as with the game's RT0 at
    // full resolution; colour writes stay off).
    uint32_t fwdShift = 0;
    Microsoft::WRL::ComPtr<ID3D11Texture2D>          fwdIdTex;    // R16_UINT (fwdShift 1 only)
    Microsoft::WRL::ComPtr<ID3D11RenderTargetView>   fwdIdRtv;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> fwdIdSrv;
    Microsoft::WRL::ComPtr<ID3D11Texture2D>          fwdDummyTex; // R8_UNORM (phase 10: at every resolution -- the batched
                                                                  // re-draw at the pass end binds it as RT0)
    Microsoft::WRL::ComPtr<ID3D11RenderTargetView>   fwdDummyRtv;
    // Creates the forward-depth target for a w x h scene at 1/2^shift (no-op when it exists at that size). false = unusable.
    bool EnsureFwd(ID3D11Device* dev, uint32_t w, uint32_t h, uint32_t shift = 0);
    void FwdShutdown() {
        fwdSrv.Reset(); fwdDsv.Reset(); fwdTex.Reset(); fwdW = fwdH = 0; fwdValid = false; fwdDraws = 0;
        fwdShift = 0; fwdIdSrv.Reset(); fwdIdRtv.Reset(); fwdIdTex.Reset(); fwdDummyRtv.Reset(); fwdDummyTex.Reset();
    }

    // ---- v0.10.0 DRAW-ID target of the same pass (mv_objects = 2): R16_UINT at the scene depth's size, cleared and written
    // by the G-buffer replay (DrawIdRecord::Replay, depth EQUAL against the scene depth); SceneDlaa::Run hands idSrv to
    // CameraMv's pass B. Own size / lifetime (Shutdown above keeps it).
    Microsoft::WRL::ComPtr<ID3D11Texture2D>          idTex;
    Microsoft::WRL::ComPtr<ID3D11RenderTargetView>   idRtv;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> idSrv;
    uint32_t idW = 0, idH = 0;
    bool     idValid = false;       // every replay of this pass ran (the ids are complete), not yet consumed by Run
    // v0.10.0 phase 3: R16G16_UINT while forward ids are live (RED = G-buffer id, GREEN = forward id, written by the forward
    // replay against fwdDsv); fwdIdValid = the forward replay of this pass ran completely (consumed by Run).
    bool     idTwoCh = false;
    bool     fwdIdValid = false;
    // Creates the draw-id target for a w x h scene (no-op when it exists at that size and channel count). false = unusable.
    bool EnsureIds(ID3D11Device* dev, uint32_t w, uint32_t h, bool twoCh = false);
    void IdsShutdown() {
        idSrv.Reset(); idRtv.Reset(); idTex.Reset(); idW = idH = 0; idValid = false; idTwoCh = false; fwdIdValid = false;
    }

    // ---- phase 49 GLOW BIAS MASK of the same pass (inject.cpp GLOW BIAS MASK, dlaa.ini dlss_bias_mask): R8_UNORM at the scene
    // depth's size, 0 = trust the history as before, 1 = NGX should take this frame's colour (the additive light glows / flares /
    // light cones that have no depth or motion of their own). Written at the pass end (the share pass after the glow re-draw),
    // SceneDlaa::Run crops it (+ last frame's glow pixels carried along the motion vectors) and hands it to NGX. biasValid = written
    // this pass and not yet consumed by Run (like fwdValid); biasOpen = the shared glow-sum target was cleared for this pass.
    Microsoft::WRL::ComPtr<ID3D11Texture2D>          biasTex;
    Microsoft::WRL::ComPtr<ID3D11RenderTargetView>   biasRtv;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> biasSrv;
    uint32_t biasW = 0, biasH = 0;
    bool     biasValid = false;
    bool     biasOpen = false;
    bool EnsureBias(ID3D11Device* dev, uint32_t w, uint32_t h);
    void BiasShutdown() { biasSrv.Reset(); biasRtv.Reset(); biasTex.Reset(); biasW = biasH = 0; biasValid = false; biasOpen = false; }

    // ---- v0.10.0 phase 8 SLOT POOL (inject.cpp, dlaa.ini mv_slot_pool): a pass slot's three big textures (the depth twin, the
    // forward depth, the draw-id target: 239 + 119 + 119 MB per slot at 4592x6496 in VR) are only needed from the pass's first
    // use until its blit consumed it. ReleaseToPool (after the blit) moves them into a process-wide pool; Snapshot / EnsureFwd /
    // EnsureIds take a matching set back before creating one. Alive sets = the passes really in flight (flat 1-2, VR 2-3)
    // instead of one per FIFO slot (4). Pool entries of another size (a resolution change) are dropped when looked at.
    bool pooled = false;                        // a pass slot's twin (inject.cpp sets it): takes from / gives back to the pool
    void ReleaseToPool();
    struct PoolStats { int depthAlive, fwdAlive, idAlive, depthPooled, fwdPooled, idPooled; double mbAlive; uint64_t created, reused; };
    static PoolStats GetPoolStats();
    static void PoolShutdown();                 // device change: every pooled texture is released
    // phase 121 (issue #41): true = two scene sizes are live (a multi-screen rig with a near-size screen): a pool entry of another
    // size is skipped, not dropped (dropped only after many skips); false (default) = the behaviour above exactly
    static void SetPoolMixedSizes(bool on);
};

class SceneDlaa {
public:
    // Runs DLAA on `tonemap` (R8G8B8A8_UNORM_SRGB, render res, the pre-UI LDR
    // scene; v0.8.0: or R16G16B16A16_FLOAT = HDR unit, any other format = false + one log line)
    // using `sceneDepth` (D32_FLOAT_S8X24_UINT, same dims, reversed-Z)
    // and camera-reprojection motion vectors (CameraMv) when `useMv`, else zero
    // MVs. (jitterX, jitterY) is the sub-pixel offset (pixels,
    // NGX sign convention) the frame was rasterized with; `reset` drops history.
    // On success the AA'd image is copied back over
    // `tonemap`; on any failure `tonemap` is left untouched. ctx must be the
    // immediate context the game is drawing on. Lazily (re)initialises NGX and
    // the private textures on first use / dimension change. Never throws.
    // v0.5.4: `depthTwin` (nullable) = the pass's own pre-clear snapshot (R32G8X24_TYPELESS copy, valid, same
    // dims): it is only converted, `sceneDepth` is not touched. Null / invalid / wrong dims = copy the live
    // `sceneDepth` into our own twin first.
    // `cand` = the candidate record of the pass being blitted (matched against this eye's previous committed
    // record, then committed as the new prev). Consumes `depthTwin->valid`.
    // v0.6.1 `candBad`: the caller classified `cand` as incomplete; CameraMv::Generate reuses the last good
    // reprojection instead of matching (no world-miss, so no forced history reset; see motion_vectors.h).
    // v0.7.0 (outW, outH): full OUTPUT size (the game's blit viewport in the eye RT / backbuffer). Non-zero AND
    // >= the tonemap in both axes AND larger in one = DLSS upscaling: no copy-back; on success the result
    // waits for Composite() (CompositePending()). 0/0 = DLAA in place (v0.6.5 path).
    // v0.10.0 `didRec` (mv_objects = 2): the pass's draw record; its draw ids come from depthTwin->idSrv when the pass's own
    // snapshot is used and depthTwin->idValid (consumed like the snapshot). Never together with `objs`.
    // v0.10.0 phase 3 `didFwdRec`: the pass's forward draw record -- used only with the draw ids, the pass's forward depth,
    // a two-channel id target and depthTwin->fwdIdValid (consumed like the snapshot).
    bool Run(ID3D11DeviceContext* ctx, ID3D11Texture2D* tonemap, ID3D11Texture2D* sceneDepth,
             DepthTwin* depthTwin, const CandidateRecord* cand,
             float jitterX, float jitterY, bool reset, bool useMv, bool mvDebug = false, bool candBad = false,
             uint32_t outW = 0, uint32_t outH = 0, const ObjRecord* objs = nullptr,
             const DrawIdRecord* didRec = nullptr, const DrawIdRecord* didFwdRec = nullptr);

    // v0.7.0 upscale composite. Call right AFTER the game's blit Draw, with that Draw's OM binding still in
    // place (RT0 = the eye RT / backbuffer). Draws the DLSS result into RT0 at (vpX, vpY) + the output rect
    // origin, size = the output rect: own fullscreen-triangle VS + PS (Load, 1:1), alpha blend with the
    // feather ramp as alpha (1 everywhere at area 100), RGB write mask (RT0's alpha untouched), RT1..7 not
    // written. srgbDecode = the game's blit SRV0 is an _SRGB view: the PS decodes our raw (encoded) texels to
    // linear so the RTV's own encode (if any) reproduces the game's blit exactly. Saves and restores every
    // piece of graphics state it touches. Must run inside the caller's re-entrancy guard (our Draw goes
    // through the hooked Draw). Ends the frame's GPU timing (stage "composite"). Returns false = nothing drawn.
    bool CompositePending() const { return m_compPending; }
    bool Composite(ID3D11DeviceContext* ctx, uint32_t vpX, uint32_t vpY, bool srgbDecode);
    void CancelComposite(ID3D11DeviceContext* ctx);   // pending result dropped (RT changed): timing slot closed
    bool Upscaling() const { return m_up; }           // v0.7.0: the last Ensure built the upscale path
    bool InitFailed() const { return m_failed || m_altFailed; }   // v0.7.0: the last Ensure failed (no retry at these dims)
                                                       // v0.10.0 phase 7: or the other colour set could not be built
    bool FeatureReady() const { return m_dlaa.IsReady(); } // v0.7.10: the NGX feature exists (DLAA/DLSS set up) -- log triage only
    // v0.8.0: the last Ensure built an HDR unit (RGBA16F colour textures; the tonemap handed to Run was RGBA16F).
    bool IsHdr() const { return m_hdr; }
    // v0.8.0 dlaa.ini dlss_hdr (process-wide, read once at load): true (default) = an HDR unit tells NGX its colour is
    // linear HDR (IsHDR); false = the RGBA16F values are passed as display-referred 0..1 (no IsHDR, highlights clip in
    // NGX). Only HDR units read it; LDR units never set IsHDR.
    static void SetHdrLinear(bool on) { s_hdrLinear = on; }
    static bool HdrLinear() { return s_hdrLinear; }
    // v0.8.0: true for the colour formats Run accepts as an HDR unit (R16G16B16A16_FLOAT).
    static bool IsHdrFormat(DXGI_FORMAT f) { return f == DXGI_FORMAT_R16G16B16A16_FLOAT; }
    // v0.7.8: the last Run returned false WITHOUT doing anything and will simply work later: the shader warm-up was
    // not finished, or the unit's (re)build waited for a Present with a free creation budget (one NGX feature create
    // per Present, see DlaaProcessor::CreateBudgetFree). Nothing was touched, nothing is marked failed.
    bool Deferred() const { return m_deferred; }

    // v0.7.8 one-time work moved off the first Run:
    //  RegisterShaders(): the depth-convert / RCAS / MV-debug / composite sources into ShaderCache (setup thread,
    //    before ShaderCache::Start). ShadersReady(): the warm-up is done -- Run returns false (Deferred) until then;
    //    callers test it first so a unit just does not run.
    //  PrewarmNgx(ctx): DlaaProcessor::Prewarm inside a save / restore of the compute stage (render thread, the
    //    game's immediate context, first Present). Returns whether NGX is pinned.
    static void RegisterShaders();
    static bool ShadersReady();
    // v0.10.0 phase 17: the core shader group is compiled (ShaderCache::CoreDone, ~2.1 s after the start instead of ~20 s):
    // enough for a menu / truck-preview unit (SetMenuUnit) -- camera MVs, depth, RCAS, composite, MV debug.
    static bool CoreShadersReady();
    static bool PrewarmNgx(ID3D11DeviceContext* ctx);
    // v0.10.2 mirror units built ahead (the injector's mirror size cache, at boot):
    //  ReadyFor(fullW, fullH, hdr, area): a Run on a fullW x fullH colour of that kind (RGBA16F = hdr), without upscaling
    //    (outW = outH = 0), at DLAA area `area`, would NOT (re)build -- its textures + NGX feature exist for exactly those
    //    sizes (a parked colour set of that kind counts, as in Run).
    //  Prebuild(ctx, fullW, fullH, hdr): the build the first such Run would do -- the same Ensure call with the same sizes
    //    (Geometry, the DLAA area in force: the caller sets it as it does around Run), without a frame or a colour texture.
    //    Render thread, the game's immediate context, compute state saved / restored. It ignores the one-create-per-Present
    //    budget (meant for the boot / loading screen). The unit's first Run then finds it built (no CreateFeature). false =
    //    not built: shaders not ready (Deferred) or the build failed -- the unit is left empty (Shutdown), so the live Run
    //    tries once more instead of finding the size marked failed.
    bool ReadyFor(uint32_t fullW, uint32_t fullH, bool hdr, int area) const;
    bool Prebuild(ID3D11DeviceContext* ctx, uint32_t fullW, uint32_t fullH, bool hdr);
    // v0.7.0 output-space rect of the last Run (origin in the full output, size = m_out / m_sharp / NGX target).
    uint32_t OutRectX() const { return m_oxc; }
    uint32_t OutRectY() const { return m_oyc; }
    uint32_t OutRectW() const { return m_ow; }
    uint32_t OutRectH() const { return m_oh; }
    uint32_t OutFullW() const { return m_up ? m_outFullW : m_fullW; }
    uint32_t OutFullH() const { return m_up ? m_outFullH : m_fullH; }
    const char* QualityName() const { return m_dlaa.QualityName(); }
    // v0.7.0: the texture the last successful Run produced (sharpened or NGX output; MV debug = m_out).
    // Upscale: output-rect-sized, what Composite() draws. Null before the first success.
    ID3D11Texture2D* ResultTex() const { return m_result; }

    void SetEye(int e) { m_eye = e; m_dlaa.SetEye(e); m_park.dlaa.SetEye(e); m_cam.SetObjFeed(e == 0); }   // v0.9.0: eye 0 feeds the object id table

    // ---- v0.10.0 phase 7: two colour sets (see the header comment) ----
    // Evaluations (Run or Warm) of this unit since the set of colour kind `hdr` last evaluated (0 = it was the last one);
    // UINT64_MAX = no set of that kind exists. The caller resets a set whose history is stale before it takes over.
    uint64_t KindIdleRuns(bool hdr) const;
    bool KindReady(bool hdr) const { return (m_ready && m_hdr == hdr) || (m_park.valid && m_park.hdr == hdr); }
    // Evaluates the PARKED set of `colour`'s kind (built here first if it does not exist yet: one NGX create, budgeted) on
    // the motion vectors / depth / jitter of the LAST successful Run of this unit -- call it right after that Run, for the
    // same pass. `colour` is only read (copy-in); no sharpen, nothing written back. false = not done (the active set is that
    // kind, no Run to borrow from, upscaling, size mismatch, build deferred / failed, evaluate failed).
    bool Warm(ID3D11DeviceContext* ctx, ID3D11Texture2D* colour, float jitterX, float jitterY);
    uint64_t SetSwaps() const { return m_swaps; }      // parked <-> active swaps (no rebuild)
    uint64_t SetBuilds() const { return m_setBuilds; } // colour-set builds that kept the other set alive
    uint64_t Warms() const { return m_warms; }         // successful Warm evaluations
    bool ParkedValid() const { return m_park.valid; }
    bool ParkedHdr() const { return m_park.hdr; }
    // GPU timing (timestamp queries around Run, read back a few frames later, logged every 600 frames).
    // v0.5.6: one timestamp per stage boundary (copy-in / depth / mv / ngx / sharpen / copy-back).
    void SetTiming(bool on) { m_timing = on; }
    // v0.5.7 (preset / sharpness changed live): drop this eye's per-stage sums and every in-flight sample
    // (they measured the old state), skip the next kTimingWarmup landed samples (feature recreate hitch),
    // then log the next "DLAA GPU cost" line after 240 timed frames instead of 600 (then 600 again).
    void ResetTiming();
    // v0.5.7: restarts the depth-snapshot GPU timer window (shared by all twins).
    static void ResetSnapTiming();

    // v0.5.6 (dlaa.ini, read once at load, before the first Run): process-wide, both eyes.
    // dlss_preset: 0 = driver default, else 'J','K','L','M','E','F'. Returns false for an unknown letter.
    // v0.5.7: also live (Shift+End); both eyes recreate their feature at their next Run (see dlaa.h).
    static bool SetDlssPreset(char letter) { return DlaaProcessor::SetRenderPreset(letter); }
    static const char* DlssPresetName() { return DlaaProcessor::RenderPresetName(); }
    static uint32_t DlssPresetFallbacks() { return DlaaProcessor::PresetFallbacks(); }
    // sharpness 0..2 (phase 104; was 0..1) (RCAS strength after NGX); 0 = pass skipped. v0.5.7: live (Shift+PageUp/PageDown); the
    // RCAS texture/shader always exist now, each eye re-uploads its constant buffer when the value changed.
    // phase 104: 0..2 (was 0..1). RCAS: the lobe tops out at 1 (AMD's limit), above 1 the change is extrapolated; NIS gets half the value (phase 124: 2 = NIS maximum).
    static constexpr float kSharpMax = 2.0f;
    static void SetSharpness(float s) { s_sharpness = s < 0.0f ? 0.0f : (s > kSharpMax ? kSharpMax : s); }
    static float Sharpness() { return s_sharpness; }
    // v0.5.8 RCAS ring-tap radius in texels, 1..4 (default 1.5). The 4 ring taps are bilinear, so a fractional
    // radius averages two neighbours; live (Ctrl+PageUp/PageDown), each eye re-uploads its CB when it changed.
    static void SetSharpRadius(float r) { s_sharpRadius = r < 1.0f ? 1.0f : (r > 4.0f ? 4.0f : r); }
    static float SharpRadius() { return s_sharpRadius; }
    // phase 101 (issue #34): which sharpen filter the pass runs -- kSharpRcas (AMD FSR1 RCAS, uses SharpRadius) or kSharpNis
    // (NVIDIA Image Scaling sharpen-only, fixed 5x5). Live: the constant buffer carries it (Mode.w), re-uploaded on change.
    enum : int { kSharpRcas = 0, kSharpNis = 1 };
    static void SetSharpType(int t) { s_sharpType = t == kSharpNis ? kSharpNis : kSharpRcas; }
    static int SharpType() { return s_sharpType; }
    static const char* SharpTypeName() { return s_sharpType == kSharpNis ? "nis" : "rcas"; }
    // phase 104 (RCAS only, live via the constant buffer): halo limit = how far past the 5-tap range the sharpened value may
    // overshoot, 0..50 % of that range (dlaa.ini sharp_halo, default 0 = the v0.5.9 clamp); brightness-only = the luma
    // change on all three channels instead of per channel (dlaa.ini sharp_luma, default 0 = per channel as before).
    static constexpr int kSharpHaloMax = 50;
    static void SetSharpHalo(int pct) { s_sharpHalo = pct < 0 ? 0 : (pct > kSharpHaloMax ? kSharpHaloMax : pct); }
    static int SharpHalo() { return s_sharpHalo; }
    static void SetSharpLuma(bool on) { s_sharpLuma = on; }
    static bool SharpLuma() { return s_sharpLuma; }
    // v0.8.1: per instance -- true = this unit runs as if the sharpness were 0 (preview units with dlaa.ini
    // preview_sharpen = 0; the RCAS pass is then skipped exactly like at sharpness 0). Default false.
    void SetNoSharpen(bool on) { m_noSharpen = on; }
    // ---- phase 82 GAME TAA (dlaa.ini game_taa, inject.cpp "phase 82"; src/game_taa.h) ----
    // SetCompositeOut(true): a Run WITHOUT upscaling copies nothing back either -- like the upscale path it arms Composite()
    // (CompositePending), and no RCAS border blend / phase-81 outside AA runs (in place or upscaled: the composite's feather is the
    // border). The game's own picture (its TAA) stays where the mod's result is not drawn. false (default) = exactly as before.
    void SetCompositeOut(bool on) { m_compOut = on; }
    bool CompositeOut() const { return m_compOut; }
    // The composite's mix: the mod's share (alpha multiplier, 1 = as before) and the split view (left half the mod, right half the
    // game's picture, a 1 px black divider each side of the middle). Read by Composite() / CompositeInto() at their draw.
    // split: the line at splitPct % of the output width; deco = the composite draws the line + labels itself (false: DrawSplitOverlay
    // draws them later -- the HDR path, whose composite goes into the tonemap's input before the tonemap)
    // rightShare = the mod's share right of the split line (game_taa_pair: 0 = the game's TAA, the mix share = Mix)
    void SetMix(float modShare, bool split, int splitPct = 50, bool deco = true, float rightShare = 0.0f) {
        m_mixShare = modShare < 0.0f ? 0.0f : (modShare > 1.0f ? 1.0f : modShare); m_mixSplit = split;
        m_splitPct = splitPct < 0 ? 0 : (splitPct > 100 ? 100 : splitPct); m_splitDeco = deco;
        m_mixRight = rightShare < 0.0f ? 0.0f : (rightShare > 1.0f ? 1.0f : rightShare);
    }
    // the split line (opaque red, GameTaa::SplitLineWidth) + the two labels alone over the bound RT0, viewport x0, y0, w x h (the
    // game's blit output: output resolution with DLSS, each eye's picture in VR); labels like "DLAA", "DLSS (OFF)", "TAA"
    bool DrawSplitOverlay(ID3D11DeviceContext* ctx, uint32_t x0, uint32_t y0, uint32_t w, uint32_t h, int pct, const char* left,
                          const char* right);
    static float LabelCell(uint32_t h) { const float c = (float)(h / 540u); return c < 1.0f ? 1.0f : c; }   // label px per font cell
    // The pending composite (a Run with SetCompositeOut, no upscaling) drawn into `dst` (scene-sized, e.g. the game's tonemap INPUT,
    // RGBA16F) through an RTV of our own: the game's RTs / DSV and PS SRV slots 0..7 are saved first and put back after (binding
    // dst as a target unbinds it as a shader input). Inside the caller's re-entrancy guard. false = nothing drawn.
    bool CompositeInto(ID3D11DeviceContext* ctx, ID3D11Texture2D* dst);
    // NGX motion vectors carry the jitter (the game jitters its projection, and the per-draw MVPs the mod reprojects with include it):
    // the unit's feature is created with MVJittered (a creation flag: a change recreates it at the next Run, history reset).
    void SetMvJittered(bool on) { m_mvJittered = on; }
    // v0.10.0 phase 17: a menu / truck-preview unit (eye tags 10 / 11; default false = world / mirror units, unchanged):
    //  * runs once the CORE shader group is compiled (CoreShadersReady; it never uses the per-object / per-draw shaders);
    //  * STILL-CAMERA FALLBACK: a frame whose candidate record has no MV candidate (the screen's first frames) runs with
    //    R = identity (MVs 0) and KEEPS the history -- until phase 16 such a frame forced a reset, so every frame was a
    //    fresh jittered picture. While that lasts, a world miss (no pair: the first record with candidates has no previous
    //    one) keeps it too; the first real camera solve takes over without a reset (StillActive() goes false).
    void SetMenuUnit(bool on) { m_menuUnit = on; }
    bool StillActive() const { return m_stillActive; }      // the last Run used the still-camera fallback
    uint64_t StillFrames() const { return m_stillFrames; }   // Runs on the fallback since the unit was created
    // v0.6.4 DLAA area: percentage kAreaMin..100 of width AND height (pixel count ~ area^2; 100 = whole image = the
    // v0.6.3 path). dlaa.ini dlaa_area + live Shift+F5 / F6; a change recreates each eye's crop textures and
    // NGX feature at its next Run (history reset). Feather = border blend width in px (0..512, dlaa.ini only).
    // v0.10.0 phase 15: the lower limit is 20 (was 40): 20 % of a 4592x6496 eye = 920x1296, of a 6120x6496 menu eye =
    // 1224x1296 -- far above NGX's minimum input and above 2 x the 96 px feather.
    static constexpr int kAreaMin = 10;   // v0.10.0: 10 (was 20; 40 before phase 15)
    static void SetArea(int a) { s_area = a < kAreaMin ? kAreaMin : (a > 100 ? 100 : a); }
    static int  Area() { return s_area; }
    // phase 91: how many times any unit's rect moved (Run's "rect moved" path; render thread). inject.cpp's Mix scissor (the
    // re-issued tonemap drawn only inside the DLAA rects) draws full for one frame after a change.
    static uint32_t RectMoves() { return s_rectMoves; }
    // phase 117 (dlaa.ini dlaa_area_gaze): true = a moved rect (same size, at least half overlap per axis) keeps the unit's history:
    // Run adds the origin delta to its MVs instead of resetting (the area follows the eyes every frame). Process-wide, render thread.
    static void SetMoveKeep(bool on) { s_moveKeep = on; }
    uint64_t KeptMoves() const { return m_keptMoves; }   // Runs whose rect moved with the history kept (log)
    static void SetFeather(int f) { s_feather = f < 0 ? 0 : (f > 512 ? 512 : f); }
    static int  Feather() { return s_feather; }
    // phase 49 GLOW BIAS MASK strength, % 0..100 (dlaa.ini dlss_bias_mask, live from the menu; 0 = off: NGX gets no mask, the
    // units drop their glow history). Process-wide. A Run whose pass carries a mask (DepthTwin::biasValid) -- or whose unit had
    // one last frame -- crops it, adds last frame's glow pixels carried along this frame's motion vectors (where the history
    // still holds the glow that has moved on) and hands NGX strength x that as its bias current colour mask.
    // phase 81 OUTSIDE AA (dlaa.ini outside_aa, startup only; process-wide): 0 = off (the raw jittered frame outside the rect, as
    // before), 1 = unjitter, 2 = unjitter + edge AA (default). SetJitterSign = inject.cpp's jitter_sign_x / _y (NGX jitter = sign *
    // viewport shift), kept in step at every change: the unjitter needs the SHIFT, Run is handed the NGX jitter.
    static void SetOutsideAa(int mode) { s_oaaMode = mode < 0 ? 0 : (mode > 2 ? 2 : mode); }
    static int  OutsideAaMode() { return s_oaaMode; }
    static void SetJitterSign(int sx, int sy) { s_oaaSignX = sx < 0 ? -1 : 1; s_oaaSignY = sy < 0 ? -1 : 1; }
    uint64_t OutsideRuns() const { return m_oaaRuns; }   // Runs / composites that replaced the outside (log)
    // phase 93: the VR visibility mask of this eye's OpenXR view (hidden triangles in NDC, 3 vertices x (x, y) each; inject.cpp
    // hands g_hm.tri[view] once its eye -> view check passed) -- the outside-AA bands skip what the headset never shows
    // (outside_aa.h BuildVisRows / SplitClip). key = any value that changes with the mesh / view (0 or ndcTris null = no clip).
    // Copied when the key changes; the per-row table is built lazily per image size.
    void SetVisibleMask(const float* ndcTris, uint32_t tris, uint64_t key);
    // phase 100 MOTION BLUR: strength % (0 = off, process-wide, live from the menu) and the per-unit permission (default false: the
    // mirror / preview / VR units never blur; inject.cpp sets it before each main-view Run).
    static void SetMotionBlur(int pct) { s_mbPct = pct < 0 ? 0 : (pct > 200 ? 200 : pct); }   // phase 100b: up to 200 %
    static void SetMotionBlurShow(bool on) { s_mbShow = on; }   // phase 100b: the pink test view
    static int  MotionBlurPct() { return s_mbPct; }
    void SetMotionBlurOk(bool on) { m_mbOk = on; }
    uint64_t MotionBlurRuns() const { return m_mbRuns; }
    static void SetBiasStrength(int pct) { s_biasPct = pct < 0 ? 0 : (pct > 100 ? 100 : pct); }
    static int  BiasStrength() { return s_biasPct; }
    uint64_t BiasRuns() const { return m_biasRuns; }   // Runs that handed NGX a mask (log / menu)
    // Crop size for a full image W x H at `area` %: each axis round(full * area / 100) to a multiple of 8
    // (at least 8), clamped to the full size; area >= 100 = full size.
    static void CropSize(uint32_t fullW, uint32_t fullH, int area, uint32_t* cw, uint32_t* ch);
    // v0.10.0 phase 9: the rect Run will use for a full image W x H at `area` % centred on (cu, cv) -- CropSize + the same origin
    // rule (inject.cpp clips the per-pixel work of a pass to it before the pass's blit knows its eye)
    static void CropRect(uint32_t fullW, uint32_t fullH, int area, float cu, float cv, uint32_t* x, uint32_t* y, uint32_t* w,
                         uint32_t* h);
    // v0.6.4: this eye's optical centre in uv (0..1, y down), used to centre the rect. Default (0.5, 0.5) until
    // the caller has one (flat: always 0.5, 0.5). The caller only changes it on a re-adopt (> 0.01 move); a
    // resulting rect-origin change resets this eye's DLSS history at the next Run.
    void SetOpticalCentre(float u, float v) { m_cu = u; m_cv = v; }
    float CentreU() const { return m_cu; }
    float CentreV() const { return m_cv; }
    // v0.6.4 rect of the last Run (crop origin / size in the full image). Whole image: 0, 0, full, full.
    uint32_t RectX() const { return m_rx; }
    uint32_t RectY() const { return m_ry; }
    uint32_t RectW() const { return m_w; }
    uint32_t RectH() const { return m_h; }
    uint32_t FullW() const { return m_fullW; }
    uint32_t FullH() const { return m_fullH; }
    // mvDebug (v0.4.1): after DLAA (or instead of it if it failed) the game's blit source is
    // overwritten with a visualization of the MV texture: (0.5 + mv.x/16, 0.5 + mv.y/16,
    // cabin ? 1 : 0). Gray = no motion.

    // Motion-vector candidate collector (the DrawIndexed hook feeds it).
    CameraMv& Mv() { return m_cam; }

    void Shutdown();

    uint64_t Frames() const { return m_frames; }

    // Snapshot accessors (v0.4.2, F10): the private textures NGX consumed. Valid after Run().
    // v0.6.4: all crop-sized (RectW x RectH). v0.7.0 upscale: OutTex is output-rect-sized (OutRectW x OutRectH).
    // v0.8.0: colour textures are R16G16B16A16_FLOAT in an HDR unit (IsHdr()).
    ID3D11Texture2D* ColorInTex() const { return m_colorIn.Get(); }   // R8G8B8A8_UNORM, pre-AA, jittered
    ID3D11Texture2D* OutTex()     const { return m_out.Get(); }       // R8G8B8A8_UNORM, NGX output
    ID3D11Texture2D* MvTex()      const { return m_mv.Get(); }        // R16G16_FLOAT
    ID3D11Texture2D* DepthTex()   const { return m_depthR32.Get(); }  // R32_FLOAT
    // v0.7.8 preview capture (Ctrl+F10 on the profile / truck-preview screen): SRVs of the same textures and what the
    // last Run did -- MV pass B ran (else zero MVs), the reset finally passed to NGX (incl. forced ones), RCAS ran.
    ID3D11ShaderResourceView* ColorInSrv() const { return m_colorInSrv.Get(); }
    ID3D11ShaderResourceView* DepthSrv()   const { return m_depthR32Srv.Get(); }
    ID3D11ShaderResourceView* MvSrv()      const { return m_mvSrv.Get(); }
    ID3D11ShaderResourceView* NgxOutSrv()  const { return m_outSrv.Get(); }   // NGX output before RCAS (null: no RCAS setup)
    bool LastMvDone() const { return m_lastMvDone; }
    bool LastReset() const { return m_lastReset; }
    bool LastSharpened() const { return m_lastSharpened; }

private:
    // v0.6.4: (fullW, fullH) = tonemap / depth size, (cw, ch) = crop size (= full at area 100), (rx, ry) = crop
    // origin (only logged / stored on a rebuild; an origin change alone does not rebuild).
    // v0.7.0: (outFullW, outFullH) = full output size (0 = no upscale), (ow, oh) = output rect size (= cw, ch
    // without upscale). m_out / m_sharp and the NGX target are ow x oh.
    // v0.8.0: hdr = build RGBA16F colour textures + an IsHDR feature (part of the "same unit" test).
    bool Ensure(ID3D11Device* dev, uint32_t fullW, uint32_t fullH, uint32_t cw, uint32_t ch, uint32_t rx, uint32_t ry,
                uint32_t outFullW, uint32_t outFullH, uint32_t ow, uint32_t oh, bool hdr);
    // v0.10.2: the sizes Run derives for a fullW x fullH colour (crop rect at `area`, upscale output rect; outW = outH = 0 =
    // no upscale) -- the Ensure arguments -- and Run's "already built for them" test. Shared by Run, Prebuild and ReadyFor.
    struct RunGeom { uint32_t cw, ch, rx, ry, ofw, ofh, ow, oh, oxc, oyc; bool up; };
    RunGeom Geometry(uint32_t fullW, uint32_t fullH, uint32_t outW, uint32_t outH, int area) const;
    bool BuiltFor(const RunGeom& g, uint32_t fullW, uint32_t fullH, bool hdr) const;
    bool m_budgetBypass = false;                       // v0.10.2: Prebuild's Ensure skips the one-create-per-Present budget
    // v0.10.0 phase 7: the colour-kind part of Ensure (colorIn / m_out / m_sharp + the NGX feature) for the CURRENT sizes into
    // the active slots; logs like Ensure. false = failed (the caller tidies up).
    bool BuildColourSet(ID3D11Device* dev, bool hdr, bool keepsOther);
    void SwapParked();                                 // active colour set <-> m_park (sizes, depth, MV, CameraMv stay)
    void ShutdownParked();                             // releases the parked set (size change / Shutdown)
    bool EnsureComposite(ID3D11Device* dev);               // v0.7.0: VS + PS + states + param buffer
    bool EnsureOwnTwin(ID3D11Device* dev);
    void GpuPoll(ID3D11DeviceContext* ctx);
    void GpuBegin(ID3D11Device* dev, ID3D11DeviceContext* ctx);
    void GpuMark(ID3D11DeviceContext* ctx, int stamp);     // timestamp at a stage boundary (1..kStamps-1)
    void GpuEnd(ID3D11DeviceContext* ctx, bool keep = true);   // keep=false: aborted Run, result discarded
    bool EnsureDebugCs(ID3D11Device* dev);
    bool EnsureSharpen(ID3D11Device* dev);                 // RCAS CS + its constant buffer (v0.5.6)
    void DepthConvert(ID3D11DeviceContext* ctx, ID3D11ShaderResourceView* twinSrv);   // twin (at rect origin) -> m_depthR32
    // phase 49: the crop / reprojection step of the glow bias mask (see SetBiasStrength). Returns the mask NGX gets (null = none).
    ID3D11ShaderResourceView* BiasPrep(ID3D11Device* dev, ID3D11DeviceContext* ctx, ID3D11ShaderResourceView* passMask,
                                       bool reset);
    void BiasShutdown();
    // phase 81 outside AA (see the header comment and src/outside_aa.h)
    bool OaaCommon(ID3D11Device* dev);                     // params buffer + SRV + linear-clamp sampler
    // in place: the CS pass (tonemap -> m_oaaTex) right after NGX; true = m_oaaTex holds this frame's outside (RCAS + copy-back)
    bool OaaInPlace(ID3D11Device* dev, ID3D11DeviceContext* ctx, ID3D11Texture2D* tonemap, DXGI_FORMAT fmt, float jitterX,
                    float jitterY);
    void OaaCopyBack(ID3D11DeviceContext* ctx, ID3D11Texture2D* tonemap);   // the 4 outer bands of m_oaaTex -> tonemap
    // upscale: Run arms it (shift + the colour texture), Composite draws the bands from the game's blit SRV0 before its own draw
    void OaaArm(ID3D11Device* dev, ID3D11Texture2D* tonemap, float jitterX, float jitterY);
    void OaaDrawBands(ID3D11DeviceContext* ctx, ID3D11ShaderResourceView* gameSrv0, uint32_t vpX, uint32_t vpY, float fx, float fy,
                      const bool edges[4]);
    bool OaaUpload(ID3D11DeviceContext* ctx, const float* p);   // Params, re-uploaded only when they changed
    void OaaFirstLog(const char* what, uint32_t bands, int luma, float sx, float sy);
    void OaaShutdown();
    // phase 100 motion blur: `src` (the result, m_ow x m_oh, format `fmt`) -> m_mbTex. true = m_mbTex holds the blurred result.
    bool MbRun(ID3D11Device* dev, ID3D11DeviceContext* ctx, ID3D11ShaderResourceView* src, DXGI_FORMAT fmt);
    void MbShutdown();

    DlaaProcessor m_dlaa;
    CameraMv m_cam;

    Microsoft::WRL::ComPtr<ID3D11ComputeShader>       m_depthCs;
    Microsoft::WRL::ComPtr<ID3D11Buffer>              m_depthCb;      // v0.6.4: b0 = rect origin (uint2 + pad), DYNAMIC
    uint32_t                                          m_depthCbX = 0, m_depthCbY = 0;   // origin last written into m_depthCb
    Microsoft::WRL::ComPtr<ID3D11ComputeShader>       m_mvDbgCs;      // MV debug view
    ID3D11ShaderResourceView*                         m_fwdSrvRun = nullptr;   // v0.9.0 r5: this Run's forward depth (no ref)
    bool                                              m_mvDbgTried = false;

    Microsoft::WRL::ComPtr<ID3D11Texture2D>           m_colorIn;      // R8G8B8A8_UNORM, SRV
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>  m_colorInSrv;

    Microsoft::WRL::ComPtr<ID3D11Texture2D>           m_depthTwin;    // R32G8X24_TYPELESS, SRV
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>  m_depthTwinSrv; // R32_FLOAT_X8X24_TYPELESS
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>  m_depthTwinStencilSrv;   // v0.9.0: X32_TYPELESS_G8X24_UINT

    Microsoft::WRL::ComPtr<ID3D11Texture2D>           m_depthR32;     // R32_FLOAT, SRV+UAV -> NGX
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>  m_depthR32Srv;
    Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> m_depthR32Uav;

    Microsoft::WRL::ComPtr<ID3D11Texture2D>           m_mv;           // R16G16_FLOAT
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>  m_mvSrv;
    Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> m_mvUav;

    Microsoft::WRL::ComPtr<ID3D11Texture2D>           m_out;          // R8G8B8A8_UNORM, UAV + SRV (RCAS input)
    Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> m_outUav;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>  m_outSrv;       // v0.5.6: RCAS input

    // v0.5.6 RCAS sharpen: m_out -> m_sharp, then m_sharp is copied back. v0.5.7: always created in Ensure
    // (also at sharpness 0, so the strength can be raised live; 4592x6496 RGBA8 = ~120 MB per eye).
    Microsoft::WRL::ComPtr<ID3D11Texture2D>           m_sharp;        // R8G8B8A8_UNORM, UAV (v0.7.0 upscale: + SRV)
    Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> m_sharpUav;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>  m_sharpSrv;     // v0.7.0: composite source (upscale only)
    Microsoft::WRL::ComPtr<ID3D11ComputeShader>       m_sharpCs;
    // b0: strength, radius, (v0.6.4) feather, blend, edge flags (L, T, R, B), (v0.8.0) mode (HDR flag + pad) --
    // 48 bytes, DYNAMIC (v0.5.7)
    Microsoft::WRL::ComPtr<ID3D11Buffer>              m_sharpCb;
    Microsoft::WRL::ComPtr<ID3D11SamplerState>        m_sharpSampler; // v0.5.8: linear clamp, bound at s0 for the RCAS dispatch
    // v0.6.4: the floats last written into m_sharpCb (was strength + radius only); re-uploaded on any change.
    // v0.8.0: 8 -> 12 (float4 Mode, x = 1 in an HDR unit; 0 = the LDR shader path exactly as before).
    static constexpr int                              kSharpCbFloats = 16;   // phase 104: + float4 Rcas2 (was 12)
    float                                             m_sharpCbData[kSharpCbFloats] = {};
    bool                                              m_sharpCbValid = false;
    bool                                              m_sharpRes = false;    // m_sharp* + CS + CB valid for m_w x m_h
    bool                                              m_noSharpen = false;   // v0.8.1 SetNoSharpen (sharpness treated as 0)
    bool                                              m_compOut = false;     // phase 82 SetCompositeOut
    bool                                              m_intoSrgb = false;    // phase 90c: CompositeInto target is _SRGB
    float                                             m_mixShare = 1.0f;     // phase 82 SetMix
    bool                                              m_mixSplit = false;
    int                                               m_splitPct = 50;       // phase 82: the split line in % of the width
    bool                                              m_splitDeco = true;    // phase 82: the composite draws the line + labels
    float                                             m_mixRight = 0.0f;     // phase 82: the mod's share right of the split line
    bool                                              m_mvJittered = false;  // phase 82 SetMvJittered
    Microsoft::WRL::ComPtr<ID3D11RenderTargetView>    m_intoRtv;             // phase 82 CompositeInto: RTV of m_intoTex
    ID3D11Texture2D*                                  m_intoTex = nullptr;   //   (identity; the RTV holds the reference)
    static float                                      s_sharpness;
    static float                                      s_sharpRadius;  // v0.5.8: RCAS ring-tap radius in texels (1..4)
    static int                                        s_sharpType;    // phase 101: kSharpRcas / kSharpNis
    static int                                        s_sharpHalo;    // phase 104: RCAS halo limit, % of the 5-tap range (0..50)
    static bool                                       s_sharpLuma;    // phase 104: RCAS brightness-only
    static int                                        s_area;         // v0.6.4 dlaa_area (kAreaMin..100; phase 15: 20..100; now 10..100)
    static uint32_t                                   s_rectMoves;    // phase 91: RectMoves()
    static bool                                       s_moveKeep;     // phase 117: SetMoveKeep
    static int                                        s_feather;      // v0.6.4 dlaa_area_feather (0..512 px)
    static bool                                       s_hdrLinear;    // v0.8.0 dlaa.ini dlss_hdr (IsHDR for HDR units)
    static int                                        s_biasPct;      // phase 49 dlaa.ini dlss_bias_mask (0..100 %)

    // ---- phase 49 glow bias mask (BiasPrep): crop-sized R8_UNORM, SRV + UAV ----
    Microsoft::WRL::ComPtr<ID3D11ComputeShader>       m_biasCs;
    Microsoft::WRL::ComPtr<ID3D11Buffer>              m_biasCb;       // b0: origin, prev-ok, strength (DYNAMIC, 16 bytes)
    Microsoft::WRL::ComPtr<ID3D11Texture2D>           m_biasCur[2];   // this frame's / last frame's glow crop (ping-pong)
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>  m_biasCurSrv[2];
    Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> m_biasCurUav[2];
    Microsoft::WRL::ComPtr<ID3D11Texture2D>           m_biasOut;      // what NGX reads
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>  m_biasOutSrv;
    Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> m_biasOutUav;
    uint32_t                                          m_biasW = 0, m_biasH = 0;   // size of the textures above
    int                                               m_biasIdx = 0;          // m_biasCur[m_biasIdx] = the next write
    bool                                              m_biasPrevOk = false;   // m_biasCur[1 - m_biasIdx] = last frame's crop
    bool                                              m_biasPrevHad = false;  // last frame's pass carried a mask
    bool                                              m_biasFailed = false;   // shader / textures could not be made (logged once)
    uint64_t                                          m_biasRuns = 0;

    // ---- phase 100 motion blur (MbRun) ----
    static int                                        s_mbPct;        // dlaa.ini motion_blur (0..200, 0 = off)
    static bool                                       s_mbShow;       // dlaa.ini motion_blur_show (pink test view)
    bool                                              m_mbOk = false; // SetMotionBlurOk (the caller's per-Run permission)
    Microsoft::WRL::ComPtr<ID3D11ComputeShader>       m_mbCs;
    Microsoft::WRL::ComPtr<ID3D11Buffer>              m_mbCb;         // b0, MotionBlur::kCbFloats, DYNAMIC
    Microsoft::WRL::ComPtr<ID3D11Texture2D>           m_mbTex;        // m_ow x m_oh, the result's format
    Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> m_mbUav;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>  m_mbSrv;
    uint32_t                                          m_mbW = 0, m_mbH = 0;
    DXGI_FORMAT                                       m_mbFmt = DXGI_FORMAT_UNKNOWN;
    float                                             m_mbData[12] = {};      // last uploaded CB (MotionBlur::kCbFloats)
    bool                                              m_mbDataValid = false;
    bool                                              m_mbCsTried = false;    // shader creation failed once: no retry
    bool                                              m_mbTexFailed = false;  // scratch creation failed at m_mbW x m_mbH
    bool                                              m_mbLogged = false;     // first blurred Run logged
    uint64_t                                          m_mbRuns = 0;
    uint64_t                                          m_keptMoves = 0;   // phase 117: KeptMoves
    // ---- phase 81 outside AA (OaaInPlace / OaaArm + OaaDrawBands) ----
    static int                                        s_oaaMode;      // dlaa.ini outside_aa (0..2, default 2)
    static int                                        s_oaaSignX, s_oaaSignY;   // jitter_sign_x / _y (+1 / -1)
    Microsoft::WRL::ComPtr<ID3D11ComputeShader>       m_oaaCs;
    Microsoft::WRL::ComPtr<ID3D11PixelShader>         m_oaaPs;
    Microsoft::WRL::ComPtr<ID3D11Buffer>              m_oaaParams;    // 5 x float4, DYNAMIC, read as Buffer<float4> (t1)
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>  m_oaaParamsSrv;
    Microsoft::WRL::ComPtr<ID3D11SamplerState>        m_oaaSampler;   // linear clamp (s0)
    Microsoft::WRL::ComPtr<ID3D11Texture2D>           m_oaaTex;       // in place: full-size scratch (colour format of the unit)
    Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> m_oaaUav;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>  m_oaaSrv;       // RCAS's border-blend source (Orig) when the pass ran
    uint32_t                                          m_oaaW = 0, m_oaaH = 0;
    DXGI_FORMAT                                       m_oaaFmt = DXGI_FORMAT_UNKNOWN;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>  m_oaaSrcSrv;    // in place: SRV of the game's colour texture (cached)
    ID3D11Texture2D*                                  m_oaaSrcTex = nullptr;   // the texture m_oaaSrcSrv was made for (identity)
    int                                               m_oaaSrcLuma = 0;        // its luma mode (0 encoded, 1 sRGB view, 2 HDR)
    bool                                              m_oaaSrcEncode = false;  // _SRGB-only texture: the CS re-encodes
    float                                             m_oaaData[20] = {};     // last uploaded Params (OutsideAa::kParamFloats)
    bool                                              m_oaaDataValid = false;
    bool                                              m_oaaArmed = false;     // upscale: Composite draws the bands
    ID3D11Texture2D*                                  m_oaaRunTex = nullptr;  // upscale: Run's colour texture (identity, no ref)
    float                                             m_oaaSx = 0.0f, m_oaaSy = 0.0f;   // upscale: the pass's shift (render px)
    bool                                              m_oaaCsTried = false, m_oaaPsTried = false, m_oaaCommonTried = false;
    bool                                              m_oaaTexFailed = false; // scratch creation failed at m_oaaW x m_oaaH
    bool                                              m_oaaLogged[2] = {};    // "first" line per path (in place / upscale)
    uint64_t                                          m_oaaRuns = 0;
    uint64_t                                          m_oaaSkipBound = 0, m_oaaSkipSrc = 0;   // skipped: colour bound for
                                                                                              // output / SRV0 not Run's texture
    // ---- phase 93: the visibility-mask clip of the bands (SetVisibleMask, OaaClip) ----
    std::vector<float>                                m_visTri;               // the hidden triangles (NDC), copied
    uint32_t                                          m_visTris = 0;
    uint64_t                                          m_visKey = 0;           // 0 = no mask: no clip
    OutsideAa::VisRows                                m_vis;                  // per-row visible spans for m_visW x m_visH
    uint64_t                                          m_visBuiltKey = 0;      // the key m_vis was built from (0 = none)
    uint32_t                                          m_visBuiltW = 0, m_visBuiltH = 0;   // the size m_vis was built for (phase 93 review)
    bool                                              m_visBuildFailed = false;
    // OaaClip's cache, one per caller (0 = the bands the outside value is computed / drawn in, 1 = the in-place copy-back's outer
    // bands): the last input and its result
    OutsideAa::Box                                    m_clipIn[2][4] = {};
    int                                               m_clipInN[2] = { -1, -1 };
    uint32_t                                          m_clipInW[2] = {}, m_clipInH[2] = {};
    OutsideAa::Box                                    m_clipOut[2][4 * OutsideAa::kClipStrips] = {};
    int                                               m_clipOutN[2] = {};
    uint64_t                                          m_clipArea[2] = {}, m_clipKept[2] = {};   // that result's band / kept px
    uint64_t                                          m_oaaAreaWin = 0, m_oaaKeptWin = 0, m_oaaClipRuns = 0;   // log window
    // the bands `b[0..n)` of a w x h image clipped to the visible area (cached per `which` on the same input); the box count
    int  OaaClip(int which, uint32_t w, uint32_t h, const OutsideAa::Box* b, int n, OutsideAa::Box* out);

    // ---- v0.7.0 upscale composite (VS + PS draw into the game's RT0 after its blit) ----
    Microsoft::WRL::ComPtr<ID3D11VertexShader>        m_compVs;
    Microsoft::WRL::ComPtr<ID3D11PixelShader>         m_compPs;
    Microsoft::WRL::ComPtr<ID3D11BlendState>          m_compBlend;    // RT0: src-alpha blend, RGB write; RT1..7: no write
    Microsoft::WRL::ComPtr<ID3D11RasterizerState>     m_compRs;       // solid, no cull, no scissor
    Microsoft::WRL::ComPtr<ID3D11DepthStencilState>   m_compDss;      // depth + stencil off
    Microsoft::WRL::ComPtr<ID3D11Buffer>              m_compParams;   // 3 x float4 (Buffer<float4> at t1; no CB slot touched)
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>  m_compParamsSrv;
    bool                                              m_compTried = false;   // EnsureComposite failed once: no retry
    bool                                              m_compPending = false; // Run produced a result for Composite()
    ID3D11ShaderResourceView*                         m_compSrc = nullptr;   // m_sharpSrv or m_outSrv (owned by them)
    ID3D11Texture2D*                                  m_result = nullptr;    // ResultTex() (owned by m_out / m_sharp)
    float                                             m_compData[28] = {};   // last written m_compParams (phase 82: + [3] mix, [4..5] overlay)
    bool                                              m_compDataValid = false;

    // Timestamps: 0 start, 1 after copy-in, 2 after depth convert, 3 after MV, 4 after NGX evaluate,
    // 5 after sharpen, 6 after copy-back. v0.5.7: with the merged MV+depth pass (MV on and Generate ran)
    // stamp 2 is taken right after stamp 1 (depth ~0 ms) and "mv" carries the merged pass.
    // v0.7.0 upscale: stamp 6 is taken after the composite draw (in Composite, after the game's blit Draw) and
    // `tc` right before it; stage 6 = "composite" = t[6] - tc, and the total skips the game's blit (tc - t[5]).
    static constexpr int kStamps = 7;
    static constexpr uint64_t kTimingWarmup = 30;     // v0.5.7: samples skipped after ResetTiming
    struct GpuQ {
        Microsoft::WRL::ComPtr<ID3D11Query> dis, t[kStamps];
        Microsoft::WRL::ComPtr<ID3D11Query> tc;       // v0.7.0: just before the composite draw (split slots only)
        bool inFlight = false;
        bool keep = true;                 // false = Run aborted, timestamps not meaningful
        bool split = false;               // v0.7.0: stage 6 measured by Composite (tc .. t[6])
    };
    GpuQ     m_q[4];
    int      m_qHead = 0, m_qCur = -1, m_qNext = 0;   // m_qNext = next stamp index not yet ended
    bool     m_timing = false;
    double   m_msSum = 0.0;
    double   m_stSum[kStamps - 1] = {};               // per-stage sums (stamp i+1 - stamp i)
    uint64_t m_msN = 0;                               // samples in the current window
    uint64_t m_msWindow = 600;                        // v0.5.7: 240 for the first window after a change
    uint64_t m_msSkip = 0;                            // v0.5.7: landed samples still to drop (warm-up)

    int      m_eye = 0;
    uint32_t m_w = 0, m_h = 0;     // v0.6.4: CROP size (= full at area 100): every private texture + the NGX feature
    uint32_t m_fullW = 0, m_fullH = 0;   // v0.6.4: full tonemap / depth size the crop belongs to
    uint32_t m_rx = 0, m_ry = 0;   // v0.6.4: crop origin in the full image (even px)
    bool     m_crop = false;       // v0.6.4: m_w x m_h != m_fullW x m_fullH (sub-rect path + border blend)
    bool     m_hdr = false;        // v0.8.0: HDR unit (RGBA16F colour textures, IsHDR feature unless dlss_hdr = 0)
    bool     m_badFmtLogged = false;   // v0.8.0: "unsupported colour format" logged once
    bool     m_up = false;         // v0.7.0: DLSS upscaling (output != render); m_out / m_sharp / NGX target = m_ow x m_oh
    uint32_t m_outFullW = 0, m_outFullH = 0;   // v0.7.0: full output size (0 without upscale)
    uint32_t m_ow = 0, m_oh = 0;   // v0.7.0: output rect size (= m_w x m_h without upscale)
    uint32_t m_oxc = 0, m_oyc = 0; // v0.7.0: output rect origin in the full output (= m_rx, m_ry without upscale)
    bool     m_resetPending = false;   // v0.6.4: rebuilt / rect moved -> next Evaluate drops history
    float    m_cu = 0.5f, m_cv = 0.5f; // v0.6.4: optical centre (uv) the rect is centred on
    bool     m_ready  = false;     // NGX + textures valid for m_w x m_h (of m_fullW x m_fullH)
    bool     m_failed = false;     // init failed for these dims; no retry until dims change
    bool     m_deferred = false;   // v0.7.8: the last Run waited (shader warm-up / creation budget), see Deferred()
    bool     m_lastMvDone = false, m_lastReset = false, m_lastSharpened = false;   // v0.7.8 capture info of the last Run
    bool     m_menuUnit = false;       // v0.10.0 phase 17: SetMenuUnit (core shaders only + still-camera fallback)
    bool     m_stillActive = false;    // v0.10.0 phase 17: the last Run ran on R = identity (no candidates yet)
    uint64_t m_stillFrames = 0;        // v0.10.0 phase 17: Runs on the still-camera fallback in total

    // ---- v0.10.0 phase 7: the parked colour set (the other kind, same sizes; see the header comment) ----
    struct ColourSet {
        DlaaProcessor dlaa;                            // its own NGX feature (own history)
        Microsoft::WRL::ComPtr<ID3D11Texture2D>           colorIn;
        Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>  colorInSrv;
        Microsoft::WRL::ComPtr<ID3D11Texture2D>           out;
        Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> outUav;
        Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>  outSrv;
        Microsoft::WRL::ComPtr<ID3D11Texture2D>           sharp;
        Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> sharpUav;
        Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>  sharpSrv;
        bool     sharpRes = false;
        bool     hdr = false;
        bool     valid = false;                        // built (textures + feature) for the unit's current sizes
        bool     resetPending = false;                 // its next evaluate drops history (fresh build / rect move)
        uint64_t lastRun = 0;                          // m_runSerial of its last evaluation
    };
    ColourSet m_park;
    uint64_t  m_runSerial = 0;                         // evaluations of this unit (Run + Warm)
    uint64_t  m_lastRunSerial = 0;                     // m_runSerial of the ACTIVE set's last evaluation
    bool      m_parkFailed[2] = { false, false };      // building that kind as the other set failed at these sizes (no retry)
    bool      m_altFailed = false;                     // the last Run asked for a kind whose set could not be built
    bool      m_warmable = false;                      // m_depthR32 / m_mv hold the last successful Run's pass (Warm may borrow)
    uint64_t  m_swaps = 0, m_setBuilds = 0, m_warms = 0;
    uint64_t m_frames = 0;
    uint64_t m_evalFails = 0;
};

#endif // WITH_DLAA
