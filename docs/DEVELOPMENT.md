# ETS2 & ATS: DLAA & DLSS Injection Mod — development notes

Internals and history of the injector. For installing and using the mod, see the
top-level [`README.md`](../README.md). Companion docs:

- [`DLAA_INTEGRATION.md`](DLAA_INTEGRATION.md) — NGX/DLSS integration, jitter and motion-vector details.
- [`CAPTURE_FINDINGS.md`](CAPTURE_FINDINGS.md) — RenderDoc findings about the ETS2/ATS frame (buffers, passes, VR eye structure).
- [`KEYS.md`](KEYS.md) — the hotkey cheat sheet.

A from-scratch DLAA anti-aliasing injector for Euro Truck Simulator 2 and
American Truck Simulator (Prism3D engine, DirectX 11.1), targeting both flat and
VR (OpenXR, e.g. Virtual Desktop).

> **v0.7.7 (re-bindable hotkeys):** every hotkey is an action with a binding in `dlaa.ini` (`key_mode_cycle`,
> `key_model_1..4`, `key_area_down/up`, `key_sharpen_down/up`, `key_width_down/up`, `key_dlaa_toggle`, `key_save`,
> `key_upscale_toggle`, `key_mv_toggle`, `key_mv_debug`, `key_passive`, `key_jitter_only`, `key_selftest`,
> `key_snapshot`, `key_trace`, `key_jitter_sign`; value `[Shift+][Ctrl+][Alt+]Key` or `none`, defaults = the old keys).
> Same rules as before (down-edge, focused game, exact modifiers, top-level Present); one per-VK edge table
> (`PollKeys`) replaces the F-key-only one. Bad values log a warning and keep the default; duplicate combos warn
> at load. See [`KEYS.md`](KEYS.md).
>
> **v0.7.3 – v0.7.5 (after the status below):** v0.7.3 flat: a blit RT with exactly the backbuffer's size and
> format is the backbuffer (the `GetBuffer(0)` pointer of the last Present is not always the texture the game
> blits into; the blit was taken for a VR eye and the mod stuck in VR mode). v0.7.4: flat / VR comes from the
> launch options at load (`-openxr` / `-oculus` = VR; log `launch mode: VR|FLAT`); flat never
> switches to VR and always uses `dlaa_area` 100 (outside the area the image is the raw jittered frame, which
> flickers on a monitor); VR always ignores the backbuffer (mirror). v0.7.5: the log file is only written with
> `debug = 1` in `dlaa.ini` (`src/log.h`, checked once at the first `Log` call). Phase 39: replaced by `log_level` (0 off,
> 1 errors = default, 2 warnings, 3 info, 4 debug; `debug = 1` without a `log_level` line = 4), see the table below.
>
> **Status: v0.7.2 — real DLSS upscaling (render res < output res) on top of the v0.6.5 per-eye DLAA (VR /
> OpenXR + flat), plus the plain-`End` mode cycle (DLAA → DLSS → off, saved to `dlaa.ini`).** v0.6.5 runs in
> VR; the v0.7.x upscale path is built but has not yet been run in the game.
> With `dlss_upscale = 1` (default) and the game's `r_scale_x` / `r_scale_y` below 1, NGX renders from the
> scene size to the eye texture / backbuffer size and the result is composited into the eye image after the
> game's own blit (see "DLSS upscaling" below). Equal sizes or `dlss_upscale = 0` = the v0.6.5 DLAA
> path, unchanged. One `SceneDlaa` per eye (own NGX DLSS feature, textures, motion-vector state); the eye blit
> is detected by shape (see "VR / per-eye" below). Hooks: `OMSetRenderTargets`, `RSSetViewports`,
> `DrawIndexed`, `Draw`, `ClearDepthStencilView`, the `Discard*` calls, `Present`. Motion vectors are
> camera-reprojection (see "Motion vectors" below).

---

## Why this architecture

Written from scratch against the public NVIDIA DLSS SDK and RenderDoc captures of
the game's own frame. It is built on:

- **NGX / DLSS SDK** (`NVSDK_NGX_*`, preset `DLSS.Hint.Render.Preset.DLAA`) —
  DLAA = DLSS at native scale (ratio 1.0).
- **Reconstructed motion vectors** — the engine has **no native velocity buffer**, so
  MVs are computed. This is the hard 80%, and the part most likely to need work
  after a game update.
- **D3D11 / DXGI hooks** (MinHook) and hotkeys with beeps for tuning; no overlay.
- **No OpenXR calls** — VR is handled by hooking at the **D3D11
  render-target level**, so each eye's pass flows through the same DLAA path.

### Two deliberate choices

1. **Loader = `dinput8.dll` proxy, not a `dxgi.dll` proxy.** A `dxgi.dll` proxy
   must also forward DXGI's internal *ordinal* exports that `d3d11.dll` imports,
   or the game crashes at launch. ETS2/ATS already load `dinput8.dll` (only 5
   simple exports to forward), so it's a clean, low-risk vector. We still get "DXGI injector" behavior by
   hooking `IDXGISwapChain::Present`.

2. **`Present` is the flat path only.** In VR, `Present` carries the desktop
   **mirror** window, *not* the per-eye images submitted to the runtime. DLAA in
   VR must run on the **eye render targets** — a device-context-level hook (v0.5),
   not `Present`. v0.1 deliberately proves the simpler hook first.

---

## Pipeline (target)

```
game frame -> [Present / RT hook]
                 grab: color RT (pre-UI), depth buffer
                 compute: motion vectors   <-- the hard part
                 NGX DLAA (scale 1.0, preset DLAA)
                 write AA'd color back -> HUD on top -> real Present
```

For ETS2/ATS the world is mostly **static** and you fly a camera through it, so
**camera-only reprojected MVs** (depth + prev/cur view-projection) get ~80%
quality on the first pass — only traffic, wheels and your own body ghost. Good
enough for an MVP; dynamic-object MVs are polish.

---

## Build

Requires Visual Studio 2022 (MSVC, x64) + CMake ≥ 3.20. MinHook is fetched automatically by CMake (needs git + internet on first configure).

DLAA is compiled in automatically when `external/DLSS` exists (a clone of the
public NVIDIA SDK, git-ignored for license reasons; tested with DLSS SDK 310.9.1):

```bash
git clone --depth 1 https://github.com/NVIDIA/DLSS external/DLSS
```

Without it the build is the logging-only injector (`-DWITH_DLAA=OFF` forces that).

```bash
cmake -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
```

Output: `build/Release/dinput8.dll`.

v0.10.0 WARP harness for the per-draw motion vectors (no game needed): `tests\build_drawid_harness.bat` builds
`build\tests\drawid_harness.exe` with `cl` (Visual Studio 2022) from `tests/drawid_harness.cpp` + the injector's
`motion_vectors.cpp`, `draw_ids.cpp`, `shader_cache.cpp` (phase 7: + `scene_dlaa.cpp` and `tests/fake_dlaa.cpp`, a stand-in
NGX). Run it with no arguments (all scenes) or `[scene 1..12] [snap
px] [debug | nocons | nofwd | noattach | notwin | noinherit | noparent | parentconj | nodepth]`; exit code 0 = every check
passed (77804 checks at v0.10.0 phase 6: S1-S4 46740 + the mirror scene S5 9277 + the consensus / forward-id scene S6 15895 +
the plate / attach / twin scene S7 3687 + the rigid-parent scene S8 2205; 81011 checks at phase 6c: S1-S7 unchanged, S8 2706
(+ the far 24x8 px plate, instanced background + text, bottom-edge plate) and a second S8 run with a 6 px march reach, "S8 short
reach", 2706 (plate text only through the 2nd pass); 81033 checks at phase 7: S1-S8 unchanged + the pre / post-tonemap stage
scene S9 22 (DlaaStage hysteresis, SceneDlaa's two colour sets, the per-pass flow); 81041 checks at phase 8: S1-S9 unchanged
(with the phase-8 defaults) + the pass-slot texture pool S10 8; phase-8 knobs from the 3rd argument on: `legacy` (every phase-8 cut
off = the phase-7 behaviour), `vres=2|4`, `cap=N`, `cands=N`, `drop=N`, `inst=0|1`, and the COMPARISON mode `cmpdump=FILE` (write
every frame's motion vectors) / `cmp=FILE` (compare with them, per pixel: run the reference with `legacy`); every scene also prints
its phase-8 counters and a "WARP perf" line (per-sub-pass timers on WARP = CPU figures, not GPU numbers); 100066 checks at phase 9:
S1-S10 unchanged (bit-identical motion vectors to the phase-8 binary's `cmpdump` with the folded dispatches) + the view unit
checks 10 + S11 16102 (= S6 + two SHADOW pipelines: the DLAA-area clip around an off-centre optical centre, full / 1/2-resolution
forward depth, compared with the whole-image pipeline every frame) + S12 2913 (= S8 + the same shadows); phase-9 knobs: `nofold`
(the phase-8 chain of separate dispatches), `mutclip` / `mutview` (S11 / S12 mutations: the G-buffer replay without its clip / the
1/2-resolution forward re-draw without the halved viewport -- they must FAIL); `debug` = under the D3D11 debug layer; `nocons` /
`nofwd` = S6 with the consensus camera R / the forward ids switched off, `noattach` = S7 with mv_fwd_attach_m = 0, `notwin` =
S7 with mv_drawid_twin = 0, `noinherit` = both (these three also switch the rigid parents off), `noparent` = S8 with
mv_drawid_parent = 0, `parentconj` = S8 with the row-vector formula typed into the column-vector code, `nodepth` = S8 without
the vote's depth test -- mutations, they must FAIL); 100686 checks at phase 10: S11 / S12 gain three BATCH shadows each (+620
checks: the forward depth only recorded during the forward pass and re-drawn in one go after the snapshot, as inject.cpp's
FwdBatch -- full resolution without the occlusion init must be bit-identical to the interleaved re-draw, full / 1/2 resolution WITH
the init (`DrawIdRecord::InitFwdDepth`) must keep every RED id and motion vector and the GREEN ids where the forward depth won);
phase-10 knobs: `listed=N` (mv_parent_max_listed), `medium` / `low` (the per-draw parts of those perf profiles: vote res 4, march
cap 24000, mv_inst_replay 1, listed 64 / 32 -- informational, `inst=1` alone already changes S8's instanced-plate checks).
Phase 14 (static replay skip): `rstatic=E` runs S1-S4 and the new S13 (S1 with every vehicle parked until frame 40, then
accelerating) through the static gate -- skipped draws must own no id pixel, keep the camera R and their state, a skipped MOVER
may keep the camera R for at most 2 frames in a row, and the gate must skip something; S13 also runs in the plain set (111238
checks without rstatic). S6, S7 and S8 (consensus convoy, plates by twin / attach, view-space + instanced plates on a turning
trailer that moves from frame 0) also run gated (their own id / parent / MV checks + "the gate must skip something"). `cmpdump`
without / `cmp` with `rstatic=4`: S1-S4 and S6-S8 0 px differ; S13 785 px in 2 frames (max 0.24 px: the start lag). Run this
comparison after any change to the gate or the vote.
Phase 18 knobs: `fold=0|1|2|3` (mv_fold_dispatch, phase 37: 3 = default; `nofold` = 0), `nocompact` (mv_vote_compact 0), `cabmin=N` (mv_cons_min_cabin) and
`hw` (the hardware adapter instead of WARP: the per-scene perf line then shows real GPU ms; the checks still pass on an RTX 5090).
Phase 19: scene 17 = S17 (car, the interior's big draws with their MVP one cb0 row later, the in-game signature) + S17b (car with a
valid interior: one big body draw against a 2-draw swinging tag); knobs `cabsmall=N` (mv_cabin_small, 0 = off) and the mutation
`mutshape` (the MVP-shape rule off, here and in pass A). Full run 134981 checks (133103 + S17 1184 + S17b 694).
What it covers: `docs/DLAA_INTEGRATION.md`, "Per-draw motion vectors
(v0.10.0)" (+ "Phase 3", "Phase 4", "Phase 5", "Phase 6", "Phase 6b", "Phase 6c", "Phase 9", "Phase 10") and "Mirror units (v0.10.0)". The pre-tonemap DLAA (phase 4 job B) is
inject.cpp plumbing around SceneDlaa::Run and is not covered by the harness (game only); phase 7's stage logic and SceneDlaa's
two colour sets are (S9), the forward-leave / discard hooks are not.

The version string in the load-log line comes from `project(... VERSION x.y.z)` in
`CMakeLists.txt` via the `DLAA_INJECTOR_VERSION` compile definition — bump it there
(and in the doc headers) only.

## Install / test

1. Back up first. Locate the game exe folder, e.g.
   `<game>\bin\win_x64\`.
2. Copy `dinput8.dll` there. (Remove any other mod's `dinput8.dll`/`dxgi.dll` first —
   only one input proxy can win.)
3. **Flat test:** launch the game normally. A `dlaa_inject.log` should appear in
   `bin\win_x64\` containing `injector v0.7.2 loaded`, five `hook installed` lines
   (Present, OMSetRenderTargets, RSSetViewports, DrawIndexed, Draw; plus the trace hooks and
   ClearDepthStencilView), `MV: ready`, `MV: first candidates collected`, `MV: CB-copy check` (the 16 floats
   must not be all zero), `jitter pass: ...` lines, `scene depth G-buffer pass`, `swapchain blit detected`,
   `eye blit detected: eye=0`, `DLAA: NGX feature created for eye 0`, and a `DLAA heartbeat` every 600 frames.
   DLAA also needs `nvngx_dlss.dll` (the game folder already ships one; the SDK's is
   in `external/DLSS/lib/Windows_x86_64/rel/`). To test with DLAA bypassed (detect +
   log only) create an empty `dlaa_off.txt` next to `dinput8.dll` before launch (DLAA then
   starts OFF; `Shift+F11` can still switch it on). The log is opened share-read, so
   you can tail it while the game runs.
4. **VR test:** add `-openxr` to the Steam launch options,
   start Virtual Desktop, launch. Confirm `Present` still fires (its resolution is the
   mirror window, expected). With v0.5.0 the log should show `eye blit detected: eye=0` and `eye=1`
   (src = scene size, RT = 6120x6496 eye texture), `eye depth snapshot: eye=0 captured ...`, two
   `NGX feature created for eye N` lines, the `frame #n summary` lines for the first Presents, and
   `DLAA GPU cost eye N` every 600 frames. See "VR / per-eye".

If the game fails to start, the most likely cause is `bin\win_x64\` being
read-only (Steam verify) or an antivirus quarantining an unsigned DLL.

---

## Controls / config

**v0.7.2 hotkeys** (scheme since v0.6.5; v0.7.0 adds `Ctrl+F4`, v0.7.2 adds the plain-`End` mode cycle). Apart
from `End`, every control is an F-key with exactly one modifier (the mod is operated blind in a VR
headset, so the scheme is uniform): **Shift + F-key = user keys**, **Ctrl + F-key = debug keys**. The modifier
must match exactly — a bare F-key, the wrong modifier, or any combination that also holds Alt does nothing. All
keys require the game window to be focused and fire on the key's down-edge. (See [`KEYS.md`](KEYS.md) for a printable
cheat sheet.)

### User keys — Shift + F-key (Ctrl and Alt NOT held)

| Key | Action | Feedback |
|-----|--------|----------|
| `End` (no modifier, v0.7.2) | Mode cycle DLAA → DLSS → off; saved to `dlaa.ini` key `mode` (`1` / `2` / `0`) at once and used at the next start. DLAA = NGX at render res + game stretch (`dlss_upscale` off), DLSS = NGX upscales to the eye texture. The render size is the game's `r_scale`; at 100 % both modes give the same picture | 1 × 1200 Hz = DLAA, 2 × 1200 Hz = DLSS, 300 Hz = off |
| `Shift+F1` | DLAA model 1 = preset `default` (driver pick) | 1 × 880 Hz |
| `Shift+F2` | DLAA model 2 = preset `E` | 2 × 880 Hz |
| `Shift+F3` | DLAA model 3 = preset `F` | 3 × 880 Hz |
| `Shift+F4` | DLAA model 4 = preset `M` | 4 × 880 Hz |
| `Shift+F5` | DLAA area −10 % (10..100; 40..100 before v0.10.0 phase 15, 20..100 until phase 24) | 3 beeps at `300 + 6·area` Hz; low 200 Hz at the 10 limit |
| `Shift+F6` | DLAA area +10 % | 3 beeps at `300 + 6·area` Hz; low 200 Hz at the 100 limit |
| `Shift+F7` | Sharpen strength −0.1 (0..2, phase 104) | 1 beep at `400 + 800·sharpness` Hz; low 200 Hz at a limit |
| `Shift+F8` | Sharpen strength +0.1 | 1 beep at `400 + 800·sharpness` Hz; low 200 Hz at a limit |
| `Shift+F9` | Sharpen width (RCAS radius) −0.5 (1..4) | 2 beeps at `400 + 250·radius` Hz; low 200 Hz at a limit |
| `Shift+F10` | Sharpen width +0.5 | 2 beeps at `400 + 250·radius` Hz; low 200 Hz at a limit |
| `Shift+F11` | DLAA on/off (jitter + evaluate) | 1200 Hz = ON, 300 Hz = OFF |
| `Shift+F12` | **Save** `dlss_preset` / `dlaa_area` / `sharpness` / `sharp_radius` / `dlss_upscale` to `dlaa.ini` | rising 600 → 900 Hz (120 ms each) on success; one long 200 Hz (400 ms) on failure |

Model select is a **direct** pick (replaces the old cycle): selecting the model that is already active just
re-beeps and does **not** recreate the NGX feature. A real change recreates both eyes' NGX feature and resets
the DLSS history; if NGX cannot create the preset it falls back to `default` (long low tone + 1 beep). Area
changes recreate each eye's crop textures + NGX feature at the next blit (one hitch) and reset its history.
**Save** rewrites `dlaa.ini` in place, preserving every other line (comments, blanks, other keys); it writes to
`dlaa.ini.tmp` and atomically replaces the original, so a failed write cannot destroy the file. After a preset,
area, sharpness or radius change the GPU timing windows restart (the next `DLAA GPU cost eye N` line after 240
timed frames, and one `rate after change: ...` line 300 blits later).

### Debug keys — Ctrl + F-key (Shift and Alt NOT held)

| Key | Action | Feedback |
|-----|--------|----------|
| `Ctrl+F4` | DLSS upscale on/off (v0.7.0; off = DLAA at render res, the v0.6.5 path). Both eyes rebuild their textures + NGX feature at the next blit, history reset | 1200 Hz = ON, 300 Hz = OFF |
| `Ctrl+F5` | Motion vectors on/off (off = zero MVs) | — (log + DLSS history reset) |
| `Ctrl+F6` | MV debug view (blit source = `(0.5+mv.x/16, 0.5+mv.y/16, cabin?1:0)`; gray = still, blue = cabin; needs DLAA on; v0.7.0 upscale: drawn by the composite, render-size MVs scaled up to output size; v0.9.0 `mv_objects=1`: magenta = pixel of a stencil object id with its own R this frame, orange = id without a usable R (camera R used; r4: no trusted non-spinning member this frame, or vetoed: a tagged draw contradicted the id's motion); v0.9.0 r2: cyan = identity rejected by the r2 rules in the last readbacks (stencil id 15 reserved while the view is on, camera R)) | — |
| `Ctrl+F7` | Passive mode on/off (no jitter / MV copies / depth snapshot / evaluate / readbacks; tracking + GPU timers only) | 1 low tone = ON, 2 = OFF |
| `Ctrl+F8` | Jitter-only debug (jitter on, DLAA evaluate skipped = raw jittered image) | — (DLSS history reset) |
| `Ctrl+F9` | Self-test (cycles OFF, the 4 jitter signs, jitter-only; dumps lossless BMP frames to `dlaa_selftest\`; v0.7.0 upscale: the DLAA modes dump the DLSS output at output res, OFF / jitter-only the raw render-res frame) | — |
| `Ctrl+F10` | NGX input snapshot (2 frames to `dlaa_snap\<n>_blit<blit>\` (one folder per press, phase 24b): color-in / out BMP, MV / depth `.bin`, info txt; needs DLAA on; v0.7.0 upscale: `out` = the DLSS output rect at output res) | — |
| `Ctrl+F11` | Frame trace (~2 frames of RT binds / viewports / draws / copies / clears to `dlaa_trace.txt`) | — |
| `Ctrl+F12` | Cycle NGX jitter sign (−1,−1) → (+1,+1) → (+1,−1) → (−1,+1) | — (DLSS history reset) |

The self-test dumps eye 0 only in VR (~89 MB per BMP at 4592×6496); snapshots are several GB (both eyes,
`_e0`/`_e1` suffix). The frame trace also fires once automatically when the Present count reaches
`trace_auto_frame`. Same resource pointer in the trace = same texture.

- **`dlaa.ini`** (optional, next to `dinput8.dll`, `key=value` lines, `#` or `;` comments; written by `Shift+F12` / `End`):

  | key | default | meaning |
  |-----|---------|---------|
  | `jitter_enabled` | `1` | `0` = never jitter (DLAA then only temporally smooths) |
  | `jitter_phases`  | `8` | length of the Halton(2,3) jitter sequence (v0.5.7: was 16) |
  | `light_redraw_jitter` | `1` | phase 55: `1` = the lighting pass's mesh redraws (depth GREATER_EQUAL / EQUAL, no depth write, depth bias) are rasterized with the G-buffer's jittered viewport; `0` = the whole lighting pass keeps the game's viewport (lit areas under canopies flicker). Startup only |
  | `jitter_sign_x`  | `-1` | sign applied to the X offset handed to NGX (`-1` or `1`) |
  | `jitter_sign_y`  | `-1` | sign applied to the Y offset handed to NGX (`-1` or `1`) |
  | `mv_enabled`     | `1`  | `0` = zero motion vectors (start state of `Ctrl+F5`) |
  | `mv_near_reject_m` | `30` | float metres; world pairs whose object-origin view depth is below this are excluded from the medoid (own truck/trailer move with the camera); ignored if it would leave no pair |
  | `mv_ego_origin_m` | `8` | float metres 0..30 (v0.6.0); world draws whose object origin is closer than this are ego candidates (own truck exterior) |
  | `mv_ego_pixel_m` | `3` | float metres 0..20 (v0.6.0); world-layer pixels closer than this use the ego reprojection `R_ego`; `0` = off |
  | `mv_sample_shift` | `2` | int 0..4 (v0.6.3); a G-buffer draw is an MV candidate only when `hash(indexCount,startIndex,baseVertex) & ((1<<shift)-1) == 0` (same draws every frame); `0` = every draw (old behaviour), `2` = ~1/4 |
  | `mv_world_slots` | `40` | int 1..128 (v0.6.3); world (layer 0) MV-candidate cap per pass (replaces the old 128 limit) |
  | `mv_cabin_slots` | `24` | int 1..128 (v0.6.3); cabin (layer 1) MV-candidate cap per pass (replaces the old 128 limit) |
  | `gpu_timing` | `-1` | `-1` = GPU timestamp queries around each eye's DLAA work at log level 4 (phase 45; was: VR only), `0` = off, `1` = on (flat too); logs avg ms per eye every 600 frames. v0.6.2: also the whole-frame `GPU spans [...]: scene .. ms/frame \| gbuf .. ms/pass` line every 300 frames, with DLAA ON, OFF or passive |
  | `trace_auto_frame` | `0` | auto-run the frame trace once when the Present count reaches this; `0` = off (`Ctrl+F11` always works) |
  | `dlss_preset` | `default` | DLSS render preset for DLAA (`default`, `J`, `K`, `L`, `M`, `E`, `F`); models 1–4 (`Shift+F1`..`F4`) select `default`/`E`/`F`/`M`; written by `Shift+F12`. v0.7.0: applied to every DLSS quality mode (all hint parameters), so it also picks the model while upscaling |
  | `sharpness` | `0.4` | RCAS sharpen strength after DLAA, 0..2 (phase 104; `0` = pass skipped); `Shift+F7`/`F8` adjust; written by `Shift+F12` |
  | `sharp_radius` | `1.5` | RCAS ring-tap radius in texels, 1..4 (bilinear taps); `Shift+F9`/`F10` adjust (v0.5.8); written by `Shift+F12` |
  | `dlaa_area` | `100` | int 10..100 (v0.6.4; 40..100 before v0.10.0 phase 15, 20..100 until phase 24): DLAA runs on a rect of this % of each eye image's width AND height (pixel count ~ area²), centred on the eye's optical centre; `100` = whole image (v0.6.3 behaviour); `Shift+F5`/`F6` adjust; written by `Shift+F12` |
  | `dlaa_area_feather` | `96` | int 0..512 px (v0.6.4): blend ramp from the raw frame to the DLAA result at the rect edges that lie inside the image; `0` = hard edge (render px; v0.7.0 upscale: scaled per axis to output px) |
  | `dlss_upscale` | `1` | `0`/`1` (v0.7.0): DLSS upscaling from the scene size to the eye texture / backbuffer size whenever that is larger (see "DLSS upscaling"); `0` = always DLAA at render res (v0.6.5 path); `Ctrl+F4` toggles; written by `Shift+F12` |
  | `mode` | *(absent)* | `0`/`1`/`2` (v0.7.2): start mode written by the plain `End` key — `1` DLAA, `2` DLSS, `0` off. When present (and no `dlaa_off.txt`) it wins over `dlss_upscale` at startup. `End` cycles and rewrites it |
  | `beeps` | `1` | `0` = no audible feedback for the hotkeys |
  | `log_level` | `1` | phase 39: `0` off, `1` errors (`LogErr`, "ERROR " in the file), `2` + warnings (`LogWarn`, "WARN  "), `3` + info (`Log`: one-time state lines), `4` + debug (`LogDbg`: periodic statistics, tracing, dumps; also `perf_timers` / `cpu_prof` = -1 on, `vrs_debug`, `did_shadow_verify` -1 = 64, the frame-end rule's counting); a number or the name. The file is created at the first line that passes. A filtered call = one atomic load. Live: the menu's `Logging` row (`LogSetLevel`); its cost column shows the logging cost (CPU ms per frame inside `LogImpl`; the sentence: lines/s, + the CPU profiler's own cost at 4) |
  | `debug` | `0` | v0.7.5: `1` / `true` / `yes` / `on` = write `dlaa_inject.log`; default off (no file is created). Phase 39: `1` = `log_level` 4 when there is no `log_level` line; `0` has no effect |

  The values in use are logged at startup. If the image shimmers or looks doubled
  with DLAA on, try flipping the signs (4 combinations).

## DLSS upscaling (v0.7.0)

The game's render-scale cvars `r_scale_x` / `r_scale_y` shrink only the **scene** texture (what the eye blit
reads); the eye texture (VR) / backbuffer (flat) keeps its size and the game's blit stretches the scene into it
bilinearly. So "scene size vs blit target size" *is* the render scale. With `dlss_upscale = 1` (default) and a
blit target larger than the scene in at least one axis, NGX renders **from the scene size to the blit target
size** (real DLSS super resolution) and the game's bilinear stretch is replaced by the DLSS result. With equal
sizes, or `dlss_upscale = 0` / `Ctrl+F4` off, it is the v0.6.5 DLAA path, unchanged.

Set **both** `r_scale_x` and `r_scale_y` in `Documents\Euro Truck Simulator 2\config.cfg`
(game closed), e.g. `uset r_scale_x "0.667"` and `uset r_scale_y "0.667"`:

| DLSS mode | `r_scale_x` = `r_scale_y` | output / render per axis | pixels rendered |
|-----------|---------------------------|--------------------------|-----------------|
| Quality | `0.667` | 1.5 | 44 % |
| Balanced | `0.58` | 1.72 | 34 % |
| Performance | `0.5` | 2.0 | 25 % |

DLAA without upscaling = `dlss_upscale = 0` (or `Ctrl+F4` off) at any `r_scale`. v0.7.1: VR at
`r_scale_x = r_scale_y = 1` (eye texture == scene size) now gets DLAA too. A scene-sized blit is accepted when its
source is the texture the last tonemap draw (RGBA16F scene -> RGBA8 scene-size RT) wrote and its RT is a different
texture. Not yet run in the game: if the game skips the blit at 100 % (tonemap straight into the eye texture) the
log shows no `eye blit detected` line and DLAA stays off.

The mode is picked automatically from the size ratio (per-axis geometric mean, nearest of 1.3 UltraQuality /
1.5 Quality / 1.7 Balanced / 2.0 Performance / 3.0 UltraPerformance); anisotropic scales work too (e.g.
`r_scale_x 0.75`, `r_scale_y 1` = ratio 1.33 × 1.0, geomean 1.15 → UltraQuality; if NGX rejects UltraQuality
the feature is retried once as Quality). The `Shift+F1..F4` model choice applies in every mode.

- **How it is drawn.** colorIn, depth and motion vectors stay at render size (MVs in render pixels, NGX flag
  `MVLowRes`); the NGX output and the RCAS sharpen run at output size (sharpen width = output texels). Nothing is
  copied back over the scene texture: the game's own blit runs first (that is the picture outside the DLAA area),
  then our fullscreen-triangle VS + PS draws the DLSS result into the same render target, viewport = the DLAA rect
  in output space, alpha-blended with the `dlaa_area_feather` ramp (scaled to output px; alpha 1 everywhere at area
  100), RGB only (the target's alpha is untouched). If the game's blit reads the scene through an `_SRGB` view the
  PS decodes to linear first, so the result matches the game's blit in brightness. Every piece of graphics state
  the draw changes is saved and restored.
- **Jitter.** Halton phases while upscaling = `max(jitter_phases, round(jitter_phases × output/render pixels))`
  (NVIDIA: 8 × ratio²), e.g. 8 → 18 at Quality; jitter stays in render pixels.
- **Fallback.** If NGX cannot create the upscale feature for a size, that size falls back to DLAA at render res
  (log line + one long low tone); `Ctrl+F4` off/on retries.
- **Debug views.** `Ctrl+F6` MV view: render-size MVs scaled up to the output rect and drawn by the composite.
  `Ctrl+F10` snapshot: `color_in` / `mv` / `depth` are render-size (crop), `out` is the DLSS output rect at output
  res (not the blit source); the info txt has `upscale`, `render_size`, `output_size`, `output_rect_origin`,
  `output_rect_size`, `dlss_quality`. `Ctrl+F9` self-test: the DLAA modes dump the DLSS output (output res), OFF /
  jitter-only dump the raw render-res frame, so the files of one run have two sizes.
- **Logs.** `DLSS upscale ACTIVE at blit #N: render (scene) 4592x6496 -> output 6120x6496 at (0,0) in RT 6120x6496
  ... | blit SRV0 view fmt=.. | RTV view fmt=..` (once, and on every change), `DLAA: ready -- 4592x6496 -> 6120x6496
  (DLSS UltraQuality, ratio x1.333 / y1.000, MVLowRes), preset=...`, `DLAA: NGX feature created for eye N -- DLSS
  UltraQuality upscale: render ... -> output ...`, `DLAA upscale rect: eye N render (x,y) WxH ... -> output (x,y)
  WxH ...`, `DLAA upscale composite: eye N first draw -- ...`, `jitter: 11 Halton phases now ...`. The GPU cost line's
  last stage is `composite` (our draw only, the game's blit excluded), and every `[preset=.. area=..]` tag ends in
  `up=4592x6496->6120x6496` (or `up=off`); the `config (...)` line has `dlss_upscale=`.

## DLAA area (v0.6.4)

In the headset only the centre of each eye image is seen sharply; the lens blurs the outer part and some of it is
not visible at all. Every DLAA stage scales with the pixel count, so `dlaa_area` (or `Shift+F5`/`F6` live) limits
the whole pipeline -- copy-in, depth + motion vectors, NGX, sharpen, copy-back -- to a rect of `area` % of the
width and of the height (each rounded to a multiple of 8). At 70 % that is 49 % of the pixels.

- **Centre.** The rect is centred on that eye's optical centre `uv = (0.5 - p/2, 0.5 + q/2)`, with `p` / `q` the
  projection's x / y skew, read from the same async MVP readback that verifies the eye map (mean of the last 16
  readbacks). Logged once per eye: `DLAA area: eye N optical centre uv=(u, v) from p=.. q=..`. Until it is known
  (and always in flat mode) the image centre is used. It is only re-adopted when it moves by more than 0.01 (a rect
  move resets that eye's DLSS history). The rect is clamped into the image; its origin is an even pixel.
- **Border.** At the rect edges that lie inside the image the result is blended into the raw frame over
  `dlaa_area_feather` px (default 96; smoothstep ramp per axis, the two axes multiplied). For this the sharpen pass
  always runs while `area` < 100, also at sharpness 0 (it then only blends). **Outside the rect the image is the raw
  jittered frame** (no anti-aliasing there).
- **Logs / snapshot (`Ctrl+F10`).** `area=N` is part of the `[preset=.. sharp=.. r=..]` tags (GPU cost, GPU spans, rate lines) and of
  the `config (...)` line. `DLAA: NGX feature created for eye N -- WxH at rect origin (x,y) of WxH (area=N%)`.
  The snapshot `color_in` / `mv` / `depth` files are crop-sized; `out` is still the whole blit source (shows the border);
  the info txt has `dlaa_area`, `rect_origin`, `rect_size`, `full_size`, `optical_centre_uv`.

## Jitter

DLSS needs each frame rasterized at a different sub-pixel offset. ETS2/ATS do not
do that, so v0.3.1 injects it: `ID3D11DeviceContext::RSSetViewports` is hooked and,
during the scene G-buffer and forward passes only, the first viewport's
`TopLeftX/Y` is shifted by a Halton(2,3) offset in [-0.5,+0.5) px (D3D11 viewports
take floats, so this jitters rasterization exactly, with no cbuffer patching). The
same offset (times the configured sign) is passed to NGX. v0.5.0: the Halton phase advances once per
Present frame, so both VR eyes use the same phase. See [`DLAA_INTEGRATION.md`](DLAA_INTEGRATION.md).
v0.10.0 phase 23: the shifted world / mirror viewport is issued 1 px larger on the right and bottom (`jitter_overscan`, default
1): with the game's W x H a negative shift left the last pixel column / bottom row unrendered (see "Phase 23" below).
v0.10.0 phase 25: a FULL-SCREEN draw inside a jittered world / mirror pass (3 / 4 vertices, viewport depth range 0..1: the
game's fog triangle in the forward pass, which samples the scene by interpolated UV) is issued with the game's OWN viewport
(`hkDraw`, no shift, no overscan) and the shifted one is re-issued after it. Shifted, it read the neighbour texel over much of the
picture (shift + the phase-23 scale), at every silhouette the neighbour's depth: a dark 1 px line on the horizon and around bushes
(ATS flat 2026-10-10, `Ctrl+F10` color_in: sky 204 / line 25 / hill 120; gone with DLAA off). Log line `jitter (v0.10.0 phase 25)`.
Phase 55: the LIGHTING pass (2 RTVs + scene depth) stays unjittered, except its mesh redraws, which get the G-buffer's shifted
viewport per draw (`light_redraw_jitter`, default 1; see "Phase 55" below). Phase 78: and its FULL-SCREEN draws (the deferred
sun light), which get the G-buffer's shift at the game's W x H, no overscan, plus an unshifted scissored re-draw of the far
column / row a negative shift loses (`light_fs_jitter`, default 1; see "Phase 78" below). The light volumes keep the game's
viewport.

## Motion vectors

The engine has no velocity buffer, but every draw in the main G-buffer pass has its full MVP in
the VS constant buffer (slot 0, bytes 64..127 of the draw's window in a big dynamic ring). The
`DrawIndexed` hook GPU-copies that MVP (and remembers a geometry key) for the first 128 draws of
each depth layer (world = viewport depth 0.01-0.9, cabin = 0.9-1.0). At the blit, draws present in
two consecutive frames are static-object candidates; `R = MVP_prev * inverse(MVP_cur)` maps current
clip space to previous clip space for everything static in that layer (the world matrix cancels).
A compute pass picks the medoid R of up to 16 world / 8 cabin pairs per layer (rejects moving cars/wheels),
a second pass reprojects every pixel using its depth (depth < 0.01, the VR far/sky layer, reprojects as
infinitely far = rotation only). If the world layer has no matched pair the frame is
sent to NGX with reset=true. Logged every 600 frames (`MV:` lines). In VR each eye has its own candidate
lists and is matched only against its own previous frame. Details: [`DLAA_INTEGRATION.md`](DLAA_INTEGRATION.md).

**Ego reprojection (v0.6.0).** The outside of your own truck (mirror housings and glass, hood, wheels) is drawn
in the world layer but moves with the camera, so `R_world` gave it a large parallax vector and the mirrors
flickered while driving. The solve pass now also builds `R_ego`: the medoid of the near world draws (object
origin closer than `mv_ego_origin_m`, default 8 m) whose motion differs from `R_world` (standing still, or
nothing left: `R_ego = R_world`). World-layer pixels closer than `mv_ego_pixel_m` (default 3 m, `0` = off)
use `R_ego`; the INSERT debug view shows them with blue = 0.5 (cabin = 1).

**Static replay skip (v0.10.0 phase 14, `mv_replay_static_frames` 6 / `mv_replay_static_every` 4).** The per-draw id replay
(`DrawIdRecord::Replay` at the G-buffer leave) was 2.1-3.0 ms per frame at 4K in ATS, nearly all of it static scenery. Design:
- *Key:* the draw's `FullKey` (IB, VB0, offsets, counts, base vertex, VS -- the key the GPU pairing groups by first). Identical
  copies share it, so a key is skipped only while none of its draws moves (conservative: a parked truck of the same model as a
  driving one is never skipped). A buffer-pool rotation gives a new key = a fresh streak (6 frames of full replay).
- *Readback:* the verdict is already on the GPU (`ResolveDraw`). Three more bitmasks in DrawIdMv's `Cnt` buffer ride the existing
  non-blocking diagnostics readback (3 staging slots, `DO_NOT_WAIT`): own-pair STATIC (dwords 384..511), RIGID PARENT this pass
  (512..639, `ParApply`), MOVES (640..767: own-pair mover, track reject, moving twin / attach / parent). `Finish` stores the
  pass's keys with the slot; `Poll` (and `DrawIdMv::PollMain`, called right before each gated replay) feeds a global 8192-slot
  table: STATIC raises the streak once per frame (two VR eyes count once), MOVES resets it, a draw in neither (no partner: new,
  culled back in) is neutral -- it neither builds nor breaks the streak but holds the key (an unpaired copy needs its pixels for
  its own rigid-parent vote). A rigid-parent mark holds the key for 30 frames.
- *Deep static only (round 3):* STATIC means own-pair state 2 AND `dev < mv_replay_static_eps_px` (default 0.02 px; `FoldU.z`).
  A draw static by the 0.1 px snap but above the epsilon (a truck followed at the player's speed: near the focus of expansion its
  own motion stays sub-snap but wobbles) sets the MOVES bit (Cnt [210] counts them) and stamps its key "moved"; a key that moved
  within 60 frames is never skipped. In game (2026-10-09 13:16 DLL) such a truck's plate alternated sharp / blurred with the 4-frame
  re-check cadence: its parts were skipped like world geometry and had no own pixels on the frames their motion crossed the snap.
  Harness S14 (vehicle + plate exactly static, then 0.04 px / frame of its own, then accelerating 0.05 px / frame per frame):
  skipped only while exactly static, never after; `cmp` with / without `rstatic=4` bit-identical.
- *The vote does not see the stagger:* in a gated pass (`ParU.x` bit 4) the marching rigid-parent vote counts a world pixel without a
  G-buffer id as a STATIC source (`kParPseudo`, state 2, the layer's camera R) -- what the skipped draw is. Without it the vote's
  inputs changed with the re-check frames (first in-game test, 2026-10-09: a moving SUV's plate lost its parent -- white in Ctrl+F6
  -- on every ~4th frame). Harness `cmpdump` / `cmp` with `rstatic=4`: S1-S4 and S6-S8 (every plate path: own matrix, twin /
  attach, view-space and instanced plates on a turning trailer) bit-identical motion vectors.
- *Rigid-parent vote, round 4 (in game 2026-10-09 13:48 DLL):* (1) a plate lost its parent for ONE frame (white in Ctrl+F6) in a
  frame where many draws were unpaired at once; (3) roadside grass took an overtaking SUV's motion (wobbly / blurry). Both are
  properties of the phase-6 vote, not of the gate: the harness reproduces (3) with the gate off (S8: four grass clumps 10 cm in
  front of the passing truck's side took its motion in 64 clump-frames). Fixes: every pass keeps a 64-entry table of its listed
  draws (IndexCount + instance count, pixel centroid on a 2 px sub-grid minus the viewport jitter, final parent, size;
  `UHoldW` / `UHoldR`). PLATE HOLD (`ParHold`, end of `CSParentPick2`): no parent this pass (or only the pseudo static source) ->
  last pass's parent is kept for up to 3 frames when the centroid, carried back by that parent's own R, lands within 6 px of last
  pass's entry (and nearer than the camera motion puts it when the two differ by >= 2.5 px; a static parent is kept by the camera
  motion -- only the label). TEMPORAL CHECK (`ParMotionOk`, in `ParBest`): a moving candidate is refused when last pass's entry lies
  clearly where the CAMERA motion puts the draw, not the candidate's (only >= 2.5 px apart: below that a 2 px-grid centroid is
  noise). CLUTTER RULE: a draw of > 4 instances never takes a moving parent (close-car plates are 1-instance draws). Stats: "plate
  holds / refused by the temporal check / to clutter batches" in the static-skip field. Harness S8: + the grass beside the truck
  (8-instance batches: 0 mover frames) and the trailer left out of the replay in frame 50 (`DrawIdRecord::SetTestSkipKey`, harness
  only): its 7 plates keep its motion (a mutation without the hold fails all 7).
- *Round 5 (static smear report, 14:47 DLL):* an id-0 world pixel and a pixel of a static draw take the SAME camera R in pass B
  (`kReprojDepthShader`: only a state-3 mover uses its own R; everything else `Solve[base]`, which `CSPick` overwrites with the
  per-draw consensus when one is found -- the log shows the consensus in 598-600 of every 600 frames). Harness `drop=5` (the
  medoid dropped after 5 healthy readbacks, as in game) `cmpdump` / `cmp` with and without `rstatic=4`: bit-identical. The low-pair
  frames of that run (8-31 per 600 in some windows, 11-26 % paired) come from the phase-8 medoid drop: without pass A, `CSGather`
  predicts with LAST frame's camera R, and an abrupt change of the rotation speed pushes far draws over `mv_drawid_max_m` /
  mis-pairs identical copies (harness `jerk=X`, S1-S4 / S13 / S14: a yaw-rate step at frame 60). A low-pair readback now re-arms
  the medoid (counted as a re-arm), so pass A predicts again until the consensus has been healthy for `mv_medoid_drop` readbacks.
- *Round 6 (ATS 15:29 clip, gate OFF, Ctrl+F6: roadside grass / vegetation solid magenta while driving; "smudgy, even the fence"):*
  the magenta was NOT the rigid-parent path -- its pixels carry no green / cyan / orange tint, i.e. state 3 by the draws' OWN pairs
  (log: 200-210 own-pair movers per frame vs 2-4 parent movers in those windows; the 12:36 clip already shows the same magenta tufts
  where the roadside has grass). Root cause, from the user capture `captures/ats_flat_fence_frame1634.rdc` (cb0 of all 1554
  G-buffer draws, RenderDoc replay): ATS draws its roadside grass CAMERA-RELATIVE -- all 79 non-instanced grass batches (PS 12755),
  all 131 instanced grass draws and 37 other draws: cb0 rows 0..3 = the view ROTATION, rows 4..7 = projection * view rotation,
  column 3 = (~1e-9, ~2e-6, near 0.1, ~-1e-7); the camera translation is in the vertices / another cbuffer. Such a draw's own pair
  gives R = the camera rotation only; with the camera driving it deviated from the camera R by the translation's parallax and
  became a MOVER with that rotation-only R (wrong motion vectors on all its pixels; its matrix twins spread it). Fix
  (`OriginFree`): a paired draw whose MVP column 3 is (~0, ~0, near, ~0) is STATIC (the layer's camera R), never a mover, never a
  skip streak, never a consensus voter (Cnt [214], "camera-relative ... held static" in the static-skip field). Also: an instanced
  draw of more than 1 instance is never counted / listed for the vote (no parent, no hold -- the round-4 clutter rule passed the
  31 of 135 ATS instanced draws with 2..4 instances), and the plate hold applies only when exactly one entry of last pass matches.
  The instance count path is verified end to end (Cnt [215..223]: the counts the shaders saw). Harness S15 (roadside: 16
  camera-relative clumps through VSSkin bones, 12 instanced 2 / 3-instance batches + one of 8, a car overtaking 25-55 cm from the
  clumps, an oncoming car, a parked van): every clump pixel exactly the camera motion in all 100 frames; `mutcr` (the rule off)
  fails it with 620891 clump px off by up to 118 px, `mutinst` (round-4 listing) with 389 parent draw-frames and 302 px.
- *Round 7 (first in-game test of round 6, ATS VR, `captures/dlaa_inject_ats_v0100p14r6_vr.log`):* every 'MV draw-ids @blit'
  window shows `camera-relative (origin-free MVP) paired draws held static 0.0/frame` while the own-pair movers climb to 200-220
  per frame on a grassy roadside (`paired 99.9 % of 1272 draws/frame (movers 212.9 ...`); the grass stayed a mover, still smudged.
  Cause (algebra, column vectors, `mul(M, p)`): a VR eye's view = T(eye offset) * head view, and the grass vertices are relative
  to the HEAD, so the MVP column 3 = P * (ex, ey, ez, 1) = (p00 ex + p02 ez, p11 ey + p12 ez, p22 ez + p23, w = ez as view depth).
  With ex = IPD / 2 ~ 0.032 m and p00 1.3-1.5, |x| ~ 0.04-0.05 clip, far over round 6's |x|, |y|, |w| <= 1e-4 |near| (~1e-5). The
  off-centre eye projection (log: `optical centre uv=(0.379, 0.403) from p=0.2425 q=-0.1932`) changes column 2, not column 3 (it
  only adds p02 ez ~ 1e-3). Fix (`OriginFreeCol`, `kOFreeW` / `kOFreeXY`): DEPTH part |w| <= 0.03 m (an eye-to-head transform
  carries a few mm, on some headsets 1-2 cm, of z; the old |w| <= 1e-4 |z| form needs |w| <= 1e-5 m and is dropped) AND LATERAL part
  |x|, |y| <= 0.25 clip (15 cm of lateral offset at p00 1.7, 17-19 cm at the VR eyes' 1.3-1.5, 25 cm at 1.0) AND |z| > 1e-6. An
  object whose origin is within 3 cm of the eye plane and ~15-25 cm of the eye laterally is only ever camera-attached (wants the
  camera R anyway); world geometry crossing the eye plane (a roadside post) fails the lateral part by metres. Diagnostics (Cnt
  [224..230], `OriginDiag` / `OriginMoverDiag`, mutation bits ignored), appended to the static-skip field as `round 7 origin-free
  split: depth ok (|w| <= 0.03 m) but lateral over 0.25 clip X/frame (nearest lateral miss max(|x|,|y|) M), origin-free max |x| A
  |y| B |w| C, own-pair movers with origin |w| < 0.5 m N/frame (min mover |w| W m)`; the Alt+F8 `MV dump` lines also print
  `col3 x .. y .. z .. w .. origin-free yes | depth only, lateral over 0.25 | no` (every mover is dumped). Harness: S15 runs as
  the two VR eyes (scene 16; also in the full run): every draw's view = T(eye offset) * head view, eye offset (-0.032 / +0.032,
  0.002, -0.004) m, a fixed eye per 100-frame run on its own unit (as the DLL: one unit per eye; alternating the sign per frame
  would be an eye swap), the clumps' cb0 = P * T(eye offset) * head rotation. Same criterion as flat: every clump pixel exactly
  the camera motion in all 100 frames (0 of 1357409 / 1354059 px off), 16 origin-free draws per readback, and the read-back
  origin-free max |x| |y| |w| = 0.0216 / 0.002402 / 0.00400012 = p00 |ex|, p11 |ey|, |ez| exactly (flat: the residues 3.5e-9 /
  2e-6 / 1.2e-7). New mutation `mutr6` (the round-6 rule, FoldU.w bit 3): flat S15 passes, both VR eyes FAIL (618928 / 619372
  clump px off by up to 118.9 px, 1568 clump draw-frames a mover, 0.00 origin-free per readback) -- the harness reproduces the
  in-game miss; `mutcr` fails flat (620891 px, 1379 / 2948) and both eyes (1379 / 2948 each); `mutinst` unchanged on flat (389
  parent draw-frames, 302 px) and fails both eyes (397 / 375, 594 / 556 px). Full run 133103 checks (127205 before: + 2 flat S15
  diagnostics checks + 2 x 2948 VR eyes), `rstatic=4` 133115. `cmp` of the round-6 binary's `cmpdump` vs this one (no rstatic):
  S1-S4, S6-S8, S13, S14, S15 0 px differ, max 0.0000 px (the wider rule changes nothing outside the camera-relative draws);
  `cmpdump` without / `cmp` with `rstatic=4` (this binary): S1-S4, S6-S8, S14, S15, S16 0 px; S13 7-778 px in 1 frame (max
  0.09-0.24 px, the start lag; it varies run to run with the non-blocking readback timing, the round-6 binary gives the same range).
  Next VR log: `held static` must be ~200+/frame on a grassy roadside, the own-pair movers back to the vehicle count, `origin-free
  max |x|` ~ p00 * IPD / 2 (~0.04-0.05), `|w|` a few mm; `own-pair movers with origin |w| < 0.5 m` near 0 (only a
  vehicle right beside the eye or a moving cabin part; the mutation shows 16 per frame = every missed clump, min mover |w| =
  |ez|). If the movers stay high: a `nearest lateral miss` just over 0.25 or a min mover |w| over 0.03 m names which threshold to
  move (Alt+F8 then gives the exact column 3 of each missed draw).
- *Round 7b (ATS flat 17:57, round-7 DLL, `captures/dlaa_inject_ats_v0100p14r7_flat.log`):* the rule fired (33-75 held static per
  frame) but 30-90 own-pair movers per frame kept an origin |w| < 0.5 m, with `min mover |w|` 0.0300-0.0307 m and `origin-free max
  |w|` 0.0296-0.0299 m in every window, max |x| up to 0.235: the camera-relative draws' origin sits at w ~ 0.03 m (and x ~ 0.04-0.24),
  right at the round-7 limits, so each grass batch flipped static <-> mover with its frame-to-frame jitter = the smudge stayed. Fix:
  `kOFreeW` 0.03 -> 0.20 m, `kOFreeXY` 0.25 -> 0.50 clip (the dump / log texts follow). Next log: `min mover |w|` well above 0.2 m,
  near-origin movers ~0/frame, held static ~100-250/frame on a grassy roadside.
- *Perf reading:* the per-section GPU timers are timestamp pairs; when the GPU runs out of queued work it waits for the CPU, and that
  wait lands in whichever section brackets it (in-game logs from before this change already show `fwd-replay` 0.01 <-> 6.9 ms and
  `fwd-depth` 0.05 <-> 4.9 ms between 600-pass windows with the same draws and CPU time). Judge the gain by the `replay` figure,
  the frame time and the `GPU spans scene` figure, not by the mod total of one window.
- *Gate + stagger:* `DrawIdRecord::SetStaticGate(true)` around `DidReplay` (main passes only); a world, non-instanced, non-cabin,
  non-late draw whose key has streak >= frames, a verdict <= 16 frames old and no parent hold is skipped unless
  `frame % every == hash(key) % every`. Only the REPLAY is skipped: the draw is still recorded, so its MVP is gathered, paired,
  votes in the consensus and gets its state every frame (that is what keeps its partner and its verdict alive); its pixels hold
  id 0 = the camera R of their layer in pass B, which is what a static draw gets anyway (harness `cmp`: bit-identical motion
  vectors). Late draws (after a forced / segment replay) are never skipped: a stale id of an earlier segment would survive under
  them.
- *Safety:* the table is cleared on `Forget` (history reset, `MvInvalidate`), an unusable record, a readback without a used world
  consensus (with `mv_camr_consensus` on), a FIFO underflow and a change of the two ini values. Stats: the `static skip` field of the `MV draw-ids`
  line; the Ctrl+F6 view shows id-0 world pixels olive while the gate runs. Harness: `rstatic=E` (S1-S4, S6-S8 and S13, parked
  vehicles that start at frame 40: lag <= 2 frames).

## VR / per-eye (v0.5.0)

VR frame structure (ETS2 `-openxr`, Virtual Desktop; facts in [`CAPTURE_FINDINGS.md`](CAPTURE_FINDINGS.md)): per Present
frame both eyes render a G-buffer pass into the SAME depth texture (eye 1 clears eye 0's depth before eye 0
is tonemapped), both tonemap into the SAME scene-size SRGB texture, then each is stretch-blitted into its own
6120x6496 eye texture. The Present'ed 2560x1440 window is only the mirror.

- **Eye detection.** A 3/4-vertex `Draw` whose PS SRV0 is an R8G8B8A8-family texture at exactly the scene
  depth dims, and whose RT0 is the DXGI backbuffer (flat) or an R8G8B8A8/B8G8R8A8-family texture at least
  scene size in both axes (VR eye texture; v0.7.1: scene-sized is allowed when SRV0 is the tonemap output). The Nth match in a Present frame is eye N
  (cap 2); a backbuffer match is flat (one eye, further matches ignored). DLAA runs on the SRV texture just
  before that blit draw, per eye, so each eye texture receives its own AA'd image.
- **Per-eye depth.** `ClearDepthStencilView` is hooked: if the DSV is the scene depth and it was rendered into
  since its last clear, it is copied into eye k's depth twin first (k = number of such clears this frame,
  0 or 1). At eye k's blit that twin is used if captured; otherwise the live scene depth (last eye, flat).
- **Per-eye state.** Each eye has its own NGX feature and textures (about 0.7 GB each at 4592x6496), and its own
  `CameraMv` (candidates recorded per G-buffer pass index, matched only against the same eye's previous
  frame). NGX itself is initialised once and shut down by the last user.
- **Eye identity from the blit render target (v0.5.4).** ETS2 VR does not alternate the eye order (the v0.5.1
  "alternation" was a Present-boundary artefact). The blit RT of each eye is an OpenXR swapchain image: the first
  blit of a frame always targets one of 3 textures, the second one of 3 others. The blit RT pointer is mapped to an
  eye (an unseen RT gets the blit index within its pair, `slot.s & 1`; the map is authoritative afterwards, a later
  opposite-parity arrival is only counted as `rt parity mismatch`). Each eye's NGX feature, textures, history and
  `CameraMv` therefore only ever see one eye. `R_world` readbacks with `|R[0][3]| > 0.25` are counted per eye in the
  `FIFO stats` line (should be ~0). `vr_eye_alternate` was removed (ignored with a log line if present).
- **Pass FIFO (v0.5.2) -- replaces all Present-based frame bookkeeping.** The mirror-window Present is not a
  reliable frame separator in VR, so eye blit #0 sometimes ran with the other eye's live depth. The game's order is
  strictly passes then blits: `[clear,G-buf A][clear,G-buf B][blit A][blit B][clear,C][clear,D][blit C][blit D]`
  (flat: `[clear,pass][blit]`). A pass starts at each scene-depth clear (only if the previous pass rendered into
  the G-buffer; the first pass starts at the first G-buffer bind) and gets a slot `{s, jitter, phase, snap, depth twin, MV candidates}` in
  a ring of 4. If the newest pass has not been blitted when the next clear arrives, its depth is snapshotted into
  its eye's twin first. Every blit consumes the OLDEST unconsumed pass: eye, NGX jitter and depth source (snapshot or
  live) come from the slot. No pass available = `fifo underflow` (DLAA skipped for that blit); more than 2
  outstanding = oldest dropped (`fifo overflow`). Each slot owns its own depth twin
  (the discard/clear snapshot goes there) and MV candidate record; at the blit the eye (from the RT map) matches
  the slot's record against its previous committed one. Jitter phase =
  `(VR ? s>>1 : s) % jitter_phases` (both eyes of a frame share a phase). Log: `FIFO stats @blit N: ...` every 600 blits.
- **Hotkeys** (DLAA on/off, MV, area, MV debug, jitter sign/only) act on both eyes. The `Ctrl+F9` self-test dumps eye 0 only. The `Ctrl+F10` snapshot
  dumps both eyes with an `_e0` / `_e1` suffix (flat: no suffix, as before).
- **Logs.** `eye blit detected: eye=N src WxH -> RT WxH fmt`, `eye depth snapshot: eye=N captured ...`,
  `frame #n summary: ...` (first 5 Presents: G-buffer pass entries, depth clears, eye blits, snapshots),
  `DLAA: NGX feature created for eye N`, heartbeat with per-eye frame counts and snapshot counts every 600
  frames, and `DLAA GPU cost eye N: avg X ms` every 600 frames (timestamp queries, read back late, never
  blocking). `dlaa.ini` `gpu_timing`: -1 (default) = VR only (phase 45: log level 4), 0 off, 1 on.
- **Cost.** About 30 MP per eye: expect a heavy GPU hit and ~1.5 GB extra VRAM with both eyes live.

## OFXR Bridge pass-through (v0.10.0)

- OFXR Bridge's D3D11 bridge opens shared textures on the game's device and copies / draws the eye pictures on the game's own immediate
  context (inside `xrReleaseSwapchainImage` / `xrEndFrame`, game render thread). `IsGameCtx` cannot separate those calls from the
  game's, so the filter is the return address, not the context: `src/ofxr.cpp` records the address range of every `ofxr*` module
  (`EnumProcessModules`, rescanned from the setup thread, then every 300 frames for 10 minutes, then every 3000).
- First statement of Draw / DrawIndexed / DrawIndexedInstanced / Dispatch / CopyResource / CopySubresourceRegion(1) /
  ResolveSubresource / OMSetRenderTargets / RSSetViewports / ClearRenderTargetView: `if (Ofxr::FromOfxr(_ReturnAddress()))` -> call the
  original and return, no counting, no blit test. Readers never lock (fixed array, atomic count written last). `ofxr_bridge = 0` disables it.

## VectorXR pass-through (phase 56)

- VectorXR (https://github.com/DienerTech/vectorxr, DienerTech LLC, MPL-2.0) is an OpenXR API layer + desktop app: Depth, Pivot,
  Quadviews, Turbo (frame-pacing override), experimental Frame Generation and an On-Screen Display. For D3D11 games its frame-generation
  bridge shares the game's swapchain images with a D3D12 device and runs compute on the GAME's immediate context; its OSD is its own
  composition layer drawn with `UpdateSubresource` on the same context. Same problem as OFXR Bridge, same cure: the return address.
- `src/ofxr.{h,cpp}` is generalised, not duplicated. `Range` gained a `kind` (`kKindOfxr = 1`, `kKindVectorXr = 2`);
  `ModuleKind(base, fullPath)` replaces `IsOfxrModule` (OFXR: base name contains `ofxr` or path under `%LOCALAPPDATA%\OFXR Bridge\`;
  VectorXR: base name contains `vectorxr` -- the layer is `XR_APILAYER_DIENERTECH_VECTORXR.dll`, registered machine-wide -- or path
  under `%LOCALAPPDATA%\VectorXR\`). `Rescan` records a module only when its kind is switched on (`g_on` = ini `ofxr_bridge`,
  `g_onVxr` = ini `vectorxr`, both default 1) and runs while `g_anyOn` (either) is set; `g_kinds` is the mask of kinds seen
  (`DetectedOfxr()` / `DetectedVectorXr()`; `Detected()` = any). `FromOfxr` keeps its name and inline fast path but reads `g_anyOn`, so
  the ten D3D11 hooks that already call it needed no change. The first scan logs whether `%LOCALAPPDATA%\VectorXR\config\settings.json`
  exists (VectorXR's own log is `%LOCALAPPDATA%\VectorXR\logs\vectorxr.log`).
- Conflict notices (`PresentFrameWork`, once, when the layer is first found): an info line, a warning when the mod's Turbo
  (`XrTurboEffective()`) is on (VectorXR has its own Turbo: run one), and a warning when `vr_fps_cap` is on (Frame Generation wants no
  frame-rate limit). Nothing is switched off automatically; the user decides. The tuning menu has an info row `VectorXR (VR layer)`
  (`MR_VECTORXR`, last row of `Upscaling and VR`).
- `src/xr_hook.cpp` gates layer-origin OpenXR calls by return address through the same `Ofxr::FromOfxr` (`LayerGate` in the
  `Thunk<I>` stubs, where `_ReturnAddress()` is the layer's call site; `NegLayerImpl` triggers `Ofxr::Rescan()` right after a layer
  negotiates, so its range is known before its first call): VectorXR Frame Generation presents from its own thread, so its `xrWaitFrame` / `xrBeginFrame` / `xrEndFrame` calls
  would otherwise look like the game's outermost calls and disturb the frame bookkeeping (Turbo, quad layers, frame pairing).
- Not tested in a headset with VectorXR yet; ask for `log_level = 4`.


## Phase 57: performance pass (2026-10-15)

Four read-only audits (hook bodies, the per-draw MV chain, the DLAA unit / NGX / OpenXR wrapping) against the VR logs
`captures/ats_2026-10-13_1812_v0130_fixed_test_vr.log` and `captures/ets2_2026-10-12_1529_v012_vr.log`. The headline: the
`hk:xrEndFrame` row (1.9-5.2 ms/frame with Turbo on, 0.03 off) was WAIT time -- the turbo frame lock, the async `xrWaitFrame`
(= the runtime pacing the frame), the real `xrBeginFrame`, the quad swapchains' `xrWaitSwapchainImage` -- charged as mod CPU.
The mod's real CPU on the render thread is ~0.5 ms/frame (fwd-depth 0.16-0.21, did-rec 0.2, the pairing sort 0.17 per eye,
hk:DrawIdx 0.12-0.17 for 3400-4500 calls). What changed:
- **Profiler truth (`xr_hook.cpp`).** `XR_DRV(cat, expr)` charges a wait / runtime call to a hook's DRIVER row (`CpuProf::Drv`):
  the `s_tbMx` lock waits (xrEndFrame / xrWaitFrame / xrBeginFrame), `TbWaitDone` + the synchronous real wait (xrWaitFrame row),
  the real `xrBeginFrame` of a turbo frame, the quad swapchains' acquire / wait / release (xrAcquire / xrRelease rows). The menu's
  "this mod" column and the Limit line's B no longer carry the pacing wait. Expect `hk:xrEndFrame` ~0.03 ms and "present + OpenXR"
  / "wait" up by the same amount.
- **Quad images drawn on change only (`xr_hook.cpp` + `inject.cpp`).** `OverlayParams::panelGen / fpsGen`: the fps box = an
  FNV-1a hash of its two text lines + colour / brightness / opacity + `fps_vr_scale` + `fps_vr_lock` (`MenuOvFpsGen`); the panel =
  a counter bumped when `MenuBuildPanel`'s bytes or `menu_vr_scale` change (`MenuOvPanelUpdate`, built ONCE per Present, the draw
  reuses the build: `MenuOvPanelTake`). `OvDrawWantedLocked` skips the acquire / INFINITE wait / draw / release when the
  swapchain's last released image is a good draw of the same `OvKey` (gen + swapchain size + box kind + quad scale) -- OpenXR
  composites the most recently released image. `drawnValid` is cleared by any failure, create / drop / reject / give-up, and while
  the quad is not wanted (the first frame it is wanted again draws). Log every 600 overlay frames: `quad images drawn X, reused Y`
  (`OverlayStats::drawn / skipped`). The RTV of each swapchain image is cached per quad (`MenuOvRtvFind / Put / Drop`, 8 entries,
  dropped on device / context change and when no quad went out for 0.5 s).
- **Late panel off while the quads are out (`MenuLateArm`).** `MenuDrawsIntoEyes()` = `MenuDrawVrOn`'s own test; with
  `menu_vr_layer = 1` nothing goes into the eye picture, so no record -> `MenuLateOnBind`'s GetResource per bind and
  `MenuLateOnDraw`'s PSGetShaderResources per small draw stop. A leftover record is retired without a verdict.
- **Hook micro-work (`inject.cpp`).** `t_inDlaa` read once per DrawIndexed / DrawIndexedInstanced (`inDlaa`; every callee restores
  the flag); `TraceOn` inline; `CountGameDraw` tests `g_plActive || FrameEndCounting()` before the out-of-line call;
  `CountGameOtherThread` reads the thread id from the TEB (`__readgsdword(0x48)`); `SlotOf` masks with 3 for the 4-slot ring (a
  64-bit division before, several times per draw); `FwdOnDraw` fetches the DSS / blend state once (`FwdDrawStates`, released at
  the hook's end) and `BiasOnDraw` takes them; the VS is read once for `FwdIdentity` + `FwdNoteMvp`; profiler blocks in
  `FrameEndOnBind` / `LodOnBind` / `ObjOnBind` / `MirOnBind` / `DidOnDiscardMap` open after the cheap early-outs;
  `FpsProfileTick` returns early out of mode 2 with nothing bound / dirty.
- **Pairing sort (`draw_ids.cpp` `DrawIdMv::Prepare`).** Was: all eligible current + previous draws (~3300) concatenated and
  `std::sort`ed every pass. Now: the current half only, stable LSD radix sort on the 64-bit keys (8 x 8 bits, a pass with one
  byte value skipped; `std::sort` below 96 entries), MERGED with the previous pass's sorted list (kept by `Finish`, a pointer
  swap; rebuilt from `m_prevFull` when stale). Same (key, sideIdx) total order = bit-identical groups / ranks (check build
  `/DDRAWID_VERIFY_MERGE` compares against the old full sort; passed on the harness default, `legacy`, `rstatic=4 didshadow=2`).
  Micro-benchmark at 1650 draws: 126 us (old) -> 25 us (radix + merge) / 43 us (std::sort + merge).
- **Record / release (`draw_ids.cpp`).** `ReleaseState` sets only `own = 0` (no 380-byte memset per draw); `ReleasePs` nulls the
  pointers it releases (Record compares `m_ps[m_n-1].srv[t]` after release, so those must stay null).
- **Readback polls.** `DrawIdMv::Poll`, `PollMain`, `CameraMv::FwdCountPoll` map the OLDEST pending slot first and stop at the
  first `DXGI_ERROR_WAS_STILL_DRAWING` (copies finish in order); `PollMain` skips a unit already polled this frame (`m_pollTag`).
  Behaviour change: two readbacks that land together are now processed in pass order (before: slot order).
- **Id-target clear by rect.** `ReplayImpl` clears the view clip + march reach + 4 px with `ID3D11DeviceContext1::ClearView`
  (whole target: no clip, the rect covers it, no ClearView support, or `SetFullIdClear(true)` while the Ctrl+F6 view is on).
  Saving 0..0.08 ms per eye -- read it from the `replay` GpuPerf section.
- **RCAS (`scene_dlaa.cpp`).** `Orig` is read only in the feather band (`if (mask < 1.0)`); at sharpness 0 the LDR path skips
  the 4 taps (`res = saturate(e0)`, bit-identical: the lobe is 0); HDR keeps the full path (the compress / expand round trip is
  not bit-exact).
- **NGX AutoExposure (`dlaa.cpp`).** The flag only for HDR features; LDR (VR eyes, mirrors, menu units) are created without it.
  Compare the `ngx` figure of `DLAA GPU cost eye N` before / after.
- **Verified:** WARP harness 150726 / 150726 checks, motion vectors bit-identical over 2237 frames (`cmp`), Release build 0
  warnings. **Not verified:** the in-game CPU / GPU figures (the next VR log's `CPU prof` lines and `DLAA GPU cost` lines), the
  quad reuse on the user's runtime (Virtual Desktop) and with OFXR Bridge / VectorXR.
- **Deferred (audit backlog):** skipping multi-instance replays (vote semantics), the depth snapshot crop (high risk), RCAS +
  copy-out as one PS pass, profiler counter-only StateSet scopes, a VR-only DLSS preset key, the rigid-parent pick over 8 lanes
  (p-pick1 / p-pick2). Done in phase 58: the replay through raw trampolines, the static-skip hot / cold split, the attach mover
  list, the 64-thread medoid, the twin hash, the CSVote voter lists.

## Phase 58: performance round 2 (2026-10-15)

The deferred items of phase 57 that are bit-identical by construction, each proven on the WARP harness (`cmpdump` of HEAD vs the
change byte-identical for the default and `legacy` runs; `rstatic=4 didshadow=2` varies run to run on WARP by itself -- the
non-blocking readback timing -- so it is judged by the check totals and a verify build, not the pixel count).
- **58a, static-skip table hot / cold split (`draw_ids.cpp`).** `StatEnt` (48 B x 8192 = 393 KB; StaticSkip probed it ~6000x per
  frame with a whole G-buffer pass between uses = a cache miss per probe) is `StatHot {key, packed}` (128 KB, `alignas(64)`) +
  `StatCold {seen, inc, parent, moved, streak, badTag}`. Poll packs the hot word (`StatPack`: bits 0..27 hi = seen + kStatFresh,
  28..55 lo = max(parent + 31, moved + 60), 56..61 streak capped at 63, bit 62 FAR = a frame number past 2^27 -> the old tests
  from the cold half); StaticSkip = one word, `lo <= frame <= hi` + the streak. `StatFind` returns a slot index. The replay loop
  prefetches the hot slot of draw i-16. A verify build (both tables fed, every decision compared) gave 88998 decisions, 0
  mismatches, also with the FAR threshold forced to 2^6.
- **58a, HLSL (`draw_ids.cpp`).** `Inherit1Draw` appends a 32-byte mover record (`kMovRec`: i | cabin << 31, oj.xyw, sx, sy --
  the same dp3 / sqrt / max / div sequence) and `AttachDraw` walks those, loading the full Mj only for `SameAxes` on candidates
  that beat the best distance. `CSPair` writes per-draw `kVoterL` (voter class with / without the far filter + IndexCount) and
  `kVoterA` (the 6 `a = Mp*probe` projections) so `CSVote` computes only `mul(Rc, Mc)` and b with the SAME thread-to-draw mapping
  (the float sum order feeds CSPick's tie-break, so no compacted list). The twin table keeps one slot per unique (matrix, layer):
  an occupied slot with `SameM` gets `InterlockedMin(slot, fwd << 31 | j + 1)` = "G-buffer first, then the lowest index";
  `TwinDraw` takes the first `SameM` slot of its layer. Work: + `kVoterL` / `kVoterA` / `kMovRec` (`kWorkBytes` = kMax*320 +
  25600, ~+440 KB per unit). The offsets are `#define`s: fxc 10.0.26100 changes the DXBC of UNRELATED entry points when a new
  `static const uint` is added (reproduced on HEAD), and `kMovList` stays for the same reason.
- **58a, pass A medoid (`motion_vectors.cpp` `kSolveShader`).** `[numthreads(2,1,1)]` with `float4x4 R[16]` per thread (four
  indexable temps, spills) -> one 64-thread group: threads 0..31 each one pair's R_k into groupshared (`NotMvp` / `Inv4` /
  `mul(Mp, ic)` as before), 0..31 the costs summing over j ascending (the same mul / mad / sqrt / add chain in the DXBC), 0..1
  the picks (strict `<`: the first index wins ties), the ego scan in chunks of 64 with `InterlockedOr` + `countbits` prefix = "the
  first 16 valid in AllPairs order", thread 32 InvRow3, thread 0 the ego pick. Proven bit for bit on WARP and on the RTX 5090 with
  an A/B tester (old vs new bytecode, 50000 random trials incl. ties / NaN / Inf / all-near / Counts.z > 128, 0 differing);
  5090 timing 53 -> 14 us per dispatch.
- **58b, the replay through the hook trampolines (`draw_ids.cpp` + `inject.cpp`).** `ReplayImpl`'s per-draw loop (the G-buffer
  replay, forward ids, the forward-depth and glow-bias batches, the mirror units) used to issue its state sets and draws through
  `ctx->X()` = the mod's own hooks (CPU_HOOK, FromOfxr, IsGameCtx, the t_inDlaa tests: ~130-220 ns per replayed draw vs ~37 for a
  game draw). `DrawIdRecord::SetRawCall(fn, vtIndex, target, raw)` (12 entries: IL / VB / IB / VS / VSCb1 / VSSmp / RS / Vp / PS /
  PSSmp / DrawIndexed / DrawIndexedInstanced, filled by `SetupThread` from the `o*` trampolines where the hook installed);
  `RawResolve` once per ReplayImpl reads the context's vtable and uses a trampoline only where the entry still equals the detoured
  function (anything else -- the harness, a hook not installed, a rewritten entry, a wrapped context -- stays the vtable call).
  Pass-level sets (OMSetRenderTargets, clears, OM states, GfxSave::Save / Restore) stay through the hooks, so the did_shadow
  trackers see the game's state come back (Restore re-sets every group; verify mode `didshadow=2 shverify=1` passes). Side
  effects given up: `ps.diGbuf / diOther / skInDlaa` no longer count replay draws (the PASS ANOMALY line says so), the F11 viewport
  trace no longer lists the replay's viewports, the shadow log's "Set calls/pass applied" excludes the replay's sets. Startup log:
  `MV draw-ids: replay calls ... through the hook trampolines (phase 58b)`; a "does not point at the hooked function" suffix =
  the vtable fallback. A scratch harness with all 12 entries registered: every argument list bit-exact, 0 px differ.
- **58c, DrawIndexed / DrawIndexedInstanced resolved per draw (`draw_ids.cpp`).** The first VR log (ATS 1.61) showed the 58b
  line flipping within a millisecond: DrawIndexed / DrawIndexedInstanced "do not point at the hooked function", the state
  sets always do. A scratch probe (d3d11.dll 10.0.26100.9711, symbols from the Microsoft symbol server) found why: the
  immediate context's vtable is a writable copy INSIDE the object, and after every command-buffer submit (Flush, or implicitly
  every few thousand draws) d3d11 rewrites its 24 work entries (Draw*, Dispatch*, Copy*, Update*, Clear*, ResolveSubresource,
  ...; never a state Set) from `CContext::TID3D11DeviceContext_DrawIndexed_<1>` (+0x1535a0, the function we detour) to
  `..._DrawIndexed_Amortized<1>` (+0x153b70). That variant runs `CContext::AcquireDevCtxIfaceNoSync` ->
  `PerformAmortizedRenderOperations` / `PerformAcquireResource` (deferred per-submit work), restores the `<1>` entries and
  re-dispatches through the vtable (= our hook). 58b picked once per replay: while Amortized it lost the trampoline for the whole
  replay; while `<1>` it skipped the Amortized prologue after a mid-replay submit. Now the draw compares its entry right before
  each call (two L1 loads): `<1>` -> the trampoline, anything else -> `ctx->X()` (the prologue runs, the next draws take the
  trampoline). State sets keep the once-per-replay pick. Multithread-protected contexts use `<2>` / `Amortized<0>` entries
  everywhere: nothing matches, all vtable. A mismatch is logged once per distinct entry: `MV draw-ids: a replayed DrawIndexed
  found the context's vtable entry at <address> d3d11.dll+0x... (TimeDateStamp, SizeOfImage)`; the debug `perf view` line
  counts the replayed draws by path. Proven on the RTX 5090 (probe with MinHook detours like SetupThread, Flush every 0 / 1 / 2 /
  7 / 64 draws: 0 px differ vs `ctx->DrawIndexed`, every vtable fallback reached the hook once) and on WARP (the harness with
  all 12 hooks installed and registered: `cmpdump` byte-identical to HEAD).
- **Not verified in game:** the CPU rows `did-replay` / `fwd-depth` / `mirror` (58b) and the static-skip gain (58a); the GpuPerf
  sections `vote` / `attach` / `twin` / `res+inh` / `medoid` (58a). Bit identity on NVIDIA hardware rests on the DXBC op patterns
  being unchanged (the medoid pass was A/B-tested on the 5090 itself).

## Tuning menu overlay (v0.10.0)

- **State** lives in `inject.cpp` (the "TUNING MENU" block after `ToggleMirrors`): `g_menuOpen` (atomic), the selected row, the
  `menu_*` placement. `MenuKeys` runs in `PresentFrameWork` before the other user keys; every row calls the hotkey's own function
  (`CycleMode` / `CycleProfile` got a direction, the Shift+F11 / Ctrl+F4 / Ctrl+F3 toggles became `ToggleDlaa` / `ToggleUpscale` /
  `ToggleFwdDepth`). The navigation keys repeat in `PollKeys` (350 ms, then 70 ms) and fire only while the menu is open; repeats
  act on the number rows only.
- **Panel** (`src/menu.cpp`, `TuningMenu`): the panel text is drawn with GDI (Segoe UI, `ANTIALIASED_QUALITY`) into a 32-bit DIB,
  only when the panel's text or its build scale changes (the whole `Panel` struct is compared), and uploaded with
  `UpdateSubresource` into an R8G8B8A8_UNORM texture. One textured quad (VS from `SV_VertexID`, rect in a constant buffer; PS alpha =
  max(0.88, luminance), SrcAlpha / InvSrcAlpha, RGB write mask), drawn under `t_inDlaa` with a full save / restore of the state it
  touches (the `PreviewBlit` set + VS / PS constant buffer 0 and PS sampler 0). An `_SRGB` view or a float (scRGB) target gets the
  colours decoded to linear first (white = 1.0, SDR white); the HDR10 screen (R10G10B10A2 with `g_hdrOut`) gets them PQ-encoded
  (Rec.2020, white at 200 nits). Device objects are made per device (a new device recreates them); the texture is dropped when the menu closes.
- **Where it draws.** Flat: at Present, into a per-Present RTV of `GetBuffer(0)` (no reference kept, so `ResizeBuffers` stays
  possible), only when the swapchain's device is the game's. Present-layer mode: at the frame boundary, into the bound RT0 when it is
  the game-side backbuffer. VR: `HandlePossibleBlit` notes the eye and its RT (`g_menuBlitEye` / `g_menuBlitRt`), and `hkDraw` draws
  into the still-bound eye RTV right after the game's blit Draw and `RunPendingComposite`, centred on `g_optC[eye]` + `menu_vr_x/y`,
  shifted inward by `menu_vr_depth`; the VR desktop mirror also gets the flat panel at Present (scaled from the eye texture, so the
  texture is built once per change). Closed: one branch per Present and per blit Draw.
- **GPU figures** (`MenuPerfOpen` / `MenuPerfTick` / `MenuPerfClose`): opening the menu switches `GpuPerf` on when dlaa.ini has it
  off (back at the close); every 60 Presents the menu turns `GpuPerf::Stats` back into window sums and shows the difference to its
  last read (`GpuPerf::Restarts` catches a `LogWindow` restart in between), grouped per feature (`MenuCostGroup`, NGX + mirror NGX
  included). `game` = the GPU spans' scene ms/frame minus the mod's total of both eyes. Texts change only at these snapshots, so
  the panel texture is rebuilt at most once a second.
- **FPS box** (`fps_*`, `g_fpsShow`): `FpsTick` (the one fps source: Presents counted, QPC, figures every 0.5 s) runs per Present
  only while the box is on or the menu is open (`MenuPerfTick` copies its figures); `TuningMenu::DrawWidget` draws it after the panel
  at the same two places (`MenuPresentTarget` at Present, `MenuDrawVr` per eye; the eye blit is noted while menu open || box on) from
  its own texture cache (rebuilt only when its text or build scale changes), dropped by `ReleaseWidget` when switched off.
- **Input hiding** (v0.12.1 phase 50: PER INPUT again, see Phase 50 below -- the text here is the v0.10.2 .. v0.12.0 state)
  (`src/dinput_wrap.cpp`, `KeySwallow`), only while the menu is open (`MenuHidesInput`; v0.10.2: EVERY key and
  controller button -- v0.10.0 / v0.10.1 hid only the 5 bound menu inputs via `MenuSwallowKeys` / `MenuSwallowJoy`, both removed):
  `DirectInput8Create` (proxy.cpp) wraps `IDirectInput8A/W`; `CreateDevice` of a keyboard returns a full forwarding
  `IDirectInputDevice8A/W` whose `GetDeviceState` clears all 256 DIK bytes and whose `GetDeviceData` drops every key-down entry; a
  controller's wrap clears every button byte / centres the POV and drops every button-down / non-centred POV entry (axes untouched).
  The game window (the swapchain's `OutputWindow`, first top-level Present) is subclassed once: every `WM_KEYDOWN` /
  `WM_SYSKEYDOWN` / `WM_CHAR` / `WM_SYSCHAR` and every `WM_INPUT` keyboard make event is dropped. Key / button releases always pass
  (a key held when the menu opened must reach the game as released). The menu itself reads `GetAsyncKeyState` and the tapped
  controller state. A DLL unload puts the original window procedure back if the window still points at ours.
- **Hold to bind** (v0.10.2 .. v0.12.0; REMOVED in v0.12.1 phase 50, replaced by the Hotkeys page -- see Phase 50 below)
  (`MenuBindTick` / `MenuBindComplete` / `MenuBindDecorate`, `kMenuBindRows`): per Present while open,
  `MenuBindScan` finds the single held input (a key `KeyChordName` can name, or one controller button / POV direction from
  `PollKeys`' copy); a down-edge on a row with actions starts a hold, `bind_hold_ms` later it replaces that part of the step's
  `KeyBind` (Backspace = none), takes it from any other action, writes `key_*` via `WriteIniPreserving` and sets
  `g_keyWasActive` so the still-held input does not fire the new binding. Rules: docs/KEYS.md "Bind a key in the menu".

### Phase 15 (v0.10.0): VR menu screens -- panel, DLAA area, limits

- **Panel / fps box on the VR menu screens.** The VR main menu (before a save is loaded) and the garage / truck dealer screens
  have no world eye blit, so `MenuDrawVr` never ran there (ATS VR log 18:10: menu opened at 18:10:30, `VR detected at blit`
  only at 18:10:49). Their eye pictures are the preview composites: `MenuDrawPreview` draws the panel + fps box through the
  game's own composite RTV (`PvTarget::rtv`) right after the target's flush -- trigger (a) after the game's first
  non-composite Draw / DrawIndexed into it (the VR verts=96 Draw), trigger (b) at the bind that leaves it; not at Present.
  Eye = `PvUnitOf` (the eye map from the preview projection verdicts); an eye not known yet gets no panel that frame (the
  composite order is not usable: the game renders the eyes in either order). With DLAA off / passive the composites are still
  matched and the candidate / layout / verdict readbacks keep running while the panel or the box is up (`PvReadbacksOn`), no
  DLAA runs. Centre = `VrEyeCentre`: the world eye's optical centre, else the preview picture's own (`g_pvOptC`, tag `preview
  DLAA area`: the reference tile's skew mapped through the tile layout, p' = (p + c.x) / h.x), else the image centre.
  `MenuVr()` (rows edit the VR placement) = an eye blit was seen, or a VR launch composited into a non-backbuffer eye picture
  in the last 120 Presents (a VR launch without a headset keeps the flat rows).
- **Limits.** `dlaa_area` 10..100 (was 40..100, then 20..100; `SceneDlaa::kAreaMin`; ini, keys, menu row). `fps_scale` / `fps_vr_scale`
  0.2..3.0 (was 0.5..3.0); the meaning of the scale is unchanged (VR 1 = 8 % of the eye width, so a saved value keeps its
  size), the VR default is 0.3 (was 1.0, ~490 px on a 6120-px eye).
- **Menu units honour `dlaa_area` in VR.** `PreviewFlush` runs the preview units (eye tags 10 / 11) on the same centred rect
  as the world eyes (SceneDlaa's crop path: feather blend, raw picture outside); flat, the VR-without-headset backbuffer route
  and the two preview debug captures keep the whole picture. The tiled depth assembly clears and reduces only inside the union
  of both eyes' rects + 32 px (`PvAsmClip`; a tile pass's eye is only known at its composite); a tile outside it is skipped.
  The per-tile DS copy stays whole (D3D11 copies a depth-stencil resource only whole; DS_P has no SRV).
- **Next VR log, look for:** `tuning menu: VR panel / fps box drawn on a menu / truck-preview eye picture (target order N ->
  eye E, ...)` before `VR detected at blit` (and no `... NOT drawn ...` lines after the first frames); `preview DLAA area: eye
  0 optical centre uv=(0.379, 0.403) ...`; `preview unit 0 (eye tag 10): DLAA area 40% -> rect (...) 2448x2600 of 6120x6496`;
  `DLAA GPU cost eye 10: ... [preset=E ... area=40 up=off rect=2448x2600 of 6120x6496]` (was total 2.32 ms, ngx 1.48 at
  area=100); `preview depth assembly GPU cost: ... | clip ON (dlaa_area 40: clear + reduce inside WxH ...)` (was 0.32-0.39 ms
  per tile pass); `preview depth assembly: ClearView supported`; `DLAA area now 20%` at the new limit.

### Phase 16 (v0.10.0): VR panel drawn last, panel faces the eye

- **Drawn LAST on each eye picture (the "VR late panel", block after `MenuDrawPreview`).** Phase 15 drew the panel / fps box
  at the point the picture is finished for the MOD (world: after the eye blit + DLSS composite; menu screens: after the
  target's flush, trigger (a) = after the verts=96 Draw). The garage / dealer screens draw the game's own menu into the eye
  picture AFTER that, so it covered the panel where they overlap (user: flicker there). Drawing at the bind that leaves the
  picture or at Present is NOT safe: the runtime gets its swapchain image at `xrReleaseSwapchainImage` (before `xrEndFrame`
  and the mirror Present) and the hooks see no OpenXR call. What they do see: the game's eye picture (6120x6496, the blit /
  preview target) is the game's own eye buffer, READ by a final `Draw(4)` into the OpenXR swapchain image
  (CAPTURE_FINDINGS "VR frame structure" step 5). That read is the safe last point. So `MenuDrawVr` / `MenuDrawPreview` now
  only ARM a per-eye record (`MenuLateArm`: the game's RTV of the picture); the hooks watch for a game read of it (PS SRV0 of
  a Draw / DrawIndexed with <= 6 vertices / indices, or the source of CopyResource / CopySubresourceRegion(1)) whose target
  is not the backbuffer and is eye-shaped (the picture's aspect +-25 %, >= 30 % of its height: the swapchain image, not a
  landscape mirror / small effect texture; `MenuLateOnRead`), and count the game draws into the bound picture (`MenuLateOnBind`,
  `MenuLateCountDraw`). Mode "arm point" (start): drawn at the arm point as in phase 15, the record only watches; 8 pictures
  in a row read after the arm -> mode "late": drawn right before that read. A late record replaced by its eye's next arm
  (within 2 Presents) without a read = a miss -> back to the arm point (3 fallbacks, forgiven after 3600 good pictures; then
  the session stays at the arm point: a setup whose eye buffer IS the swapchain image never reads it). A record older than 2
  Presents (screen change / pause) is "stale", not a miss. `menu.cpp` saves / restores PS SRVs 0..15 now (was 0): the late
  draw binds the picture as RT while the game has it bound as SRV. Nothing runs while the menu is closed and the fps box is
  off (`g_menuLateN = 0`).
- **The panel faces the eye** (`menu_vr_face`, default 1, menu row `Panel faces you (VR)`, no key). `MenuFacingGeom`: the
  centre direction C = (tx, ty, 1) from the flat placement (menu_vr_x / y in % of the eye from the optical centre), half size
  = the flat panel's at the optical centre (a = pw / 2 / fx, b = ph / 2 / fy) times |C| (constant angle), turned to face the
  eye (normal = -C / |C|, right axis horizontal, no roll), the 4 corners projected through THIS eye's projection
  (px = u W + fx x / z, py = v H - fy y / z, fx = W / 2 |P00|, fy = H / 2 |P11|) and handed to the menu VS in clip space with
  w = z (`TuningMenu::DrawCorners`, perspective-correct). |P00| / |P11| come from the same verdict MVPs as the optical
  centre (`MvpScale`: |row0 - (row0.row3 / |row3|^2) row3| / |row3|, model scale cancels; median per readback, 16-sample
  window, `g_eyeScale` world / `g_pvEyeScale` menu picture mapped through the tile layout / h), else 0.9 assumed.
  menu_vr_depth stays the per-eye inward px shift (both eyes share the view-space quad, so the stereo depth comes only from
  it, as before). menu_vr_x = menu_vr_y = 0 = the flat panel (drawn by the flat path, pixel-snapped). The fps box stays flat.
- **Next VR log, look for:** `tuning menu (v0.10.0): ... menu_vr_face=1 (the VR panel turns to face the eye)`;
  `DLAA area: eye N projection scale |P00|=... |P11|=... (view about W x H degrees)` (also `preview DLAA area: ...` on the
  menu screens); `tuning menu: VR late panel: first eye picture recorded ...`; `tuning menu: VR late panel (learning): eye
  N's picture is read by the game's Draw (4) into WxH fmt=F ... N game draw(s) went into it after our panel there` (the
  destination should be the swapchain image, ~3060x3248; a draw count > 0 on the garage = the old overlap);
  `tuning menu: VR panel / fps box now drawn LAST on every eye picture ...`; `tuning menu: VR panel / fps box drawn LAST on
  eye N's picture: right before the game's Draw (4) reading it ...`; `tuning menu: VR late panel stats (menu closed): mode
  late ..., missed 0 ..., game draws over the panel 0 ...` (mode late: 0 expected). With the panel moved to the side:
  `tuning menu: VR panel faces the eye (menu_vr_face=1): eye N centre direction yaw +X deg pitch +Y deg, panel W x H deg ...
  projection |P00|=... (measured, world eye)`. Bad signs: `VR late panel MISSED`, `back to the arm point`, `mode at the arm
  point (stays: no reliable read)` (then no read of the picture exists in this setup: a Ctrl+F11 trace on the garage screen
  with the menu open shows what the game does after its menu draws).

### Phase 17 (v0.10.0): menu / garage DLAA starts at once, shader warm-up on several threads + disk cache

- **Why it started ~20 s late** (ATS VR logs `captures/dlaa_inject_ats_v0100p15_vr2.log`, `_p16_vr.log`): load 20:44:48.05,
  preview targets at Present #31 (20:44:53.4), but `shader warm-up: 38 shader(s) ... in 20283.3 ms` only at 20:45:08.34 and
  the menu units' `DLAA: ready` 10 ms later. `PreviewFlush` (`SceneDlaa::ShadersReady`), the preview jitter (`JitterLive`)
  and `CameraMv::Init` all waited for the LAST of 38 shaders compiled in series on one thread (the draw-id set: ~18 s,
  `drawid_parent_pick1` ~7.4 s). Second gate, hidden behind it: on the VR main menu the preview pass had ONE DrawIndexed for
  ~9 s (`DrawIndexed=1, collector skips: sampled=1`, p14r6 / p8 logs) and the MV sampling hash rejected it -- no candidate
  record, so no eye verdict / tile layout (both need a candidate in every pass; first verdict at #599, 20:45:02) and, once
  DLAA ran, a history reset EVERY frame (`Generate` early-out -> `reset = true`). The readback throttle was not a gate: it
  only starts after the layout / eye map has settled.
- **Shader warm-up** (`src/shader_cache.*`): the core group (ids 0..`kCoreLast` = `kPvEdgeFill`: camera MVs, depth, RCAS,
  composite, MV debug, preview blit / depth assembly / edge fill) first, then the menu quad, then the world set; hardware
  threads / 2 workers (2..8, the extra ones below normal priority) take entries in that order; every blob is published at once
  (`Ready(id)`, `Code`), `CoreDone()` after the core group, `Done()` after all. DXBC disk cache next to the game exe:
  `dlaa_shader_cache\<name>_<key>.dxbc`, key = FNV-1a 64 of source / name / entry / profile / flags / compiler version;
  header (magic, version, key, size) + payload hash + "DXBC" checked at load; a bad file is ignored, recompiled, rewritten
  (temp file + rename); a changed shader gets a new key and its old file is deleted. Never on the render thread.
- **Who waits for what now:** menu / truck-preview units (`SceneDlaa::SetMenuUnit`), their viewport jitter (`PvJitterLive`),
  the preview depth assembly, edge fill, preview blit and the texture LOD bias on preview passes: the core group.
  `CameraMv::Init`: its two shaders. World / mirror units, world jitter, LOD bias on world passes: `Done()` as before
  (`CameraMv::InitObjects` now also waits for `Done()` instead of failing). Tuning menu: its two shaders.
- **Preview MV candidates:** the first DrawIndexed of every preview pass is collected even when the sampling hash rejects it
  (`CollectMvCandidate(..., force)`): eye verdict + tile layout get their readbacks from the screen's first frame.
- **Still-camera fallback** (menu units only): a frame whose record has no candidate runs with R = identity (MVs 0) and keeps
  the history; while that lasts a world miss keeps it too; the first solve with pairs takes over without a reset.
- **Tile layout wait:** while the layout of a target order is unknown its flush leaves the picture untouched for at most 8
  flushes per episode (`kPvLayWaitFrames`), then the reference-slot path runs as before (a TILED picture run as untiled =
  one tile's depth stretched + half the jitter, and the verdict resets the history anyway).
- **Start of the game:** the 30-Present "no world G-buffer" wait before a preview pass counts only once a world G-buffer bind
  was ever seen (it delayed the first menu frames by 31 Presents).
- **Next log, look for:** `shader warm-up: N shader slot(s), T worker thread(s) ...`; `shader warm-up: core set ... ready
  after X ms`; `shader warm-up: N from the disk cache, M compiled in X ms on T thread(s) ...` (first start after an update:
  N = 0; later starts: N = 38, well under a second); `preview MV (v0.10.0 phase 17): the first DrawIndexed of a preview pass is
  collected ...`; `preview DLAA: started N Presents / S s after the first preview target (R identity until candidates |
  real camera R from the first run, layout TILED|single after K frames) ... | first eye verdict after E frames | ... held: H
  flush(es) waiting for the tile layout ...`; if the fallback ran: `preview DLAA: unit U (eye tag T) runs with R = identity`
  and `... real camera R takes over at Present #P (S s after the first preview target) ...`.
- **Preview unit vs scene eye unit** (for the garage-door shimmer): same Halton phases (8, one phase per frame for both eyes),
  same preset rule (menu units always E), same RCAS (strength / radius, `preview_sharpen`), same LOD bias sets. Different:
  the picture is the game's 2x2-supersampled tile composite in LDR (post-tonemap, 8-bit), the tile passes are shifted by
  2x the jitter in tile px (+ the edge fix); depth = nearest of each 2x2 tile footprint (tiled) or the reference tile's
  snapshot (untiled), no forward-depth pass; MVs = camera-only medoid R of <= 40 hash-sampled draws of the reference pass
  (no per-draw / per-object MVs, near-reject 0, no ego); no pre-tonemap HDR unit.

### Phase 18 (v0.10.0): VR GPU cost of the per-draw chain -- the two single-thread hot spots

- **Evidence** (ATS VR, Quest 3 / VD, eye 3064x3248, `captures/dlaa_inject_ats_v0100p16_vr.log`): mod GPU 1.41 ms per eye (NGX
  apart), of it `pick+res` 0.15-0.18, `p-vote1` 0.12-0.18 and `p-vote2` 0.08-0.17 in every window, while `p-count` -- the same
  vote grid, more texture reads per thread -- cost 0.012. Both hot spots are LATENCY, not work: `CSPickResolve` (phase 9) resolves
  ~2200 draws in ONE group of 256 threads (9 draws per thread, on one SM); in the vote one thread of a small (FINE) plate marches 4
  sub-samples x 8 directions x 16 steps in a row (512 dependent texture reads) while the rest of the GPU idles. The harness on the
  hardware adapter (`hw`, 960x540) shows the same: `pick+res` 0.044-0.058 ms for ~100-300 draws, S8 `p-vote1` 0.066-0.128 ms.
- **`mv_fold_dispatch = 2` (new default; 1 = phase 9, 0 = phase 8, both unchanged):** the list + twin + attach group stays
  (`list+twin`); the consensus pick runs as `CSPickPar` (the |consensus - medoid| statistic's loop over the candidates, one thread
  each, summed by thread 0 in candidate order -- identical values), then `CSResolveInherit` = resolve + inherit in ONE wide dispatch
  (one thread per draw; `Inherit1Draw` reads only the state its own thread just wrote). GPU sections `pick` + `res+inh`.
- **`mv_vote_compact = 1` (new default; 0 = the phase-8 grid vote):** `CSParentCount` (same 8x8 groups as the vote) appends every
  group that saw a COUNTABLE pixel at any sample a vote thread reads (grid sample + the three 2 px sub-samples) to a tile list -- the
  listed draws are a subset of the countable ones, so no vote thread outside those tiles could march; `CSParentList` writes the
  indirect args over the tiles (more than 65536 tiles: the full grid). Per vote pass `CSParentCollect` (over the tiles) does exactly
  `CSParentVote`'s per-pixel tests and appends each march sample as an item (more than 131072: marched in place, as before);
  `CSParentMarch` runs one thread per (item, direction) through the same `ParMarchDir` into the same vote tables (each item's
  counters summed in groupshared and added once). Sections `p-col1` / `p-col2` (collect) + `p-vote1` / `p-vote2` (the marches).
  Buffers per DrawIdMv unit (made on first use): 2.3 MB tile / item list + 32 B march args; Cnt grows to 3328 B (dwords 768..772).
- **Bit-identical:** harness `cmpdump` of the pre-change binary (HEAD c7bf34c) vs this one, all scenes (S1-S16, 1598 frames): the
  two dump files are BYTE-identical (default knobs, and `legacy`); `cmp` with `fold=1 nocompact` and with `fold=0`: 0 px, max
  0.0000; `rstatic=4` per scene: S1-S4, S6-S8, S14, S15, S16 0 px, S13 24 px in 1 frame (max 0.24 px) -- the base binary against
  itself gives 17 px in 1 frame (max 0.24): the documented readback-timing start lag. Mutations `noparent` / `parentconj` / `nodepth`
  still fail S8; S8 under the D3D11 debug layer: 0 messages. Full suite 133103 / 133103 (WARP).
- **Per-eye cost, before (p16 VR log) / after (expected; the hw harness rows are measured, GPU ms per frame, 960x540):**

  | section | VR before | VR after (expected) | hw S8 before / after | hw S7 before / after |
  |---------|-----------|---------------------|----------------------|----------------------|
  | pick+res -> pick + res+inh | 0.15-0.18 | ~0.01 + ~0.03 | 0.057 / 0.011 + 0.006 | 0.054 / 0.011 + 0.008 |
  | p-vote1 -> p-col1 + p-vote1 | 0.12-0.18 | ~0.01 + 0.01-0.03 | 0.066-0.128 / 0.010 + 0.008-0.015 | 0.092 / 0.010 + 0.012 |
  | p-vote2 -> p-col2 + p-vote2 | 0.08-0.17 | ~0.01 + 0.01-0.02 | 0.031-0.033 / 0.007 + 0.007 | 0.027 / 0.007 + 0.009 |
  | mod total | 1.41 (@21000, Ctrl+F6 on: dbg-view 0.10 of it) | ~1.0-1.1 | 0.274-0.339 / 0.168-0.173 | 0.302 / 0.187 |

  Expected saving 0.27-0.42 ms per eye (both eyes: 0.5-0.8 ms per frame). The "after" VR figures are an estimate from the phase-8
  wide-dispatch numbers (resolve 0.004-0.006, inherit 0.022-0.028 ms at ~1900 draws) and the hw harness; the next VR log decides.
- **Cabin consensus (target 3, diagnostic + opt-in):** the cabin layer never reached the 24-draw consensus (`cabin: consensus 0 /
  fallback N` in every window), so its medoid and its 24 candidate copies per pass (`cand-copy*`, a sampled UPPER bound of 0.09-0.17
  ms) stayed. The `cabin:` field now prints the largest agreeing cluster of the fallback frames; `mv_cons_min_cabin = 8..64` (default
  0 = 24, unchanged) lets a smaller cabin cluster replace the medoid (and `mv_medoid_drop` then drop the cabin copies). Not
  bit-identical when set (the cabin camera R comes from another static cabin draw's exact R: float-rounding differences), so it is
  off until a VR log shows the cluster size.
- **Not changed:** pass B / RCAS / copies (the tonemap texture is typed R8G8B8A8_UNORM_SRGB, fmt 29: no UNORM view, no UAV -- RCAS
  cannot write into it and NGX cannot read it as UNORM, so copy-in / copy-out stay; the depth convert is already inside pass B);
  the depth snapshot (phase 10 job C: the game's depth has DSV binding only, substituting our own depth for it still risks a bind we
  do not see -- 0.067 ms per eye now, the risk is the same); `dbg-view` costs nothing while Ctrl+F6 is off (the section is inside
  `if (mvDebug ...)`; the @21000 window had the view ON since 21:18:31).
- **Next VR log, look for:** `phase 18 (v0.10.0): mv_fold_dispatch=2 mv_vote_compact=1 mv_cons_min_cabin=0 ...`; `perf eye N`:
  `pick` + `res+inh` in place of `pick+res`, `p-col1` / `p-col2` next to `p-vote1` / `p-vote2` (their sum vs the old 0.25-0.35);
  `perf vote @blit N: ... X of Y vote groups per pass hold a countable pixel (P %) ...` (P a few %; items over the cap and tile
  overflows 0); the `cabin: consensus 0 / fallback N (largest agreeing cluster avg C draws there; 24 needed)` field (C >= 8 steady
  = `mv_cons_min_cabin` can be tried).

### Phase 19 (v0.10.0): the car's cabin -- interior draws whose cb0 rows 4..7 are not their MVP, a small cabin layer

- **Evidence** (ATS VR, driving a car, `captures/dlaa_inject_ats_v0100p17_vr.log`, Alt+F8 dumps 21:49:41 / :43 / :49): the cabin layer
  has 7 draws. The four big ones (ic 6168 / 642 / 4614 / 2517, the interior) are state 3 MOVERS (probe dev 10.5-17.4 px, 2.5-2.9 px
  in dump 3) and print `col3 x 1.0000e+00 y a z b w c` in EVERY dump, while the camera-locked ic 18 / ic 6 beside them print
  `col3 x a y b z c w ...` with the same a, b, c (dump 1: 0.11267 / 9.4642e-04 / 0.10092 for ic 6168 / 642 and the pair). A real
  MVP's clip x of an origin cannot stay at exactly 1.0000 through three head poses: that shader keeps its MVP one row later, the
  injector's rows 4..7 read is (a row with .w = 1, MVP rows 0..2). Such a "matrix" still inverts and pairs; its R lives in the wrong
  coordinates, the probe deviation is meaningless, and pass B throws those pixels' vectors far away (harness: 1644 px) = the
  see-through hole in the cabin wall that grows with the head turn. `cabin: consensus 0 / fallback N` in every window: the cabin R
  was pass A's medoid of those 7 pairs -- 4 garbage, 2 identical camera-relative overlays (their own R: the head rotation only) and
  ic 24. (The phase-18 debug frames show the interior flat cabin-blue = static while the head was still.)
- **What pass B does for cabin-depth mover pixels** (`kReprojDepthShader`): a pixel owned by a state-3 draw uses THAT draw's R
  whatever its depth (`didMover`: `c = Rd * (ndc, zd, 1)`, zd from the draw's own viewport range [0.9, 1] for a cabin draw); only a
  non-mover pixel picks `Solve[cabin]` (d >= 0.9) or `Solve[world]`. So the hole sat on the four movers' own pixels; the junk-R
  idea (non-mover cabin pixels with a bad cabin R) is the second, smaller effect below.
- **MVP shape (`NotMvp`, draw_ids.cpp + pass A):** a real MVP's clip-w row 3 is the view axis in object space (|row3.xyz| = the
  object's scale, about the x / y rows' length / p00); the misread row 3 is the clip-z row (|xyz| = the projection's z scale: 0 for
  the infinite world projection, ~0.007 for the cabin's finite one). |row3.xyz| < 0.02 x the longest of rows 0..2 = not an MVP:
  never paired (CSPair), never a voter / candidate, state 5 (no MVP: the layer's camera R; grey in Ctrl+F6), and never a pass-A
  medoid / ego candidate. Cnt [232] / [233] count them (all / cabin); the Alt+F8 lines print `mvp-shape ok | NOT AN MVP (|row3.xyz|
  X, longest row Y)` and every such draw gets a line. Harness mutation `mutshape`.
- **Small cabin layer (`mv_cabin_small`, default 12; 0 = off, 2..64):** fewer paired cabin draws than this (a car; a truck cab has
  dozens) -> the cabin candidates are ranked by the summed IndexCount of the voters that agree with them (CSVote also sums the
  agreeing voters' IndexCount into Work `kVoteW`; a cluster of 1 is enough: the largest real cabin part decides) instead of
  falling back to the medoid. Pass A's medoid is KEPT when it agrees with that cluster within 0.01 px at every member's probes
  (`kCabKeepPx`; no write at all -- S1-S4's 8-draw cab keeps it in every readback); else the cluster's R replaces it (Cnt [28] = 5;
  6 = kept). Not counted as a healthy consensus: the cabin medoid and its candidate copies stay armed. Movers relative to the cab (a
  swinging freshener) keep the normal own-pair mover rule against the better reference. Without the shape rule this rule makes the
  car WORSE: the heaviest cluster is then the garbage dashboard + console pair (harness `mutshape`: the cabin R itself 1805 px off).
- **Harness S17 / S17b** (`drawid_harness.exe 17`; last in the full run so an older binary's full-run `cmpdump` still lines up): a
  car driving 0.5 m / frame over a static world, VR-like head motion inside it (yaw +-0.35 rad, pitch +-0.12 rad, 2 / 1.5 cm head
  bob), a finite reversed-Z cabin projection (0.05..15 m), three camera-relative overlays (projection * head rotation + per-frame
  offsets), the hood as a world-layer draw moving with the car, an oncoming car. S17: the interior's 4 big draws with the MVP in cb0
  rows 5..8 (row 4 = (0, 0, 0, 1); `VSShift` / `PSMain9`), 2 small real parts, a swinging freshener; S17b: one big body draw (1440
  indices) against a 2-draw swinging tag (6 indices each: more draws, far less IndexCount). Checks per frame: every cabin-depth pixel
  = the exact cabin motion (<= 0.05 px + fp16), the freshener / tag their own R, the hood its own, world pixels the camera R, the
  cabin R of the solve buffer vs the exact one on a grid (<= 0.05 px), the draw states (S17 big draws state 5, overlays / small parts
  2, hood 3), the shape count (4 / 0 per readback), the rule used. Result: S17 1184 / 1184 (0 of 13.3 M interior px off, worst
  0.035 px, cabin R worst 0.0003 px), S17b 694 / 694; `fold=0` / `fold=1` / `nocompact` / `legacy` the same; under the debug layer
  0 messages. Mutations: `mutshape` fails S17 (12.8 M of 13.3 M interior px off by up to 1817 px, cabin R off by up to 1805 px, the
  big draws movers); `cabsmall=0` fails both (the medoid = an overlay's rotation-only R, cabin R off by up to 6 px: S17 12.8 M of
  13.3 M interior px off by up to 4.9 px; S17b's body turns mover with its own R, its overlays off by up to 3.9 px).
- **Bit-identical:** the full run's `cmpdump` of S1-S16 (1598 frames) is byte-identical to HEAD 2d14fa7's (rebuilt from `git archive`);
  `rstatic=4` passes (134994; HEAD itself varies 133116-133121 with the readback timing). Full suite 134981 / 134981 (WARP).
- **Next ATS car log, read:** `phase 19 (v0.10.0): mv_cabin_small=12 ...`; in `MV draw-ids @blit`: `cabin: consensus 0 / fallback N
  (...) ...; small cabin layer (mv_cabin_small 12): small-cluster R F frames, last from draw ic X (cluster weight W IndexCount, dev to
  medoid D px) (max dev to medoid M px), medoid agreed K; cabin paired P / voters V per frame; rows 4..7 not an MVP S draws/frame
  (cabin C)` -- expected in the car: C ~ 4 (the interior), paired ~3, voters ~1 (ic 24), X = 24; an Alt+F8 dump shows the four big
  draws `mvp-shape NOT AN MVP ... state 5 no MVP (camera R)` and no cabin movers. In a truck: C 0, `medoid agreed` in most frames.
  Ctrl+F6: the car interior grey (state 5), not magenta, while the head turns; the hole must be gone. If C stays 0 with the
  interior still magenta, the shape rule does not see that layout: the dump's `|row3.xyz|` vs `longest row` says by how much.
- **Risks:** (1) a real MVP of a mesh scaled very unevenly (one axis < 2 % of another) seen along that axis fails the shape rule ->
  camera R for it (a moving one would lose its own motion; none seen so far). (2) The interior draws now take the cabin R, which in
  the car comes from ic 24 alone (the only paired, non-camera-relative cabin voter): if ic 24 is not cab-fixed, the cabin R follows
  it. (3) IndexCount weighting: a big cabin part that moves (a steering wheel while steering) outweighs a few small static voters
  and becomes the cabin R while it moves. (4) The interior's real motion is the cabin R, not its own: correct for a cab-fixed
  interior, wrong for an interior part that moves (doors, wheel) -- those parts' real MVP is not read.

### Phase 20 (v0.10.0): VR late panel -- the eye read accepted by its written rect, one panel per eye per Present

- **Evidence** (ATS VR, Quest 3 / Virtual Desktop, `r_manual_stereo_buffer_scale` 1.0 = eye picture 3064x3248, log
  `captures/dlaa_inject_ats_v0100p16_vr.log`): the phase-16 read test never accepted a read (`game reads of the picture 0`), but
  from Present #8013 (the screen before the world, then the world) it rejected exactly 2 reads per frame "into other targets":
  `CopySubresourceRegion` of each eye picture into ONE 6128x3248 R8G8B8A8_UNORM target (2 x 3064 wide: both eyes side by side).
  The whole target is 2:1, the test wanted the whole target eye-shaped. The garage / menu screens showed no read of any kind
  (also not at stereo 2.0). The same log has one `eye-blit-like draw on a non-game context ... 4 verts, PS SRV0 3064x3248
  fmt=27 tid=...` (a reader of an eye-sized picture on another thread).
- **Acceptance rule** (`MenuLateOnRead` + `MenuLateWrittenRect`): the read is measured by the rectangle it WRITES, not by its
  whole target: copy = the source box (or the whole source subresource) placed at DstX / DstY, clipped to the destination mip;
  CopyResource = the whole destination; Draw / DrawIndexed (<= 6 vertices / indices) = viewport 0 clipped to RT0 (the whole RT0
  without one). Accepted = destination is a 2D texture, NOT the mirror window / backbuffer (pointer, or its size + format), and
  the written rect has >= 50 % of the picture's area with an aspect within 40 % of the picture's (either way, max(a/b, b/a) <=
  1.4). The side-by-side copy above: rect 3064x3248 = 100 %, aspect 1.0 -> accepted. Still rejected: a blur / effect / small
  texture (< 50 %), a landscape mirror copy (aspect), the backbuffer. The small-Draw read now looks at PS SRV 0..7 (was 0; the
  slot is logged). Every distinct destination (resource + verdict, up to 16) is logged ONCE: `read target #N` with size, format,
  array size, aspect, area %, mirror / backbuffer yes / no, the written rect, a layout guess (side-by-side / stacked / eye-sized
  / part of a bigger target), the caller module (`DescribeAddr` of the hook's return address) and the verdict.
- **Once per eye per Present** (all modes): a per-eye stamp (`MenuLateEye::drawnFr`, the Present interval the eye got its panel
  in) blocks any second draw into that eye in the same Present (`dupSkips`). Several distinct pictures of one eye in one Present:
  the panel goes on the eye's LAST one of the frame pattern -- learning: the last arm, late: the last accepted read; "last" =
  the smaller of the previous two Presents' counts (`MenuLatePat`; a pattern alternating 1 / 2 keeps picture 1 every frame instead
  of flickering every other frame; an eye whose count drops below that gets no panel that Present: counted, `noPanel`). Further
  fixes of the duplicates: the same picture re-armed in the same Present AFTER its read keeps its record (phase 16 retired it and
  drew a second panel at the new arm); a picture already recorded for the OTHER eye in the same Present is not recorded again
  (one picture for both eyes / an eye-map flip drew two panels, at both eyes' placements, into one picture; `shared`). A record
  replaced by another picture of the same eye in the same Present is `superseded` (an intermediate picture): not a miss, does not
  reset the learning run.
- **Loading-screen choice: no loading-screen detection, no skip.** The hooks have no reliable loading-screen signal, and the
  loading screen DOES read its picture (the side-by-side copy starts there), so it reaches mode late like the world and gets its
  panel right before that read, once per eye; the pattern rule covers a screen that writes several pictures per eye. Skipping
  the panel there would hide the fps box exactly where the user watches the loading progress.
- **Mode per arm-point category** (`g_menuLateM[2]`: world eye blit 'w' / menu-preview flush 'a' 'b'): learning, fallbacks and
  forgiveness are kept per category, so the garage (no read) no longer throws the world's late mode back to the arm point.
  Unchanged per category: 8 pictures in a row read -> late; a late picture never read before its next arm (in a LATER Present,
  within 2 Presents) = a miss -> back to the arm point, 3 fallbacks -> that category stays there, forgiven after 3600 good ones.
- **Other-context reads** (`MenuLateOnForeignDraw`, hkDraw / hkDrawIndexed non-game branch, <= 6): PS SRV 0..7 compared with the
  recorded pictures through atomics (`g_menuLateTexA`, published by `MenuLateUpdateN`; the other thread never touches
  `g_menuLate`); counted, the first 3 logged with the context type (deferred / immediate), same device as the game's or not, tid,
  caller and RT0. Never a draw point.
- **Stats line** now: `mode world <..>, menu / loading screens <..> | eye pictures N (panel drawn LAST L, at the arm point A;
  skipped S1: not the eye's last picture / read of the frame pattern, S2: the eye had its panel this Present already;
  eye-Presents without a panel P) | game reads of the picture R accepted (+ M into the mirror window / no target and O into other
  targets, rejected; F on another context, never used) | read accepted: target #K = <what> into WxH fmt=F (<layout>, written rect
  wxh, caller <module+off>), N read(s) | missed ..., superseded ..., arm(s) of a picture the other eye had recorded ..., fallbacks
  world a / menu b of 3, game draws over the panel ...`.
- **Next VR log, read:** `tuning menu: VR late panel: read target #0: eye N's picture 3064x3248 read by the game's
  CopySubresourceRegion (0, caller X) into ... 6128x3248 fmt=28 ... written rect 3064x3248 at (0,0) / (3064,0) ... layout:
  side-by-side, both eyes -> ACCEPTED` (caller X = the game exe or the runtime's DLL: says who copies); `VR late panel (learning,
  menu / loading screens)` / `(learning, world): eye N's picture is read ...`; `VR panel / fps box on the world now drawn LAST on
  every eye picture`; `VR panel / fps box drawn LAST on eye N's picture: right before the game's CopySubresourceRegion ...`; the
  stats line with `read accepted: target #0 = CopySubresourceRegion into 6128x3248 ...`, `game draws over the panel 0` in late
  mode, `skipped ... the eye had its panel this Present already` or `arm(s) of a picture the other eye had recorded` > 0
  on the loading screen (= the old duplicates, now blocked; the first ones are logged one by one), `eye-Presents
  without a panel` near 0. Garage: any `read target` line there (slot > 0, or a Draw with a viewport) or `read on ANOTHER
  context` = where the garage picture goes. Bad signs: `MISSED`, `back to the arm point`, `eye N got NO panel in Present` every
  frame.
- **Risks / not verified:** (1) the side-by-side copy is ASSUMED to be the runtime taking the picture (Virtual Desktop's stream
  image, inside `xrReleaseSwapchainImage` / `xrEndFrame` on the game context, like OFXR Bridge); if it is the game's own desktop
  mirror copy made AFTER the release, the late panel lands in the mirror only and vanishes from the headset in the world / on the
  loading screen -- the `read target` caller module tells (then reject that caller). (2) The garage / dealer screens still have
  no accepted read: there the panel stays at the arm point and the game's menu can still cover it (problem (a) remains until the
  next log shows the garage read). (3) The game's own fps meter "duplicating" was assumed to be the same double draw; not proven.
  (4) The pattern rule can drop the panel for one Present when an eye's picture count falls (a screen change): `noPanel` counts it.

### Phase 21 (v0.10.0): mirror_vr_mode 2 handled no mirror at all; Alt+F8 pixel probe (pink shop windows)

- **Mirror evidence** (ATS VR, `captures/dlaa_inject_ats_v0100p19_vr.log`, `mirror_vr_mode 2`, `mirror_vr_views 2`): every
  `mirror units @blit` line says `handled 4, not handled 63072 in total`, all three units `views 0, dlaa ok 0`, and
  `views left to the game as not among the largest ~1444` per window. So every mirror (the car's interior mirror sits on the
  right side of the left eye) showed the raw jittered picture = the flicker there; `mirror_vr_mode 1` was the workaround.
- **Cause:** the phase-9 selection ("the `mirror_vr_views` largest views of the previous frame") was built in `MirBeginView`
  inside `if (fr != g_mirFrame)`, from `g_mirSeen`. But `MirNextFrame` (the Present boundary, `OnPresentBoundary`) runs first:
  it already sets `g_mirFrame = g_frames` (the NEW frame number, `g_frames` was incremented before) and empties `g_mirSeen`.
  So the block never ran in a normal frame: `g_mirSelN` stayed 0 for the whole session and `g_mirSelUsed` (the "first N views
  before the first selection" counter) was never reset -- the first 2 views of the session were handled, every later view
  was left to the game. (The 4 instead of 2: most likely the block ran on a rare frame boundary that did not pass
  `MirNextFrame`, with an empty table -- it reset the counter but built nothing; not proven.) Not VR-specific:
  `mirror_flat_mode 2` had the same bug. The VR timing candidates (two eyes per Present, eye 1's views after eye 0's main pass)
  were not the cause: the mode-1 log shows ~2-3 mirror views per Present for both eyes together (the mirrors are rendered once
  per frame, not per eye).
- **Fix** (`MirSelEndFrame`, inject.cpp MIRROR UNITS): called by `MirNextFrame` BEFORE the frame's table is cleared (and by
  `MirBeginView` when a frame boundary was missed). `g_mirSelUsed` restarts every frame. The selection is learnt from a table
  of view KEYS (size + order among the views of that size in the frame, `MirSeen.sord`), each with the frame it was last seen
  in; a key not seen for 120 frames with mirror views is forgotten (16 keys max). The selection = the `mirror_vr_views`
  largest known keys (area; ties: lower order, then wider). Why not "the largest of the previous frame" only: the mode-1 log
  (`v0100p19_vr2`) shows the game renders some views on some frames only (1024x512 every frame, 2048x512 most frames, a 256x512
  / second 1024x512 now and then) -- a one-frame selection would drop the main mirror on every frame after one that skipped
  it. Frames without mirror views (menus, loading) change nothing. Before the first frame with views has ended, the old
  "first `mirror_vr_views` views of the frame" rule applies (now per frame, counted as `handled before the first selection`).
- **New log lines (mode 2 only):** `mirror units (mirror_vr_mode 2): selection now [2048x512 #0, 1024x512 #0] -- the 2
  largest of the known view keys [...]` on every change (first 24), and after every `mirror units @blit N` line: `mirror units
  mirror_vr_mode 2 selection @blit N: mirror_vr_views 2, selected 2: [WxH #o (in F of W frames), ...] | views matched M
  (handled), not selected U (left to the game), handled before the first selection P | selected entries absent from their
  frame A | selection rebuilt B times, changed C | known view keys K: [WxH #o (n frames, last seen k frames ago), ...]`.
- **Pixel probe (Alt+F8, same key, same dump; "pink shop windows").** In the `Ctrl+F6` view magenta = blue (cabin class,
  d >= 0.9 in pass B's merged depth) + red (mv.x > 0); the `v0100p19_vr2` dumps show ~0 movers, so the windows are NOT movers
  but pixels that pass B classifies as cabin depth (cabin camera R = wrong motion = wobble). Why a facade at 30-100 m reads
  d >= 0.9 is the open question; the probe names the draw and the reason:
  - `RequestMvDump` passes eye 0's optical centre (VR: `g_optC[0]`, image centre until known; flat: image centre) to
    `DrawIdMv::RequestDump(why, u, v)`. At the dumped pass's `Prepare` the centre is packed (x | y << 16) into pass B's
    `FwdMode.w` (`CameraMv::WriteDims`, `DrawIdMv::ProbePacked`; 0 = off, every other pass) and `DispatchReproj` binds a
    3200-byte raw buffer at u4 (`DrawIdMv::ProbeUav`, cleared). `kReprojDepthShader` (end of CSMain, after `MvOut` is written --
    the MVs are unchanged): the pixels of a 5 x 5 grid 48 px apart around the centre write a 128-byte record each (scene depth
    of the pass's twin, the forward depth as read, merged d, G-buffer / forward ids, flags: forward won / id valid / mover R /
    per-pixel attach / cabin / ids on / ego / stencil id / forward >= 0.9 overlay, the id used + its state, the G-buffer id's
    state, R base, z, zd, mv, clip w, view distance, the camera path's mv, ndc). `Finish` copies it to a staging buffer with
    the dump tables; `DumpPoll` logs it with the CPU facts of both draws (`DrawIdMv::ProbeLog`).
  - Every recorded draw now keeps the game's pixel shader (identity: `hkPSSetShader` -> `DrawIdRecord::NoteGamePs`, copied by
    `Record`); `DxbcPsClass` (phase 12 scan at `CreatePixelShader`) also reports a depth output -- `dcl_output` (opcode 0x65)
    of operand type 12 / 38 / 39 = `oDepth` / `oDepthGE` / `oDepthLE` (token values checked against fxc output) -- stored as
    bit 4 of the shader table entry (`kLodPsDepth`), read through `DrawIdRecord::PsInfo` (`DidPsInfo`). The existing
    `MV dump n/N` lines end with ` | vp depth [min, max] | PS <ptr>: no SV_Depth | WRITES SV_Depth (, discard) | unknown (no
    DXBC scan)`; every G-buffer draw whose PS writes SV_Depth gets a line; a new header line counts them (`G-buffer pixel
    shaders ...: N of M draws write SV_Depth (C of them with the cabin viewport) ..., D alpha-tested (discard), U unknown ...;
    V G-buffer draws with the cabin viewport`).
  - **Probe log format:** `MV probe (<why>): eye 0 pass, 25 pixels = 5 x 5 grid 48 px apart centred on px (cx, cy) of the WxH
    image ... | pass B crop at (x0, y0) wxh | draw ids: G G-buffer + F forward ...`, then per pixel `MV probe [r,c] px (x, y)
    (+dx, +dy): scene depth 0.xxxxxx, <forward 0.xxxxxx -> FORWARD won | scene won (forward behind) | no forward depth -> SCENE
    | forward ... >= 0.9 (an overlay at the camera: ignored) -> SCENE>, d 0.xxxxxx = <CABIN layer (d >= 0.9) | world layer |
    sky> | R: <own-mover R of id N (own pair | rigid parent id P | matrix twin id T | attached to G-buffer mover id M) | the
    G-buffer MOVER under the forward pixel (per-pixel attach) | CABIN camera R | WORLD camera R | EGO R> | MV (x, y) px, camera
    path (x, y), clip w W | GBUF id N GBUF ic I xK flags 0x.. <CABIN | world> vp depth [a, b] state S <state> (<source>)
    mvp-shape <ok | NOT AN MVP | no MVP> col3 w .. | PS <ptr> <no SV_Depth | WRITES SV_Depth | ...> | FWD <same, or none>`,
    plus for a cabin-layer pixel a NOTE: `cabin-range depth WITHOUT a G-buffer id` (no recorded G-buffer draw reproduces the
    depth: SV_Depth PS / not a G-buffer draw / depth rewritten after the replay), `cabin-range depth on a WORLD-viewport
    G-buffer draw` (impossible without SV_Depth or a later depth write), or `the G-buffer draw under it has the CABIN viewport
    [0.9, 1]` (the game draws that surface in the cabin layer). A pixel outside pass B's crop: `not computed`. Last: `MV probe
    (<why>): N of 25 pixels computed | cabin layer C (no G-buffer id a, a world-viewport G-buffer draw b, a cabin-viewport
    G-buffer draw c; under a PS writing SV_Depth d) | forward won f | mover R m | mv.x > 0.5 px x`.
- **Verified:** Release build, 0 warnings, fxc validates `kReprojDepthShader`; WARP harness `drawid_harness.exe` 134981 /
  134981 (the probe is off in every scene: `FwdMode.w = 0`, u4 unbound, 4 UAVs as before); a manual S1 run with `HDUMP=40
  HPROBE=1` (new debugging aid; needs `build\tests\dlaa.ini` with `debug = 1`) wrote 25 probe lines (a cabin mover pixel, world
  movers, static world pixels, sky) whose values agree with the dump lines of the same pass; `lod_scope_test` 239 / 239 with 7
  new SV_Depth scan checks (built by hand: `tests\build_lod_scope_test.bat` does not link at HEAD -- it lacks `src\ofxr.cpp`,
  `src\dinput_wrap.cpp`, `dxguid.lib`, `dinput8.lib`; pre-existing, not changed here).
- **Not verified (needs the game):** the mirror selection in game (the next ATS VR log); the probe on real game data (VR
  crop, 1/2-resolution forward depth, forward ids); the SV_Depth flag on the game's shaders (shaders created before the
  `CreatePixelShader` hook read "unknown").
- **Next VR log, read:** `mirror units (mirror_vr_mode 2): selection now [...]` once or a few times, then the `mirror units
  mirror_vr_mode 2 selection @blit` line every 600 blits with `views matched` ~ 2 per frame (the selected keys `in ~F of F
  frames`), `not selected` = the small views only; the `mirror units @blit` line: `handled` growing, the units of the
  selected sizes with `dlaa ok` ~ their views. Pink window: look at it, press Alt+F8, then read the `MV probe` block: the
  pixels on the window should say `CABIN layer`, and the NOTE / GBUF part says which draw (vp depth, PS SV_Depth) put the
  cabin depth there; the `MV draw-ids dump ...: G-buffer pixel shaders` header says whether any G-buffer PS writes SV_Depth.
- **Risks:** the key selection assumes a view's size + order identify the same mirror every frame (true in the mode-1 log;
  a game that swaps the order of two equal-size mirrors between frames would swap their units -- the same as before for the
  unit match). A key that disappears stays selected for up to 120 frames with views (a mirror the game stopped drawing: the
  next largest is not promoted until then). The probe costs nothing outside the dumped pass (one uniform branch on
  `FwdMode.w`).

### Phase 22 (v0.10.0): the real MVP per draw -- the cb0 layout of each vertex shader (shop windows rows 6..9, car interior 5..8)

- **Evidence** ([`captures/shop_window_audit.md`](../captures/shop_window_audit.md), four ATS flat RenderDoc captures, the cb0 rows of
  every G-buffer and forward draw, VS disassembly): the game's vertex shaders do not all keep the MVP in cb0 rows 4..7. Normal world
  draws: rows 0..3 = model-view (row 3 = (0, 0, 0, 1)), rows 4..7 = MVP. The car interior (VS R3109, phase 19): row 4 = (0, 0, 0, 1),
  MVP in rows 5..8. Both shop-window families (fake-interior glass VS R38017 / R38019, reflective windows VS R37723 / R37725):
  r0 = object position + seed, r1 = parameters, r2..r5 = model-view, MVP in rows 6..9 (`dp4 o1.x..w, cb0[6..9], v0`). Phase 19's
  `NotMvp` caught only the car: the windows' misread rows 4..7 = [MV row 2, (0, 0, 0, 1), MVP row 0, MVP row 1] have the clip-y row
  as "row 3" (|xyz| ~ 2), so they paired with that wrong matrix -- static while parked (R = I), a state-3 mover with an R in the
  wrong coordinates as soon as the head moves (simulated: 0.05 deg of yaw -> 3.6 px probe deviation, pass B gives the window ~0 px
  where the truth is -2 px; 0.3 m of driving -> 98 px) = the wobbly pink shop windows in VR.
- **Layout rule = a SHAPE test, first passing block from row 4 up** (`ShapeOk`, kDrawIdCs): a 4-row block is an MVP when its clip-x,
  clip-y and clip-w rows (0, 1, 3) each have an xyz part > 0.02 x the longest of rows 0..2 (the clip-z row may be ~0: the infinite
  reversed-Z projection's (0, 0, 0, near)). A (0, 0, 0, 1) row inside a block fails it, so rows 4..7 fail for both shifted layouts
  (car: block row 0, windows: block row 1), rows 5..8 fail for the windows (block row 0). Checked against the audit's cb0 census
  (all four captures, every G-buffer and forward DrawIndexed): the scan picks rows 4..7 for every normal draw, 5..8 for the 4 car
  interior draws, 6..9 for every window draw (G-buffer and forward) -- exactly the disassembly; the smallest passing ratio min(|row
  0|, |row 1|, |row 3|) / longest is 0.478, the largest failing ratio 0.0 (every rejected block holds the exact (0, 0, 0, 1) row): a
  24x margin to the 0.02 limit. Every G-buffer VS had ONE layout in all four captures (the only VS with mixed results is the
  full-screen fog triangle: a forward `Draw`, never recorded). Why not the anchor ("the block after the (0, 0, 0, 1) row"): it fits
  the three layouts too, but needs rows 0..3 to be a model-view, which neither the harness nor every game shader guarantees; the
  shape test reads only the block itself and is phase 19's test extended by the two clip rows.
- **Mirror:** the recorded cb0 copy holds rows 0 .. min(window, 12) - 1 of every draw (`DrawIdRecord::AddRing` copies from the
  window's row 0; was rows 4..7 only; the mirror always held the whole ring, only the copied byte range grows by 64 B before / 128 B
  after each draw's MVP -- ring ranges are copied contiguously anyway). `MirrorOff` keeps its meaning (row 4); `MirrorRows` = the
  rows mirrored (Tab .z bits 16..19); the dump's `cb0 first N num M` stays the draw's window, `cb0 rows mirrored R` is new.
- **GPU (`CSGather`):** a draw whose VS has a cached start row (Tab .z bits 20..23) tests only that block -- passes = used (code 7),
  fails = no MVP for this draw (state 5 through `NotMvp`; the scan result is reported, not used). A VS not cached yet scans rows
  4..8 and uses the first passing block (codes 1..5), none = rows 4..7, which fail the shape = state 5 (code 6; phase 19's
  fallback). Everything downstream reads the gathered matrix (CurM / PrevM), so pairing, consensus votes / candidates, twins (the
  MVP hash), origin attach, the parent vote's sources, the origin-free rule, forward ids (the forward record's mirror, same scan),
  the static-skip verdicts and the dump's origin / col3 fields all use the found block with no change of their own. `NotMvp` =
  the chosen block fails `ShapeOk` (a degenerate block, rows 0..2 ~0, is left to `Inv4` as before). Per-draw 4-bit codes in Cnt
  dwords 832..1343 (Cnt 3328 -> 5376 B), counters Cnt [236..240] (G-buffer draws by block: rows 4..7 .. 8..11), [241] none,
  [242] cached block failed, [243] forward draws with a shifted block, [244] draws that scanned.
- **Per-VS cache** (`VsLay`, draw_ids.cpp; `DrawIdMv::MvpRow`): keyed by the VS pointer (the layout is a property of the VS, like the
  phase-12 PS discard flag), global (every unit -- both VR eyes, mirror units -- feeds it from its diagnostics readback through
  the per-draw codes; Prepare / Finish keep the draws' VS + cached row per readback slot). The FIRST read-back draw of a VS whose
  scan found a block decides it; a VS whose cached block fails in 8 draws in a row (no draw confirming it in between) that all
  found the same other block switches (a VS pointer reused by another shader; logged `MVP rows of VS ... CHANGED`). Draws that find
  no block never decide a VS. 4096 slots (3072 used at most; full = new VSes keep scanning, counted), cleared on a device change
  (`DrawIdRecord::ShutdownDevice`). Log once per VS: `MV draw-ids: MVP rows r..r+3 for VS <ptr> (layout: normal | +1 | +2 ...) --
  decided from its first read-back draw (... VS layouts known: normal N, +1 A, +2 B, ...)` -- every shifted VS (up to 64), the first
  16 normal ones (the rest are counted in the @blit field). Per-draw cost: one table lookup per change of VS between consecutive
  draws in Prepare, one extra 64-byte load + `ShapeOk` per draw on the GPU (the scan only for a VS not cached yet).
- **Other readers of "rows 4..7" changed:** pass A's camera candidates (inject.cpp, `CandidateRecord` copies) read the MVP at the
  VS's cached row (`VSGetShader` + `MvpRow`, only while that layer's medoid is not dropped), and pass A's `NotMvp` is the same 3-row
  shape (rejects a misread shifted layout while its VS is not cached yet); the forward-depth near-camera check (`FwdNoteMvp`) reads
  at the cached row too. The phase-21 dump / probe text (`mvp-shape`) follows the new rule. NOT changed: the v0.9 stencil-id path
  (`ObjRecord`, `mv_objects = 1`, legacy) still reads rows 4..7.
- **Kept:** phase 19's state-5 fallback (no MVP-shaped block), `mv_cabin_small`.
- **Log:** startup `phase 22 (v0.10.0): MVP layout per vertex shader -- ...`; `MV draw-ids @blit` cabin field: `MVP layout (phase 22):
  normal N / +1 A / +2 B / +3 / +4 / none C draws per frame (none = no MVP-shaped block + the VS's cached block failed: state 5),
  forward draws with a shifted block F, draws that scanned the rows S per frame; VS layouts known: normal .., +1 .., +2 .., undecided
  ..`; Alt+F8 dump: a header `MVP layout (v0.10.0 phase 22) of the G-buffer draws ...: rows 4..7 (normal) N, 5..8 (+1) A, 6..9 (+2)
  B, ... | VS table: ...`, every draw whose MVP is not in rows 4..7 gets a line, and every line says `MVP rows r..r+3 (layout X, the
  VS's cached block | found now: the VS was not cached) , VS <ptr>, cb0 rows mirrored R` (or `NO MVP-shaped block ...` / `the VS's
  cached rows .. FAILED the shape -> no MVP this draw`).
- **Harness** (WARP): S17 now pairs the interior's big draws with their rows-5..8 MVP: they are static cabin draws and cabin voters
  (want state 2, was 5; the shape count 0, the +1 layout count 4 per readback, the per-VS table row 5), and the left door OPENS from
  frame 50 (hinged at its front end) -- a cabin mover with its own motion (48 of 48 frames a mover, 0 of 3.4 M door px off its own
  motion). The pass-A medoid is now a correct cab-fixed draw and is KEPT by the small-cabin rule (S17 check: the rule ran in every
  readback; S17b still needs the replacement). New **S18 shop windows** (`drawid_harness.exe 18`, after S17 in the full run): 12
  facades, 40 posts, 10 boxes, six windows in two families (two G-buffer VSes) on the facades, each window ALSO drawn as a forward
  reflection (a third VS, recorded in the forward record: 1 cm in front of the glass on the odd windows -- the forward id is used --
  and 1 cm behind it on the even ones -- the G-buffer id is used), all with the shop-window cb0 layout (MVP rows 6..9, the audit's
  r0 / r1 / model-view rows), the camera driving 0.3 m / frame and yawing 0.05..0.5 deg / frame with a pitch wobble, an overtaking car.
  Result: 1282 / 1282 -- 0 of 496232 window px off the EXACT camera motion (worst 0.016 px; 148988 via the forward id, 347244 via the
  G-buffer id), 1176 / 1176 window draw-frames static, 0 movers, the +2 count 6 / forward-shifted 6 / none 0 per readback, the
  three window VSes at rows 6..9 in the table, the main VS at 4..7. **Mutation `mutlayout`** (SetParentMutation bit 6 = FoldU.w bit
  5 / pass-A Params.w 2: rows 4..7 + the phase-19 rule everywhere = phase 21): S18 FAILS (122 window draw-frames movers, 840 states
  wrong, 7063 window px off by up to 12.8 px), S17 FAILS (the big draws state 5, the opening door never a mover: 1.66 M of 3.4 M door
  px off by up to 43.8 px, shape count 4, layout count 0). `mutshape` (phase 19's fallback off) no longer fails S17 (the detection
  finds the block; the fallback is unused there) and passes S18; `cabsmall=0` still fails S17 and S17b. S17 / S18 also pass with
  `fold=0`, `fold=1`, `nocompact`, `legacy`, `cabsmall=0` (S18) and under the D3D11 debug layer (0 messages). Full run 136218 /
  136218 (snap 0.1 and 0.02; was 134981: S17 1184 -> 1137 checks, S17b 694 -> 696, + S18 1282), `rstatic=4` 136230 / 136230.
- **Bit-identical:** the full run's `cmpdump` of S1-S16 (1598 frames, the first 3139430400 bytes) is BYTE-identical to HEAD 99a361c's
  (rebuilt from `git archive`); the first difference is S17 frame 3 (the interior now paired). Scene 8 alone: HEAD / HEAD / new
  identical.
- **Not verified (needs the game):** the layout and the per-VS table on real game draws (only the audit's four flat captures were
  replayed through the rule, offline); the VR head-motion case in game; ETS2 (the audit is ATS); the cost on the GPU (WARP numbers
  only; the change adds one 64-byte load + ~10 ALU per draw and ~2 atomics per draw to CSGather).
- **Next VR log, read:** `phase 22 (v0.10.0): MVP layout per vertex shader ...`; `MV draw-ids: MVP rows 6..9 for VS ... (layout: +2)`
  -- expect one line per shop-window G-buffer VS that has been in view (2 in the audit scenes: R38017, R37723; the forward window
  draws are not recorded, so R38019 / R37725 appear only if a forward-depth batch draw uses them) and `MVP rows 5..8 ... (layout: +1)`
  once in the car; no `CHANGED` lines. In `MV draw-ids @blit`: `MVP layout (phase 22): normal N / +1 ~4 (in the car) / +2 ~1-6 (shop
  windows in view) / ... / none ~0`, `draws that scanned the rows` ~0 after the first seconds, and `rows 4..7 not an MVP 0.0
  draws/frame (cabin 0.0)` (phase 19's 4 car draws are now read correctly). Ctrl+F6 with the head moving: the windows no longer
  magenta (static: the world's static colour, olive where the static gate skipped them), the car interior the static cabin tint (not
  grey state 5), a door opening magenta (its own motion). Alt+F8 on a window: `MVP rows 6..9 (layout +2, the VS's cached block)`,
  `mvp-shape ok`, state 2 (static).
- **Risks:** (1) a shader whose cb0 holds another 4x4 with clip-like rows BEFORE its MVP (rows 4..7 an unrelated matrix, MVP at
  8..11) would be read at the wrong block -- not seen in the audit. (2) The first read-back draw decides a VS; a wrong first decision
  (a degenerate matrix that happens to pass elsewhere) needs 8 consecutive contrary draws to switch back; meanwhile that VS's draws
  are state 5 (no MVP, camera R), not a wrong mover. (3) A VS not cached yet scans per draw for the 2-3 frames until its first
  readback lands (correct block, just uncached). (4) Pass A candidates of a VS not yet cached read rows 4..7 for those frames (the
  3-row shape rejects a misread shifted layout). (5) The interior's real MVP now makes car-interior parts that move (doors, wheel)
  movers with their own motion -- correct, but the small-cabin rule's heaviest cluster can now include more draws; a big moving part
  (a steering wheel while steering) is excluded as a mover only when it disagrees with the cluster.

### Phase 23 (v0.10.0): the jitter's unrendered edge column / row (sun haze blinking on the right side)

- **Bug** (Ctrl+F10 depth snapshots, ATS VR, eye 3832x4064): on frames with a negative Halton shift in x the whole last pixel
  column of the scene depth stayed at the clear value (sky), with a negative shift in y the whole bottom row. The game's sun-shaft
  sky mask (1 where depth == 0) and bloom read it as a bright sky line and smeared it toward the sun: the haze blinked on about
  half of the 8 phases.
- **Edge rule, measured** (scratch D3D11 test, WARP and RTX 5090, 64x48 and 3832x4064, full-screen draw, x and y separately):
  the rasterizer cuts the far edge at floor(TopLeft + size) and the near edge by the pixel-centre rule. W x H viewport: any
  shift < 0 (even -0.001) loses the last column / row, any shift > +0.5 the first; safe domain [0, +0.5] -- half the Halton span,
  so a constant bias cannot fit the offsets in ([0, 1) would blink on the left / top edge instead). (W+1) x (H+1) viewport with
  the same top-left: safe domain [-1, +0.5], which holds the whole [-0.5, +0.5) range. Table: `captures/phase23_jitter_edge.md`.
- **Fix:** `ReconcileViewports` adds 1 px to Width / Height of viewport 0 of every jittered world and mirror pass
  (`g_jitterOverscan`, dlaa.ini `jitter_overscan`, default 1; 0 = phase 22). TopLeft = the shift, unchanged, so the NGX jitter
  (sign x shift, inside the DLSS guide's [-0.5, 0.5]), the draw-id jitter key and the replays are unchanged; the picture is scaled
  by (W+1)/W about its top-left corner, identically on every frame (<= 1 px at the right / bottom edge; MVs from the matrices are
  off by MV / W). The preview passes keep W x H and their round 4/5 edge fix (tile shifts up to +-0.875 px).
- **Logs:** startup `jitter (v0.10.0 phase 23): viewport shift in [-0.5, +0.5) px with the jittered world / mirror viewport 1 px
  larger ...`; Ctrl+F10 `info_*.txt`: `viewport_overscan=1` and `depth_edge_sky=col0 a/H, colW-1 b/H, row0 c/W, rowH-1 d/W`
  (texels at 0 per edge of the snapshot depth; a whole edge at 0 = the bug).
- **Harness:** knob `overscan` = all jittered scene viewports (W+1) x (H+1). Default run unchanged 136218 / 136218. With
  `overscan` 136206 / 136215: S1-S3 fail one draw-frame (frame 34, an unpaired culled grass clump next to a spinning wheel within
  ~4 % depth wins a 34/34 rigid-parent vote for the wheel; W x H: 0 of 46, no parent). Not an overscan defect: the same failure
  appears with the W x H viewport when the whole raster is offset by a constant (0.48, 0.57) or (0.05, 0.4) px (a temporary
  `HJOFF` experiment, not kept); offsets (0.25, 0.25), (0.1, 0.1), (-0.3, -0.3) pass. Pairing is identical in both modes
  (`HDUMP=34` dumps). A sub-pixel sensitivity of the phase-6c vote for that scene.
- **Not verified (needs the game):** that the haze no longer blinks; mirrors with the overscan; ETS2.

## Roadmap / history

| Ver  | Goal | Key work |
|------|------|----------|
| v0.1 | **Injection proof** ✅ | dinput8 proxy + Present vtable hook + logging |
| v0.2 | Buffer capture ✅ | RenderDoc capture: see [`CAPTURE_FINDINGS.md`](CAPTURE_FINDINGS.md) |
| v0.3 | DLAA on flat 🔧 (built, needs in-game test) | Draw + OMSetRenderTargets hooks find the tonemap draw; NGX **D3D11** DLAA at scale 1.0 on the pre-UI image, zero MVs, reversed-Z depth via a compute copy |
| v0.3.1 | Jitter + End toggle 🔧 | viewport-offset Halton jitter in the scene passes, offset passed to NGX, live toggle, `dlaa.ini` |
| v0.4 | Motion vectors 🔧 (built, needs in-game test) | per-layer clip-space reprojection from per-draw MVPs (`MVP_prev * inverse(MVP_cur)`, medoid of matched static draws); dynamic objects later |
| v0.5 | VR eyes 🔧 (built, needs in-game test) | per-eye blit trigger + per-eye depth snapshot (ClearDepthStencilView hook) + one DLSS feature / CameraMv per eye; see "VR / per-eye" |
| v0.6 | Overlay | ImGui tuning UI (sharpness, preset, on/off), persisted |
| v0.7 | DLSS upscaling 🔧 (built, needs in-game test) | render at `r_scale` size, NGX to the eye texture size, composited after the game's blit; see "DLSS upscaling"; v0.7.2 adds the plain-`End` mode cycle |

### Phase 24 (v0.10.0): the VR jitter phase parity -- a parked truck wobbled, each eye saw only half of the Halton positions

- **Evidence** (ATS VR 2026-10-10, `E:\OpenXR-EyeCapture\captures\amtrucks_20261010_101035_SBS.mkv`, Ctrl+F10 `dlaa_snap\`): the user
  saw a parked pickup in front wobble slightly, no magenta. The four snapshot frames (passes e0 e1 e1 e0) showed the per-draw motion
  vectors on the truck CORRECT (the previous frame warped by `mv - jitter delta` lands on the current one, best of a 2D search; the
  DLAA output follows the same shift), but the Halton phases were eye 0: 0, 2 and eye 1: 1, 1. `n.phase = (s >> 1) % 8` pairs the
  pass serials (2k, 2k+1) as one frame; the eye order flips between frames (e0 e1 | e1 e0), so once the serial parity is off by one
  (any odd pass: menu, loading) the pairs straddle two frames: each eye gets only the even or only the odd phases (in x all of one
  sign), each twice in a row -- half the sample positions and a 2-frame rhythm on every bright edge.
- **Fix** (`g_vrPhaseOff`, inject.cpp pass start + the blit's eye site): `phase = ((s + off) >> 1) % phases`. The blit knows the eye of
  pass s; two consecutive passes of the SAME eye belong to two frames, so the boundary sits between them and `off = s & 1`. Learned
  again at every such pair (no state to get stuck). Log: `jitter (VR): phase parity -> N at pass s=...` (first 8) and
  `jitter (VR) @blit N: phase parity P, corrections C` every 600 blits. In the 10:47 log: ~150 corrections while the loading
  screens had both passes on eye 0, then stable; Ctrl+F10 at 10:48: eye 0 / eye 1 phases 4 / 4 then 5 / 5. User: the truck is good.
- **Not the mod: pole edges crawl / sparkle in VR** (same run): the user sees it unchanged in passive mode (Ctrl+F7 = no mod work),
  so it is the game's own aliasing of sub-pixel poles; a 2-frame lamp-post check (driving, 8.75 px/frame) showed the per-draw
  motion vectors right within 0.15 px and the output following. Levers: a stronger model (Shift+F1), less RCAS (Shift+F7), the
  texture LOD bias back toward 0 (Ctrl+F2).
- **Static replay skip** (`mv_replay_static_frames = 0` test in the ATS ini): the user "thinks" the ghosting was less. Not proven;
  left off in the ATS ini for now (GPU +0.15..0.3 ms / pass, 72 fps held).
- **RenderDoc is blind to all of this**: under RenderDoc NGX fails (PlatformError) and phase 12 holds the jitter, so a capture has
  no mod work in it.

### Phase 29 (v0.10.3): the VR panel and fps box as OpenXR quad layers (`menu_vr_layer`, default 1)

- **Why**: drawn into the eye picture (phases 16 / 27, `MenuDrawVrOn`) a head-locked overlay is part of the projection layer the
  runtime (Virtual Desktop) timewarps with the game's submitted pose every frame -- the panel swims / flickers by the head motion
  between that pose and the display ("jittery, not solid"); the phase 28 "fixed in cab" box needed pose maths with one frame of lag.
- **How** (`src/xr_hook.cpp`, OpenXR side only; `src/inject.cpp` `MenuOverlaySet` / `MenuOverlayDraw`, D3D side): `xrEndFrame` and
  `xrDestroySession` are wrapped (outermost = the game's call). The functions we call (`xrEnumerateSwapchainFormats`,
  `xrCreateSwapchain`, `xrEnumerateSwapchainImages`, `xrAcquire` / `xrWait` / `xrReleaseSwapchainImage`, `xrCreateReferenceSpace`,
  the destroys) are resolved through the real `xrGetInstanceProcAddr` of the component whose thunk handles the outermost
  `xrEndFrame`, with the `XrInstance` its GIPA was last asked with; every call of ours runs inside `++t_depth` (our images never reach
  the image map or the phase 27 release callback). Per session, at the first frame that wants a quad: two D3D11 swapchains
  (`R8G8B8A8_UNORM_SRGB` preferred, else `B8G8R8A8_UNORM_SRGB`, `R8G8B8A8_UNORM`, `B8G8R8A8_UNORM` -- OpenXR reads non-sRGB 8-bit
  images as linear), the panel 1824 x 1769 and the fps box 736 x 352, and one VIEW reference space. Each frame: acquire, wait
  (infinite), the callback clears the image and draws the panel / fps box into its top-left corner (`TuningMenu::kOutOverlay`:
  blend off, RGBA written; panel alpha `max(0.88, luminance)`, the fps box its outline alpha), release; an
  `XrCompositionLayerQuad` per quad (sub-image = the drawn part, `BLEND_TEXTURE_SOURCE_ALPHA | UNPREMULTIPLIED_ALPHA`, both eyes)
  is appended after the game's layers in a copy of its `XrFrameEndInfo` (cap 16 layers). A runtime that rejects it gets the game's
  frame again unchanged, and the quad path stays off for that session.
- **Placement**: panel in our VIEW space at 1 m, width `fov_w * 0.54 * menu_vr_scale` (fov_w = tan R - tan L of the submitted view 0
  fov), centre `(fov_w * menu_vr_x %, -fov_h * menu_vr_y %)`; fps box "Follow head" the same at 0.8 m with 8 % per `fps_vr_scale`;
  "Fixed in cab": in the game's projection-layer space (LOCAL: its origin = the seat; another type: a pivot = the submitted eyes'
  midpoint + head yaw, captured at lock-on), position `pivot + 0.8 (sin y cos p, sin p, -cos y cos p)`, orientation
  `rot_y(-yaw) * rot_x(pitch)` so the quad's +z points back at the pivot (checked once with `QRot`, logged). `menu_vr_depth` /
  `menu_vr_face` are ignored on the quad path (the compositor gives real depth and facing) -- phase 29b below brings both rows back.
- **Draw resolution**: image px per reference px = 1.6 x `menu_vr_scale` (panel; 1216 px wide at 1.0) and 4.0 x `fps_vr_scale`
  (fps box), capped by the image; the texture caches build at that scale and `g_menuVrBuild` / `g_fpsVrBuild` follow it (the
  desktop mirror reuses the texture).
- **Thread**: the draw needs the game's immediate context: at `xrEndFrame` when it runs on the render thread (the late panel's arm
  thread, else the Present thread), else at the game's first `xrReleaseSwapchainImage` of the frame on the render thread (the layers
  still go in at `xrEndFrame`). Logged once: `OpenXR overlay: the game's xrEndFrame runs on tid=..., the render thread is tid=...`.
- **Fallback**: `XrHook::OverlayActive(which)` = that quad went to the compositor at the last `xrEndFrame` (within 0.5 s), or the
  path is up and the quad is not wanted; otherwise `MenuDrawVrOn` draws it into the eye picture exactly as before (each of the two
  separately). `menu_vr_layer = 0` = always the old path.
- **Log**: `OpenXR overlay: ...` (resolve, the swapchains + format, the first quad of each kind with its pose / size, the
  orientation check), `tuning menu: VR <panel | fps box> drawn into its OpenXR quad image ...`, and a `VR overlay quads` line with
  every VR late panel stats line (quads submitted, failures, rejects, the fixed box's space).
- **29b: Depth / Facing rows on the quad path + the fps box's own cost.** Phase 29 left `Panel VR depth` / `Panel faces you (VR)`
  doing nothing on the quad path. Now: (1) new key `menu_vr_dist` (cm, 30..300, default 100) = the panel quad's distance in our
  VIEW space (`OverlayParams::menuDist`; was a fixed 1 m); the width is `d * fov_w * 0.54 * menu_vr_scale` and the centre scales with
  `d` too, so only the stereo depth changes. The Depth row edits it in 5 cm steps and shows `1.00 m` while the panel IS a quad
  (`MenuVrQuad()` = `menu_vr_layer` && VR && `XrHook::OverlayActive(0)`), else `menu_vr_depth` px as before; both keys are saved,
  reset (34 keys) and logged. A panel nearer than the fps box (< 0.8 m) is appended after it (the later quad layer is on top). (2) `menu_vr_face = 1` (`OverlayParams::menuFace`): the panel quad and the head-following fps box quad
  are turned to face the VIEW origin with the fixed-in-cab construction, now one helper `OvFacingQuat` (dir = pos / |pos|,
  yaw = atan2(dir.x, -dir.z), pitch = asin(dir.y), q = rot_y(-yaw) * rot_x(pitch); `QRot` check once per kind at its first
  off-axis use, logged `OpenXR overlay: <panel facing the head | fps box fixed-in-cab ...> quad orientation check: ... dot +1.000
  -> OK (faces it)`; 180 deg about y if it ever points away), and their size times |pos| / d (the same angle as straight ahead,
  phase 16's "same size from every angle"); 0 = identity (parallel to the view plane). The fixed-in-cab box is unchanged.
  (3) GpuPerf section `kOverlay` ("fps-box", a new PER-FRAME kind: not tagged with a pass / eye, summed per landed query set =
  per Present, `GpuPerf::FrameStats`) around every fps box `DrawWidget` (the VR quad image's clear + draw in `MenuOverlayDraw`, each
  eye picture in `MenuDrawVrOn`, the flat / desktop-mirror backbuffer in `MenuDrawAtPresent`); the `FPS counter` row's cost column
  shows ms per frame (`MenuPerfTick` deltas, frames without a box draw count 0), not in the per-eye "this mod" total (that is per
  pass, and the box is drawn after the scene -- at xrEndFrame, the eye picture's release or Present -- so mostly outside the scene span the "game" figure is derived from). `debug = 1` logs `perf @blit N: fps-box ...
  ms per frame`. The box texture is rebuilt only when its text changes: `FpsTick` updates the two lines every 0.5 s (2x/s). The desktop mirror at Present now builds at the quad's scale whenever that quad is active (also before `MenuVr()` is set, the VR main menu): two different build scales would rebuild the panel / box texture twice per frame.
- **29c: menu groups + short footer.** Header rows `MR_PANELGRP` (children `MR_POSX` .. `MR_MENUKEYS`, Menu keys moved into it) and
  `MR_FPSGRP` (`MR_FPSLOCK` .. `MR_FPSSIZE`), 31 rows (`kMaxRows`); both collapse at every open, Right / Left open / close (fresh press),
  Up / Down step over hidden rows (`MenuStepRow`), and `MenuBuildPanel` compacts the visible rows to the front (`nRows` / `sel` = visible;
  the panel shrinks; the VR quad image is now 1824 x 1860). The footer is one constant line of `KeyShortName`s (keyboard chord only), its
  rebind hint shortened / dropped when `TuningMenu::FooterFits` (GDI, scale 1) says it would reach the licence line; Draw clips it there.
- **29d: description fits 3 lines + Reset is a hold.** `kDescH` 54 -> 64 ref px (one 14 px Segoe UI line is 19 px, 3 lines need up to 62
  at some scales; the VR quad image is now 1824 x 1884) and `RenderPanel` draws only whole lines, cut at a word + `...` (`DescFit`); the Reset row
  resets after a `bind_hold_ms` hold of the menu Right (`MenuResetTick`, the bind bar, `hold Right 5 s`), no longer on a Left / Right press.

### Phase 41: mirrors in turns (`mirror_turns`, default 0)

- **Investigation.** Mirror views per frame: ETS2 flat 4 (512x1024 x2, 512x512, 512x256, ~1.44 MP), ATS 2-3 (2048x512,
  1024x512, now and then a 256x512 / second 1024x512). VR: the game renders the mirrors ONCE per frame, not per eye (phase 21:
  ~2-3 mirror views per Present for both eyes together) -- so "one DLAA for both eyes" has nothing to share. Everything a mirror
  unit costs is per view and per run: the draw-id replay (`MirReplay`, GPU `replay`), the depth snapshot, the camera / per-draw
  MV chain + pass B, copy-in, NGX (`mirror-NGX`), copy-out (README: 1.3 ms MV + ids + 0.4 ms NGX for the 4 flat views; VR ~0.4 ms
  per mirror with per-part motion, ~0.15 ms camera-only). A skipped mirror without anything put in shows the game's raw aliased
  picture (not jittered: `jitOn` needs a run) -- every 2nd frame aliased = a 36 Hz edge flicker over the glass (phase 21's
  "raw jittered picture = the flicker").
- **What it does** (`src/mirror_turns.h` = the decisions, `inject.cpp` MIRROR UNITS = the plumbing). Each unit has a turn slot
  0 / 1; on frame fr the slot with (fr + slot) even runs the full path, the other HOLDS: no jitter, nothing recorded / replayed,
  no snapshot, no Run, and at its depth discard (`MirFlush`) its last DLAA output (`SceneDlaa::ResultTex`) is copied over the
  game's raw mirror colour before the game down-samples it (the existing mode-3 hold, now timed: `gpuHold`). Held, not raw:
  edges stay clean, only moving things in the glass update at half rate (own trailer / cab are static to the mirror camera).
  A cheap path instead (camera-only MVs + NGX every frame) would keep NGX + pass B + copies and break the per-draw pairing
  (the record of a camera-only frame is missing for the next full run). Out of turn (`MirTurns::Runs`): first run / reset
  pending / epoch change (`MirInvalidate`), no run in the previous frame (never 2 frames stale), no last output of this size,
  a camera cut (`MirTurnsNoteCut`: the main view's `dl.LastReset()` after its Run, or a mirror unit's own reset after a run
  without one -- a mirror that resets every run is not a cut each time; covers this frame and the next), the jitter-only key.
  Slots: a new unit takes the lighter slot (`PickSlot`), and `MirTurnsEndFrame` re-balances all units in view (last 8 frames)
  by area, largest first (`AssignSlots`) whenever that set changes -- ETS2 flat: 0.79 / 0.66 MP per slot of 1.44 MP, so the
  PEAK per frame drops too. Mode 3 (`mirror_vr_mode` / `mirror_flat_mode` 3, each unit every 2nd frame by index parity) now
  takes this path (`MirTurnsOn() = mirror_turns || mode 3`).
- **History.** Everything temporal is per unit and moves only on its runs: the Halton phase (`phaseCtr` counts jittered views;
  a held view is not jittered), the camera record / previous matrices and the per-draw record pairing (CameraMv / DrawIdMv commit
  inside `Run`), NGX's history. So a run's motion vectors point back to the unit's LAST RUN. `MirFlush` keeps the history over a
  gap of 1, or 2 with turns on or when the frame between was the unit's hold (`GapKeepsHistory`; was: mode 3 only, gap exactly 2).
  WARP harness S20 (= S5 with the mirror unit running on even frames + every f % 13 == 7: gaps of 1 and 2 mixed, 220 frames):
  0 of 7.97 M mirror pixels outside the MV tolerance vs the unit's last run, no world miss / reset, the own trailer a mover with
  R = I in 118 of 118 frames. `tests/mirror_turns_test.cpp` (594 checks): never a hold after a non-run, exactly one slot per
  steady frame, longest gap 2, no history reset over a gap, every forced case, slot moves, 51 % of the mirror pixels per frame.
- **Menu / ini / log.** Row `Mirrors in turns` (`MR_MIRTURNS`, under Mirror DLAA; greyed while mirror DLAA is off or in mode 3;
  cost column = the mirrors' live cost), `ToggleMirTurns`, `mirror_turns` saved when explicit, removed by Reset (40 keys =
  `kIniMaxKeys`), `kMaxRows` 36. Config line `phase 41: mirror_turns=...`; log level 4: the first 24 frames with mirror views
  after turns switch on get `mirror turns @Present N: R ran, H held -- unit u WxH slot s turn / HELD / <forced reason>`;
  `mirror turns: slots balanced for N units [...]` on a re-balance (first 16); the `mirror units @blit` line gains per unit
  `{turns unit u: slot, ran on its turn + forced, held (copy ms)}` and `mirrors in turns (...): views on their turn, held,
  forced [reasons] | camera cuts: main view, mirror | slot balances | ~X ms GPU per frame saved by the held views | last frames
  (units): #fr ran [..] held [..]` (saved = held views x (that unit's DLAA + replay ms per run - its copy ms) / Presents, from the
  per-unit GPU span timers).
- **Not verified (needs the game):** the saving in the `perf eye` lines / menu GPU line; how the half-rate traffic in the glass
  looks (flat and VR); how often the main view's reset forces a full frame while driving.

### Phase 44: fps box colours, VR distance and turn; Foveated size scaler; "attached to truck" investigated, NOT built (built in phase 47)

- **Colours (`fps_color`, 0..19, default 0).** `src/fps_pose.h` `FpsPose::ColorOf`: 20 named presets (text + outline colour;
  0 = white text / RGB 8,8,8 outline = the box before phase 44; 19 = black text, white outline). `TuningMenu::SetWidgetColors`
  (menu.cpp) feeds `RenderWidget`; the colours are part of the widget texture cache key (a change rebuilds it once).
  `FpsSyncColor` runs before every `DrawWidget` (flat Present, VR eye pictures, the quad layer image). Menu row `FPS colour`
  (fresh presses, wraps).
- **VR distance (`fps_vr_dist`, cm 30..300, default 80).** Quad layer (`OvBuildQuadLocked`): the fps quad's `d` (was 0.8 m) in
  both lock modes; its width scales with `d` (same angle at every distance); the panel / fps layer order compares
  `menu_vr_dist` with `fps_vr_dist`. Drawn-in, fixed in the play space (`FpsVrLockedPlace`): the anchor distance, size factor
  `dA / depth` (same angle). Drawn-in, following the head: the box keeps its angular size (it is placed in % of the picture)
  and gets an EXTRA inward stereo shift `ipd/2 * fx * (1/d - 1/0.8)` on top of `menu_vr_depth` (`FpsPose::ExtraShiftPx`; ipd
  from the located views when 40..90 mm, else 63 mm; fx from `VrEyeScale`), so 80 cm draws exactly as before.
- **The box's own turn (`fps_vr_yaw` -90..90, `fps_vr_pitch` -90..90, `fps_vr_roll` -180..180, degrees, default 0).**
  `FpsPose::TurnQuat` = Ry(+yaw) Rx(-pitch) Rz(-roll) in the box's local OpenXR frame (+z = its front): yaw + = the front
  turns right, pitch + = the top leans away (lying back on a dashboard), roll + = clockwise. Quad layer: `ComposeTurn`
  (base facing * turn) for both lock modes (follow head: on top of the `menu_vr_face` facing; fixed: on top of facing the
  pivot). Drawn-in fallback: all three angles work -- `FpsPose::TurnedCorners` builds the box as a quad parallel to the
  picture at unit depth through its placed centre, turns it about its centre and projects it with the eye's pinhole
  (`VrEyeCentre` + `VrEyeScale`) into clip corners (w = depth, perspective-correct), drawn by the new
  `TuningMenu::DrawWidgetCorners`; a corner at / behind 0.05 (edge-on) falls back to the flat box. The flat (non-VR) box is
  never turned. Menu rows `FPS turn` / `FPS tilt` / `FPS rotate`, 5 degree steps, auto-repeat.
- **Lock row renamed:** `Fixed in cab` -> `Fixed in play space` (it is fixed in the game's OpenXR reference space, phase 28).
  Logs / descriptions follow.
- **Foveated size scaler (user request).** The row was 3 presets; now `vrs_outer` 10..100 in 5 % steps (`Right` = bigger,
  auto-repeat), `vrs_inner = max(10, vrs_outer - 25)` (the presets' gap). Value `80 %`, + `(balanced)` / `(wide)` / `(narrow)`
  when it matches a preset; custom `dlaa.ini` radii (not on that scale, or 101..150) keep working and show `inner / outer %`
  -- the first step snaps to the nearest 5 % on the pressed side. Reset = balanced (55 / 80) as before.
- **Menu / ini plumbing:** 5 new rows in the FPS counter settings group (`kMaxRows` 42 -> 47, the group's last row
  `MR_FPSROLL`, static_asserts extended, `kMenuDesc` in enum order); 5 new keys (Save under `g_fpsExplicit`, Reset removes them;
  `kIniMaxKeys` 48 -> 56); LoadConfig reads them as standalone `if (...) { ...; continue; }` lines (C1061).
- **Logs:** level 3: the startup `fps box (v0.10.0): ... phase 44: fps_color=.. fps_vr_dist=.. fps_vr_yaw/pitch/roll=..` line,
  each menu change (`fps box colour:`, `fps box VR distance`, `fps box VR turn:`, `Foveated size (VRS): 80 % = balanced ...`),
  Save / Reset lines list the keys. Level 4: `OpenXR overlay: fps box quad (...) -- fps_vr_dist .. turn .. -> pose q=.. p=..`
  whenever the quad's lock / distance / turn changes; `fps box VR (drawn into eye N, ...)` per eye when the drawn-in settings
  change (+ the extra stereo shift in px, ipd, fx).
- **Test:** `tests/fps_pose_test.cpp` (`tests\build_fps_pose_test.bat`, in CI): the presets (20 unique names, preset 0 =
  the old colours, a text / outline luminance gap > 80), the turn conventions (yaw / pitch / roll signs, unit quaternion,
  `ComposeTurn` = base * turn), `TurnedCorners` (0/0/0 = the flat box exactly, shift, roll 90 swaps the edges clockwise,
  yaw / pitch shorten the far edge, edge-on refused), `ExtraShiftPx` (0 at 80 cm, signs, value). 289 checks.

#### "Attached to truck" (`fps_vr_lock = 2`): investigation, why it was not built then (phase 47 built the GPU plan below)

- **How the cab moves in VR.** The mod's own motion-vector design already shows it: the game draws its cab interior as a
  separate CABIN LAYER (viewport depth range [0.9, 1], its own finite projection, cab-relative coordinates) with its own
  camera, and the per-eye reprojection needs a separate cabin camera R (`R_cabin`, solve buffer floats 16..31) because cab
  content does not move like the world. The OpenXR side carries no cab information: the game locates the head in its
  reference space (LOCAL / the seat) and SUBMITS the head pose it rendered with; the cab sway (suspension, braking pitch,
  bumps, the game's head / seat physics) is only inside the rendered pictures, as a change of the cabin camera
  (eye-in-cab = seat * sway(t) * head(t)). So a box fixed in the play space (mode 1) is still against the cab whenever the
  game sways the cab around the seated head -- the user's report on hills / bumps. Not measured in a log yet (nothing logs
  the cab's motion against the play space today).
- **What the mod has per frame.** (a) The located / submitted view poses on the CPU (`XrHook::LatestViews`): head in the play
  space, no cab. (b) Every G-buffer draw's MVP -- but only on the GPU: the game writes its constants into a WRITE_DISCARD ring
  on the CPU once per frame, the mod copies the used range GPU-to-GPU at the pass LEAVE (`ObjRecord::Flush`) and the pairing /
  consensus run as compute. (c) `R_cabin` per eye, a frame-to-frame CLIP-SPACE delta (current -> previous clip of static cab
  content), read back to the CPU through a 3-slot `DO_NOT_WAIT` staging ring: 2-3 frames late, and frames can be skipped.
- **Why no source is good enough for the quad layer (the default path, `menu_vr_layer = 1`).** The quad pose must be on the
  CPU before the game's `xrEndFrame`. Option (c) is late by 2-3 frames (~30-45 ms at 72-90 Hz); tracking a motion with a
  delay t leaves 2 sin(pi f t) of it, which is WORSE than not tracking at all above ~1 / (6 t) = 4 Hz -- exactly the bump
  band the user complains about (the slow hill pitch would improve). It is also relative: the anchor would be a chain of
  per-frame deltas, so every skipped readback or bad-consensus frame (car interiors: camera-relative overlays, a moving
  steering wheel winning the small-cabin rule, phase 19) shifts it for good; and turning a clip-space R into a metric pose
  needs the cabin projection's depth terms (near / far + the [0.9, 1] viewport mapping), which the mod does not know. Reading
  the CPU ring directly (keeping the mapped WRITE_DISCARD pointer past Unmap) is undefined behaviour in D3D11: not done.
- **What a robust version needs (the plan, if wanted):** a ZERO-LAG GPU path, drawn into the eye picture (it then behaves
  exactly like the dashboard under the runtime's reprojection; no quad layer): (1) pick a reference cab draw per eye by its
  geometry key from the verdicts (static cab-layer draw, MVP-shaped per the phase 22 layout, not origin-free / camera-relative,
  biggest IndexCount, never a mover); (2) at lock-on, a compute pass stores the anchor in that draw's MODEL space,
  a = MVP(t0)^-1 * c0 (c0 = the box centre in that eye's clip space); (3) every frame a vertex-shader variant of the widget draw
  reads that draw's CURRENT MVP from the ring mirror at its byte offset (known on the CPU at the draw) and places the box at
  MVP(t) * a (+ the turn as model-space corners); (4) re-acquire: when the key disappears (LOD, buffer pool rotation, truck
  change) carry a to the new reference draw in a frame where both exist (a' = MVP'(t)^-1 MVP(t) a); no reference (exterior
  camera, menus, loading) = mode 1 + a once-log; (5) per-10-s stats from a lagged readback of MVP(t) * a. Harness work: a
  cab-sway scene in `drawid_harness` (the S17 cabin + a swaying cab camera) to check the box stays on the cab to < 0.1 px.
  A diagnostic first would also settle how big the sway is: log R_cabin vs the head-only prediction from the located poses.
- **Not verified (needs the game):** colours in flat / VR (quad and drawn-in); fps_vr_dist in both lock modes (the quad's
  depth, the drawn-in follow-head extra shift feels right, the drawn-in fixed box keeps its angle); the turn signs as seen in
  the headset on the quad path (the unit test covers the maths and the drawn-in projection, not the runtime); layer order
  with the panel when both distances are close; the Foveated size scaler's steps.

### Phase 45: the menu's cost column shows CPU | GPU, a Limit line; measuring only while the menu is open

- **Cost column.** Each row's cell is `<CPU> | <GPU>` in ms PER FRAME (VR: the GPU side = both eyes summed; before: eye 0's
  ms per eye), the CPU text in blue (RGB 86,180,233) and the GPU text in orange (RGB 230,159,0) -- Okabe-Ito, not red / green.
  `-` = that side does not apply / is not measured, `...` = no complete ~1-s interval yet (warm-up after the open), `off`,
  `same`, `no extra` as before. The colours are control characters in the strings (`TuningMenu::kInkCpu` 0x01, `kInkGpu` 0x02,
  `kInkEnd` 0x03, built with `%lc`); `menu.cpp` `inkText` draws the segments left to right (greyed rows: inks dimmed halfway
  to the background); a string without marks draws as before. Header `CPU | GPU ms` in the same inks. `Row::cost` 24 -> 32.
- **Row -> CPU block** (`cpu_prof.h`, the RENDER thread, ms per frame): Mode / DLAA = every mod hook + block except the
  menu's own (`menu`, `gpu-timers`, `prof`) | GPU the mod total; Model, DLAA area = `ngx-eval` | NGX; Sharpen strength /
  width = `-` (inside `dlaa-run`) | sharpen; Texture sharpness rows = `lod` | `-`; See-through depth = `fwd-depth` |
  see-through; Per-part motion = `mv-gen + did-rec + did-replay + mv-collect + obj-ids` | per-part; Mirror DLAA, Mirrors in
  turns = `mirror` | mirrors; Foveated rows = `vrs` | `-` (the saving is in the game's own GPU time); Hidden area mask =
  `hmask` | `-`; FPS counter = `-` (inside `menu`) | the fps box (`kOverlay`); Logging = `LogCost` (every thread, per
  Present; was in the value column) | `-`. Rows without either: `-`.
- **CPU data (`MenuCpuRead`).** At the menu's ~1-s snapshots (`MenuPerfTick`, the Present thread) the profiler registry is
  read lock-free (single-writer relaxed counters; the 10-s log report keeps its own baseline). Render thread = the slot with
  the most game D3D11 hook calls in the interval (Present / OpenXR excluded) -- the per-thread handling of phase 33: the
  rows use that thread only; the mod on all other threads together is shown in the perf lines (`other threads`). Frames =
  the profiler's frame marks (the game's xrEndFrame in VR, Present in flat), the same divisor as the report. **Profiler cost
  taken out:** each entry of a category minus one calibrated transition (`g_transTicks`; hook bodies two: their push + the
  pop of the game's call inside), clamped at 0; `measuring` (perf line 2) = every thread's transitions x `g_transTicks` + the
  `gpu-timers` and `prof` blocks. `CpuProf::Calibrate` now takes the best of 8 rounds (a cold first round read 58 instead of
  29 TSC ticks on the 9950X3D).
- **Limit line (`MenuLimit`, perf line 0).** T = wall ms per frame; P = the budget (VR: the runtime's
  `predictedDisplayPeriod`, new `XrHook::DisplayPeriodNs`; flat: T); B = the frame loop's CPU busy time = per thread with a
  Present / xrWaitFrame / xrEndFrame role, T minus its time inside the original Present / OpenXR calls minus measuring, the
  SMALLEST of them (a thread waiting for the other one outside the hooks looks busy); G = the whole-frame scene span (game
  + mod, both eyes; reads a little low: no UI / post / compositor). Rules in order: VR and T <= 1.04 P -> `headset (N Hz)`;
  B >= 0.90 P and G >= 0.85 P -> `CPU and GPU`; B >= 0.90 P -> `CPU` (flat: `CPU (or a game fps cap)` -- the game's own
  limiter sleeps outside the hooks); G >= 0.85 P -> `GPU`; flat with >= 10 % of the frame inside Present -> `vsync / fps
  cap`; G not there yet -> `...`; else `unknown`. Never a guess.
- **Perf lines.** 0: `Limit: ..   fps N (T ms[, headset N Hz])   frame busy B | G ms`; 1: `this mod: CPU | GPU ms -- GPU:
  NGX .., part motion .., camera .., see-through .., mirrors .., sharpen .., copies ..` (VR: both eyes, was one line per
  eye); 2: the legend (`CPU` blue | `GPU` orange), `CPU = the game's render thread, other threads x; measuring costs y ms
  CPU (taken out)`.
- **Measuring only while asked (user requirement: nothing while the menu is closed).** The CPU profiler is switched on by
  `MenuPerfOpen` like the GPU timers (`cpuForced`), back at `MenuPerfClose` (`cpu_prof` 1 / level 4 keep it on);
  `ApplyLogLevelGates` with the menu open leaves both on and only updates the forced flags (it used to switch the profiler
  OFF on a level drop with the menu open). New `g_measure` (`MeasureOn` / `MeasureUpdate`: menu open or log level 4) gates
  the legacy debug-line timers that ran ALWAYS: the per-draw TSC pairs (collector, object ids, draw record, forward depth --
  phase 35 measured the QPC version at ~0.13 ms per VR frame), the per-pass QPC timers (replay, forward replay, forward
  batch, blit), the per-Present `TscCalibrate`, the preview depth-assembly GPU timer, and every `GpuSpanTimer` (new static
  `s_on`; replay, forward replay, pairing, pass B, mirror run / replay / hold, forward batch). Exception (a feature, not a
  statistic): the forward-batch timer stays on while the VR forward-depth budget guard can still act (VR, budget > 0,
  `mv_fwd_depth` not explicit, not switched off yet, on). `gpu_timing = -1` (DLAA stage timestamps, depth snapshot timer,
  whole-frame spans) now means log level 4 instead of "always in VR"; the menu does not need it (its spans run under
  `GpuPerf::On`). Closed menu below level 4: each profiler scope = one relaxed load + a not-taken branch, each GPU section =
  one call + a flag test, each legacy timer = one relaxed load.
- **Measured (micro-benchmark, Ryzen 9 9950X3D, `cpu_prof.h` as built):** profiler OFF: +0.2 ns per hooked call or block
  (one load + branch); ON: 26.6 ns per hooked game call (4 timer transitions) and 12.8 ns per mod block entry (2); one
  transition = 29.3 TSC ticks (~6.7 ns). So the menu's profiler costs about 0.27 ms per 10,000 hooked game calls per frame;
  the menu shows the live figure (`measuring costs .. ms`) and takes it out of its numbers.
- **Not verified (needs the game):** the figures and the Limit line in flat / VR (headset / GPU / CPU cases; Turbo mode;
  reprojection at half rate), the render-thread pick in flat, the inks' readability in the headset, the warm-up, that the
  `CPU prof` log line and the `perf eye` lines still appear at level 4, that a closed menu below level 4 really shows no
  `GPU spans` / `DLAA GPU cost` lines in VR any more.

### Phase 46: menu_shot -- the README pictures are rendered offline from the real menu code

- `tests/menu_shot.cpp` (`tests\build_menu_shot.bat` -> `build\tests\menu_shot.exe <dir>`) renders the tuning menu and the fps
  box to PNG without the game: a WARP D3D11 device, a render target over a generated dark blurred-road background (no game
  assets), then the REAL `src/menu.cpp` (`TuningMenu::Draw`, `DrawWidget`, `SetWidgetColors`; linked, not copied), read back and
  saved with WIC. Writes `tuning-menu.png` (all groups closed, `Mode` selected), `tuning-menu-vr-performance.png` (`VR
  performance` open), `tuning-menu-picture.png` (`Picture` open), `fps-counter.png` and `fps-counter-colours.png` (the 20
  `src/fps_pose.h` presets with their names). Run it as `build\tests\menu_shot.exe docs\images` to refresh the README images.
- **The panel is filled by hand**, from ONE table (`kRows` at the top of the file): the rows of `MenuBuildPanel`, the
  descriptions of `kMenuDesc`, the perf lines of `MenuPerfLines` and the CPU | GPU cost cells (ink marks `<c>..</>` blue /
  `<g>..</>` orange), for a VR session at 72 Hz with plausible figures. `inject.cpp` cannot be linked without the whole mod. **When
  a menu row is added, renamed or reordered, update `kRows` and re-run the tool**, then commit the new PNGs.
- CI runs it as a smoke test only (the exe must exist, exit 0, the five files must exist); the CI outputs are not committed.
- Not changed: `src/menu.cpp` is used as it is.

### Phase 47: fps box lock mode 2 "Attached to vehicle" (GPU-placed from a cab draw's MVP, zero lag)

- **What.** `fps_vr_lock = 2` (menu row `FPS counter lock`: `Follow head` -> `Fixed in play space` -> `Attached to vehicle`,
  Right = next, Left = previous). The box is a sticker in the cab: it sways with it (braking pitch, bumps, hills, the game's
  head / seat physics), in trucks and cars. It is placed where lock 1 would put it at the moment of the lock-on
  (`fps_vr_x` / `fps_vr_y` degrees at `fps_vr_dist` around the seat, facing it, + `fps_vr_yaw` / `_pitch` / `_roll`,
  `fps_vr_scale`), and a later change of those settings moves / turns / resizes it INSIDE the cab (same lock frame).
  No new ini key (a new value), no new menu row (`kMaxRows`, `kIniMaxKeys`, `kMenuDesc` count unchanged; LoadConfig's
  existing `fps_vr_lock` line clamps 0..2).
- **How (the phase 44 plan; `src/fps_cab.h` = the maths + the design comment, `src/fps_cab.cpp` = the runtime).**
  1. *Lock-on (CPU, lagged on purpose: it is the picture of ONE moment t0).* At a VR eye blit that starts a frame (the
     phase 24 pass parity; the other eye = serial + 1) the biggest 16 cabin-layer draws of that pass's `DrawIdRecord`
     (`kFCabin`, not instanced, an MVP window, the same full key never twice) have their cb0 rows 4..11 copied from the
     record's GPU mirror into a staging buffer, with both eyes' OpenXR poses (`XrHook::LatestViews`, corrected to the
     submitted pose). On the readback (`DO_NOT_WAIT`, ~1-3 frames): the MVP block per draw (the CSGather scan on the CPU:
     the first ShapeOk block from row 4, so the ATS car interior's rows 5..8 work), rejected: no MVP block,
     camera-relative (`OriginFree`, the car's head-locked overlays), degenerate, scale out of 1e-3..1e3, origin > 30 m.
     **Reference rule:** the biggest IndexCount usable in BOTH eyes, else in one eye. From the reference's MVP M = P V W
     the eye's frame in its MODEL space is exact (`EyeFrameOf`: C = where rows x, y, w vanish, right / up / forward, k =
     metres per model unit = |row 3 xyz|, 2 / p00 = the fov width); with the eyes' poses that gives the affine map play
     space -> model space at t0 (`PlayToModel`; the scale from the eyes' separation in the model vs in the play space
     when within 2x of 1 / k; the eye order checked: the eye that is right in the model must be right in the play space,
     else the OpenXR views are swapped). The box is built in the play space as the lock-1 quad (`BoxPlay` = the
     `OvBuildQuadLocked` fixed pose and size `d fw 0.08 scale`) and mapped: 4 corners in the reference's model space. Every
     other usable part c gets them in ITS model space: `a_c = M_c(t0)^-1 M_ref(t0) a_ref` (= model_c^-1 model_ref; view and
     projection cancel exactly; the other eye's product is compared and logged at level 4 as a check).
  2. *Draw (every eye picture, zero lag).* `FpsCabBlit` (HandlePossibleBlit, the VR eye blit, after the pass's replay
     flushed the mirror) finds the parts of the lock in THIS pass's record (full key, else a unique loose key: buffer-pool
     rotation) and takes the best-ranked one that is not demoted: its mirror SRV + the byte offset of its MVP block.
     `FpsCabDraw` (MenuDrawVrOn, the late draw point) calls `TuningMenu::DrawWidgetMvp`: the `kMenuVs` entry `VSCab`
     (ShaderCache `kMenuCabVs`, fxc-validated) reads that MVP from the mirror (`ByteAddressBuffer` at VS t0, saved /
     restored with the other state) and outputs `clip = M(t) a_k` (z = 0.5 w; not MVP-shaped / not finite = nothing drawn).
     Same eye, same pass, same frame as the cab pixels in that picture: the box and the dashboard are one picture, and the
     runtime's reprojection treats them the same. NDC map: the whole eye texture, or the view's sub-rect when the target is
     a side-by-side / array swapchain image (`XrHook::ViewForImage`).
  3. *Monitor (lagged, every 72 eye blits ~0.5 s).* The present parts' MVPs are read back the same way; each part's
     predicted box centre `M_c(t) a_c`, brought into part d's model space, must equal d's (`Disagree`, metres). The group
     that agrees (< 1.5 cm) with the biggest summed IndexCount is the cab; a part > 3 cm off it MOVES (steering wheel, door,
     wiper) and is demoted for this lock (level 3 line) -- the next draw uses the next part (a re-acquire). The same
     readback puts the attached box centre into the play space with that frame's pose (`PlayOf`): how far the cab moved
     against the play space (level 4, per 10 s: max / rms / largest change between two readbacks).
- **Depth: none (decision).** The box is drawn over the finished eye picture with depth off, like the other drawn-in paths.
  The eye picture has no depth buffer of its own (the scene depth belongs to the scene render target, before the blit /
  DLAA / upscale); testing against it would need the scene depth resampled to the eye picture and the cab layer's [0.9, 1]
  range -- for a HUD box that the user places in free air (default 80 cm ahead), occlusion by the steering wheel would
  mostly hide it. Not worth the cost / risk now.
- **Fallbacks (the box is drawn as lock 1, fixed in the play space, until it can attach; `FpsCab::Why`, level 3 line per
  change, counted per 10 s):** no world blit of that eye this frame (VR main menu / garage preview pictures, loading); no
  flushed draw record (DLAA off, passive, motion vectors or `Per-part motion vectors` off, a jitter-only mode) -- the
  feature needs the per-draw record and its GPU mirror; locking on (the first readback, ~1-3 frames); no cabin-layer draw
  in the pass (exterior camera): the lock is KEPT and the box comes back to the same spot in the cab; none of the lock's
  parts in the pass while it has cab draws: after 90 such blits of an eye (~1.25 s at 72 Hz) a NEW lock (truck change /
  a different cab), placed like lock 1 at that moment; the VSCab shader not ready / failed. No OpenXR poses at the lock:
  the box is placed from the eye's own view (straight ahead + the offsets), logged. The quad-layer path (menu_vr_layer = 1)
  never shows the box in mode 2 (`MenuOverlaySet` asks for no fps quad); the panel stays a quad.
- **Logs.** Level 3: `fps box attached to vehicle: ON / off`, `LOCKED ON (lock #n) -- reference cab draw IndexCount ..
  (MVP in cb0 rows ..), seen in .., N cab part(s) can carry the box; play -> cab map from ..; game IPD / headset IPD ..`,
  `cab part IndexCount .. MOVES against the cab ..`, `eye N re-acquired -- ..`, `.. none of the lock's parts for 90
  frames -- a new cab ..`, `drawn FIXED IN THE PLAY SPACE for now -- <reason>` / `ATTACHED to the cab again`, the lock row
  change. Level 4: the lock-on candidate list (IndexCount, verdict / MVP rows per eye), the both-eyes transform check (mm),
  and every 10 s `fps box attached to vehicle (10 s): N eye picture(s) attached, M fixed instead (reasons) | lock #.. part
  in use eye 0 / 1, parts, moving, re-acquires | THE CAB AGAINST THE PLAY SPACE ..: max .. cm, rms .. cm; largest change
  between two readbacks .. cm`.
- **Cost.** CPU: one pass over the pass's draw flags + keys per eye blit (a few us); a staging copy of <= 16 x 128 B per eye
  every ~0.5 s. GPU: the same one textured quad as the other drawn-in boxes (`kOverlay` in the menu's cost column).
- **Test: `tests/fps_cab_test.cpp`** (`tests\build_fps_cab_test.bat`, in CI). Part A (maths): the eye frame of an MVP, the
  box through 3 parts x 3 moments x 2 eyes = the cab-fixed truth (1e-12 px), at t0 = the lock-1 box, the size rule, the
  MVP-block rules (rows 4..7, car rows 5..8), the eye-order swap, the moving-part test. Part B (WARP, the REAL
  `DrawIdRecord` Record / Flush through a WRITE_DISCARD cbuffer ring, the REAL FpsCab runtime and `menu.cpp` VSCab draw),
  2 eyes x 360 frames of a cab that sways 4 deg pitch / 2 deg roll / 3 cm bounce against the play space with a moving head;
  each attached eye picture is compared with the box drawn at the TRUE corners of the SAME frame (`DrawWidgetCorners`):
  max centroid error 0.004 px, 0 % of the box pixels different, while a 1-frame lag would be off by 3.6 px on average.
  Events: the biggest usable part is a steering wheel that turns from frame 60 (it carries the box off the truth until the
  monitor demotes it, then the cab body takes over), a camera-relative overlay with the biggest IndexCount and a world draw
  (never used), a car-layout part (MVP in rows 5..8), an exterior camera (no attach, lock kept), a buffer-pool rotation
  (loose keys, no new lock), a truck change (one new lock after 90 blits, then exact again), the logged cab-vs-play-space
  figure = the scene's own sway (15.2 cm). Three variants: right eye first, left eye first, OpenXR views handed swapped;
  178 checks.
- **Not verified (needs the game, VR):** that the cabin layer's biggest usable draw in ETS2 / ATS trucks and cars is a
  rigid cab part (the lock-on line at level 4 lists them) and that the monitor's demotions catch the real steering wheel;
  that the eye picture's NDC is the scene's NDC in every setup (DLSS upscale, side-by-side swapchains); the look in the
  headset (the box should now ride the dashboard on bumps, braking and hills, in a car too); the logged cab sway figures;
  the fallback in the exterior camera / menus and the new lock after a truck change.

#### Phase 47b: fixes after the first VR test (ATS 2026-10-12 14:32, captures/ats_2026-10-12_1432_p47_vr.log)

- **Report:** the box flickers in menus, triples on loading screens; white number plates in some flicker frames.
- **Flicker / triples (menus, loading).** Mode 2 had forced the box into the eye pictures everywhere (no quad); the user runs
  `menu_vr_layer = 1`, where lock 1 is a stable quad in menus and loading (the log: `0 xrEndFrame(s) with our quads ... fps box
  in-picture`). On loading screens the drawn-in box lands on the game's intermediate / preview pictures and the views are
  located in a VIEW space, so the drawn-in fallback followed the head; the attach decision was also made per eye picture
  (`no world blit` / `none of the lock's parts` alternated every 40 ms). Now: ONE decision per frame (`FpsCab::Latch`, at
  Present in `MenuOverlaySet`, with hysteresis): attached after `kOnFrames` (8) frames in a row where both eyes had their blit
  with the attached placement; fixed again when `kOffFrames` (3) of the last 8 frames were not (scattered misses count: a
  loading screen whose every 3rd frame looks attachable does not flap). Attached frame = the drawn-in attached box in both eyes,
  an eye that cannot have it this frame gets NO box (`held`, never the other kind); fixed frame = lock 1 exactly (the quad
  with `menu_vr_layer = 1`, `MenuOverlaySet` asks for it; else drawn in). One box per eye picture, one kind per frame, and the
  quad and the drawn-in decision read the same latched value (set at Present for the next frame).
- **Stale mirror.** `Get` now takes `g_passSeq`: the eye's pass must be one of the two newest (`passSeq <= serial + 2`), else
  `kStale` -- a newer pass may have reset the record slot / overwritten the mirror. The old check (Present count + 1) allowed a
  1-frame-old pass on frames without that eye's blit. "Since this eye's blit": `latchAge` <= 1 (a Present between the eyes'
  blits is tolerated).
- **Lock gate.** Lock #1 of the test was taken on a loading picture with eye 0 absent (`game IPD / headset IPD 0.000`), lock #2
  with no OpenXR pose (VIEW-space views during loading). Now a lock needs: `kLockSteady` (72) blits in a row with cab draws in a
  flushed record and usable poses, the reference usable in BOTH eyes, both eyes' poses -- else refused (logged), tried again.
- **Monitor "0 readbacks".** The monitor ran (it demoted IndexCount 13200 of lock #2), but the play-space figure needs the lock's
  OpenXR pose and lock #2 had none; with the lock gate every lock has one. The 10-s line now also prints the monitor readbacks
  and lock refusals, frames attached / fixed, eye pictures drawn / held.
- **284 "no flushed draw record" (14:34:41-43):** the user pressed `Ctrl+F5` (motion vectors OFF, `MV draw-ids: inactive`) --
  the per-draw record is off, the box is fixed for those frames. As designed.
- **White number plates:** no phase-47 path writes a game resource: the GPU work is a copy FROM the record's own mirror into
  our staging buffer, a Map of our staging buffer, and the box draw into the eye picture with the full state save / restore
  (VS t0 included). The pre-47b stale case used a pass at most one frame old (its slot not yet reused with 4 ring slots), so a
  garbage MVP was not possible either. Not explained by this code; the frames were loading transitions (FIFO underflows, eye
  map corrections in the same seconds). To check in game: the same loading screens with lock 1 / the box off.
- **Test** (`tests/fps_cab_test.cpp`, 261 checks): the timeline now has eye 0 without a record (frames 0-29: no lock), VIEW-space
  views (30-44: no lock), a loading screen (260-299: eye 0 without a blit, other cabin draws in eye 1, every 3rd frame
  attachable: at most 1 switch, <= 2 x kOffFrames attached boxes in it), a stale pass refused, never an attached placement on a
  fixed frame, <= 8 switches in the whole run, > 40 monitor readbacks, the first lock with both eyes + poses; variant 3 = a
  Present between the two eyes' blits. Zero lag unchanged (0.002 px vs 3.65 px for a 1-frame lag).
- **Not verified (needs the game):** the box in menus / loading = the lock-1 quad; the transitions (a few eye pictures without a
  box when the attach drops); the white plates.

#### Phase 47c: the lock-on reference = the largest RIGID CAB GROUP (never the steering wheel)

- **Why:** 47b's VR test (captures/ats_2026-10-12_1458_p47b_vr.log) was clean, but after a car -> truck change the new lock took
  the biggest draw, the STEERING WHEEL, and the box rode the wheel until the 0.5 s monitor demoted it.
- **Rule (`ProcessLock`, every lock: the first one, a new lock after a cab change):** the candidates usable in both eyes are
  grouped by identical MVP in both eyes (`FpsCab::SameTransform`: max |a - b| <= 1e-5 of the largest entry; parts fixed to the
  cab share one model transform, so their MVPs in one pass are the same matrix; the wheel, doors, wipers and needles have
  their own). The group with the largest SUMMED IndexCount is the cab (summed, not counted: the shell / dashboard outweigh a
  cluster of tiny gauge draws; a part's size is what makes it the cab), its biggest member is the reference, and ONLY its members
  carry the box (re-acquires stay inside the group). Parts with their own transform are never carriers -- not even after a
  monitor check. The both-eye + pose gate and the monitor (it can still demote a group member) are unchanged. The LOCKED ON
  line names the group (parts, IndexCount sum, groups, parts left out).
- **Test:** the dashboard and the car-layout console now share the body's transform; the wheel (the single biggest draw, 3000
  vs 2400) has its own. The first lock and the lock after the truck change both use the body (3 carriers), the wheel turns
  for 50 frames: 0 re-acquires, 0 demotions, every attached eye picture exact (no settling window any more). Part A: the
  transform groups. 263 checks.
- **Not verified (needs the game):** that ETS2 / ATS cab parts really share one transform per pass (the level-4 lock-on line lists
  the candidates; the level-3 line the group sizes).

#### Phase 47d: moving cab parts remembered per session; the monitor every ~0.08 s

- **Why:** the 15:06 ATS log (captures/ats_2026-10-12_1506_p47c_vr.log ~693): only 3 usable candidates (the big cab draws are
  camera-relative), 3 different transforms, so 47c's group rule fell back to the biggest single part, IndexCount 13200 -- the
  steering wheel (the 14:58 log line 717: it moved 43.9 cm).
- **Memory:** a part the monitor demotes is remembered (`Remember`: full key + loose key -- IndexCount, start index, base vertex,
  VS -- so it survives the buffer-pool rotation; up to 64, the oldest dropped). One list for the session rather than one per
  truck: a key is the geometry of one draw of one cab, so another truck's parts never match it, and going back to a truck
  finds its wheel again without any truck identity. Every lock-on (the first, after the exterior camera / menus, a Reset, a
  cab change, a return to the truck) refuses remembered parts (`a remembered MOVING part` in the level-4 candidate list,
  level 3 `lock-on SKIPS N remembered moving part(s)`); level 3 `REMEMBERED as moving for this session` on each new one. A
  device change clears it (the keys hold VS pointers).
- **Carriers when nothing shares a transform:** a best group of ONE part proves nothing, so then every usable part carries the box
  (ranked by IndexCount) and the monitor drops the moving one; with a real group (>= 2 parts) only its members (47c). When every
  carrier is demoted, a new lock starts at once (not after 90 blits).
- **Monitor every 12 eye blits (6 frames, ~0.08 s at 72 Hz; was 72 = 0.5 s).** Cost: the staging copy is <= 16 parts x 128 B x 2
  eyes = 4 KB per readback (~12 per second, a ring of 4 staging buffers, `Map` with `DO_NOT_WAIT`: never a stall), the CPU side
  `ProcessMonitor` 4-9 us per readback in the WARP test (16 x 16 pair checks at most; ~0.1 ms per second). The cab-vs-play
  figure stays per 10 s (more samples).
- **Test (variant 4, 640 frames, every part its own transform):** the first lock takes the wheel (the biggest), it is found
  moving 5 frames after it starts to turn (the box exact again 2 frames later), the re-lock after a Reset takes the body, truck B
  locks (its own wheel is not remembered: it never moved), back on truck A the body again -- the wheel stays remembered (1).
  Variants 0-3 unchanged (the cab group: the wheel never a carrier). 324 checks.

### Phase 48: fps box brightness (`fps_brightness` 10..100 %)

- `fps_brightness` (default 100 = the colour as it is). `FpsPose::Dimmed(ColorOf(g_fpsColor), g_fpsBright)` scales the glyph
  colour by pct / 100 toward black (outline kept); a preset with a LIGHTER outline than text (19, black on white) scales the
  outline instead, so the box still dims. `FpsSyncColor()` (inject.cpp) pushes the result into `SetWidgetColors` before every
  `DrawWidget` -- flat, VR quad layer, VR drawn-in and phase 47 "Attached to vehicle" all go through it, and the widget texture
  cache already compares the colours, so a change rebuilds once; no separate cache key.
- Menu: row `FPS brightness` (`MR_FPSBRIGHT`, after `FPS colour`, Left / Right 10 % steps, fresh presses, live; Shift+F12 saves
  with the other fps_* keys under `g_fpsExplicit`; Reset removes the key). `kMaxRows` 47 -> 48; the group's last row stays
  `MR_FPSROLL`; 48 reset keys (cap 56). LoadConfig reads it as a standalone `if (...) { ...; continue; }` line (C1061).
- Test: `tests/fps_pose_test.cpp` (clamp / step, 100 % unchanged for all 20 presets, outline kept, 50 % white = 128, preset 19
  dims the outline, amber at 10 %).

### Phase 49: light glow ghosting fix -- NGX bias current colour mask (`dlss_bias_mask` 0..100 %, default 100)

- **Report** (night driving, flat + VR): street-lamp and vehicle-light glows leave a trail behind them when the camera moves;
  vertical street lights flicker.
- **Cause (glows)**: the glows / flares / light cones are ADDITIVE forward draws (frame 1969: 31 per frame, `DestBlend ONE`, depth
  test without depth write; see the forward-pass audit above). They write no depth and have no motion of their own -- the
  forward depth / forward ids leave additive draws out on purpose -- so NGX sees the depth and motion of what lies behind them and
  its history keeps the glow where it was. The mod never set NGX's `DLSS.Input.Bias.Current.Color.Mask` (the DLSS answer for
  exactly this: 1 = trust the current frame there).
- **Record** (`BiasOnDraw`, hkDrawIndexed after the game's draw, main forward binding `g_fwdBound`, world-layer viewport): RT0
  `BlendEnable`, `DestBlend ONE`, `BlendOp ADD`, `SrcBlend ONE` or `SRC_ALPHA`, colour written, no A2C; depth test GREATER /
  GREATER_EQUAL without write. Into `g_didBiasRing[slot][kind]` (a `DrawIdRecord` in forward mode with the PS state captured);
  the RT0 texture (the pass's forward colour) is kept in `PassSlot::biasF`. Independent of the forward depth (`mv_fwd_depth` 0
  keeps it working).
- **Pass end** (`BiasBatch`, next to `FwdBatch`: scene depth discard / forward leave, next pass start, forced by a
  WRITE_DISCARD of a buffer a pending glow reads): `ReplayDepth` into ONE shared R11G11B10_FLOAT glow sum (scene size; blend
  ONE + ONE or SRC_ALPHA + ONE like the game), GREATER_EQUAL against a READ-ONLY DSV of the pass's scene depth (`DidRoDsv`),
  through the pass's area clip; then `DrawIdRecord::BiasShare` writes the pass's R8 mask (`DepthTwin::biasTex`, pooled):
  `smoothstep(0.05, 0.5, lum(glow) / lum(forward colour))` = the share of the pixel's light the glows made (exposure-free: a
  glow over the night sky = 1, a faint glow over a bright day background ~ 0, so daytime anti-aliasing is not touched). Full
  resolution always: the depth test needs the full-size depth, so `mv_fwd_depth_res 2` does not apply.
- **Blit** (`SceneDlaa::BiasPrep`, after the MV pass, before NGX): the mask at the DLAA crop, max'ed with LAST frame's crop
  sampled around `current + mv` (2x2) -- the pixels whose history still holds the glow that moved on = the trail -- times
  `dlss_bias_mask / 100`, -> `DlaaProcessor::Evaluate(..., biasMask)` -> `pInBiasCurrentColorMask`. Per unit ping-pong (3 R8
  crop textures); reset / new crop = no carry-over. A pass without glows after one with = one more frame of carry-over only.
  Mirror units, menu / truck previews: no mask (their passes have no forward hooks).
- **Menu**: `Light glow ghosting fix` (`MR_BIAS`, last row of the Picture group, Left / Right 25 % steps, fresh presses; cost
  column GPU = GpuPerf `bias-mask` = new menu group `MG_BIAS`); `kMaxRows` 48 -> 50; 49 reset keys (cap 56); Save writes
  `dlss_bias_mask` once changed (`g_biasExplicit`).
- **Log**: `DLSS bias mask (phase 49): dlss_bias_mask=N %` at the start; `first pass with light glows (pass s=..): N additive
  forward draws flagged ...` once; at log level 4 every 1200 passes `glow draws per pass X (SrcBlend ONE a, SRC_ALPHA b), passes
  with glows P %, ... failed, record full, glow draws without the forward colour`.
- **Cost / memory** (estimated, not measured in game): the glows once more (small sprites), one share pass over the clip, one
  crop dispatch per eye. Glow sum 4 B per scene pixel (VR 4592x6496: ~114 MB, one, shared), R8 mask per alive pass slot (~28 MB
  VR), 3 crop-sized R8 per unit.
- **Pole flicker (report point 2) -- investigated, no change**: lamp poles are opaque G-buffer draws; static scenery keeps the
  camera R (the static replay skip / static snap give it exactly), and the 2026-10-10 two-frame lamp-post check measured their
  MVs right within 0.15 px; the "pole edges crawl" note above (same in passive mode) puts the edge sparkle on the game's own
  sub-pixel aliasing. What phase 49 changes there: the glow quads around the lamp heads / any vertical glow streaks are additive
  draws and now get the bias -- that removes their trail, but where a glow makes most of a pixel's light DLSS now shows the
  CURRENT (jittered) frame, so a thin, hard-edged glow streak can shimmer more. If lamps flicker more with it, lower
  `dlss_bias_mask` (75 / 50) and compare with 0.
- **Test**: `tests/bias_mask_test.cpp` (WARP): T1 the glow re-draw through `ReplayDepth` against a read-only D32S8 depth
  (occluded glow rejected, overlaps summed, the recorded PS cbuffer used, the game's binding back), T2 `BiasShare` values on 4
  bands + clip + state restore, T3 `kBiasPrepShader` (crop origin, carry-over along the MVs, strength, PrevOk 0).
- **Not verified**: anything in game (whether ETS2 / ATS draw their glows exactly like this in every case, the visual result,
  the cost, the NGX response to the mask on the user's preset).

### Phase 50 (v0.12.1): Hotkeys page -- one fresh press binds, the game keeps every key but the menu's (GitHub issue #16)

- **Why**: issue #16 -- a player with an H-shifter opened the menu while in gear; hold-to-bind bound the gear (a button held
  all the time) to the Mode row, so every shift into that gear toggled the mode. The "ignore input held since the menu
  opened" set lost the gear whenever its controller slot read all up for one Present (`ControllerState` returns a slot the
  game has not read for 0.5 s, or one cleared by a failed read / `Unacquire` / a new data format, as all up), after which the
  next read was a "new" press. And the open menu kept EVERY key and button from the game, so nobody could drive with it open.
- **Main rows never bind.** New top-level row `Hotkeys...` (`MR_HOTKEYS`, above Save); `Right` on it (or on `Menu keys`, which
  opens on the `Menu: open / close` line) switches the panel to the Hotkeys page (`g_menuPage`, `MenuBuildHotkeysPanel`: the
  same `TuningMenu::Panel` / `Draw` / VR quad path; `Panel::colHead` names the columns Action / Keyboard / Controller,
  `Row::wide` lets the bind line span the Value + Hotkey + Cost columns; `Row::value` grew 40 -> 72). Lines = `< Back` +
  `kMenuHkLines` (28 actions: every former `kMenuBindRows` action on its own line). `MenuHkKeys`: `Up` / `Down` wrap, `Left`
  (fresh press) or `Right` on `< Back` = back, `Right` (fresh press) = bind mode.
- **Bind mode** (`MenuHkBindStart` / `MenuHkBindTick` / `MenuHkBindApply`, `src/hotkey_scan.h`): `HotkeyScan::Start` takes the
  snapshot of every scanned key (`KeyChordName` keys + Escape, `GetAsyncKeyState`), controller button and D-pad direction
  (`PollKeys`' copy) and the KNOWN controller slots (`ControllerState`'s new `freshSlots`). `HotkeyScan::Step` per Present
  returns the fresh down-edges: keys = down now and not at the previous Present; controller = only while the known-slot set is
  the same as at the previous Present (a change: everything down anywhere stays held = adopted) and the input up in the TWO
  previous compared Presents (a single torn read is no release). Exactly one candidate edge binds (two in one Present are
  ignored). Rules: a key replaces the keyboard part with the modifiers held at the press (`HeldMods`), a button the controller
  part; taken from another action (written too); never the last binding of `key_menu` (refused, bind mode stays and its 10 s
  restart). Cancel: menu `Left` (fresh press; not on the 5 menu-key lines), `Esc`, 10 s (`kMenuHkTimeoutMs`), the game in the
  background, the menu closed (the open key closes it, except on the menu-key lines where it is a candidate). `Backspace` =
  clear to `none` (on the menu-key lines: cancel). On the 5 menu-key lines the menu inputs are candidates; elsewhere they are
  skipped. While bind mode runs, `MenuHkKeys` clears every `KeyBind::hit` of the Present (the binding press fires nothing).
- **Input hiding per input** (`MenuPublishHide` -> `KeySwallow::SetMenuHide`, at the end of `MenuKeys` and at `MenuClose`, only on
  a change): closed = nothing; open = `kHideMenuInputs` -- the 5 menu actions' VKs (any modifiers; their DIK codes via `DikOfVk`,
  back from v0.10.1) and controller codes + the "swallowed" input that ended the last bind (`g_hk.swallow`, until
  `MenuHkSwallowTick` sees it released); bind mode = `kHideAll` (every key / button; axes pass). The input threads read relaxed
  atomics (`g_hideMode` acquire, the bit sets relaxed). `WM_CHAR` of a hidden key is matched by its scan code (`VkOfCharMsg`).
  Alt+F4 always passes. `MenuHidesInput` is gone.
- **`bind_hold_ms`** is now only the Reset row's hold (`MenuResetTick`, `MenuHoldBar`); the ini key and its clamp are unchanged.
- **Test**: `tests/hotkey_scan_test.cpp` (no D3D): A = `HotkeyScan` (held-at-start Right, the issue #16 gear held 600 Presents /
  slot stale 40 / back / one torn read / one-Present stale flicker / a tap of another button / a real release + re-engage, a
  new slot with a held button, D-pad, keys, a press at a slot-set change); B = `dinput_wrap.cpp` compiled in: `SetMenuHide`
  modes on the keyboard state / buffer (DIK bytes), the controller state / buffer (gear passes, menu button and D-pad
  direction hidden, axes untouched), `ControllerState` known slots after a read / a failed read. `tests/menu_shot.cpp` renders
  `tuning-menu-hotkeys.png` (the page with a line in bind mode).
- **Not verified**: anything in game -- binding with a real wheel / H-shifter (the slot staleness pattern of a real device),
  driving with the menu open (that the game reacts to everything but the menu keys in both DirectInput and window-message
  paths), the VR quad path with the 29-line page.

### Phase 52: frame rate -- NVIDIA Reflex + FPS cap (flat), VR FPS cap (`reflex`, `fps_cap`, `vr_fps_cap`, all default 0)

- **Module**: `src/frame_pace.h` (pure maths, tested) + `src/frame_pace.cpp` (NVAPI, sleeper, stats). NVAPI only with
  `WITH_NVAPI` (CMake sets it with `WITH_VRS`, the same external/nvapi + static nvapi64.lib as phase 34); without it the Reflex
  row says `not built in` and `fps_cap` runs on the own limiter.
- **Flat, hkPresent (depth 0, not a present layer)**: `FramePace::BeforePresent` (PRESENT_START marker) right before the original
  Present -- after the mod's own frame work, which belongs to the game's frame; `FramePace::AfterPresent` right after it returns
  (inside `CPU_ORIG`: a wait, not mod CPU). There: settings applied when they changed or the device changed
  (`NvAPI_D3D_SetSleepMode(bLowLatencyMode, bLowLatencyBoost, minimumIntervalUs = 1e6 / fps_cap)`, the status logged once per
  change), then either `NvAPI_D3D_Sleep` (PRESENT_END marker before, `++frameId` + SIMULATION_START after: the next frame's
  simulation starts there on the presenting thread) or the own limiter: `next = max(prev + interval, now - interval)`, a
  `CREATE_WAITABLE_TIMER_HIGH_RESOLUTION` timer for all but the last 0.5 ms, a spin for the rest. A refused SetSleepMode =
  `Support() 0` + one ERROR line; `fps_cap` falls back to the own limiter. If the game presents from a render thread separate
  from its simulation thread, the sleep holds the render thread and the simulation waits on it one frame later (still a cap).
- **VR**: `FramePaceVrLoop()` (`g_vrMode` or a game xrWaitFrame within 1 s) = no Reflex Sleep, no flat cap (sleep mode set
  back off once if it was on). `vr_fps_cap` lives in `xr_hook.cpp WaitFrameImpl`: before the game's REAL xrWaitFrame (never
  turbo's made-up path, no lock held) it sleeps until `lastReturn + div * period - period / 4` (`FramePace::VrWaitTarget`;
  `period` = the smallest predictedDisplayPeriod of this run of waits, re-seeded after a 2-s gap), then calls the real
  xrWaitFrame. The runtime blocks the call to its next wake point = the slot `div` periods after the last one, and returns ITS
  predicted display time for that slot: wait / begin / end order, the frame's display time and pose stay the runtime's own
  (sleeping AFTER the real wait and handing out a later made-up display time was rejected: the game would render a pose for a
  time the runtime never promised, and every layer above would see a frame the runtime has not scheduled). A quarter period
  of margin: the previous wake point is 3/4 of a period behind (a late timer cannot hit it), the next one ahead.
- **Turbo**: excluded -- the cap WINS. `ApplyXrTurbo()` gives XrHook `xr_turbo && !vr_fps_cap` (turbo's phase 33 switch-off
  drains the pending async wait); the Turbo row reads `on (FPS cap wins)`; WaitFrameImpl also never caps while turbo is wanted.
- **Reprojection**: the point of the VR cap. At half rate every real frame is followed by exactly one synthetic one (ASW /
  Motion Smoothing / SSW) -- a constant cadence instead of a game that swings between 72 and 50 fps. A runtime that already
  locks the game to half rate itself keeps its slots; `vr_fps_cap = 2` then changes nothing, `3` may land on every 4th slot
  (the runtime's half-rate slots) -- documented, not handled.
- **Menu**: new group `Frame rate` after `VR performance` (`MR_FRGRP`, `MR_REFLEX`, `MR_FPSCAP` (step row, the
  `FramePace::kCapSteps` list), `MR_VRFPSCAP`); `kMaxRows` 50 -> 56; 52 reset keys (cap 56); Save writes all three once one was
  set (`g_paceExplicit`). LoadConfig reads them as standalone `if (...) { ...; continue; }` lines (C1061).
- **Log**: `frame rate (phase 52): reflex=.. fps_cap=.. vr_fps_cap=..` at the start; `frame pace (phase 52): ... -> ...` at the
  first flat Present and each change (the NvAPI status); `VR FPS cap (phase 52): 1/N of the headset rate ...` once the period is
  known and at each change; at level 4 the `CPU prof` header line ends with `| frame pace (phase 52): ... limiter sleep X
  ms/frame, Reflex Sleep Y ms/frame; vr_fps_cap=.. -> Z ms/frame slept before xrWaitFrame (n of m waits delayed, period ..)`.
- **Test**: `tests/frame_pace_test.cpp` (deadline rule: exact cadence, no drift over 10000 frames, no wait for a slow game, at
  most one interval caught up after a hitch; steps / clamps; the VR target against a model runtime at 72 / 80 / 90 / 120 Hz
  with a timer up to 0.2 periods late: every frame on every 2nd / 3rd slot, none early).
- **Not verified**: anything in game (Reflex on the user's driver, the limiter's precision on the game thread, how each VR
  runtime's xrWaitFrame and reprojection react to the delayed waits).

### Phase 53: mirrors at a lower resolution + DLSS back to full size -- investigated, NOT built

- **Idea**: shrink the viewport of every mirror pass to a scale s (0.5 .. 0.85) inside the game's full-size mirror textures,
  then let a DLSS mirror unit rebuild the sub-rect to the full size before the game's down-sample reads it.
- **Evidence**: `scripts/rdc_mirror_scale_audit.py` + `scripts/rdc_mirror_scale_cb.py` on `captures/ets2_flat_frame1969.rdc`
  (outputs `captures/ets2_flat_frame1969.mirror_scale_audit.txt`, `.mirror_scale_cb.txt`, shader text in
  `.mirror_scale_dump\`). Every mirror view (512x256, 512x512, 512x1024): G-buffer (4 RTV) -> lighting (1 full-screen draw,
  VS R80 / PS R142) -> forward (1 RTV): a full-screen composite (PS R303), lit forward draws (PS R2317, R14226, R14742), forward
  lights (PS R664, ~20 draws), a full-screen fog / haze pass (PS R311), sky -> down-sample (VS R62 / PS R63, a full-screen draw
  reading the forward colour with 0..1 UVs into a texture of half the size: 256x128, 256x256, 256x512). Scissor is on, the
  scissor rect = the full view.
- **Why it breaks**: none of the screen-space reads uses `SV_Position`. Each one computes its texel as
  `ftoi(uv * cb.xy / cb.zw)` with `uv` 0..1 across the VIEWPORT (full-screen interpolant, or the projected position) and
  `cb = (view W, view H, 1, 1)` from the draw's OWN constant block in the game's D3D11.1 constant ring: lighting PS cb0[61],
  composite PS R303 cb0[1], fog PS R311 cb0[1], PS R2317 cb0[1], PS R664 cb0[5], PS R14226 / R14742 cb0[12], and the full-screen
  VS R80 cb0[3] (`o1.zw = v0 * cb0[3].xy`). With a smaller viewport, `uv * W` reads texels outside the rendered sub-rect: the
  lighting pass would light the wrong G-buffer pixels and every forward read would sample a stretched, mostly stale picture.
  There are also derived texel sizes (lighting PS cb0[64].y = 1/512 for its checkerboard neighbour, fog PS cb0[9].y = 1/512).
  Rescaling = rewriting those rows per draw, per shader (different row in every shader, written by the CPU into the ring,
  ~30 draws per view, more shaders in other scenes / weather / ATS) -- not something to ship.
- **The game already has the lever**: `config.cfg` (ETS2 and ATS, both at the default) `r_mirror_scale_x "2"`,
  `r_mirror_scale_y "2"` = the mirror view is rendered at 2x the mirror texture per axis (the 512x1024 view -> 256x512 glass
  texture) -- the game's own 4x supersampling of the mirrors. `r_mirror_scale_x / _y 1` should render the views at the glass
  texture size (4x fewer pixels, the game's constants stay consistent), and mirror DLAA then anti-aliases at that size; a DLSS
  rebuild to 2x would only be down-sampled again by the game. **Not tested in game**: the expected log after the change is
  `mirror view detected: ... 256x512` (ETS2) / `512x256` (ATS) instead of 512x1024 / 1024x512; check the mirror picture and the
  `mirror units @blit` cost. Views below `mirror_min_px` (128) are left to the game.

### Phase 51: per-vehicle fps box profiles (fps_vr_lock = 2) + number-only fps text

- **Vehicle key** (`src/fps_profile.h` `VehicleKey`, computed in `FpsCab` `ProcessLock` from the lock-on readback): the 3
  biggest cabin-layer draws of both eyes' candidate lists (Gather: up to 16 per eye, all of them -- camera-relative and
  remembered moving parts included, they are still the cab's geometry), each as (IndexCount, VB0 stride, index format),
  deduplicated, put in a canonical order (IndexCount desc, stride, format) and hashed. No buffer / shader pointers (new every
  run) and no start index / base vertex (offsets into the game's buffers; phase 47e had to fall back to IndexCount-only
  matching because a part's keys changed mid-session). The order of the draws and which part became the anchor do not matter.
  `DrawIdRecord::VbStride` / `IbFormat` added for it (two UINTs per recorded draw).
- **Risk:** the 3 biggest cab draws must be the same set at every lock-on: a big part culled at the lock-on (head turned far
  away) or another LOD gives another key (= another profile that starts from the current values). Two vehicles whose 3 biggest
  cab meshes have the same index counts share a profile. A 47e same-cab re-lock (`LockSameCab`) whose key differs is made an
  ALIAS of the bound vehicle (both keys get the edits), so a second key of one cab follows the first.
- **Runtime** (`inject.cpp` `FpsProfileTick`, Present thread after `MenuKeys`): a new lock (`FpsCab::LockCount` changed) with a
  key: a stored profile is applied to the live `fps_vr_*` values (log `fps profile: vehicle K -> loaded`), else the live values
  become its start (`-> new`). While mode 2 is active, any change of the 7 values goes into the bound vehicle (+ aliases).
  Mode 0 / 1 unbinds (their edits never reach a profile). The Reset row switches the box off and mode 0: profiles untouched.
- **Persistence:** `fps_profile = <16 hex> x y dist yaw pitch roll scale`, up to 64 (least recently used dropped, its line
  removed). Written when the tuning menu closes and at process exit / DLL unload (`OnProcessDetach`), only when something
  changed, by `FpsProfile::Rewrite` (lines of stored keys replaced in place with their own terminator, a later duplicate
  dropped, every other byte kept, new keys appended) through `WriteIniAtomic` (dlaa.ini.tmp + MoveFileExW, shared with
  `WriteIniPreserving` now). Read by `LoadConfig` (malformed / duplicate lines ignored and kept on disk). The Save row does not
  write them; the global `fps_vr_*` keys stay the default for new vehicles.
- **fps_text 3..5:** the same as 0..2 without the units ("72" + "13.9", "72", "13.9"); the FPS counter row now has 7 values
  (`Off`, `72 fps + 13.9 ms`, `72 fps`, `13.9 ms`, `72 + 13.9`, `72`, `13.9`). The single-line modes use RenderWidget's
  one-line big-font path.
- **Test:** `tests/fps_cab_test.cpp` Part P (key order / duplicates / small parts / other mesh, stride, format; line round trip,
  clamps, malformed; store LRU; the CRLF / LF / new-file rewrite byte for byte) and Part B (every lock has a key; truck A != B;
  A after a Reset, after the 47e key change and when coming back = the same key).
- **Not verified:** in game -- whether the key really is the same at every lock-on of the same truck / after a restart (the log
  line `vehicle key ... from the 3 biggest cab draw(s)` lists the index counts), the save at menu close / exit.

### Phase 51b: the attached box on the SAME cab spot at every lock-on, look per vehicle, fps_profiles switch

- **Root cause of the few-pixel shift** (ATS VR test 2026-10-13 13:41-13:52): mode 2 built the box in the play space and mapped
  it into the cab with `PlayToModel` from ONE lock readback, with the `XrHook::LatestViews` poses (the newest locate corrected
  by the located -> submitted correction C). C changes by 0 .. 1.1 deg from frame to frame (`OpenXR hook pose diag` lines), and
  the parked-cab monitor showed a steady offset of the box against its lock spot ("max 1.5 cm, rms 1.4 cm, largest change
  0.1 cm"): each lock-on landed a few mm .. 1.5 cm elsewhere. The play-space origin (the headset recentre) moved it too.
- **Cab pose** (`FpsProfile::CabPose`; `fps_cab.h` `CabCorners` / `RefMapFromCab`): the play -> part-model map A (3 x 4) of one
  rigid cab part (IndexCount + VB0 stride + index format) + the LockFrame. Corners = A BoxPlay(settings). Storing the MAP (not
  4 corners) keeps edits continuous (the rows move the box in the same virtual play space) and gives the same corners for the
  same settings bit for bit. At a lock-on `ProcessLock` asks the provider (`SetCabPoseProvider`: inject.cpp `FpsProfCabPose`)
  for the vehicle key's pose; when its part is one of the lock's rigid entries, A_ref = T_j^-1 A_j (T_j = the lock's
  reference -> part j transform, exact for a rigid pair): no pose of the lock-on frame is involved (`kPlacedCab`). Part
  missing (LOD / mod) = the play-space path below, the stored pose kept. Stored at the first lock-on of a vehicle (none yet /
  a v1 line) and replaced only when a PLACEMENT row (x, y, dist, yaw, pitch, roll, scale) is edited while bound
  (`FpsProfileTick`; `CurrentCabPose` = the stored pose verbatim when the lock was placed from it).
- **Averaged play-space lock** (first lock-on of a vehicle, part missing, the shared mode): `kLockSamplesDefault` = 12 lock
  readbacks (both eyes each) of the same reference part, `AverageMaps`: each map's box-corner images vs the per-coordinate
  median; a map further than max(3 x the median distance, 2 mm) is dropped (a pose glitch); the rest averaged and the linear
  part re-orthogonalised (Gram-Schmidt, the maps' mean column length). 12 .. ~36 frames longer to lock on; no extra GPU work
  (the same staging readbacks, one in flight). A 47e same-cab re-lock still carries the previous map (`kPlacedSameCab`).
- **Threads:** Present (FpsProfileTick, the menu, FpsCabSync / Latch) runs on the game MAIN thread, the blits / draws / lock
  readbacks on the RENDER thread. FpsCab: one CRITICAL_SECTION around every public call (the whole state). The profile store:
  an SRW lock in inject.cpp, copy in / out only (FpsProfPut / PutCab / Get / Peek / CabOf / Copy), never around the file write
  (the store is copied, then written); lock order FpsCab -> profile (inject.cpp never calls FpsCab under the profile lock).
- **Look per vehicle:** `fps_color`, `fps_brightness`, `fps_text` are in the profile (`fps_show` stays global).
- **Line v2:** `<key> x y dist yaw pitch roll scale v2 color brightness text (- | cab ic stride fmt a00..a23 pivot(3) yaw0 fw)`,
  17 significant digits. v1 lines load (look = -1 = "not stored": the live values are kept and stored at the next tick); an
  untouched entry without look / cab pose is written back as v1. `LoadConfig`'s line buffer 256 -> 1024 (a v2 line is ~300).
- **`fps_profiles`** (default 1; menu row "Position per vehicle" right after "FPS counter lock", greyed "VR attached only" unless
  VR + mode 2): 0 = no profile load / save / cab pose (the provider answers none), the fps_profile lines untouched. Off -> On
  re-handles the held lock (its profile loaded or a new one; `PlaceFromCab` re-places it from a stored pose); On -> Off saves the
  pending changes once and keeps the live values as the shared ones. Save writes it, Reset removes it (= 1). `kMaxRows` 50 -> 52.
- **Logs (level 3, one line per lock-on):** `fps profile: vehicle K -> placed from the stored cab pose (part IC N)` /
  `-> placed from the play space (averaged over n lock readbacks, m kept, spread x mm; no stored cab pose -- this lock's is
  stored now | the stored cab pose's part IC N is not among this lock's rigid cab parts -- the stored pose is kept)`; the
  `LOCKED ON` line names the source too.
- **Roll -2 vs 0 in the 13:41-13:52 log:** not a bug -- the user set roll 0 (and x / y / dist) at 13:47:17-21, saved 13:47:29.
- **Test:** `fps_cab_test` Part P2 (cab pose -> corners = the lock path; through the line exactly; a 1.5 deg / 1 cm pose
  error: stored pose 1e-14, the lock's own map 9 cm; AverageMaps drops an 8-deg outlier; v1 back-compat, v2 clamps /
  malformed) and Part C (WARP runtime: lock 1 from the play space; two re-locks with the pose error placed from the stored pose
  = the same corners to 1e-13 cm; the same error without it moves the box 1.2 cm; a missing part falls back; PlaceFromCab; the
  12-readback averaged lock). Part B runs with `SetLockSamples(1)` (its truth is one lock frame).
- **Not verified:** in game -- the same pixel spot after re-entering the cab / after menus / after a headset recentre; that the
  stored part is in the rigid group at each lock-on of the same truck (log `placed from the stored cab pose`); the averaged
  lock-on while driving (the cab sways during the ~0.3 s of readbacks: their average is used).

### Phase 51c: the stored cab pose never on a moving part (the "tilted box with all turns at 0" bug)

- **Cause** (ATS VR 2026-10-13 14:38-14:43, vehicle 47a81f298a9ee69e): its lock-ons say "NO shared transform among the parts (each
  its own group)" (the phase 47d case), so the biggest usable part became the reference: IndexCount 13200, the STEERING WHEEL. The
  monitor proved it ("cab part IndexCount 13200 MOVES against the cab ... 4.5 cm" 14:40:41, "21.6 cm" 14:43:10). 51b stored the
  cab pose in that part's model space (its rows: a 48.3 deg column tilt + a 6.2 deg turn about the wheel axis at that moment), so
  every later lock-on put the box where the wheel's turn then said: rotated about the column = the tilt the user saw (he set
  roll -10 to compensate). Not gravity / slope: the other truck's stored part (18144, a 4-part rigid group) maps play -> model
  within 0.24 deg of identity -- the LOCAL play space is the seat's, the game keeps it in the cab. Two more holes: the moving
  memory matched only by keys, which change (47e), so locks #5 / #7 took 13200 as the reference again after it was REMEMBERED;
  and 51b re-took the map from the live lock at an edit.
- **Fix:** (1) the cab pose holds the box in up to 3 carriers (`FpsProfile::CabPose` part 0 + `x[]`; line: `+ ic stride fmt
  a00..a23` per extra part). `ApplyCab` maps each found stored part to a reference map and takes the largest group whose box
  corners agree within 1 cm (ties: summed IndexCount); found parts that all disagree = not placed (the play space; the stored
  pose kept). (2) The moving memory also matches by geometry (IndexCount + stride + format): a remembered wheel is never a
  reference / carrier / stored part again in the session. (3) A stored part the monitor finds moving is dropped from the
  vehicle's pose (`CabMovedSerial` -> `FpsProfDropCabPart`; the last one dropped = the next lock-on stores a fresh pose). (4) Edits
  never re-take the map (only the settings change on top of it). (5) Menu row "Re-measure cab spot" (after Position per vehicle,
  Right): `FpsCab::Remeasure` -- the next lock-on ignores the stored pose, takes a fresh averaged map and the profile replaces the
  stored pose (settings kept). Fixes an existing pose with a baked turn. (6) A lock readback whose game / headset IPD ratio is
  outside 0.8 .. 1.25 (lock #7: 0.006) is not used for a play-space map (up to 240 skipped, then accepted). No "levelling": the
  box is built upright in the play space of the first lock, which is the cab's own frame when the stored part is rigid.
- **Test:** `fps_cab_test` Part C 51c (every part its own transform, the wheel the reference, turned 7 deg at the first lock):
  3 parts stored; re-lock with the wheel straight + a pose error -> 2 of 3 agree, placed from the body, the box within 5e-5 cm (the
  stored 3 x 4 drops T's float-noise projective row); the 51b wheel-only pose is 2.1 cm off; the turning wheel is reported
  (`CabMovedSerial`), `DropCabPart` 3 -> 2 -> cleared; the wheel is not the reference again; Remeasure; 60 frames of broken
  maps -> no lock until they end.
- **Not verified in game:** that the truck's rigid parts agree at each lock-on (log `placed from the stored cab pose (part IC N;
  2 of 3 stored part(s) found agree)`); the Re-measure row on 47a8 (its stored pose has the wheel only: until the user steers or
  re-measures, the old tilt stays).

### Phase 51d: the attached box SQUARE TO THE CAB; Reset never reaches a vehicle's profile; moving parts leave the stored pose

- **Bug 1, cause** (ATS VR 2026-10-13 15:02-15:06, vehicle 47a81f298a9ee69e, "rotated even with tilt and everything at 0"): the box was
  built UPRIGHT IN THE PLAY SPACE (BoxPlay: gravity-up, the play -z forward) and mapped into the cab at the vehicle's first lock. The
  play space is not the cab's frame. Evidence: the vehicle's stored maps (dlaa.ini line 77) play -> part 12246 and play -> part 8325 are
  the SAME rotation, 11.4 deg off identity (cab up in play = (-0.180, 0.981, 0.078): 10.4 deg sideways, 4.6 deg fore / aft; ~1 deg
  yaw: not a recentre), and the steering wheel 13200 relative to 12246 is a pure 49.1 deg turn about x (its column tilt axis, a cab
  side axis by construction) -- that axis lies 10.4 deg off the play horizontal. So at that first lock the play space was rolled
  ~10 deg against the cab, and the stored pose kept that roll for every later lock-on. The play space also moves against the cab
  while driving: the 10-s "THE CAB AGAINST THE PLAY SPACE" figure of lock #1 grows from 0.4 cm (parked) to 15-20 cm steady
  (15:03:07-15:04:21; at the box's 0.95 m that is ~9-12 deg), lock #2 (placed from lock #1's pose) starts at a steady 14.2 cm, lock #3 at
  7.8 cm -- the game's VR camera follows the play space's gravity, the cab pitches / rolls under it on the road. Vehicle 7b8a's stored
  map (part 18144, a rigid 4-part group) is 0.24 deg off identity: it was stored on a level spot, it looks fine. Not proven in the log
  (no MVP dumps): that the camera-relative draws' rotation is the dashboard's -- the new lock-on log line shows it (below).
- **Fix: the CAB FRAME** (`fps_cab.h` `FrameRot` / `SameRot` / `HeadLocked` / `CabLevel` / `LevelT` / `CabTilt`; `fps_cab.cpp`
  ProcessLock / `LevelLock`). At every lock-on readback the cab draws of the anchor eye (all 16 candidates, camera-relative ones
  INCLUDED: their MVP block has no translation but its rotation is still P V W -- the cab's own axes; in the 47a8 lock 13 of the 16 cab
  draws, the 3 biggest among them, are camera-relative) are grouped by MODEL ROTATION (their eye frames' R / U / F agree within 0.0035,
  ~0.2 deg; the translation may differ), remembered moving parts and head-locked draws (a bare projection) left out; the group with the
  largest summed IndexCount is the cab. S = FrameRot(reference, cab) = the cab's axes in the reference model (exact: one pass, the view
  / projection cancel). `CabLevel(A, S)` puts those axes into the box's frame (A^-1), up = the cab axis nearest the frame's up (the
  game's models are y-up: then forward = the model's -z, so a recentre yaw cannot turn it; any other up axis: the axis nearest the
  frame's back), right = up x back; Q = those columns. The map becomes A T_Q (T_Q = Q about the pivot), yaw0 = 0. Then BoxPlay's x / y
  degrees, distance and the box's own yaw / pitch / roll are all measured in the CAB's frame around the seat: a zero-turn box is upright
  with the cab and faces the seat along the cab's axes, and the same settings give the same cab-relative spot in every truck. The
  orientation comes from MVPs only (no pose); the pivot (the LOCAL origin = the seat) and the scale still come from the play -> cab map.
  A cab frame more than 30 deg (`kCabLevelMaxDeg`) from the box's frame is not trusted (logged, the box stays play-built).
- **Stored poses:** `CabPose::level`, line token `cabsq` (square) instead of `cab`. A new pose is stored square. An OLDER pose (`cab`,
  built in its lock's play space) is levelled ONCE at the next lock-on that has a cab frame (`ApplyCab`: the agreeing majority's map
  levelled, every stored part turned by the same T_Q, yaw0 0) and the profile stores it (`FpsProfCabAtLock`, log `its older cab pose
  LEVELLED onto the cab (turned X deg ...)`): **that one time the box moves** (turned about the seat by the old roll / pitch, ~11 deg for
  47a8; the user's X / Y were tuned in the tilted frame). A square pose is never re-levelled (stable when a lock-on sees a different
  draw set); its residual against the lock's cab frame is logged (~0 for a rigid cab). A 47e same-cab re-lock inherits the flag.
  Older DLLs read a `cabsq` line as malformed (kept on disk, a second line for that key appended); this DLL takes the first line of a key.
- **Logs:** the `LOCKED ON` line ends with `cab frame from N draw(s) sharing one rotation (IndexCount sum S, biggest IC); the box is
  SQUARE TO THE CAB -- its frame turned X deg onto it (the cab leans a deg sideways, b deg forward and is turned c deg against the play
  space)` (or `the stored pose is square to the cab already (r deg residual)`, `NOT used: ... over 30`, `NO cab frame`); level 4 adds
  `cab draw rotation groups of eye E against the cab frame: [n draw(s) from IndexCount I, sum S, k camera-relative: d deg] ...` --
  the in-game check of the evidence above (for 47a8 expected: the camera-relative group 0 deg, 12246 / 8325 ~0 or ~11 deg).
- **Bug 2, cause:** `FpsProfileTick` gated the binding on `FpsCab::Active()` only. The Reset row sets the fps defaults and mode 0 in
  the same Present, but FpsCab switches off at its next `FpsCabSync` (log: Reset at Present #11185, `fps box attached to vehicle: off
  (Present #11186)`): that one tick saw mode 2 still bound and copied the defaults into vehicle 47a8's profile (loaded 15:06:05 as x 0
  y -25 dist 80 scale 0.3, saved at exit). **Fix:** the binding is `FpsProfile::Session` (pure, fps_profile.h; inject.cpp keeps the logs /
  apply / cab-pose side effects): not bound unless the LIVE mode is 2 (`g_launchVr == 1 && g_fpsShow && g_fpsVrLock == 2`) and FpsCab
  is active and profiles are on; ResetSettings also unbinds (`FpsProfUnbind`). When the box is attached again, the lock-on loads the
  vehicle's own values. 47a8's profile in the user's dlaa.ini already holds the defaults (it was saved): the user re-places it once.
- **Reset one vehicle:** Left on the existing "Re-measure cab spot" row (no new row, `MR_COUNT` stays 52) = `FpsBoxDefaults`: the live
  fps_vr_x / y / dist / scale / yaw / pitch / roll, colour, brightness, text to the Reset row's values; an ordinary edit, so only the
  bound vehicle (+ its aliases) gets them; the cab pose is kept. Hotkey column `Right: now, Left: defaults`, value `box defaults`
  until the next lock-on.
- **The moving stored part** (47a8's line kept the wheel 13200 first although the monitor found it moving 2 s after lock #1): 51c
  reported a moving part to the profile only when the lock was PLACED FROM a stored pose (`L.hasCab`). Lock #1 was placed from the
  play space; its pose (wheel + 12246 + 8325) was stored from the lock, the wheel demoted at 15:02:38 -- not reported -- and every later
  lock-on skipped the remembered wheel, so it was never found to be dropped. **Fix:** every demotion is reported (`ReportMoved`, a
  16-entry queue: `CabMovedSince`; the profile drops each from the bound vehicle's pose, a no-op when the part is not stored), and a
  stored part the lock-on skips as a remembered moving part is reported too (once per lock-on). 47a8's current line: after a restart
  the wheel is not remembered; it is dropped the first time it moves (steer) while attached.
- **Test:** `fps_cab_test` Part D -- (1) a cab turned 18.5 deg (yaw 15, pitch 4.6, roll 10.4) against the play space: the levelled
  zero-turn box = the cab-square truth to 2e-16 m (top edge along the cab x, side edge along the cab y, 0.8 m along the cab -z from the
  seat), the play-built one 0.21 m off; the body's own z-up axes give the same frame (the fallback snap); CabTilt of a 10-deg roll;
  HeadLocked. (2) Two cabs turned 18.5 / 20.9 deg, x 8 y 26.2 dist 95: 3e-15 m apart in cab space (play-built: 0.46 m). (3) WARP:
  the lock in the tilted cab levelled 18.47 deg, 3e-5 cm off the truth; an older `cab` pose levelled once at the next lock (with a
  1.5-deg pose error) to 5e-14 cm, round-trips as `cabsq`, the next lock does not move it (residual < 1e-6 deg). (4) A play-space lock
  on the wheel: its stored pose has the wheel; the turning wheel is reported and dropped (3 -> 2 parts, the line without it); a stored
  pose naming the remembered wheel is placed from the others and reports it. (5) Session: the Reset Present (live mode 0, FpsCab still
  active) keeps the profile, the next lock-on brings its values back; the 51c gate reproduced (it stores the defaults); Left = the
  defaults for that vehicle only; the shared mode never binds. Parts B / C now compare against the cab-square truth (Part B's sway at
  the lock frame is levelled away: the box is square to the cab at t0, not to the play space); Part C's pose-error lock moves only the
  1 cm shift (the 1.5-deg turn is gone).
- **Not verified in game:** that the camera-relative group is the dashboard's frame in ATS / ETS2 (level-4 groups line); the one-time
  move of 47a8's (and 7b8a's: 0.24 deg, invisible) older pose; that the cab frame is found at each lock-on (`cab frame from N draw(s)`);
  the Reset row with the box attached; Left on Re-measure cab spot.

### Phase 51f: fps box opacity (`fps_opacity` 10..100 %, per vehicle)

- Brightness only darkens the text colour, so a dim box was a black outline blob. `fps_opacity` (default 100, step 10, menu row
  `FPS opacity` = `MR_FPSOPAC` after `FPS brightness`) scales the alpha of the WHOLE box.
- One place: the widget pixel shader (`menu.cpp` kMenuPs) returns `texture alpha * Opt.y` for the fps box (`Opt.z = 1`);
  `DrawCb` sets `Opt.y = g_wOpacity` (`TuningMenu::SetWidgetOpacity`, called from `FpsSyncColor` before every `DrawWidget*`)
  instead of the panel's 0.88. Every path blends straight alpha: flat / VR drawn-in / attached (SrcAlpha, InvSrcAlpha) and the
  OpenXR quad layer image (RGBA written as is, the quad layer is `BLEND_TEXTURE_SOURCE_ALPHA | UNPREMULTIPLIED_ALPHA`, xr_hook.cpp),
  so no premultiplication and no texture rebuild (the cache key is unchanged; the texture stays at full alpha).
- Profile: line `v3` = v2 + opacity after text (`... v3 color brightness text opacity <cab>`); written only when an opacity is stored
  (else the line stays v2/v1); v1/v2 lines load with opacity -1 = the live value stays (`Session::Applied`). Reset row and
  Left on `Re-measure cab spot` set 100.

### Phase 55: lighting-pass redraws get the G-buffer's jitter (`light_redraw_jitter`, default 1)

- **Report** (ATS 2026-10-13, VR + flat): the sunlight shining through a market tent canopy flickers. With the jitter off (self-test)
  it is always lit.
- **Cause** (RenderDoc `amtrucks_2026.10.13_13.44.08_frame1323.rdc` + `Ctrl+F10` / `Ctrl+F9` dumps): the game's lighting bind
  (2 RTVs + the scene DSV) is never jittered by the mod (the "Jitter-pass test" in `hkOMSetRenderTargets`; mirrors: the `n == 2`
  branch of `MirOnBind`). It contains mesh REDRAWS: the canopy mesh drawn again (EID 21000, VS 12256 / PS 12257, additive One / One),
  depth test GREATER_EQUAL, depth write off, rasterizer `SlopeScaledDepthBias` 1.0, `DepthBiasClamp` 1.5e-5. The game lights only
  where the redraw's depth matches the G-buffer's. The G-buffer is drawn with the shifted viewport ((W+1) x (H+1) with
  `jitter_overscan`), the redraw with the game's own: on steep surfaces the depth gap is larger than the 1.5e-5 clamp on ~3 of the 8
  Halton phases, and the whole lit area fails the test on those frames. Same class: the emissive redraws EIDs 20966-20991 (VS 9918 /
  PS 9919, same depth state and bias). The forward pass's redraws were fine (the whole forward binding is jittered).
- **Fix** (`src/inject.cpp`, block above `hkOMSetDepthStencilState`): `hkOMSetRenderTargets` sets `g_lightBind` (1 = 2 RTVs + the
  scene depth, 2 = the open jittered mirror view's lighting bind, `g_mirLight` from `MirOnBind`; 0 otherwise or with
  `light_redraw_jitter = 0`) and starts every bind unshifted. `LightRedrawOnDraw` (hkDrawIndexed / hkDrawIndexedInstanced, game
  draws in a lighting bind) qualifies a draw as a REDRAW when the game's depth-stencil state (`g_objGameDss`, tracked by
  hkOMSetDepthStencilState) has `DepthEnable`, `DepthWriteMask ZERO` and `DepthFunc GREATER_EQUAL` or `EQUAL` (reversed depth: the
  G-buffer tests GREATER) AND the rasterizer state has a depth bias (`DepthBias != 0` or `SlopeScaledDepthBias != 0`; light volumes
  and decal boxes -- depth LESS, cull front -- have none), and the jitter is live (`JitterLive` and not `WorldJitterHeld`; mirror:
  the unit's `jitOn`). A qualifying draw sets `g_lightRedrawShift`; `ReconcileViewports` then issues the G-buffer's viewport: the
  pass's `g_jx` / `g_jy` (main; per eye the order is G-buffer, lighting, forward, as the forward pass relies on) or the view's own
  shift (mirror), with the overscan, only when the game's viewport is the pass size. Any other draw of the binding gets the game's
  viewport back: a `Draw` (the full-screen light passes, `hkDraw`; since phase 78 those get the G-buffer's shift themselves, see
  "Phase 78"), a non-qualifying `DrawIndexed`, or a depth-stencil state change
  to a non-qualifying state (`LightRedrawOnDss`, covers a following unhooked draw). Viewports are issued only when the
  qualification changes (one `RSSetViewports` at the start and one at the end of a run of redraws). The two state verdicts are
  cached per state object (64 entries each, ref held, dropped at a game context change). The game's own `RSSetViewports` inside the
  binding goes through `ReconcileViewports(ctx, true)` as in the G-buffer pass.
- **Log**: `lighting redraws (phase 55): light_redraw_jitter=N` at the start; `lighting redraws (phase 55): first main / mirror
  lighting-pass mesh redraw issued with the G-buffer's viewport -- shift (..), game viewport WxH, depth func .., depth bias ..`
  once (a WARNING tail if the viewport could not be shifted); at log level 4 with the `jitter check` line: shifted redraws, lighting
  binds, redraws per blit, runs, unshifts (Draw / DrawIndexed / depth-stencil state), redraws NOT shifted, cached states.
- **Not covered**: `DrawInstanced` / indirect draws are not hooked (a qualifying one would keep the game's viewport; one right
  after a redraw with the SAME depth-stencil state would keep the shift). Without `WITH_DLAA` (no depth-stencil hook) the feature
  is off.
- **Not verified**: anything in game -- the canopy light (VR + flat), the emissive redraws, mirrors (the mirror lighting bind's
  viewport must be the view's size for the shift to apply), the level-4 counts. Unit tests: the existing suite only (none of it
  exercises the lighting bind).

### Phase 70 (v0.14.0): VR panel fixed in the cab (`menu_vr_lock`) + sharper VR panel text

- **Why.** The head-locked panel quad (our VIEW space) shivered while the head moved: the runtime locates a VIEW-space quad at
  the frame's `displayTime`, and with Turbo mode that time is made up (up to ~1 frame off), so the head pose used for the quad
  is wrong by head velocity x time error, different every frame. The fps box "fixed in play space" (game layer space) was steady.
- **What.** Menu row `Panel lock (VR)` (`MR_PANELLOCK`, first in Panel settings; greyed in flat or without the quad path):
  `Follow head` / `Fixed in cab`. Fixed = the panel quad in the game's projection-layer space at yaw / pitch degrees and a
  distance from the seat (`menu_vr_lock_x` / `_y` / `_dist`, defaults 0 / 10 / 80 cm), placed by the same code as the fps box:
  `OvBuildQuadLocked`'s `anchored` lambda (LOCAL space: pivot = origin; other spaces: eyes' midpoint + head yaw captured at
  lock-on). Pivot state is per quad (`OvState::lastLock / pivotSpace / pivotHave / pivot / yaw0 [2]`); the panel's pivot is
  dropped whenever the menu is closed. While locked, the X / Y / depth rows edit the fixed spot; the head-locked keys stay. The
  in-picture fallback (`menu_vr_layer = 0`) stays head-locked. Draw order uses `menu_vr_lock_dist` while fixed.
- **Sharper text.** `kOvPanelDensity` 1.6 -> 3.2 (image px per reference px per `menu_vr_scale`): at scale 0.4 the panel image
  was 486 px wide with ~10-px GDI fonts the compositor stretched (thick, soft). Capped by the unchanged swapchain (2.4): full
  density up to scale 0.75. Images are redrawn only on content change (phase 57), so the cost is per change, not per frame.
- **Other.** `kIniMaxKeys` 64 -> 80 (the save writes up to 65 keys). The new ini keys parse as standalone `if` + `continue`
  outside the key chain (C1061) and outside `WITH_DLAA`.
- **Verified.** VR (ETS2, Quest 3 via Virtual Desktop, LOCAL layer space): the fixed panel holds still, text sharp at size 0.4.
  Not verified: a non-LOCAL layer space (pivot capture path for the panel).

### Phase 74 (v0.15.0): the tuning menu in the game's 43 languages (`src/lang.h`)

- **Why.** Russian and Korean players; the game itself has 43 languages (`locale.scs`: the same list in ETS2 and ATS).
- **Keys = the English text (gettext).** `TR(L"...")` / `TRF(L"fmt")` at the use: a per-call-site static resolves the text
  once per `Lang::Gen()` (an FNV-1a 64 hash of the UTF-16 English -> binary search), so a panel build costs one compare per
  text. `TRF` = a printf format: the translation is used only when its conversions (+ the ink marks 0x01..0x03) equal the
  English ones (`Specs`), else English + one log line -- a player's file can never make swprintf read the wrong argument.
  Tables keep the English (`N_` / `NA_` marks for the extractor) and translate at the use (`Lang::Tr` / `TrA`). Narrow texts
  (hotkey action names, `kProfName`, log level names, the row tags) go through `TrA` and `%ls`.
- **Files.** `lang/template.pot` = every text (`scripts/lang_tool.py extract`, CI checks it is current), `lang/<code>.po` per
  language (the game's codes; `update` merges new texts in). The build packs them (`lang_tool.py pack`, Python 3) into RCDATA
  `LANGPACK`: hash + UTF-8 translation, no English copies. `lang\<code>.po` next to the DLL wins text by text and is re-read when
  its time / size changes (at every menu open).
- **Language.** dlaa.ini `language` (`auto` default). `auto` = the game's own: the last `uset g_lang "xx"` or `Selected
  language: xx` in `Documents\<game>\game.log.txt` (this session; read with FILE_SHARE_WRITE, cached by size + time), else
  `config.cfg` `g_lang` / `g_lang_init`, else English. Not the Windows UI language: Proton reports English there. Menu row
  `Language` (`MR_LANGUAGE`, top level after Logging): auto, English, then the packed languages; Save writes it.
- **Fonts.** No fonts are shipped (the zip stays small). Per language a face list (Segoe UI; Yu Gothic UI / Meiryo for ja,
  Malgun Gothic for ko, Microsoft YaHei UI for zh_cn, Microsoft JhengHei UI for zh_tw, plus the usual Linux names) and every
  character of the loaded texts is probed with `GetGlyphIndicesW` (font linking does not apply there, which is the point): the
  first face with all of them wins, <= 1 % missing is accepted, else English + "font missing" in the row + an error line
  (README: `protontricks <appid> cjkfonts`). `TuningMenu::SetFace` rebuilds the panel texture; the fps box keeps Segoe UI.
- **Layout room.** Description 3 -> 4 lines (`kDescH` 64 -> 84), name / value columns +20 / +16 px (hotkeys -36), Panel buffers
  larger (name 64, value / keys 96, desc 800, footer 160, title 160, perf 320).
- **Tests.** `tests/lang_test.cpp` (CI): .po parsing, the placeholder guard, TrA, the font pick; `lang_test.exe fit lang` = a
  width report per language for translators. CI also runs `lang_tool.py extract --check` and `check`.
- **Not translated.** The fps box (numbers + units), the hotkey notes ("= Ctrl+F5 (taken from ...)"), the support reasons of
  Reflex / VRS (`SupportText`), the licence line, every log line.

### Phase 77: coverage-preserving alpha mips for cut-out textures (`cutout_mips`, default 0, startup only)

- **Why.** Far chain-link fences shimmer and vanish. The game's BC3 alpha mips are binary 0 / 255 from a 2x2 box + a 0.5
  threshold, so 1-2 texel wires drop out: the ATS fence (128x2048, 12 mips; `captures/ats_flat_fence_frame1634.fence_dump`)
  covers 17.5 % at mip 0 (alpha >= 0.05, the PS cut: `lt r1.x, r1.x, l(0.049988); discard_nz`), then 16.0, 9.9, 6.7, 6.6, 7.8,
  14.1, 6.2, 0, 0, 0, 0 %. The fence PS reuses the alpha after the discard (`mul o1.xyz, r0.wwww, cb0[1].xyz`, G-buffer RT1), so
  the output stays BINARY (no soft Castano alpha scaling).
- **How the game uploads** (a temporary probe, ATS 2026-10-28): `CreateTexture2D` with `D3D11_USAGE_DEFAULT`, bind SRV, no CPU
  access and NO initial data (5500 of 5500 BC3 textures); right after, on the same loader thread, the IMMEDIATE context's
  `ID3D11DeviceContext1::UpdateSubresource1` (vtable 116) uploads mip by mip, mip 0 first (DstSubresource = the mip, array size 1,
  whole mip). No `UpdateSubresource`, `CopySubresourceRegion`, `CopyResource` or deferred-context upload into BC3.
- **What** (`src/cutout_mips.h`, pure; `Cutout::` in `src/inject.cpp`). `hkUpdateSubresource1` (+ `hkUpdateSubresource`, vtable 48,
  the same way for safety; `t_cutoutIn` stops a second pass when one calls the other) skips the mod's own work (`t_inDlaa`) and
  OFXR / VectorXR. Mip 0 of a `BC3_UNORM` / `_SRGB` Texture2D, no box (ATS sends a box with every mip upload; a box that covers the whole mip, block aligned, counts as no box -- found in the first game test, when all 1500 textures were skipped as `size`): shape rule (array 1, the full mip chain, 64 <= W, H <=
  4096) -> FNV-1a 64 of the alpha halves -> the cache (64 MB / 4096 entries, rejections too) or `Analyse`: decode the alpha;
  BINARY = >= 97 % of the texels <= 0.02 or >= 0.6 (early stop: a soft alpha costs ~0.06 ms); coverage at the 0.05 cut 2 .. 60 %;
  a REAL LOSS = the game rule (box of mip 0 >= 0.5, texels >= 128 for the alpha sum) keeps < 70 % of cov0 on some mip 2..(last
  >= 4 px). Then per mip L >= 1 (not 1x1): the mip-0 footprint counts (an exact partition, NPOT too; halved axes summed from the
  mip above), K_L = round(cov0 x W_L x H_L) texels opaque by key (covered count, then >= 128 count, then a fixed per-texel
  dither; `nth_element`), encoded as binary BC3 alpha blocks (a0 = 255, a1 = 0, index 0 / 1: exact; texels outside a < 4 px mip
  = 0). A per-texture record (resource pointer + W / H / mips / format, 10 s, dropped after the last mip or at a new mip 0)
  waits for mips 1..N: `Replace` measures the game's own mip and, below 85 % of cov0, uploads a scratch copy of the game's
  blocks with our alpha half (same row pitch; the colour 8 bytes untouched).
- **Diagnostic** (permanent, instead of the probe): at log level 4, also with `cutout_mips = 0`, the Texture2D mip-0 uploads are
  counted per DXGI format (BC1 / BC2 / BC3 / BC4 / BC5 / BC6H / BC7 / RGBA8 / other) in the stats line: do cut-outs also come as
  BC1 (1-bit alpha) or BC7? Per-call cost while off and below level 4: an int + an atomic load.
- **Log.** Start: `cut-out mips (phase 77): on|off (cutout_mips=N cutout_max_dim=N, 77c: analysis on a worker thread)`; 77c adds `cut-out mips (phase 77c): worker thread started` and, at the first rebuilt texture, the device creation flags. Level 3: `cut-out mips: first texture rebuilt WxH mips N fmt F
  hash H cov mip0 ..% game rule mips2..7 a/b/.. % -> ours a/b/.. %, .. ms`. Level 4: one line per candidate (first 200), and
  `cut-out mips: seen S patched P skipped K (soft, coverage, no loss, size) cache hits H cpu total .. ms max .. ms | mips
  replaced R, left to the game G | uploads by format (...)` every 500 BC3 textures (every 2000 uploads while off) and at exit.
  `scripts/feature_check.py` row "Cut-out alpha mips".
- **Tests.** `tests/cutout_mips_test.cpp` (CI): block codec round trip, shape / soft / grey / no-loss / coverage rejections, a
  synthetic 128x2048 chain-link (1 + 2 texel wires, period 16; the game rule loses everything from mip 2) with exact coverage on
  every replaced mip, colour bytes and row padding untouched, a kept mip left alone, NPOT 96x40 / 96x64 / 100x68, padded pitches;
  plus the captured ATS fence when `captures/` is there (local only): game 9.9 / 6.7 / 6.6 / 7.8 / 14.1 / 6.2 / 0 % on mips 2..8 ->
  17.5 % on mips 2..5. CPU (the test's timing): ~1.8 ms for 128x2048 or 512x512, ~6 ms 1024x1024, ~24 ms 2048x2048 per rebuilt
  texture (once; reloads hit the cache).
- **Risks / not verified.** Nothing in game yet: the fence look near and far (VR + flat), load-time hitches, the counts. A BC3
  whose alpha is binary but NOT a cut-out (a binary gloss / emissive mask) gets coverage-preserving mips too (still a sane
  binary downsample). Textures uploaded with a partial box, as an array, or without the full chain are left alone. BC1 / BC7 cut-outs are
  not handled (see the format counts first).

### Phase 78: the lighting pass's full-screen draws get the G-buffer's jitter (`light_fs_jitter`, default 1, startup only)

- **Report** (ATS flat, DLSS 2880x2160 -> 3840x2160, 2026-10-28, OBS video + RenderDoc frame1890): a shed roof in the soft edge of a
  shadow (sunlit, penumbra) flickers dark while the mod jitters; Shift+F11 (jitter off) removes it.
- **Cause** (Fable analysis of the capture): the deferred sun light is a full-screen `Draw(3)` of the lighting bind (EID 19329, PS
  R188, 2 RTVs + the scene depth). It fetches the G-buffer with `ld` at `ftoi(v1.xy * size)` (point) and rebuilds the position as
  `viewZ * (v1.xy * scale + offset, 1)`; `v1` = the full-screen triangle's UV = the UNSHIFTED pixel centre, while the G-buffer texel
  was rasterised with the jitter. On the grazing roof (0.275 m of view z per row) a +-0.46 px y shift moves the rebuilt point
  +-0.13 m: the shadow lookup (cascades + a world-projected dither texture) lands elsewhere in the penumbra on every phase (luma
  96-99 vs 88-91, with the sign of the y shift). Until now every `Draw` of the lighting bind kept the game's viewport (phases 25 / 55).
- **Fix** (`src/inject.cpp` `hkDraw`, block above `hkRSSetViewports`; `src/light_fs.h`): a `Draw` with 3 / 4 vertices in the main
  lighting bind (`g_lightBind == 1`) or the open jittered mirror view's (`g_lightBind == 2`, `g_mirLight`), on the game context,
  not our work, not in a jitter pass / preview pass, viewport depth 0..1, jitter live (`JitterLive() && !WorldJitterHeld()`;
  mirror: `g_mirLight` = the unit's `jitOn`) sets `g_lightFsShift` for that one Draw. `ReconcileViewports` then issues viewport 0 =
  the game's + the pass's `g_jx` / `g_jy` (mirror: `g_mirShX` / `g_mirShY`) -- only when the game's viewport is the pass size
  (`g_sceneW x g_sceneH`; mirror `g_mirW x g_mirH`) -- with NO overscan (`over` is false while `g_lightFsShift`). Math: UV at
  pixel p = (p + 0.5 - s) / W, so the ray matches the geometry the G-buffer stored in texel p, and `ftoi(uv * W)` = p for every
  |s| < 0.5 (the rasterizer's 1/256 px snap moves that limit to ~0.498; 8 Halton phases reach 0.4375). The overscan viewport
  would scale uv by W / (W + 1) and read the wrong texel toward the far edge (the phase-25 defect). After the Draw:
  `LightFsEdgeFill` -- by the phase-23 edge rule a W x H viewport with a negative shift loses the LAST column / row; those pixels
  (`LightFs::EdgeRects`: column full height, row left of it, the corner once) are drawn again with the game's own viewport and a
  scissor (a cached scissor-enabled twin of the game's rasterizer state; if the game's state already scissors, its rect 0 is
  intersected instead), so every pixel is written exactly once (additive light blends stay right). The game's rasterizer state and
  scissor rects are restored; then `g_lightFsShift = false` + `ReconcileViewports` = the game's viewport again (the lighting bind
  stays unshifted between draws). A phase-55 redraw run ending at this Draw goes straight to the full-screen shift (one viewport
  call, not two). The 36-vertex light-volume `DrawIndexed` calls keep the game's viewport (out of scope).
- **Bind tracking**: `g_lightBind` is now set when `light_redraw_jitter` OR `light_fs_jitter` is on; `LightRedrawOnDraw` checks
  `light_redraw_jitter` itself. Context reset: `LightFsOnContextReset` drops the scissor twins.
- **Log**: start `lighting full-screen jitter (phase 78): light_fs_jitter=N (...)`; once `lighting full-screen jitter (phase 78):
  first main / mirror lighting-pass full-screen draw (verts=3) issued with the G-buffer's shift (..), game viewport WxH, no overscan`
  (a WARNING tail if not shifted); level 4: the phase-55 stats line ends with `| phase 78 light_fs_jitter N: full-screen light draws
  shifted A, full-screen NOT shifted B, edge re-draws C, scissor twins D`. `scripts/feature_check.py` "Lighting redraw jitter" row:
  PASS on shifted redraws OR shifted full-screen draws (`tests/feature_check_test.py` `TestLightFsJitter`).
- **Test** `tests/light_fs_test.cpp` (WARP, CI): the mod's sequence with a full-screen triangle whose PS point-fetches at
  `ftoi(uv * size)` with an additive blend, 3 sizes x 13 shifts (the 8 Halton phases, +-0.49, -0.001, 0): every pixel written once,
  its own texel read, uv * size = p + 0.5 - s (edge pixels p + 0.5); mutations: no edge fill -> holes in the last column / row,
  overscan viewport -> wrong texels. Plus `EdgeRects` / `Clip` cases.
- **Risks / not verified**: nothing in game yet (the roof, VR, mirrors, the counts). Any OTHER full-screen draw of the lighting bind
  that samples the G-buffer BILINEARLY by UV now samples half-way between texels by the shift (blends neighbours at silhouettes, the
  phase-25 line class) -- audit 2026-10-28: every Draw(3) of every lighting bind (main, mirrors, a 2048x512 view) in 4 ATS captures reads the G-buffer with point `ld` only (PS R188 / R298 / R148 / R142), none samples a screen-sized target by UV; `light_fs_jitter = 0` reverts. VR: per eye the order is
  G-buffer, lighting, forward, so `g_jx` / `g_jy` are that eye's; a lighting viewport not of the eye's scene size is left alone
  (counted NOT shifted). `DrawInstanced` / indirect full-screen draws are not hooked (stay unshifted).

### Phase 80: AI cars are not dithered as far wires (`wire_solid_static_only`, default 1, startup only)

- **Report** (ATS VR drive 2026-10-29, log level 4, `wire_widen = 1`; phase-79 rewind captures `shimmer_20261029_2024xx`): a near
  van shows one-frame bright 1 px lines / small boxes on its bumper and undercarriage (not at the silhouette, a new place every
  frame); a far car's outline changes every frame (no history at all). Pairing was healthy (96.6-99.2 %), and "instanced draws
  with a moving parent 0".
- **Facts** (RenderDoc, `scripts`-style replay of the last G-buffer writer per pixel + a per-draw VS / PS hash list):
  every AI car pixel tested in `amtrucks_2026.10.09_21.10.01_frame5633` (pass 4, 3840x2160: parked cars ~80-90 m away),
  `..._frame7227` (pass 2: 6 cars incl. a ~40 px far one) and the ambulance in the mirror pass of `ats_roof_flicker_frame5519` is
  written by a plain `DrawIndexed` (no instancing), VS `07dfaa00`, a per-draw MVP in cb0 rows 4..7 (rows 0..3 = model-view, row 7
  = the w row), a FullKey unique in the pass (IB / VB offsets per car) -- the pairing handles them. But 11 of the 33 draws with
  VS `07dfaa00` + PS `b67da69f` in frame5633 are car parts (windows, the wheel draw, trims: draws 74-84, origin w 78-87 m): that
  is the phase-63 SOLID pair A ("far high-voltage wires"). With `wire_widen = 1` every such draw goes through `GSolidA` + the
  dither PS copy: each triangle whose estimated 3D face width is under `wire_min_px / 2` becomes a band whose pixels are kept with
  a share k that changes every frame (`g_q.x`), and its G-buffer id replay (no GS) leaves the band pixels without an id. A far
  car's triangles are all that small (its pair-A parts are dithered whole: no stable coverage, no history -- the body draws use
  other PSs, e.g. draws 137 / 142); on a near van only the small trims and bolts are (the 1 px lines). The VR log: 78-108 solid G-buffer draws dithered per pass while driving (21 at the start, before
  traffic). The cars are not instanced and pair normally; the dither is the cause the captures support (not proven pixel by
  pixel for the VR van itself: no RenderDoc capture of that drive).
- **Fix** (`DrawIdMv::SolidDitherOk`, `src/draw_ids.cpp` next to `StaticSkip`; `src/inject.cpp` `SolidOnDraw`): `DidOnDraw` keeps
  the FullKey it just recorded (`g_didLastKey`, cleared before each G-buffer `DrawIndexed`); `SolidOnDraw`, after the shader
  match, asks the phase-14 static table: a NON-instanced draw is dithered only when its key has a fresh deep-static verdict
  (streak >= 1, seen within `kStatFresh` = 16 frames) and did not move within `kStatQuiet` = 60 frames. A mover, a key with no
  verdict yet (a car that just appeared, an LOD switch) or only shallow-static (a car at the player's speed) is drawn by the
  game's own shaders (no GS, no dither, no phase-64 forward record). Unchanged (old rule): instanced draws (the phase-66 street
  lights: not in the static table), a draw without a recorded key (`mv_objects` not 2, record full), `mv_replay_static_frames 0`,
  or `wire_solid_static_only = 0`. Wires / towers / parked cars are dithered as before once the table knows them (2-4 frames after
  they appear; a table clear -- a 1-frame consensus failure -- leaves them undithered for those frames: the game's own dashes).
- **Log**: start `solid dither gate (phase 80): wire_solid_static_only=N (...)`; level 4: the `wire widening (phase 61, ...)` stats
  line ends with `| phase 80 solid dither gate (wire_solid_static_only N) per pass: known static .., old rule (instanced / no key /
  gate off) .., NOT dithered: moving .., no static verdict ..`.
- **Test**: `tests/drawid_harness.cpp` S15 (and its VR eye runs, scene 16) asks `SolidDitherOk` every frame with the frame's real
  keys after the real pairing / readback: the overtaking car, its plate and the oncoming car must never be dithered from frame 12
  (264 checks), the parked van, the ground and the 10 boxes must be known static from frame 20 (936 checks; 4 frames after a
  static-table clear are not checked -- S15 has 2 one-frame consensus failures; fewer than 720 static checks = FAIL, so the grace
  cannot hide a broken table). `mutsolid` (the gate off) fails S15 and both VR eye runs (264 car checks each); every other
  scene passes either way. Full run 154393 / 154393.
- **Risks / not verified**: nothing in game yet (does the van's line / the far car's flicker go; do far wires and towers still
  get the dither in VR). The harness checks the gate's decision, not `SolidOnDraw`'s use of it (inject.cpp is not in the
  harness). Parked cars ARE dithered once known static (their motion is the camera's, so DLSS averages the dither like a wire;
  with the dither they look slightly see-through at distance, as before). A car stopped at a light becomes static after 60
  frames without motion and is dithered until its next moving verdict (2-4 frames of dither when it pulls away). The phase-63
  dither of the real far wires is unchanged; mirrors / cabin never ran it.

### Phase 81: outside AA -- the picture outside the DLAA area no longer shakes with the jitter (`outside_aa`, default 2, startup only)

- **Report** (VR video, still head, `dlaa_area = 50`, `dlss_upscale = 1`: DLSS Quality, render rect 2072x2928 of 4136x5848 ->
  output 2761x2928 of 5512x5848, x1.333 / x1.0; also in plain DLAA): strong flicker on thin dark edges against a bright sky
  (bridge railings and undersides, sign gantries, street-light heads, sign rims). 89 % of the strong-flicker pixels lie OUTSIDE the
  AA rect; inside it the same railing is steady to 0.01 px.
- **Cause**: `scene_dlaa.h` -- outside the rect the image is the raw frame, and the mod's viewport jitter
  (`ReconcileViewports`: viewport 0 `TopLeft += (g_jx, g_jy)`, [-0.5, +0.5) px, 8 Halton phases, `jitter_overscan` (W+1) x (H+1))
  moves all of it every frame -- worse than the game without the mod (no jitter at all).
- **Fix** (`src/outside_aa.h`: geometry + the HLSL block `kOutsideAaShader`; `src/scene_dlaa.cpp` `OaaInPlace` / `OaaCopyBack` /
  `OaaArm` / `OaaDrawBands`): every pixel whose feather mask (the rect's own `dlaa_area_feather` ramp, `kRcasShader` /
  `kCompositePs`) is below 1 gets, instead of the raw value:
  1. **unjitter** -- the raw frame resampled at `o_c * render / output + s` (uv `o_c / output + s / render`), s = the pass's viewport
     shift in RENDER px = NGX jitter x `jitter_sign` (inject.cpp tells NGX `njx = g_signX * slot.jx`; `OutsideAa::ShiftFromNgx`;
     the sign reaches `SceneDlaa::SetJitterSign` once per Present). The shifted viewport puts the scene point of render position X
     at X + s, so sampling at X + s gives the shift-0 picture; jitter_overscan's (W+1)/W scale is the same every frame and is what
     DLSS sees inside the rect, so it stays. Kernel: 5-tap Catmull-Rom (the 9-tap bilinear-optimised bicubic without its 4 corner
     taps, renormalised) clamped into the 2x2 texels around the sample -- bilinear would be sharp at fraction 0 and blurred at 0.5
     (sharpness pulsing with the phase).
  2. **edge AA** (`outside_aa = 2`) -- FXAA 3.11 "console" on the unjittered grid (offsets in render texels). Luma: encoded LDR as
     is; an `_SRGB` view (linear) and HDR (`l / (1 + l)`) through `sqrt`.
  The seam: `mask * DLAA + (1 - mask) * outsideAA` (was `... * raw`).
  - **DLAA in place**: right after the NGX evaluate (before the copy-back) a CS reads the game's colour (an SRV made per texture:
    TYPELESS / UNORM -> the UNORM view = the encoded bytes like colorIn; `_SRGB`-only -> the `_SRGB` view + re-encode; RGBA16F) and
    writes a full-size scratch (the unit's colour format, ~92 MB RGBA8 / 185 MB RGBA16F at 4136x5848; threads in the mask-1
    interior return at once). RCAS's border blend reads its raw side from the scratch (`Mode.yz` = the rect origin, t1 = the
    scratch; 0 / colorIn as before when the pass did not run) and the 4 outer bands are copied back after the rect. Skipped (counted,
    WARN once) when the colour is bound as a render target at Run time (the runtime would null the SRV) -- the BGRA truck-preview
    path now unbinds its scratch RT after its format copy for that reason.
  - **DLSS upscale**: Run arms it (`OaaArm`: the shift, the colour texture's identity); `Composite` draws, after its GfxState save
    and before the DLSS draw, one `Draw(3)` per band (`OutsideAa::Bands`: the complement of the mask-1 interior in output space,
    feather = Composite's per-axis output-px feather) with the composite's VS / blend (alpha 1 = replace, RGB only) / rasterizer /
    depth state, the source = the game's blit SRV0 (checked to be the texture Run was handed; its view decodes sRGB exactly like the
    game's stretch), PS sampler 0 saved / restored. The DLSS draw then blends over it with the feather as before.
  - Runs wherever a unit with a crop runs (VR world eyes, VR truck-preview units at the VR area; mirrors and flat use area 100 =
    nothing). Nothing at `dlaa_area = 100` (no crop), with `outside_aa = 0`, with DLAA off / passive / jitter-only (no Run), with the
    jitter off or held (Run gets (0, 0)), or after a failed evaluate.
- **Cost** (estimate, not measured in game): mode 1 = 5 bilinear + 4 point fetches per outside pixel, mode 2 + 8 bilinear; at
  `dlaa_area = 50` ~75 % of the pixels are outside (~24 M per eye at 5512x5848 output). In place also copies the outer bands back.
  Expect a few tenths of a ms per eye on an RTX 40/50, above the 0.15 ms aimed at. GpuPerf section `outside-aa` (level 4 `perf eye`
  lines; the menu counts it with the copies).
- **Log**: start `outside AA (phase 81): outside_aa=N (...)`; once per unit and path `outside AA (phase 81): eye N first
  outside-AA draw (in place | upscale, drawn over the game's stretch) -- ... rect, band(s), shift (sx, sy) render px (= NGX jitter x
  jitter sign), source ...`; in place also `... in-place scratch WxH ... created (N MB)`; WARN once for a skip (colour bound as a
  render target / not readable / blit SRV0 not the DLSS texture), ERROR for shader / resource failures.
  `scripts/feature_check.py` row "Outside-AA (outside the area)" (VR; PASS on the `outside-aa` section of a main eye's `perf eye`
  line, or the first-draw line at level 3; NOT USED at `dlaa_area` 100; `tests/feature_check_test.py` `TestOutsideAa`).
- **Test** `tests/outside_aa_test.cpp` (WARP, CI): the feather interior / bands against a brute-force mask (640 cases), Catmull-Rom
  weights, `ShiftFromNgx`, `FillParams`; then frames RASTERISED with the mod's jittered (W+1) x (H+1) viewport for the 8 Halton
  phases through the real HLSL: in place (RGBA16F, mode 1) the outside matches the shift-0 frame (mean error 3.5 % of the raw
  frame's jitter error, max 0.011), the interior is never written, the OPPOSITE sign is worse than raw (~2x) -- the sign is
  checked against what D3D does with a viewport shift, with NGX jitter of both signs; mode 2 stays within 15 % of its own shift-0
  output (edge AA blurs smooth texture by design, but does not move with the phase); upscale (PS per band, origin offset, 72x80 ->
  96x80) matches the analytic shift-0 picture (mean error 0.0006 vs the game's bilinear stretch 0.009-0.038), interior and RT
  margin untouched, every band pixel written, opposite sign fails.
- **Risks / not verified**: nothing in game yet. (a) SUB-PIXEL lines: unjitter cannot steady them -- which pixels a 0.7 px line
  covers changes with the phase (aliasing); resampling moves the pattern back but does not fill it in. The WARP thin-line scene:
  per-pixel spread over the 8 phases raw 0.40, mode 1 0.43 (slightly worse), mode 2 0.30 (-26 %). The vanilla game (no jitter)
  is steady there; only a temporal (history) pass outside the rect would get close, which needs the camera reprojection outside
  the crop (not built). (b) Edge AA softens fine texture outside the rect (FXAA). (c) In place: the colour texture must be readable
  (SHADER_RESOURCE, not an array / MSAA) and not bound as a render target at Run; else it stays raw (WARN once). (d) Upscale: the
  game's blit is assumed to stretch the WHOLE colour texture across its viewport (the composite's rect mapping assumes the same).
  (e) If the shift sign were wrong in game, the outside would shake at ~2x the raw amplitude (the test's mutation); `outside_aa =
  0` reverts.

### Phase 82: the game's own TAA together with the mod (`game_taa`, default 0; `game_taa_mix`, default 50)

- **Why.** The mod's scope is the game's Anti-aliasing = Disabled (`r_aa 0`). With the game's TAA on (`r_aa 5`) the mod's DLAA ran on
  an already TAA'd frame (stacked = blur) and the game's projection jitter and the mod's viewport jitter fought. `game_taa` (menu
  rows "Game TAA" / "Game TAA share", Upscaling group; saved like every other key) lets a player run both on purpose:
  0 off (default, the mod exactly as before; a TAA resolve seen logs one WARN), 1 mix (the game's TAA and the mod's DLAA / DLSS on the
  SAME raw jittered frame, blended by `game_taa_mix` = the TAA share), 2 split (the mod left of `game_taa_split` % of the width, the
  game's TAA right of it; a 1 px white line between 1 px black sides and 5 x 7-font labels "DLAA" / "DLSS" | "TAA" at the top, drawn
  by `kCompositePs` Params[3] / [4]; the HDR path draws them after the game's tonemap into its 8-bit target, `DrawSplitOverlay`; VR:
  per eye at the same %). Round 2 (after the first game test) dropped the first build's "TAA only" (= DLAA off with the game's TAA
  on); `game_taa_ver = 2` marks the numbering, a dlaa.ini without it is migrated (2 -> 0, 3 -> 2, a WARN). The DLAA quality rows
  (model, sharpen, light glow fix, DLAA before tonemap) are greyed while the main scene runs no DLAA (`MainDlaaRuns`), and the Game
  TAA row's description line says in the player's language when mix / split fell back to the game's TAA and why (`GameTaa::Why`).
- **The game's TAA** (RenderDoc, ATS flat 3840x2160, `captures/taa_2026-10-30/FINDINGS.md`; `src/game_taa.h` header): PS 535
  range-compress (t0 = the raw jittered lit scene), PS 533 nearest depth, PS 524 the resolve (2 RGBA16F targets = result + next
  history, `cb0[8].xy` = the jitter in UV, `cb0[11].xy` = the target size), PS 534 sharpen + inverse compress (= the tonemap's linear
  HDR input), PS 327 tonemap, then the blit.
- **Detection** (robust, not by event order): the resolve and compress pixel shaders by their DXBC checksum at `CreatePixelShader`
  (`GameTaa::kResolvePs` / `kCompressPs`, RenderDoc's "Shader hash" dword order), plus the resolve's shape (2 RGBA16F targets, RT0
  scene-size) at its `Draw`. Live = a resolve within `GameTaa::kLiveFrames` (30) Presents. A post chain (compress -> resolve ->
  tonemap) is paired with its pass by the compress input = that pass's forward colour (`TaaNewest`), so a VR frame that renders both
  eye scenes first still pairs correctly; else the newest pass.
- **Jitter.** In modes 1..3 with a live resolve every world pass HOLDS the mod's viewport jitter (`StartPass` `g_taaHoldPass`,
  `ReconcileViewports` no world shift / overscan; light redraw / full-screen jitter follow). NGX gets the GAME's jitter of the pass:
  the resolve's `cb0[8].xy` x the target size = the geometry shift in px (same axes as the mod's own shift; NGX = `jitter_sign` x it,
  so the existing jitter-sign key flips it if it is wrong in game). A GPU readback would stall or be late, so the game's own UPLOAD is
  copied (`GameTaa::CbShadow`). **First game test (ATS flat, 070452f): 0 copies, every pass "no game jitter".** The resolve's cb0
  rotates over THREE 2 MB DYNAMIC rings (usage 2, CPU write) at an offset that moves a little each frame (813824 -> 812800), and each
  ring is filled by one Map(WRITE_DISCARD) / Unmap per frame on the game's MAIN thread (the CPU profiler: Map ~5 / frame there, ~1 on
  the render thread) BEFORE the render thread binds it; the first build copied only the buffer the LAST resolve had bound (a new
  buffer cleared it) -- never the one being filled. Now every buffer a resolve has read is watched (4, LRU); each of its Map / Unmap
  (the new `hkUnmap`, vtable 15) or UpdateSubresource copies a window (+- 64 KB, doubling up to 512 KB when the offset leaves it)
  around the resolve's last offset with SSE4.1 streaming loads (write-combined memory); the resolve's draw reads its own offset from
  the copy of the buffer it bound when that copy is newer than this buffer's previous read (or from the same frame: VR's two eyes).
  Map / Unmap and the draw run on two threads: one mutex. `tests/game_taa_test.cpp` simulates the rotation (3 rings, moving
  offsets, a VR pair, a jump out of the window, UpdateSubresource). `GameTaa::ParseJitter`
  accepts it only when row 11 is the target size and the jitter is sub-pixel (else: no jitter -> the pass is TAA only). The main
  units' NGX features get `MVJittered` while held (`DlaaFrameParams::mvJittered`, a creation flag: recreated once at a change): the
  per-draw MVPs the mod reprojects with carry the game's projection jitter. **Evidence status:** the three TAA captures were deleted
  after their text dumps were made, so the G-buffer VS matrices of a TAA frame could not be checked; the dumps only show that the
  resolve's own reprojection matrix (cb0[0..3]) does NOT carry cb0[8].xy (its column-2 x term is 0 in all 3 frames while cb0[8].x is
  -5e-05 / +7e-05 / +1e-05) -- the resolve applies the jitter separately, which says nothing about the G-buffer MVPs. Hence
  `game_taa_mvjit` (startup only): -1 auto = on unless the game's held world-pass viewports have a fractional origin (= viewport
  jitter: clean MVPs), 0 / 1 forced; the verdict and its counts are logged (`NGX MVJittered ON / OFF (game_taa_mvjit auto)`).
- **Per pass, at its tonemap** (`TaaOnTonemap`, before the game's tonemap draw; `GameTaa::Decide`):
  - `kActHdr` (flat DLAA, the stage logic wanted the pre-tonemap HDR unit -- `PreTonemapPoint` defers its run in a held pass):
    `PreTonemapRun` (split out of `PreTonemapPoint`) on the raw scene with `SceneDlaa::SetCompositeOut` (no copy-back), then
    `SceneDlaa::CompositeInto` the tonemap's INPUT (own RTV; RTs / DSV / PS SRV 0..7 saved and put back): `lerp(TAA, mod, 1 - share)`
    in linear HDR, or the split. The resolve's outputs / history are never written (pure TAA history). The blit does nothing (`pre 1`).
  - `kActLdr` (DLSS upscaling, VR, the post-tonemap stage): the game's tonemap draw is re-issued once with t0 = the raw scene into a
    mod texture of the tonemap target's shape (`TaaReissueTonemap`, 2 textures ping-pong); at the blit the unit runs on THAT and
    composites over the game's own blit (the TAA picture, stretched when upscaling) -- `SetCompositeOut` for native size (the
    upscale composite as before for DLSS), alpha x the mod's share, or the split (`kCompositePs` Params[3]). No RCAS border blend /
    outside AA in that mode (outside the DLAA rect the game's TAA picture stays). The game's own draws into the tonemap target after
    the tonemap and before the blit (frame15407: 2 x DrawIndexed, PS 674, no texture inputs -- not present in the r_aa 0 capture
    `ats_roof_flicker_frame5519`, `captures/taa_2026-10-30/raa0_ats_frame5519.post_tonemap.txt`) are REPLAYED into the mod texture
    (`TaaPostAfterDraw`, after each game Draw / DrawIndexed from the tonemap to the next blit: RT0 swapped, a read of the tonemap
    target swapped for the mod texture), so the composite does not cover them. Raw-scene / mod-texture SRVs are cached (per texture).
  - `kActTaaOnly` (a FALLBACK: a held pass the mix cannot take: no resolve in the pass, no jitter copy, no raw scene, a failed /
    deferred run, no 8-bit tonemap at all -- Windows HDR output, logged): the mod's main-scene DLAA / DLSS is skipped for the pass (MV
    history kept rolling). Never DLAA on the TAA'd frame.
  - A held pass that had its blit without a resolve releases the hold at the next pass (the game's AA switched off: no ~30 passes
    without any AA).
- **Logs.** `game TAA (phase 82): mode=... | TAA resolve DETECTED / not seen | jitter: ... | path: ...` once per change (mode,
  detection, share, path, fallback reason); `the TAA resolve reads cb0 = buffer ...` when it learns the buffer (says if the Unmap hook
  is missing); a WARN once at `game_taa = 0` with a running TAA; at log level 4 a stats line every 1800 Presents (passes per path,
  jitter misses, copies by kind). The menu's Game TAA row says whether the game's TAA runs now.
- **Round 3 (game test 2, d4b0b4e, ATS flat 4K, split): 479 of 594 passes fell back to the game's TAA, no split line seen.** Cause:
  the composite needs an SRV of the unit's result, and `SceneDlaa` made `m_outSrv` / `m_sharpSrv` ONLY for upscaling units -- a
  native-size unit with `SetCompositeOut` evaluated (the log: `first DLAA evaluate OK BEFORE THE TONEMAP`, ngx 0.96 ms) but could
  never arm its composite (no `DLAA: upscale composite ready` line in the whole log): every HDR pass reported "the HDR run or its
  blend did not happen", and the re-issued-tonemap passes drew nothing. Both SRVs are made for every unit now. Also: a unit built
  while the jitter is held gets MVJittered at its creation (`DlaaProcessor::PresetMvJittered`; the log had create-then-recreate for
  each colour set); the jitter-copy window is the RANGE of the offsets in recent use + 64 KB each side (max 1.5 MB, re-measured every
  900 reads; the offsets jumped 12 KB -> 186 KB -> 327 KB -> 368 KB in the first frames); per-reason fallback counters
  (`fallbacks by reason`) and the stats every 600 Presents at log level 4. The stage hysteresis (post-tonemap -> pre-tonemap after 60
  passes) is the one path change seen at the start, not a per-pass flap.
- **Split line (round 3, user request):** an opaque RED vertical line of `GameTaa::SplitLineWidth` px (2 px per 1080 px of height:
  4 px at 4K) at `game_taa_split` %, with the labels, drawn EVERY frame while `game_taa = 2` right after the game's blit of the main
  scene (`TaaDrawSplitOverlay` -> `SceneDlaa::DrawSplitOverlay`: the blit's output rect -- output resolution with DLSS, each eye's
  picture in VR, independent of the DLAA area), also when the pass fell back (the mod's label then reads "DLAA (OFF)" / "DLSS (OFF)";
  "TAA (OFF)" when the game's TAA is not running). The composite itself only cuts at the line.
- **Split compares (round 3, `game_taa_pair`, menu row, saved, live only in split):** 0 DLAA | TAA (default), 1 Mix | TAA, 2 DLAA | Mix
  -- the left side is the first. Mix = the mod's result blended with the game's TAA at `game_taa_mix` (the share row is live in mix
  and in a split with a Mix side, `GameTaa::ShareUsed`). The composite gets the mod's share left (`Params[3].x`) and right
  (`Params[3].z`) of the line (`GameTaa::MixOf(mode, mix, pair)`); the labels name each side ("DLAA" / "DLSS", "TAA", "MIX 50%", each
  " (OFF)" when that side's input is missing this pass; `GameTaa::SideLabel` / `PairSides`; the font has D L A S T O F M I X ( ) % 0-9).
- **VR game test (ATS, 5512x5848 per eye, dlaa_area 50): the mix ran 4784 of 4802 passes, but two bugs.** (1) Two red lines: the line
  was at the same % of each eye's PICTURE, and the eyes' optical centres are uv 0.379 / 0.621 -- a different view angle per eye, seen
  double. The split (line AND the composite's cut) is now at the same offset from each eye's optical centre, `GameTaa::SplitXc`
  (x0 + width * (cu + (pct - 50) / 100), clamped; flat cu = 0.5 = as before); the line is capped at 6 px (11 px at 5848 px before).
  (2) A darker square on one eye (inside its DLAA rect): not found for certain from the code and the log. Fixed on suspicion: a tonemap
  drawn in MORE than one draw had only its first draw re-issued (the rest of the mod's texture stayed unwritten = dark inside the rect
  after the 70 % composite) and the further draw also ended the post-tonemap replays -- each further tonemap draw of the same pass is
  now re-issued into the same texture (`TaaReissueTonemap(..., again)`, logged once). New diagnostics: `tonemap re-issue ... viewport
  / scissor ... PARTIAL` (a partial tonemap draw) and per eye `eye N composite at RT ... rect ... unit centre uv ... DLAA input fmt ...
  blit SRV0 view fmt ... sRGB decode` (on every rect change). Checked and ruled out from the code: the composite rect follows the unit's
  rect every Run (`m_oxc` = the optical-centred crop); the two re-issued tonemap textures alternate per pass and the log shows each
  eye's tonemap -> blit in order; both have the same format, and both eyes' blits decode sRGB.
- **VR game test 2 (b7081e4): the darker square stayed -- eye 0 only, exactly the DLAA rect, only on the Mix side.** The recording
  shows the inside darker by ~0.66-0.70 in sRGB while a white cloud stays white (a tone change, not a shift / ghost). The log shows
  the order of a VR frame: pass 0's tonemap, pass 1's tonemap, then both blits (`tonemap re-issue pass s=10 / s=11` at the same time).
  The post-tonemap replay (`TaaPost`) was ONE armed target and each new tonemap re-armed it: eye 0's post-tonemap draws (the 84-index
  DrawIndexed into the tonemap target) came after eye 1's tonemap and were never replayed into eye 0's re-issued texture -- eye 0's
  mod picture missed them, eye 1's had them. In flat (one tonemap per frame) this never happened. Now one entry per tonemap target
  (`TaaPost::e[2]`), each armed from its own tonemap until the blit that reads that target (`Disarm(srcPtr)`). One-shot check per
  eye: `game TAA (phase 82) probe eye N` -- the mean colour of 32 x 32 px at the DLAA rect centre in the re-issued tonemap, the game's
  TAA picture, the DLAA input, the NGX output and the composite source (staging copies after 240 such blits, read without waiting);
  all should be about equal.
- **VR game test 3 (57882fb): the cause of the dark square.** The probe (log at 21:16:44): eye 0's re-issued tonemap 38.0 / 45.5 /
  55.0 vs the game's TAA picture 109.4 / 133.8 / 168.2 at the same spot, the DLAA input / NGX output / composite source equal to the
  re-issued value; eye 1 all ~109 / 134 / 168. So the re-issued tonemap of eye 0 was already dark: its RAW scene (the compress pass's
  t0) was no longer raw at the tonemap -- the game reuses its pooled scene-size RGBA16F targets, and in VR the one eye 0's compress
  read is bound again as a render target before eye 0's tonemap (a compressed-range picture of the same eye: tonemapped as linear =
  midtones ~0.34 x, highlights near white). Fix (`TaaKeepRawOnBind`, from `hkOMSetRenderTargets` and `hkClearRTV`): when the game
  binds / clears an outstanding held pass's raw scene before that pass's tonemap, the raw is copied first into a kept texture (2) and
  the pass reads the copy (logged, first 4). (The 57882fb premise -- both tonemaps before the blits -- was wrong: the log has tonemap0
  -> blit0 -> tonemap1 -> blit1; the per-target replay change is harmless.) The mod's own binds in the re-issue / replay now run
  inside its re-entrancy guard. A compute shader writing the raw through a UAV is not watched (not seen so far).
- **Not verified in game yet / limits.** Whether SCS TAA runs in VR (if not: VR stays exactly mode 0). Whether the constants come
  through the window copy for every frame (round 2; a window miss grows it and is logged). The
  jitter sign (cb0[8].xy taken as the geometry shift). MVJittered (see above). Mirrors keep the mod's own mirror jitter (if the game
  also jitters the mirror projection, they double-jitter). What the 2 post-tonemap PS 674 draws are (the TAA capture is gone; replayed
  either way).
  `tests/game_taa_test.cpp` (CI) covers the pure logic; the settings round-trip test checks the two rows against `g_gameTaa`.

### Phase 83: the game's in-game VR UI placement, live from the menu (group "In-game UI" (VR), `src/vr_ui.h`; delivery replaced in phase 85)

- **What.** The game places its VR UI with console variables: `r_manual_stereo_ui_<y x dist pitch yaw fov radius>_game` while
  driving and the same without `_game` on the menu screens (config.cfg; `uset r_manual_stereo_ui_y_game "-0.4"` in the console moves
  the HUD at once -- user test, ATS). The group's rows: Layout (driving / menus, session only), Height, Side, Distance, Tilt, Turn,
  Size, Curve (steps 0.05 / 0.05 / 0.1 / 0.05 / 0.05 / 1 / 0.5) and "Reset to config.cfg" (Right). VR only (hidden / greyed flat).
- **Values.** Read from `Documents\<game>\config.cfg` (`Lang::ReadGameConfig`, the folder by the exe name) at the first use and at
  every menu open (only the values not changed this session). Never written to config.cfg (the game saves its own cvars at exit)
  or to dlaa.ini. Needs the console: config.cfg `g_developer "1"` and `g_console "1"` (`VrUi::ConsoleEnabled`); else the rows are
  greyed and their description says how to enable it. Startup INFO line: what was read.
- **How a change reaches the game.** The mod TYPES the console command. `VrUi::Debounce`: a changed value is sent once it stayed
  0.4 s, one command per changed cvar, nothing when it went back to the game's value. `VrUiTick` (once per Present, render thread)
  starts a batch only when the player typed nothing that reached the game for 2 s (`KeySwallow::LastUserKeyMs`: DirectInput key
  presses and key / char window messages the menu did not hide -- console or chat in use) and never in Hotkeys-page bind mode.
  `VrUi::KeyPlan`: console key (DIK_GRAVE) down / 50 ms / up, 150 ms, the text, Enter down / 50 ms / up, 100 ms per command, console
  key again. Delivery (`dinput_wrap.cpp`, `dlaa.ini vr_ui_keys`, startup only): 0 (default) = the console key and Enter as
  DirectInput events on the game's keyboard device (the key's state byte reads pressed in GetDeviceState while held + one buffered
  entry appended to the game's GetDeviceData, queued in order, PEEK-safe), the text as WM_CHAR posted to the game window, Enter also
  as WM_KEYDOWN / WM_CHAR '\r' / WM_KEYUP; 1 = window messages only; 2 = DirectInput only (letters as US-layout scan codes). The
  mod's posted messages carry scan code 0: the menu's key filter and the player-typing watch pass / ignore them; the menu hides only
  its own 5 inputs, so the console key, Enter and the text reach the game while the menu is open. One INFO line per sent command.
- **Risks / not verified in game.** Whether SCS's console takes the toggle / Enter from DirectInput and the text from WM_CHAR (the
  three `vr_ui_keys` modes are there to find out); a console the player left open would be closed by the toggle; the menu-screen
  cvars may only apply on the menu screens. `tests/vr_ui_test.cpp` (CI): parsing, steps, debounce / queue, the keystroke plan.

### Phase 84: menu regroup -- most-used first, rows of the other mode hidden

- **Layout** (`enum MenuRowId`, `kMenuGroups`, `kMenuDesc` reordered by a script, the contiguity `static_assert` regenerated): top
  Mode / Profile / Model; Picture (sharpen strength / width, texture / cut-out sharpness, see-through depth, light glow fix, DLAA area);
  Motion and mirrors (part motion, mirror DLAA, mirrors in turns); Frame rate (was "Frame rate and CPU": CPU tuning, FPS cap, Reflex,
  VR FPS cap); VR performance (Turbo, the Foveated rows, hidden area mask, OFXR Bridge, VectorXR); In-game UI (VR) (phase 83); the
  `FPS counter` row + its group (was "FPS counter settings"; flat / both rows first, then the VR ones); Menu panel (was "Panel
  settings"); Compare and test (new `MR_CMPGRP`: "DLAA off to compare (not saved)" = the old DLAA on / off row, Game TAA + share +
  split position + split compares, the three thin-wire switches, DLAA before tonemap); Logging, Language, Hotkeys, Save, Reset, Close.
  The DLSS upscale row (`MR_UPSCALE`) and its group "Upscaling and VR" are gone: the Mode row cycles off / DLAA / DLSS on the same
  `g_dlssUpscale`; its hotkey and `dlss_upscale` stay. No dlaa.ini key changed.
- **Visibility:** `MenuRowMode(id)` (Both / Flat / VR) in `MenuRowVisible`: rows of the other mode (by `MenuVr()`, so the VR main
  menu / preview counts as VR) are hidden; a group header whose rows are all hidden is hidden; grey keeps its "not applicable right
  now" meaning. `dlaa.ini menu_show_all = 1` (startup only) shows everything, greyed as before (the settings round-trip test boots
  with it). After a flat <-> VR flip a hidden selection steps to the next visible row (`MenuBuildPanel`).
- **Tests:** settings round-trip (show-all, the header list, no DLSS upscale row), `tests/menu_shot.cpp` (the VR layout).

### Phase 85: fix round after the VR test of 287b6f3 and two audits (Opus + Fable)

- **In-game UI typing never reached the game.** ATS binds the console on `sys.keyboard` (controls.sii: raw input / window
  messages; only joysticks are DirectInput) and game.log.txt had no `r_manual_stereo_ui_*` line, so none of phase 83's 15 "sent"
  commands ran. The default delivery (`vr_ui_keys` renumbered, `VrUi::kKeys*`) is now **SendInput**: 0 = console key (0x29) and
  Enter (0x1C) by `KEYEVENTF_SCANCODE`, the text as `KEYEVENTF_UNICODE` (VK_PACKET -> WM_CHAR); 1 = also the text by scan code on the
  game thread's layout (`VkKeyScanExW` + `MapVirtualKeyExW`, Shift / Ctrl / Alt as the layout needs; a character without a key falls
  back to Unicode); 2 / 3 / 4 = the phase 83 mix / window messages / DirectInput. Every step (and the batch start) waits for
  `GetForegroundWindow() == GetAncestor(game window, GA_ROOT)` (`KeySwallow::GameHasFocus`); while it waits the row says "click the
  game window" and one INFO line is logged. The mod's events carry `dwExtraInfo = 'DLAA'` (`KeySwallow::kInjectMark`): the window
  procedure (`GetMessageExtraInfo`, plus VK_PACKET and a 250 ms self-typing window for the TranslateMessage WM_CHAR), WM_INPUT
  (`RAWKEYBOARD.ExtraInformation`) and the DirectInput tap (the self-typing window: DirectInput has no extra info) neither stamp
  `LastUserKeyMs` nor hide them. WM_INPUT keyboard make events of the PLAYER now stamp it too (a game that reads raw input only).
  Injected DirectInput entries carry a timestamp and are dropped after 300 ms unread; `ClearInjected` empties the queue and the held
  keys at every batch end. **Confirmation:** the log size is taken at the batch start; after the last key `VrUiCheckConfirm` reads
  what game.log.txt grew by (every 200 ms, up to 2 s, 256 KB) and looks for the exact command (`VrUi::Echoed`): INFO "CONFIRMED ...
  N ms after the batch's last key" or WARN "NOT confirmed after 2 s" (the row then says the log did not confirm). The echo of a
  TYPED command is assumed to look like the config.cfg exec lines (`<time> : uset <var> "<value>"`); not verified yet -- if every
  command is "NOT confirmed" while the HUD moves, the echo differs (log it and adapt `Echoed`). Not done: reading the console key
  from controls.sii (scan 0x29 = the key under Esc is assumed).
- **Jitter misses in VR.** `GameTaa::CbShadow`: six 2 MB rings rotate in VR but `kBufs` was 4 (the LRU evicted each ring before it
  came round), and the copy window was one min..max range of every offset centred on the last one -- the two eyes sit at both ends of
  the ring, so one eye missed in bursts. Now: watch by SHAPE (`g_taaCbShape` = the resolve buffer's ByteWidth; a DISCARD Map of a
  DYNAMIC constant buffer of that width is watched from that first Map, with a per-thread cache of resources known not to match;
  kBufs 12), the copy = merged CLUSTERS of the last 32 offsets (+ 256 + 32 KB each side, circular mod ByteWidth, newest first up to
  1 MB, at most 8 segments) per upload -- ~2 x 64 KB instead of up to 1.5 MB of write-combined reads. A miss no longer falls back to
  the game's TAA: the same Present's other eye's jitter (when the VR pairs read so far agree; a disagreement is logged and disables
  this) else the last jitter read; counted in the stats line ("jitter reused ... other eye / last", "VR pairs same / different").
  The TaaNote 60-line cap is per reason.
- **Model row flicker.** `MainDlaaRuns()` used the LAST pass's verdict, so one fallback pass greyed the DLAA quality rows for a
  frame and rebuilt the panel texture. Now greyed only after 30 Presents without a pass that ran the mod (`g_taaLastModRanFrame`:
  a mix / split pass, or an unheld pass); the Game TAA row's sentence uses the same hold.
- **Menu.** A row hidden by the MODE inside an open group now moves the selection (only a row hidden by its collapsed group keeps it);
  "closed (N)" counts the rows of the current mode. Titles lose "(VR)" / "(flat)" / "VR " where the group / mode says it (DLAA area,
  DLAA before tonemap, Turbo mode, Hidden area mask, Reflex, FPS cap x2, Panel lock / depth / faces you, FPS distance; groups
  Performance, In-game UI); the panel title line ends in "VR settings" / "Flat settings" ("all settings (flat and VR)" with
  `menu_show_all = 1`, which keeps the old titles: `MenuGroupDef::titleAll`). The FPS counter / Menu panel group rows now use the
  table titles (they still built "FPS counter settings" / "Panel settings"). With the game's console off the In-game UI group header
  is greyed and does not open (Right beeps; not force-closed with `menu_show_all`). 17 new texts, AI drafts in all 41 languages.
- **Tests:** game_taa_test (rotation watched by shape: 1 miss instead of 3; VR: 6 rings, eyes at both ends, 240 frames = misses only
  in frame 0, 2 clusters, < 200 KB per upload; circular end; 12 watched + LRU), vr_ui_test (modes, clamp, `Echoed`), settings
  round-trip `MenuRules` (closed (N) per mode, the title label, no mode words in shown titles, the mode-hidden selection, the
  console-locked group). The save set is unchanged (settings_check: Save writes 72 keys, Reset removes 73).

### Phase 86: the Game TAA row switches the game's Anti-aliasing

- **What.** A Game TAA row change (`StepGameTaa`) asks for the game's `r_aa` of the new mode (`VrUi::RaaFor`: off -> `0`, mix /
  split -> `5` = TAA, as captured; the game's TAA tuning / sharpening cvars are not touched). `VrUiTick` types it with the phase 85
  delivery (SendInput, focus gate, `dwExtraInfo` mark, game.log.txt confirmation) in the same console batch as any In-game UI command,
  debounced like them (400 ms stable: off -> mix -> split in a row types once), in FLAT and VR (the In-game UI rows stay VR-only),
  only with the console on (`g_developer` / `g_console`; off = the row works as before, its line says to turn the console on), only
  when `VrUi::RaaDecide` says the game's value differs: `g_raaKnown` = config.cfg `r_aa` (`VrUi::RaaFromCfg`, at start / menu open
  until the mod typed one), then the value the mod typed. Never at startup by itself; Reset to defaults asks for it (game_taa 0 ->
  `r_aa "0"`) only if the mod typed `r_aa` this session. `r_aa` is never written to dlaa.ini.
- **Status / log.** The Game TAA row's line ends in "Game AA: TAA / off / unknown / other" + "switching..." / "waiting: click the
  game window" / "switch confirmed" / "switch NOT confirmed (see the log)". INFO lines "Game AA (phase 86): typing ...", "... CONFIRMED
  by game.log.txt", "... NOT confirmed after 2 s".
- **Not verified in game:** whether the game applies `r_aa` live from the console (assumed: the user's capture switched it);
  the echo format assumption of phase 85 applies here too.
- **Translations:** from now on new / changed menu texts go into `lang/template.pot` only (English fallback); the .po files are
  translated once before a release.
- **Tests:** vr_ui_test `TestRaa` (row -> command or nothing, console off -> nothing, unchanged -> nothing, config.cfg parse);
  settings round-trip: a Game TAA row change requests r_aa, Save writes `game_taa` but never `r_aa`.

### Phase 87: plain-language menu, AMD cache cores row, no greyed rows

- **Row titles** (text only, dlaa.ini keys unchanged): Quality preset, Sharpness size, Leaves and fences sharpness, Track moving
  parts, Smooth mirrors, Mirrors take turns (faster), Glass and fence fix, Light trail fix, Wire fix: motion / depth, Thicker wires
  (test), Run DLAA earlier (test), Game TAA amount, Split line position, Split: left | right, Foveated: lighting too, Skip hidden
  edges, Low delay (Reflex), Log detail. `kMenuDesc` help lines rewritten without jargon (history, motion vectors, tonemap,
  reprojection, GPU queue ...). Not renamed: the Hotkeys page's action labels and feature_check.py's report labels (they match log
  lines / name features, not rows). Strings English only (template.pot), per the translate-before-release rule.
- **CPU tuning** help line says which part works where: prefer fast cores = Intel P-core / E-core CPUs only; priority + no Windows
  power saving = every CPU.
- **AMD cache cores (X3D)** (`MR_CPUPIN`, Frame rate group after CPU tuning, both modes): `cpu_cache_pin` LIVE. `cpu_pin.h`:
  `Detect()` (topology once, cached: the V-Cache mask or why not; < 4 logical processors = not supported), `Supported()`,
  `Apply(on)` narrows the process affinity to the biggest L3 and remembers the one before; `Apply(off)` restores it (only if the
  mod narrowed it). SetProcessAffinityMask is safe at any time (threads move at their next scheduling). Startup still calls Apply
  before `CpuTuning::Start`, so cpu_pcore still defers to a narrowed affinity; a LIVE pin after start does not re-run cpu_pcore's
  decision, which only matters on a CPU with two efficiency classes -- an X3D part reports one. Saved once explicit
  (`g_cpuPinExplicit`, also set by LoadConfig), Reset removes it and restores the affinity. settings_check: Save 73 keys, Reset 74.
  kMaxRows 88 vs 80 rows; the VR overlay image size cap (287b6f3) depends on kMaxRows, unchanged.
- **No greyed rows** (user amendment): `g_menuHide[]` = the panel's grey flags at the end of each MenuBuildPanel (unless
  `menu_show_all`); `MenuRowForMode` returns false for a hidden row, so the group header hiding, the selection step, "closed (N)"
  and the compaction all follow (a hidden header also hides its rows). The rules read settings / slow state (the DLAA quality rows
  use MainDlaaRuns' 30-Present hold), so rows do not pop per frame; the state lags one panel build. OFXR / VectorXR rows now count
  as greyed when not present. Kept visible on purpose: `Panel depth` and `Panel faces you` (both also work on the in-picture
  fallback without the VR layer); only `Panel lock` needs the layer. Hidden rows are still saved / loaded (by globals).
- **Tests:** settings round-trip `MenuRules`: no greyed row is shown, every row greyed with show-all is hidden without it, "closed
  (N)" = the shown rows, a row hidden by its rule while selected moves the selection (Sharpen strength 0), the console-off In-game UI
  group is hidden; gates for the new row (value = cpu_cache_pin, grey = !Supported). menu_shot leaves greyed table rows out.


Capture a frame of the unmodified game to learn empirically: which pass writes
the final HDR color, where the depth buffer is, and where the scene is blitted to
the screen / eye texture. Identify buffers by **format/size/usage**, not draw-call index, so the
injector survives game updates that break index-based hooks.

---

## Risks / notes

- **No anti-cheat** in ETS2/ATS single-player → DLL injection is safe. Convoy
  multiplayer / TruckersMP have their own rules — check before using online.
- **NVIDIA redistributables** (`nvngx_dlss.dll`, Streamline `sl.*.dll`) have their
  own license — fetch at build time, don't commit them (see `.gitignore` and `THIRD_PARTY.md`).
- DLAA requires an **RTX** GPU.
- Present is hooked with MinHook trampolines (inline detour on dxgi's Present),
  not the shared swapchain vtable: the Steam overlay (`gameoverlayrenderer64.dll`,
  always injected by Steam) detours dxgi Present and calls back through the
  vtable, which made a vtable hook recurse forever. A thread-local depth guard
  remains as a safety net.

### Phase 89: steady edge (removed)

- A post-DLSS anti-ghost clip (`steady_edge`, a YCoCg variance box of the input 3x3, + an edge history) was tried on 2026-10-31
  and removed the same day: in game it added flicker; DLAA alone looked best. Old `steady_edge*` dlaa.ini lines are ignored.

### Phase 89b-d: the one-press bug report (Insert twice, menu group "Bug report")

- **What** (`src/bug_report.h`: CRC-32, stored ZIP writer, privacy scrubber, capture plan, rewind length, keep-N pruning, double
  press; `inject.cpp` namespaces `Cap` / `Rewind`, `CaptureRequest` / `CaptureEnd` / `CaptureAtPresent`, the shimmer branch of
  `SelfTestStep`): the phase 71 shimmer capture becomes a bug report. `key_shimmer_capture` needs TWO presses within 1 s (the
  first arms, one short beep); the menu's `Capture now` row closes the menu and captures at once.
- **Sets** (`BugReport::Plan`, eye 0 / main view, consecutive frames, PNG via WIC on the writer thread, cropped to the DLAA area
  rect when the picture is bigger; `full_on_0.png` once uncropped; flat: `final_<set>_0.png` = the presented back buffer):
  Quick (`capture_mode 1`) = `on` (8, no settle: the player's own picture) + `off` (2 + 4). Full (`2`) = `on` with the planes
  (`color_in`, `ngx_out`, `mv` colour view made from the RG16F MVs, `depth`, + `mv_0.bin` / `depth_0.bin` raw: uint32 'RAW1', w,
  h, comps, float32), `mvview` (Ctrl+F6), `partsoff` (ToggleDrawIds,
  quiet), `mvoff`, `jitonly`, `off`. 124 frames incl. settles (Quick: 14).
- **Restore**: `Cap::ApplyBase` puts every switch back before each set and at the end; `CaptureEnd` also restores the log level
  (raised to debug for the capture) and the jitter sign; the watchdog (`CaptureAtPresent`: no eye-0 blit for 120 Presents) stops
  the capture early with the same restore. Requests while one runs / is being written are refused (low beep).
- **Rewind** (phase 79 ring, now PNG): length `rewind_secs` (0 / 0.5 / 1 / 2 / 3 s at the headset rate, flat: the measured
  Present rate; -1 = unset: `rewind_frames`), LIVE (a change releases the ring at the next Record, never while draining).
  Diag planes for the last `rewind_diag_frames` (default 8): copies of eye 0's colorIn / MV / depth (the unit's own crop-size
  textures), only for frames whose Run really happened (`SceneDlaa::Frames` changed). GpuPerf section `rewind`; real VRAM in
  `Rewind::g_vramBytes` (the menu's cost column). Default stays OFF (Fable design): estimate VR 2761 x 2928, 72 Hz, 0.5 s = 36 x
  32 MB = 1.15 GB + 8 x 72 MB diag = 0.58 GB and ~0.2 - 0.4 ms of copies per frame -- over the 600 MB / 0.1 ms bar.
- **Finish job** (writer thread, after every frame job): `sysinfo.txt` (render-thread part at the key + versions, OpenXR
  ActiveRuntime, modules outside the Windows folder, config.cfg `uset r_*` / `g_vr*` lines, active dlaa.ini lines without
  `fps_profile`), `README.txt`, copies of `dlaa_inject.log` (last 48 MB), `dlaa.ini` (without `fps_profile`), the last 2000 lines
  of `game.log.txt`, `info.txt` -- all through `BugReport::MakeScrubber` (USERPROFILE, the user name as a path component, the Steam
  library root) -- then `shimmer_<time>.zip` (stored), `capture_keep` pruning, "capture ready: <zip>" + two beeps.
- **Menu** group `Bug report` (`MR_BUGGRP` after Compare and test, kMaxRows 88 -> 96): Send everything (`report_all`: forces
  debug / 2 s / Full LIVE via `CaptureModeNow` / `RewindSecsNow`, saves only itself; Save writes the pre-forcing log level),
  Log detail (moved here; locked while Send everything is on), Rewind before key, Capture includes (hidden without DLAA),
  Capture key (Right = Hotkeys page line), Keep captures, Capture now (status). Cost sentences estimate VRAM / seconds / MB.
- **Not done**: the Ctrl+F10 snapshot is not triggered (the Full planes are the same data); the GPU timer / CPU profiler figures
  are only in the copied log, not summarised in sysinfo.txt. **Not tested in game.**
- **Test** `tests/bug_report_test.cpp` (CI): zip read back byte by byte, scrubber (three path spellings), plan, pruning, guard.

### Phase 89e: the capture after the first in-game test (ATS flat 4K, 2026-10-31)

- **Found** (two Full captures, `shimmer_20261031_201805` / `_201905`): one writer thread encoded a 4K PNG in ~0.5 s, the 538 MB
  queue cap was hit at once, 600 frames were skipped and the capture STOPPED EARLY at set 7 / 9 both times -- DLAA off was never
  saved. Zips 1.3 GB (80 rewind frames at 4K, ~8.7 MB per PNG). HDR planes pale (no exposure), the MV picture one flat colour
  (/16 far too small). The menu closed at Capture now and never came back; nothing showed progress.
- **Writers**: a pool of min(4, max(1, cores / 4)) below-normal threads; HOLD during the sets (pixels only read back into RAM, cap
  1 GB), released at CaptureEnd; the finish job waits until it is the last (WaitAlone). PNG filter "Sub" (WIC FilterOption).
- **Order**: on, off, then mvview / partsoff / mvoff / jitonly (BugReport::Plan; 58 frames incl. settles in Full, 12 in Quick).
- **Size**: every saved picture is the centre of the picture (or of the DLAA area rect) at most 1920 x 1080 flat / 1440 x 1440
  VR (CentreCrop; the planes DLSS got: their centre, NGX output the same scene part via ScaleBox) + `full_on_0.png` once. The
  Phase 89f: CropMax = no limit and no DLAA-area cut -- the 4K centre crop cut the gantry sign and missed the side signs
  (user test 2026-10-31), so every picture is whole again (zip ~4x). The rewind drains AFTER the sets and saves the last 12 frames + 12 spread over the rest (RewindPick); `rewind_diag_frames` 8 -> 4;
  the raw .bin pair once (from the rewind planes when there are any).
- **Pictures**: HDR planes auto-exposed (log-average luma -> 0.18, AutoExposure), MVs auto-ranged (99th percentile, MvScale99);
  each factor goes into info.txt ("how the pictures were made viewable").
- **Status box** (`TuningMenu::DrawStatus`, the fps box's look, 300 ref px, white): "capturing i / n: <set>", "writing files a / b",
  "making the zip p %", "done (N MB)" for 6 s, "FAILED: <why>" for 10 s. Flat: over the presented picture, but not on the Present
  whose back buffer the capture saves (final_*.png); VR: into each eye picture after the blit (the capture reads its frames AT the
  blit, so the box is never in one). Started from the menu: the menu opens again on the Capture now row when the sets end.
- **Estimate** (not measured in game yet; PNG ~1.1 B/px from the 4K captures): flat 4K Full + 2 s rewind ~ 200 MB zip (rewind 24 x
  ~2.5 MB, planes 4 x ~5 MB + raw 25 MB, sets 21 x ~2.5 MB, full picture 9 MB, final 2 x 2.5 MB, planes of the sets 3 x ~7 MB);
  Quick without rewind ~ 40 MB. Capture window Full ~0.8 s of frames at 70 fps + the read-back syncs; encoding ~2 - 4 s on 4 threads.
- **Removed** with it: the steady-edge filter (phase 89) and its capture sets.

### Phase 89g: the capture in GitHub-sized parts

- GitHub issue attachments take at most 25 MB per file (many per comment; .zip yes, .001 no). FinishJob now writes INDEPENDENT
  stored zips `shimmer_<time>_part01.zip`, `_part02.zip` ... of at most 24 MB each (always `_partNN`, also for one part); every
  part opens alone. `BugReport::PackParts`: priority order (text files, on_0 / off_0, the rest of on / off / final / full, rewind
  newest first, rw_* planes, the other sets, .bin last), first fit by size. A file bigger than one part is CUT into
  `name.part01`, `name.part02` ... (its own entries; README.txt: `copy /b name.part01 + name.part02 name`) -- no deflate in the
  project (no zlib / miniz), and downscaling would lose the raw data. FitsZip32 per part; a failed part is deleted.
- `capture_keep`: a capture = its folder + every `_partNN.zip` (`CaptureStem`). Status box / menu row / log: "N parts, X MB".
- Test (bug_report_test): parts <= 24 MB, every byte in exactly one piece, part 1 = the text files then off_0 / on_0, a 66 MB
  .bin -> 3 pieces, the pieces written with a 100 KB limit and read back byte-exact, pruning with part zips.

### Phase 90: VR test fixes (2026-11-01) and Mix on the Mode row

- **Bug report status box in VR**: `MenuDrawVrOn` returned right after `FpsCabDraw` (fps box attached to the cab,
  `fps_vr_lock = 2`), so the status box was never drawn. It is now a lambda (`drawCapStatus`) called on both paths.
- **In-game UI tilt / turn**: the game's `r_manual_stereo_ui_pitch[_game]` / `_yaw[_game]` are DEGREES. The rows stepped
  0.05 up to +-1.6 (under 2 degrees: nothing visible). Now step 5, pitch -90..90, yaw -180..180 (`VrUi::kFields`).
- **FPS graph**: no dark background (the game shows through); the target line is white with a dark edge above and below.
- **Mix on the Mode row** (user request): `CycleMode` (Mode row and `End`) walks off -> DLAA -> DLSS -> Mix (TAA + DLAA) ->
  Mix (TAA + DLSS) -> off. Mix = `game_taa 1` on top of `mode` 1 / 2; into / out of Mix writes `game_taa` + `game_taa_ver`
  at once (like `mode`) and asks for the game's `r_aa` (phase 86). `MR_TAAMIX` ("Mix amount", value "N % TAA") moved under
  Mode; the Compare and test row `MR_GAMETAA` is now "Split with game TAA" (off / on; Right replaces Mix, Left only turns the
  split off). The Mode row shows the Game TAA status sentence while Mix is on. No dlaa.ini key changed.
- **review3 fixes** (Sonnet / Opus / Fable on `src` since v0.15.1): the capture writer catches a job's exception (was
  std::terminate), a failed capture no longer prunes older ones, `Crc32`'s table is a magic static, Save and Send everything
  are refused while a capture's sets run (`Cap::g_state == 1`).
- Tests: settings_roundtrip (Mode values incl. Mix, Mode -> Mix writes game_taa, split row on / off), vr_ui_test.- **Console stuck open (flat test 2026-11-01):** after `uset r_aa "5"` the game and the mod rebuild their AA (NGX features recreated,
  the rewind ring re-made) -- a 100+ ms frame took the closing console key's down AND up in one game frame, the game missed the
  toggle and the console stayed open (the next batch then toggled it the wrong way: `r_aa "0"` NOT confirmed). Every wait step of
  the key plan now lasts its ms AND at least `VrUi::kMinWaitFrames` (3) Presents.
- **Console-off hint (phase 90b, user request):** Mix and the split stay visible with the console off (they work when the player sets
  the game's Anti-aliasing to TAA by hand). When Mix / split is chosen, the game's TAA is not running and the console is off, the
  help line (Mode row in Mix, Split with game TAA row) says to set Anti-aliasing to TAA in the game's graphics settings, or to turn on
  the console (`g_developer` / `g_console` 1 in config.cfg) so the mod switches it.

### Phase 91: performance pass (status box, menu at Present, Mix tonemap scissor)

- **Status box cache per caller** (`TuningMenu::DrawStatus`, `slot` = `kStatusEyes` / `kStatusFlat`): one cache served the VR eyes
  (build scale W / 1920 x 1.1) and the desktop mirror (H / 1080 x 1.25 x 2), so with both drawing every call rebuilt it (GDI
  `RenderWidget` + texture create + upload): 1.58 ms/frame measured while the capture ran (`Cap::g_state == 3`, 6 s). Each slot
  owns its texture and pixels; `RenderWidget` paints into a caller's buffer with explicit colours and the status box passes its
  opacity to the draw, so the eyes (render thread) and the mirror (Present) no longer swap the fps box's `g_wPixels` /
  `g_wText` / `g_wLine` / `g_wOpacity` under each other.
- **Menu panel built once per Present** in VR: `MenuDrawAtPresent` reuses the panel `MenuOvPanelUpdate` built in the same
  Present on the same thread (`t_presentPanel`, cleared before `MenuOverlaySet` every Present) -- was two `MenuBuildPanel`.
- **Mix (`kActLdr`) re-issued tonemap scissored**: `TaaReissueTonemap` drew the game's tonemap over the whole eye picture, but
  only the DLAA rect of that texture is read (Run copies the rect, `SetCompositeOut` = no outside AA / no copy-back, the
  composite / split / `CompositeInto` draw the unit's rect-sized output). Now it draws inside one box = the union of the rects
  the blits will use (`SceneDlaa::CropRect`, every known optical centre + the image centre) + 64 px, via a ScissorEnable twin of
  the game's rasterizer state (phase 78's `LightFsScissorRs`); the game's state and scissor rects are restored. The kept raw
  scene (`TaaKeepRawOnBind`, a whole-resource copy of 134 MB in the VR test) copies only that box when the pass gets it. Full
  draw / copy as before at dlaa_area 100, during a capture / self-test / rewind write-out, with the MV debug view, and for one
  frame after any unit's rect moved (`SceneDlaa::RectMoves`). The blit checks that its rect lies inside the pass's box
  (`TaaScissorCovers`); if not, that pass shows the game's TAA (log "phase 91 ... not inside"). Stats in the game TAA LogDbg block.
  **91b**: ATS draws its tonemap with its own scissor on (rect = the whole target), and a review fix had made that case a full draw,
  so the first VR test logged "re-issues scissored 0". Now the game's rect 0 is intersected with the box (its own state, no twin);
  no rect / an empty intersection = the full draw.
- **CPU profiler rows** splitting "frame-work": `fw-overlay` (MenuOverlaySet), `fw-menudraw` (MenuDrawAtPresent), `fw-boundary`
  (back buffer refresh + OnPresentBoundary), `fw-ticks` (VrUiTick .. FpsProfileTick, incl. MenuKeys / FpsTick), `fw-late`
  (MenuLateAtPresent).
- **Not done**: caching the back buffer RTV in `MenuPresentTarget` -- a view kept across Presents holds a reference on the back
  buffer, and the mod has no `ResizeBuffers` hook (the game's resize would fail) nor sees the game release its swapchain (a kept
  reference keeps it alive; a new flip-model swapchain on the same window then fails). One view per Present stays.

### Phase 92: bug report capture fixes (VR test 2026-11-02)

- **Full capture stalled and stopped early**: the writers are HELD while the sets run (phase 89e), and since phase 89f every
  picture is the whole one (3448x4872 RGBA8 = 67 MB in VR). In DLAA mode the 1 GB queue cap (`Cap::kQueueCap`) filled in set 3
  of 6; `WriterBehind` then waited for writers that could not run, 600 frames (~9 s, with the `partsoff` setting live), and
  `CaptureEnd("STOPPED EARLY")` lost the last 3 sets. Now `WriterBehind` ends the hold (`Rewind::SetHold(false)`, LogDbg "the
  writers start now, during the sets"). VR re-test: both Full captures 2.0 s, 6 of 6 sets (some frames inside a set skipped).
- **Mix capture saved only the DLAA square before the mix** (`on_N` 1728x2440 = the unit's `ResultTex`). After a 90c
  `CompositeInto(ctx, tex)` the capture now saves `tex`: the whole eye picture with the mix in it. Rewind frames in Mix are still
  the square (not changed).
- **False "game's own TAA is ON while game_taa = 0" warning** right after leaving Mix: the game draws its TAA ~1 s more until the
  typed `uset r_aa "0"` lands. `TaaOnResolve` skips the warning while `RaaSwitching()` (as the menu's "switching...").

### Phase 93: performance pass (Fable audit 2026-11-09)

A Fable audit of `captures/ats_2026-11-02_1717_phase92_rc1.log` (ATS VR, 72 Hz, log level 4). Read-only / scheduling changes: the
picture is meant to stay the same (item 2 only skips pixels the headset never shows).
- **93a, DidShadow PS / OM bank (`draw_ids.h` 14., `draw_ids.cpp`, `inject.cpp`; dlaa.ini `did_shadow_ps`, default 1, startup
  only, needs `did_shadow` >= 1).** Why: ~265 ns per forward-pass entry (the `fwd-depth` CPU row) -- `FwdOnDraw` read the
  depth-stencil / blend state + the VS through the getters and every forward record (`SetCapturePs`: the forward-depth batch, the
  glow bias records, the mirror units) the PS, PS cbuffers 0..3 + windows, 16 PS SRVs and 8 PS samplers, each pointer an AddRef /
  Release. How: a second shadow bank fed by the already-hooked `PSSetShader` / `PSSetSamplers` / `OMSetBlendState` /
  `OMSetDepthStencilState` + new `PSSetConstantBuffers` (16) / `PSSetConstantBuffers1` (123) hooks, and by every direct trampoline
  call of two of them (`ShNotePsSmp`: the LOD sampler sets in `LodEnter` / `LodLeave` / `LodBindSet`; `NoteDss`: the v0.9.0
  stencil-id twins in `ObjBindForGame` / `ObjLeave` / `hkDrawIndexed`). The hooks note what was ACTUALLY bound (the LOD twins, the
  stencil twins), right after the original call. Armed only by a forward use (`FwdStates` / `CapturePsShadow` -> `ArmAndSeed(ctx,
  true)`), so the G-buffer pass's Notes stay one relaxed load; dropped with the first bank on every drop / kill / pass start /
  frame start / ClearState / ExecuteCommandList / SwapDeviceContextState / other thread / vtable change (the 6 entries joined the
  liveness targets). Exactness rules as phase 35: an output-capable PS cbuffer reads its group through the getter; the PS SRVs
  ALWAYS read the getter (the runtime's hazard tracking unbinds an SRV whose resource is bound as an output -- not tracked); the
  record AddRefs only a pointer its previous unreleased draw does not already name (`PsState::own`, `OwnAllPs` before a partial
  release, `ReleasePs` honours it). `FwdStates` hands BORROWED pointers (the binding holds them while the draw hook runs;
  `FwdDrawStates::borrowed` releases nothing, `BiasOnDraw` takes them as before). The replay's per-draw `PSSetConstantBuffers1`
  goes through its trampoline (`kRawPsCb1`, phase 58b rules: `GfxSave::Restore` puts every PS cbuffer slot back through the hook).
  `CaptureShadow`'s arm / seed code moved into `ShUsable` + `ArmAndSeed` unchanged. Verify mode (`did_shadow_verify`, 64 at log
  level 4) compares the bank too: fields ps / pscb / pssmp / dss / bs (vs in the first bank's field). Expected saving: most of
  the ~6 refcount pairs of `FwdOnDraw` + the ~13 of each PS record's shader / cbuffers / samplers (the PS SRV getter stays), on
  the order of 0.05-0.1 ms per VR frame. **Check in the VR log:** startup `did_shadow_ps=1 (phase 93)`; the "MV draw-ids" stats
  line's new `| PS/OM bank (phase 93): forward draws N/pass from it ... verify: X compared, 0 mismatching`; no `PS/OM bank
  MISMATCH` warnings; the `fwd-depth` row of `CPU prof` (was ~0.16-0.21 ms/frame). Kill switch: `did_shadow_ps = 0`.
  WARP harness: `drawid_harness.exe -1 0.1 didshadow=1 didshadowps=1 shverify=1` (new CI step) -- 2408 PS records from the bank,
  0 mismatches, MV dump byte-identical to the HEAD build's default run; `FwdStates` itself is not in the harness (no `FwdOnDraw`
  there): its verify runs in game.
- **93b, outside-AA bands clipped to the VR visibility mask (`outside_aa.h` `BuildVisRows` / `ClipBox` / `SplitClip`,
  `scene_dlaa.cpp` `SetVisibleMask` / `OaaClip`, `inject.cpp` `HmVisibleMask`).** Why: 0.207 ms per eye (GpuPerf `outside-aa`) over
  the whole picture outside the rect, lens corners included. How: per eye, the hidden triangles of its OpenXR view (`g_hm.tri`,
  phase 40, NDC from the SUBMITTED fov = the compositor's own mapping) only when phase 40's eye -> view check accepted that view's
  current mesh for this eye (`HmCheckEye`'s cached verdict) and `xr_hidden_mask` is on; no mask = no clip (the bands as before). A
  per-row CONSERVATIVE visible span (each row's centre line cut exactly against every triangle, float gaps between triangles count
  as visible, the hull of what is left, + 8 px and +- 8 rows), each band cut into 8 strips along its long side, each strip shrunk
  to the bounding box of its visible pixels (cached per unit until the bands or the mask move). Upscale path: one draw per box
  (same PS, smaller viewports). In-place path: one CS dispatch over the union box (new `Params[4].zw` = the dispatch origin; 0 =
  the old whole-image dispatch) + the copy-back of the clipped outer bands; the scratch is zeroed once at creation (hidden pixels
  the copy-back / RCAS feather can still reach hold finite values). Tests: `outside_aa_test` part C (a lens-like mesh, 4 sizes:
  every visible band pixel inside a box, boxes inside the bands, no mask = unchanged; 22-26 % of the band pixels skipped at
  257..400 px images) and B5 (WARP: the CS with an origin writes exactly the full dispatch's pixels inside its box, nothing else).
  **Check in the VR log:** `outside AA (phase 93): eye N visibility clip ready for WxH` (once per mesh / size, with its build time),
  the LogDbg `visible-area clip -- X % of the band pixels skipped` every 600 runs per eye, and the `outside-aa` figure of the
  `perf eye N` lines (was 0.207 ms).
- **93c, preview depth assembly at half rate: NOT done.** The assembled picture depth (`PvAssembleTile`, 8 tile passes, 1.02 ms
  per frame on the truck / profile screen) is THIS frame's NGX depth input and the depth the preview MVs reproject with: keeping the
  previous frame's on every second frame changes what DLSS gets (the truck turns, the head moves in VR) -- not picture-identical.
  (`A.frameMask` / `twin.valid` are also reset at every Present, so "keep the previous result" would need a validity change too.)
- **93d, profiler self-cost at log level 4.** (a) `CPU_HOOK_COUNT` (`cpu_prof.h` `HookCount`): the light state Set hooks
  (StateSet incl. the new PS cbuffer hooks, PSSetShader, PSSetSamplers, OMSetBlendState, OMSetDepthStencilState, RSSetViewports;
  ~500 game calls per VR frame) count their calls but read no clock (a timed hook = 4 TSC reads, ~30 ns). The scope keeps a ghost
  stack entry (`kGhost` bit) so hooked calls issued inside stay the mod's and a Block inside is still timed (Push charges nothing to
  a ghost; `Drv` inside one is not timed either). Their hook-body time and the game's own call now land in "outside the hooks"; the
  report prints them as `Name calls n/t`. (b) GpuPerf frame sampling: with the tuning menu closed only every 8th Present frame opens
  a query set (`GpuPerf::SetFrameEvery`, `FrameTimed`; `Sampled()` also needs a timed frame); the menu sets 1 while open (its cost
  column). Averages stay per timed pass; the `perf eye N` line says `sampled 1/8 frames`. The WARP harness keeps every frame.
  **Check:** `CPU prof` line `profiler ~x ms/frame (N timer reads/frame ...)` (was 2081 reads/frame, ~0.014 ms) and `gpu-timers`
  (was 0.015 ms/frame, 73 entries).
- **Not verified in game:** every figure above; `FwdStates`' verify; the visibility clip on the user's headset (Virtual Desktop) and
  its savings at the real mesh / 2928 px eyes; the in-place clip path (not the user's config).

### Phase 97: the new SCS water without the jitter overscan (`water_overscan_fix`, default 1, startup only)

- **Report**: issue #30 (Iceland DLC water, flat triple screen, AMD + OptiScaler) and the user's VR: ponds / sea vanish in big
  rectangular blocks that move with the jitter phase (the gravel bed shows). VR A/B: `jitter_overscan = 0` -> the water is steady.
- **Cause** (`captures/ets2_pond_water_audit.md`, RenderDoc ETS2 2026-11-11 frames 2564 / 3700): the new water keeps the bed's
  G-buffer and the water surface on a checkerboard of the same G-buffer. Its G-buffer writer (PS `c369f136-...`) discards on
  `(ftou(v5.yz / v5.x * cb0[17].xy) sum + cb0[20].x) & 1`, its forward reader (PS `185d5b7a-...`) picks the water / bed cell by the
  same parity from its own interpolant; both use the INTERPOLATED clip position x the scene size, not `SV_Position`. A W x H
  viewport shifted by |s| < 0.5 keeps that cell = the rasterised pixel; the phase-23 (W+1) x (H+1) viewport scales it by W / (W+1),
  so beyond x = (0.5 - s) W / y = (0.5 - s) H the cell is 1 px off in that axis, the parity flips where exactly ONE axis is off,
  and the reader takes the bed cell for the water cell. The model predicted all 8 VR phases of the user's capture.
- **Fix** (`src/water_ps.h`, `src/inject.cpp` block above `hkCreatePixelShader`, `ReconcileViewports`, `hkDrawIndexed`,
  `hkDrawIndexedInstanced`): every created pixel shader is classified once (`WaterPs::Classify`, a DXBC taint walk): **checker
  writer** = a `div` of an input register by a component of the same input register (perspective divide), times a cbuffer value,
  `ftou` / `ftoi`, `and ..., l(1)` of that integer, a `discard` on the parity; **checker reader** = the same parity chain and an `ld`
  whose address carries the integer pixel AND the parity; **material flag** (PS `4b5eb7ed-...`, the G-buffer draw that writes the
  water's depth + RT3 id before the writer tests GREATER_EQUAL against it) = no inputs, no resources, >= 4 outputs, only
  `mov oN, l(...)` with an integer immediate; **hash** = the three audited checksums when no structural rule matched. Resource
  fetches do not pass the address taint on (a flag bit loaded at the pixel is data, not the pixel's parity). The classified shader
  objects live in a small lock-free-read table (`g_waterPs`, 64 slots; a shader created at a released one's address replaces / clears
  its slot). A `DrawIndexed` / `DrawIndexedInstanced` of a jittered world / mirror pass (`g_jitterPass || g_mirJit`, not a preview)
  whose current PS is classified sets `g_waterNoOver` BEFORE anything records the draw: `ReconcileViewports` issues the game's
  viewport 0 + the pass's shift at the game's W x H (no overscan; TopLeft and size are the game's own, so one wide view, an offset
  viewport and the flat multi-view passes get their own). After the draw (after `FwdOnDraw` / `BiasOnDraw`): the far column / row a
  negative shift lost is re-drawn with the game's own viewport + scissor (`VpEdgeFill` = phase 78's `LightFsEdgeFill` body as a
  template; cells there are exact too), then `g_waterNoOver = false` + `ReconcileViewports` = the overscan viewport again.
- **MV replay**: `DidOnDraw` / `MirOnDraw` / `FwdOnDraw` read the viewport with `RSGetViewports` at the draw, so the draw-id replay
  (depth EQUAL) re-issues these draws with the same W x H viewport and their ids line up. The edge re-draws are not recorded (that
  1 px column / row of water gets no draw id on negative-shift frames: camera MVs there).
- **Log**: start `water overscan exempt (phase 97): water_overscan_fix=N (...)`; one line per classified shader `water overscan
  exempt (phase 97): PS <ptr> <checksum> classified: <rule> -- known hash (2026-11 audit) / NEW shader (...)` (a WARNING for a
  hash-only match or a full table; 48 lines cap); once `first water draw (G-buffer / forward / mirror pass, ...) issued with the
  pass's shift (..) at the game's viewport 0 = x,y WxH (no overscan; N viewport(s))`; level 4: the phase-55 / 78 stats line ends
  with `| phase 97 water_overscan_fix N: water draws without overscan A, water draws NOT shifted B, water edge re-draws C, water
  shaders D`.
- **Test** `tests/water_ps_test.cpp` (CI): `Classify` on fxc look-alikes of the three game shaders (their disassembly matches the
  audit's instruction for instruction in the parity chain; the reader compiles to `swapc` instead of the game's `movc`, both are
  covered) -> writer / reader / flag, on SM4 too; negatives (soft-particle depth fetch, screen-space decal, `SV_Position` checker,
  a loaded flag bit `& 1` + discard, a constant float colour, a VS, truncated / random-garbage blobs) -> none; patched known
  checksums -> the hash fallback. WARP: a perspective quad whose PS writes the game's cell: W x H shifted by the 8 Halton phases ->
  cell = pixel everywhere, holes exactly the edge rule's; + the edge re-draw -> no holes; mutation (W+1) x (H+1) -> 43-84 % wrong
  parity, matching the audit's model. `water_ps_test.exe <folder>` classifies every `*.dxbc` in it: 0 matches over 333 game pixel
  shaders of the older ETS2 / ATS captures (`ets2_flat_frame1969`, `ats_roof_flicker_frame1890`,
  `amtrucks_2026.10.18_19.23.51_frame2443`) and the 10 PS in `captures/*.dxbc`.
- **Not verified**: nothing in game. The real water bytecode was not available to the test (the 2026-11-11 `.rdc` files are gone;
  the rules were written from the audit's disassembly). Multi-view: the exemption keeps the game's own viewport 0 per pass, but the
  water's `cb0[17]` = viewport size assumption was only seen in a single-view capture. The water picture sits up to x / W px off the
  overscanned ground around it (static, not per frame); `Draw` / `DrawInstanced` / indirect water draws are not hooked.

### Phase 99: the VR fps box "attached to the vehicle" no longer locks on the coach's steering wheel

- **Seen** (ETS2 VR, Coaches DLC, 2026-11-12): the box turned with the steering wheel. In the coach 13 of the 14 cab-frame draws
  are camera-relative (no lock), so the only multi-part transform group left was the steering wheel + column (31.4 deg off the
  cab frame); it won on summed IndexCount.
- **Fix** (`src/fps_cab.cpp` `ProcessLock`): the cab frame (the rotation with the largest summed IndexCount of eye 0's cab draws,
  camera-relative ones included) is found first; only transform groups that share its rotation can carry the box. With one-part
  groups only the cab-turning parts carry. Only when no group shares it does the old rule pick.
- **Tests**: `tests/fps_cab_test.cpp` 51c / 51d updated: a wheel turned at the lock-on never enters the stored pose (the body is
  the reference, 3 parts); a wheel straight at the lock-on still can, and the monitor drops it once it turns (486 checks).
- **Tested**: ETS2 VR in the coach (2026-11-13): the box stays put.

### Phase 100: motion blur, flat only (`motion_blur`, default 0 = off, live; issue #33)

- **Ask**: issue #33 asked for object-based motion blur as a look. The mod already has per-object motion vectors (`mv_objects = 2`)
  for every DLAA unit, so no new data from the game is needed.
- **Where** (`src/motion_blur.h`: maths + the HLSL block `kMotionBlurShader`; `src/scene_dlaa.cpp` `MbRun`, step d1b of `Run`):
  after RCAS and before the copy-back / composite, the result is smeared along each pixel's own motion vector into `m_mbTex`
  (the result's size and format), and that goes back instead. The game's UI is drawn later, so it never blurs. Only a unit the
  caller allows (`SetMotionBlurOk`): the flat main view (pre-tonemap run and backbuffer blits, `!FramePaceVrLoop()`). VR eyes,
  mirrors and the menu / truck preview never blur. Skipped on a history reset (camera cut), without motion vectors, with the MV
  debug view.
- **How**: `v = mv * (output / render) * motion_blur / 100`, clamped to 4 % of the output width (at least 16 px); below 1 px the
  pixel is copied. Taps centred on the pixel at WHOLE-pixel offsets (pure shifts: a uniform smear keeps all of its light; random
  per-pixel tap offsets lost 15 % on the test stripe), point reads at the texel whose speed is judged. SPEED WEIGHT: a tap moving
  at <= 25 % of the pixel's speed counts 0, >= 75 % counts 1 -- the world seen through the windscreen does not smear the static
  cab into itself. Own truck: it moves with the camera, its vectors are ~0, it stays sharp.
- **Menu**: "Motion blur" row at the end of Motion and mirrors (flat only, 25 % steps), cost column = GpuPerf "motion-blur"
  (`MG_MBLUR`). Save / Reset / LoadConfig handle `motion_blur`; the new menu texts are English until the release translation pass.
- **Tests**: `tests/motion_blur_test.cpp` (WARP, 23 checks: still = bit-exact, smear keeps the light, no bleed from a static
  neighbour, DLSS upscale scale, MaxLen clamp, NaN vectors, 50 %). `settings_roundtrip_test`, `settings_check.py`, `lang_tool.py`
  pass.
- **Phase 100b** (first game test, ATS flat: the blur ran -- a passing car in the OBS video is smeared, road and HUD sharp -- but
  the user could not tell it from "normal" blur): the range goes to 200 % (MaxLen 6 % of the width, 48 taps), and a test view
  `motion_blur_show` (the row's last step "200 % + pink (test)") tints blurred pixels pink by smear length (full at 24 px).
- **Not verified**: the cost, the cab edges, the DLSS upscale path, flat multi-view, the 200 % / pink steps in game.

### Phase 105: Steady own shadow row (105a) and sharpen presets (105b)

- **105a, menu row "Steady own shadow"** (Picture, after Light trail fix; `dlaa.ini shadow_lock`, phase 103's own-vehicle shadow
  grid lock). Default now **1** (was 0; the user's VR test: clearly better). Left / Right and `key_shadow_lock` (`Ctrl+Shift+F3`)
  call `SetShadowLock`: `g_slUser` = the choice (Save writes `shadow_lock`, Reset sets 1), `g_slWant` = the switch the render code
  takes at the next shadow slice set (`SlOnBind`, as phase 103c). The four extra draw hooks are installed in every WITH_DLAA start
  and `SlNoteCreateVs` classifies every vertex shader (was: only with `shadow_lock` or `shadow_lock_diag` = 1), so a start with
  both 0 can switch on live: the first switch-on sets `g_slOn` (learning starts; the lock arms after `kSlStableN` clean Presents).
  Hidden (phase 87) without the draw hooks (`g_slDrawHooksOk`) or while the main scene runs no DLAA. Cost column: CPU of the
  `kBShadowLock` profiler block. Hotkeys page label "Steady own shadow on / off".
- **105b, menu row "Sharpen preset"** (after Sharpen type; RCAS only, the Halo row's rules: hidden with NIS / without DLAA, shown
  at strength 0). `src/sharp_preset.h`: Soft 0.4 / 0 % / colour, Balanced 0.8 / 0 % / colour, Crisp 1.2 / 10 % / brightness only,
  Extra crisp 1.6 / 20 % / brightness only, Custom = unchanged. A named preset sets `sharpness` + `sharp_halo` + `sharp_luma`
  (never `sharp_radius` / `sharpen_type`). **Halo limit** and **Sharpen colour** are shown only with Custom. A hand change of one
  of the three (row or `Shift+F7` / `F8`) makes a named preset Custom (`SharpPresetTouched`). `dlaa.ini sharp_preset` =
  soft | balanced | crisp | extra | custom; load rule (`SharpPreset::Resolve`): no key = the preset whose three values match,
  else custom (old files keep their values); a named preset fills the keys the file lacks, a key it sets that differs = custom.
  Default = Soft (= the fresh-install 0.4 / 0 / colour, so a new install looks the same as before); Reset = Soft.
- **Tests**: `tests/settings_roundtrip_test.cpp` -- `PresetRules` (Resolve / Parse / the row wrap; preset values set, size / type
  untouched; strength row + hotkey, halo, colour -> Custom; the shadow switch from shadow_lock 0 + diag 0, the pending switch
  reaching `g_slCfg` at the next slice set, the key's path), `IniRules` (8 dlaa.ini cases flat + VR incl. the user's two files'
  shapes, an old file through Save, `shadow_lock` default / 0 / Save), GateCheck (preset name and values, the expert rows only with
  Custom, the shadow row against `g_slUser` / `g_slWant` / `g_slCfg`). `settings_roundtrip_test.exe --rows-at <dlaa.ini>` prints
  which of the new rows a player with that file sees, flat and VR.
- **Not verified in game**: the live switch-on from a start with `shadow_lock = 0` and `shadow_lock_diag = 0` (arming from cold).

### Phase 106: a view-space plate whose loose key repeats keeps its body's motion (truck trailer plate ghosting)

- **Symptom** (ETS2 VR, following a truck, captures `dlaa_selftest/shimmer_20261114_175628` .. `_175705`): the trailer's number
  plate ghosts up to ~0.9 px behind DLSS, decaying over ~4 frames. The game's input plate is clean; in 6 of 28 frames the plate's
  motion vector was the camera R instead of the trailer's (tail lights and underrun bar always right).
- **Cause**: the plate (GBUF, 1 instance, ic 132 / 84) is drawn in VIEW space -- its MVP is the eye's projection (column 3
  ~ (-0.029, 0, 0.200, ~0)). When its dynamic-VB offsets repeat, the loose key (ic, startIndex, baseVertex, VS) PAIRS it with
  last frame's draw; `ResolveDraw` then sees an origin-free MVP (round 6, `OriginFree`) and forces state 2 = the static camera
  R, and `ParCountable` / the U list (`ParentListGroup`) only took UNPAIRED state-1 draws, so the plate was never voted or held.
  In the frames where it did not pair, the vote gave it the trailer's R (Alt+F8: "unpaired, parent -> body").
- **Rule** (`draw_ids.cpp` `ResolveDraw`): a paired origin-free draw that is a WORLD draw (not `kFCabin`) of at most
  `kOFreeSmallIc` = 512 indices (instanced draws are state 4 before this) stays at **state 1** (R = the camera R, as before)
  and is marked in `kOFreeS` (one word per draw; the unused `kMovList` words). `ParCountable` and the U list accept a state-1
  draw that is unpaired OR marked (a continuity reject -- state 1 with a partner -- is still not listed), so it is voted, held
  (`ParHold`) and temporally checked (`ParMotionOk`) exactly like an unpaired plate. No parent = state 1 with the camera R =
  the same motion as before. The game's camera-relative grass batches (3360..19830 indices) and cabin draws keep the round-6
  rule (static, never listed). Harness mutation: `SetParentMutation` bit 7 -> `FoldU.w` bit 6 (`mut106`).
- **Log**: the static-skip field's round-6 part now reads `... held static X/frame (phase 106: origin-free small listed -- of
  them small world draws, IndexCount <= 512, left for the parent vote A/frame, listed B/frame, took a moving parent C/frame)`
  (Cnt [245] / [246] / [247]). The Alt+F8 dump marks such a draw `origin-free yes (phase 106: paired small world draw, left
  for the rigid-parent vote)`.
- **Harness**: new **S21** (`drawid_harness.exe 21`, after S20 in the full run) = S8 with REPEATING loose keys, every frame and
  within runs of 4 frames: the view-space plate + text on the turning trailer and the far van's plate pair and are origin-free
  (bare projection) and must still take their body's motion (every pixel, every frame, incl. the frame-50 plate hold); the
  parked trailer's plate and the gantry sign next to the passing truck (small origin-free STATIC draws) must stay static. `mut106`
  (the rule off) FAILS S21 exactly like the game (plates state 2, 1.2-3.2 px off). S15's camera-relative clumps are padded to
  3360 indices (degenerate triangles: the game's smallest grass batch) and S15 checks Cnt [245] = 0. Full run 160243 checks
  (didshadow=1 runs 160289); `cmp` against the pre-106 binary's `cmpdump`: S1-S20 0 px differ.
- **Known limit**: with the 512-index guard removed (experiment, not shipped), S15's 12-index clumps beside the overtaking car took
  the car's motion in some frames (2 px off) -- the temporal check cannot separate a static draw from a vehicle moving only
  ~1-2 px / frame against it. So a SMALL camera-relative static world draw right beside a passing vehicle at its depth could
  now take that vehicle's motion (no such draw is known in game; the next VR log's counters show how many are listed).
- **Not verified in game**: the plate in VR (re-capture of the followed truck), sports-car plates (likely the same path).

### Phase 107: tree-leaf cut-out mips (107a) + more solid thin geometry for the opt-in dither (107b)

Source: the user's ETS2 flat RenderDoc captures `eurotrucks2_2026.11.14_17.59.49_frame{2247,3179,4145,7916,8453}` (taken with
NGX failing under RenderDoc: the frames are raw, unjittered) and the ETS2 log of 2026-11-14 19:00.

#### 107a: anti-aliased cut-outs (tree leaves) qualify for the phase-77 mips; the worker queue no longer drops textures

- **Why.** The birch leaf alpha (frame 7916 R13758, 2048x1024 BC3_SRGB, PS 438d1a63 / a9d39be8 with VS 6d2c4e63, instanced,
  `discard` below 0.05) covers 35.5 % at mip 0 but the game's mips fall to 34.7 / 32.0 / 28.8 / 25.6 / 22.4 / 20.3 / 19.5 % on
  mips 1..7 (the canopy thins out with distance). Phase 77 skipped it as "soft alpha": 5.28 % of its texels are between 0.02 and
  0.6, over `kMaxSoft` 3 %. Those soft texels are an ANTI-ALIASED RIM (1-3 texels) between alpha 0 and 255, not a soft alpha.
- **Rule** (`src/cutout_mips.h` `Analyse`, `CountSoftOffRim`): a soft texel counts as soft only when NO texel <= 0.02 x 255 AND
  NO texel >= 0.6 x 255 both lie within `kRimR` = 2 texels (a 5 x 5 window) -- a rim between transparent and opaque always sees
  both, the inside of a gradient (decal fade, gloss, glass) sees one side or none. The off-rim share must be <= `kMaxSoft` (3 %,
  unchanged). The rim pass runs only when the raw share is between 3 % and `kMaxSoftRaw` = 25 % (above: early stop, soft, as
  before; most BC3 alphas stop there; also a > 50 % soft rate after 1/8 of the rows). `Plan::softRaw` = the raw share, `Plan::soft` = the off-rim share. `Analyse(..., rimR = 0)`
  = the phase-77 rule (tests). The decoded mip 0 is now kept as alpha bytes instead of 3 classes (same memory).
- **Checked on the real textures** (all 448 BC3 textures of frame 7916 dumped with RenderDoc, scratch tool, old vs new rule): 54
  decisions change, all soft -> patched; 47 of them are textures of DISCARD draws (tree / leaf PSs 438d1a63, a9d39be8, 180589ca:
  raw soft 3.1-11.5 %, off-rim 0.2-2.4 %), the birch: raw 5.28 % -> off-rim 0.19 % -> patched. The 7 others belong to non-discard
  PSs (the blended wire PS a5aa1c2d, fd5e16e5 / 9c062880 masks) and phase 77b never applies mips to a texture that is not drawn
  with a discard PS. Genuinely soft alphas stay soft (gloss texture6 of b67da69f: raw 6.85 %, off-rim > 3 %; the blended wire alpha
  of a5aa1c2d 18.7 %; every texture with cov0 0 % stays skipped). Many patched leaf textures are left alone anyway by `Replace`
  (the game's own mips already keep >= 85 % of cov0: e.g. 13028, 14828, 15615 keep 33-55 % on every mip).
- **Edge brightness.** a9d39be8 / 438d1a63 do NOT multiply the albedo by t6.a (only the alpha test reads it: `o2 = 2 * v0 *
  t6.rgb * cb0[0]`), so our binary alpha changes only WHICH texels pass the cut. The colour half is the game's box-filtered colour:
  texels that become opaque in our mips (cut away in the game's) average leaf and background colour -- on the birch the new
  texels have ~0.08 linear luminance against ~0.24-0.29 of the ones the game keeps. Per mip, the mean colour of all our opaque
  texels is 0.207 / 0.203 / 0.205 (mips 3 / 4 / 5) = the mip-0 leaf average 0.206; the game's mips are brighter (0.24-0.28) but
  sparser: coverage x luminance (the canopy's energy) is 0.073 at mip 0, 0.060 in the game's mip 5, 0.073 in ours. So far
  canopies keep the near-field density and brightness (the individual edge texels are darker, the average is right).
- **Queue** (`src/inject.cpp` `Cutout::FinishRecord`, `WorkerMain`): the ETS2 log shows `queue full 83` in one 0.4 s burst of
  500 BC3 uploads (the queue at 101 textures / 141 MB a moment later: the 256 MB BYTE cap, not the 1024 count). Now (1) a full
  queue makes a loader thread wait (`g_roomCv`, g_mx released) up to `kQueueWaitMs` = 100 ms for a worker to take a job -- only
  when the thread is not the render thread (`g_renderTid` known and different; the render thread or an unknown one never waits);
  then queued, or `queue full` as before; (2) `kWorkersMax` = 2 worker threads (1 below 8 logical CPUs) at below-normal priority,
  fed by a semaphore (one count per job). Memory caps unchanged (256 MB / 1024 jobs): the fix is back-pressure + throughput, not
  more memory.
- **Log.** Decision lines show `soft X% (raw Y%, phase 107a rim rule)`; the level-4 stats line adds `phase 107a: N workers, loader
  waited for room W times (T ms total, max M ms)`; the worker start line adds `(phase 107a: n of N, C logical CPUs)`.
- **Tests** (`tests/cutout_mips_test.cpp`, CI): section 8 = synthetic anti-aliased leaves (512x256 discs, 1-texel AA rim, raw
  soft 8.7 %, off-rim 0.01 %): soft under the old rule, PATCHED under the rim rule, our mips keep cov0 on every mip; a wide-gradient
  decal (raw 18.8 %, between the limits) stays soft under both rules; a flat grey stays soft by the raw share. Section 9 (local
  only, `E:\ETS2-DLAA-Injector\captures\ets2_cutout_2026-11-14`, skipped in CI): the real birch (old soft -> patched; mips 3..10
  replaced: 28.8 / 25.6 / 22.4 / 20.3 / 19.5 % -> 35.5 %), the real gloss 12291 and wire alpha 13224 stay soft. 385 checks.
  CPU: a 2048x1024 leaf texture ~15 ms on the worker (rim pass included). A soft texture stops early at 25 % raw OR when more
  than half of the texels are soft after the first 1/8 of the rows (an AA rim is a thin line): the test's fully soft pattern
  0.076 ms at 512x512 (phase 77: ~0.06), 1.0 ms at 2048x2048; the 448-texture corpus decisions are the same with and without
  this second stop.
- **Not verified in game**: the canopy look near / far (flat + VR), the loader-wait counts and whether a wait ever stalls the
  game during a load (it should only lengthen the loading thread's work during a burst), the 2-worker CPU use.
- **Still default off**: `cutout_mips` stays 0 by default in the code and the sample (phase 77 rule); turning it on by default is
  a separate decision.

#### 107b: cranes, railings and ETS2 street lights through the solid dither (`wire_widen = 1` only, still OFF by default)

- **Pairs** (`src/wire_widen.cpp`; bytecode + disassembly `captures\ps_57a4e1f1 / ps_2d7ed0e6 / ps_d3af2ebb / vs_3847be86 /
  vs_9d2904cd / vs_d87f5280` .dxbc / .txt, dumped with `scripts\rdc_dump_draw_shaders.py`, game data):
  - **C, cranes** (frame 2247 EIDs 11884 / 13874 / 13884, 1900-2200 of 2400-4700 triangles under 1 px): VS 07dfaa00 (= pair A's)
    + PS 57a4e1f1. Its input signature is pair A's byte for byte -> **GSolidA** + the new **PSSolidC**. The game's o3.w is
    `bfi(1, 13, cb0[0].x, 8064)` on the RAW bits of cb0[0].x (asuint), not `ftou` like pair A's `Tail()`; o3.y = bit 5 when
    t1.z > 0.5; o2.w = 0; o1 = (t1.y, t1.y, t1.y, t1.x^2 x 1024).
  - **D, railings** (frame 7916: 21 draws of VS 3847be86, 12000 of 16900 triangles thin; + VS 9d2904cd, BLENDINDICES /
    BLENDWEIGHT, 2 draws; + VS d87f5280 instanced, 1 draw): PS 2d7ed0e6, discard if t6.a < 0.05 (0x3d4cc000) -- kept, BEFORE the
    dither. **PSSolidD**.
  - **E, ETS2 street lights** (frame 7916 EIDs 8574 / 8578: DrawIndexedInstanced, 5 / 14 instances, 1822 triangles, all thin): VS
    d87f5280 (instanced: packed position + quaternion in TEXCOORD4 / 5) + PS d3af2ebb (= 2d7ed0e6's maths without the discard,
    o3.z without bit 0). **PSSolidE**. ETS2's counterpart of the ATS phase-66 lights.
  - The three VSs share ONE output signature (COLOR0, SV_Position, TEXCOORD0..3 float3, TEXCOORD4 float4, TEXCOORD5 float2,
    registers 0..7) that fits neither GSolidA (5 registers) nor GSolidB (6) -> a new **GSolidD** (same `MakeBand`, VD / VDK
    structs). D and E share it.
  - Exact literals from the bytecode (`D3DDisassemble` with hex literals): 2.0078125, -1.0078125, 0.39990234375, 0.60009765625,
    0.04998779296875. Note: `sample r.z, t1.yzxw` writes t1.**x** (the destination .z takes the 3rd swizzle component).
- **Kind overflow fixed.** inject.cpp stamped forward records with `1 + g_lastSolidKind` and `BindReplay` indexed
  `g_gsSolid[kind - 2]` for 2 / 3 only: a third PS kind would have overflowed. Now `WireWiden::SolidKind` (1 A .. 5 E) picks the
  PS copy, `SolidGsOf(kind)` the GS (A / C -> GSolidA, B -> GSolidB, D / E -> GSolidD) and `SolidReplayKind(kind)` = 2 + that GS
  index (2 / 3 / 4) is what both inject.cpp sites stamp; `BindReplay` accepts 2..4 only. `IsSolidVs(vs, kind)`: A / C use pair A's
  VS set, D / E the new set of 3847be86 / 9d2904cd / d87f5280.
- **Gates**: unchanged -- `wire_widen = 1` (default 0), G-buffer pass, DLAA running, the phase-80 static gate (`SolidDitherOk`)
  for non-instanced draws (cranes, railings: dithered only once the per-draw MVs know them as static; 9d2904cd's skinned draws
  likewise), instanced draws (street lights, d87f5280 railings) by the old rule. ShaderCache ids `kSolidGsD`, `kSolidPsC / D / E`
  appended before `kCount`; CMake fxc validation + embedding for the 4 new entries. `EnsureSolid` creates 3 GS + 5 PS (a failure
  leaves every solid pair to the game, logged with the shader's name).
- **Log**: one `wire widening (phase 63): first solid thin draw dithered -- <pair> (instanced), ..., replay GS kind N` line per
  kind and instancing (crane lattice / railing / ETS2 street light named); the level-4 wire stats count `solid N / 11` (6 VS + 5
  PS objects known).
- **Harness** S107 (`drawid_harness.exe 107`, in the full run): the kind -> GS / replay mapping; the three VSs' output signatures
  are identical and = GSolidD's input; pair C's PS input = pair A's; the copies at k = 1 vs the game's bytecode on 4 targets
  128 x 64: **C, D, E bit-exact** (D with t6 alpha below the cut: the same 53 pixels discarded), pair C's o3.w at cb0[0].x = 1.1f and
  3.0f (raw bit 0 clear, ftou bit 0 set: 8064 like the game); GSolidA + PSSolidC, GSolidD + PSSolidD / E on a 0.06 px ribbon over
  64 frames: 108 / 108 columns, mean coverage 0.060; a 3 px ribbon unchanged (0 words). 30 checks (the game-data checks skip
  without `captures\`).
- **Risks / not verified**: nothing in game (do far crane lattices / railings / ETS2 lights look steadier or just fainter; the
  per-pass dithered counts). The forward-depth / forward-id replays draw the full band WITHOUT the railing's alpha cut (as for
  every widened draw: the replay PS has no texture) -- band pixels over a railing's holes take the railing's depth / id; for far
  (sub-pixel) railings that is the intended band. Railing draws whose near triangles are wide pass through the GS unchanged and
  run the exact copy (bit-exact). The 9d2904cd draws carry blend weights: if they animate, the phase-80 static gate keeps them
  undithered.

### Phase 108: the shader census -- find, show and dump the draws likely to flicker (`census`, `census_dump`, `census_max_mb`)

- **Why.** Every flicker fix so far started with a RenderDoc capture of the exact spot. The census lets the mod find the
  candidates by itself while the player drives, show them live, and save enough per new suspect that a developer can port the
  shader and judge it without a capture. After a drive the developer reads ONE file: `dlaa_census.txt` next to `dlaa_inject.log`.
- **Files.** `src/census.h` (pure, both builds: the DXBC classifier `ScanPs`, `Judge`, `ThinVerdict`, `Impact`, the texts,
  `DdsHeader`, the HLSL block `kCensusTintPs`); `src/census_run.h` (the D3D / hook side: PART OF `inject.cpp`, included once
  inside `WITH_DLAA` right before `hkDrawIndexedInstanced`; it uses inject.cpp's globals and has no `#include` of its own: it is
  read inside inject.cpp's anonymous namespace); `tests/census_test.cpp`.
- **Kinds** (one bit each, `Census::Kind`; a pair VS + PS can have several):
  - **pixel-reader** (magenta): the PS `ld`s a texture at an integer pixel computed from an INTERPOLANT -- a perspective divide of
    an input register by a component of the same register (`div r, vN.yz, vN.x`, never the `SV_Position` register), times a
    constant-buffer value, `ftoi` / `ftou`. With the phase-23 (W+1) x (H+1) overscan that index is one texel off over most of
    the picture. Found by the 2026-11-14 audits: 9a5fca98 (old SCS water forward), 9c062880, b0852ebe, 1a104d6e, a5aa1c2d,
    0a3c1386, 079791a9, 19f12dc2, 31586e4b, fd5e16e5 -- all classify pixel-reader on their real bytecode; the corpus has 22 such
    PSs (also 1d656a5d, 1e829469, 4e0422e2, 78449ac1, d602b470, 68ad6bcb and the wire hardware b97c44a3 / 3cc84c95 / cedce1aa).
  - **cut-out** (orange): a `discard` whose condition comes from a texture fetch; the taint walk records which t-slot(s) feed it
    (the alpha source). The texture bound there is looked up in the phase-77 decision table (`Cutout::CensusWhy`, below).
  - **thin** (cyan): measured, not read from the bytecode: occlusion queries around sampled draws (`kQueriesPerPresent` = 8 per
    Present, read 2+ Presents later with `DONOTFLUSH`); thin = < 0.5 px per triangle over >= 3 samples of >= 64 triangles.
    Samples: draws of an interesting PS until the pair has 32 (suspect) / 8 samples, every 16th draw of any other PS of the
    jittered passes (the thin search over the whole scene).
  - **water-like** (blue): a projective `sample` (address from a divide of a value by a component of the same register) AND a
    pixel `ld` or >= 2 scrolling samples (interpolant + constant). 9a5fca98, 78449ac1, d602b470 in the corpus.
  - **unknown-VS** (yellow): a wire PS (`WireWiden::PsKind`) or a solid PS (pairs A..E by checksum) drawn with a VS outside its
    VS set. The lamp VS ccd6b6d1 with the solid PS b67da69f is one.
- **KNOWN = covered, per kind** (`Census::Judge`): pixel-reader and water-like by phase 97 (`WaterPs::Classify` rule != 0: the
  parity checker shaders are drawn without the overscan); thin by wire_widen's pairs (phases 61-66, 107b: wire VS + wire PS,
  solid PS + a VS of its kind's set -- covered also while `wire_widen = 0`: the feature exists); cut-out when the alpha texture's
  phase-77 decision is patched / applied / no loss. Not counted as fixes: draw ids / plates (motion only), the lighting redraw /
  full-screen light jitter (phases 55 / 78: lighting-bind draws the census does not look at), the glow bias mask, shop windows.
  So a5aa1c2d (a known WIRE PS) stays a pixel-reader suspect: nothing fixes that kind for it.
- **Where** (`inject.cpp`): `hkCreatePixelShader` / `hkCreateVertexShader` -> `CensusNotePs` / `CensusNoteVs` (one `ShInfo` per
  distinct checksum: the scan, the water / wire / solid facts, the bytecode up to 96 MB; a lock-free pointer table for the
  draws). `hkDrawIndexed` / `hkDrawIndexedInstanced`, gated by `CensusGate` (census live, game context, not our work, a
  jittered world / mirror pass `g_jitterPass || g_mirJit`, not a preview): `CensusRun::Before` right before the game's draw,
  `AfterDraw` (the query's End) right after it, `Tint` at the end of the hook (game state back, the draw's own viewport --
  before phase 97's water edge fill). `hkVSSetShader` notes the VS (did_shadow hooks it; ClearState / ExecuteCommandList /
  SwapDeviceContextState mark it unknown; every 256th slow call compares it with `VSGetShader`, a mismatch = the getter from
  then on). `PresentFrameWork` -> `CensusOnPresent`. Keys in the debug-key block. `OnProcessDetach` -> `CensusAtExit`.
  `CaptureStatus` -> `CensusStatus` (the legend in the status box for 10 s, when no capture runs). Draw / DrawInstanced /
  indirect draws are not looked at. `CensusStart` (SetupThread, after the hooks) makes it live; a new game device stops it.
- **Fast path** (every draw of the gated passes): the PS pointer memo (`g_lodPsCur` vs the last one + the table generation),
  one flag (the PS has a structural kind, a known VS set, or a thin pair), a counter for the thin sampling -- then return.
  **Slow path** (interesting draws): the VS (the hook's note), the pair (memo for the same VS + PS, else an open table, 4096
  pairs), its counters (frames seen, draws, IndexCount range, instanced, passes), the first-sight state text once per pair
  (blend / depth-stencil / rasterizer / topology, every declared t-slot's format / size / mips / role, the samplers), the
  cut-out reason (re-read 3 times, 10 / 20 / 30 s later: the phase-77 worker may decide after the first sight), the verdict,
  a query, the tint decision. A NEW suspect logs one line (`census (phase 108): NEW suspect #i -- kinds | VS PS | pass ...`, 64
  max) and queues its dump. The mod's own D3D calls in there run with `t_inDlaa.Quiet` (the hooks pass them through).
- **Tint** (`Ctrl+Shift+F5`, `key_census_view`; flat and VR, G-buffer and forward, mirrors too): the same draw again with the
  census PS (`kCensusTintPs`: no inputs, so it links with any VS; one colour from cb13: 10 immutable buffers = 5 kinds x albedo /
  HDR (x2)), a blend state with RT0 = SRC_ALPHA (0.7) / INV_SRC_ALPHA on RGB only and RT1..7 write mask 0, and a twin of the
  game's depth-stencil state without depth or stencil writes (EQUAL when the game's state wrote depth: the draw's own pixels;
  else the game's own test). PS + class instances / cb13 / blend + factor + mask / DSS + ref restored from the getters; binds
  with `t_inDlaa.Quiet` (VRS untouched), the draw through the trampoline. The tinted G-buffer albedo is then lit by the game;
  DLSS sees the tint as part of the picture. View off = no re-draw and no state read.
- **Census file** (`dlaa_census.txt`, written by the census writer thread every 60 s from a snapshot taken at Present, after a
  mark, and directly at process exit): a header (mode, the relevant switches, counters, the kind legend), the suspects sorted by
  impact = kind weight (pixel 3, water 2, thin 2, cut-out 1, VS 1) x frames seen x (1 + avg pixels / 1000), each with VS / PS in
  wire_widen.cpp's `ChecksumIs` constant format, kinds / covered, the facts (water rule, wire / solid kind, VS in set, cut-out
  reason), the PS scan counts, first seen (local time, seconds since start, Present #, pass, viewport), frames seen, draws,
  IndexCount range, instancing, screen pixels (avg / max from the queries) and px per triangle, the first-sight state, the dump
  folder and the marks it was on screen at; then the KNOWN pairs (one line each) and the MARKS. **Camera world position: not
  available** -- the game sends only camera-relative matrices (CAPTURE_FINDINGS.md: no per-frame view cbuffer), the file says
  so; time + Present # + the pictures place a suspect.
- **Dump per new suspect** (`census_dump = 1`): started at the pair's next draw (its state is bound) when >= 2 s since the last
  dump and the budget allows; `dlaa_census\<vs8>_<ps8>\`: `vs.dxbc`, `ps.dxbc` (+ `vs.txt` / `ps.txt` = `D3DDisassemble`, only
  when `d3dcompiler_47.dll` loads -- Proton may not have it), `draw.txt` (the census entry + what was saved), `tex_tN.dds` for
  every declared PS t-slot that is a Texture2D, not a render target / depth, MSAA-free, <= 32 MB, a known format (DX10 DDS, every
  mip and slice), `ps_cb0..3.bin` / `vs_cb0..1.bin` (the bound D3D11.1 windows, <= 64 KB each), and `picture.png` = the presented
  frame (the back buffer; VR = the mirror window) with ONLY this pair tinted for ~6 Presents (DLSS history), halved while wider
  than 1920 px. Read-back without a stall: `CopyResource` / `CopySubresourceRegion` into staging at the draw, `Map(DO_NOT_WAIT)`
  at later Presents, the mapped pointers handed to the writer thread, `Unmap` once it is done (`PumpGrabs`; dropped after 600
  Presents). Caps: 200 dumps, `census_max_mb` (default 500) on disk, 64 MB per dump, 192 MB of staging in flight.
- **Mark** (`Ctrl+Shift+F6`, `key_census_mark`): MARK n with the local time, seconds, Present # and every suspect drawn in the
  last 2 Presents -> the census file (the pairs list their marks too) + `dlaa_census\marks\mark_NN.png` (next Present) + a status
  box note for 4 s + 2 beeps; the file is rewritten at once.
- **Cut-out reasons** (`Cutout::NoteWhy`, a direct-mapped 8192-entry pointer table under `g_mx`): set at every phase-77 decision
  -- mip 0 decided at once (shape / cache hit: soft, coverage, no loss, size), a record waiting for the worker (`pending`, or
  `patched` on a cache hit), the worker's verdict, `queue full`, and `applied` when our mips go up at the first discard draw.
  The census adds `cutout_mips = 0`, `format not BC3` (BC1 / BC7 / RGBA cut-outs: phase 77 handles BC3 only), `no Texture2D`,
  and `not seen by the uploader` (created with initial data, or its slot was taken by a later texture).
- **dlaa.ini** (startup only, flat `if`s outside the LoadConfig chain: C1061): `census` 0/1 (default **1**), `census_dump` 0/1
  (default **1**), `census_max_mb` 16..4096 (default 500); keys `key_census_view` (`Ctrl+Shift+F5`), `key_census_mark`
  (`Ctrl+Shift+F6`), both on the Hotkeys page ("Shader census view" / "Shader census mark"). Not menu settings: Save / Reset
  leave the lines alone (settings_roundtrip `CensusRules`). Defaults on because the view-off cost is ~0 (below) and the dumps are
  rate-limited, capped and written off the render thread; `census_dump = 0` keeps only the text file. No menu row.
- **Cost** (estimated from the code, NOT measured in game; the in-game figures are the level-4 line `census (phase 108): N pairs,
  suspects S, CPU per Present: slow path .. ms, tint .. ms, Present work .. ms (fast-path calls N per Present, not timed) ...`
  every 60 s): fast path ~3-5 ns per draw of the jittered passes (1500 draws -> ~6 us); slow path ~40-80 ns per draw of an
  interesting PS (pixel-readers, cut-outs: a few hundred draws in dense scenes -> ~15-30 us); + every 16th other draw (~100
  lookups -> ~5 us); 8 queries (~1 us each); Present work a few us, a snapshot copy of the pairs every 60 s (~0.1-0.3 ms once a
  minute). Expected under the 0.05 ms per Present budget flat; VR (two eyes) about twice the per-draw part -- check the line.
  The tint view costs one extra draw per suspect draw (GPU) while it is on. No render-thread file write (the exit write runs in
  DllMain with the other threads gone).
- **Tests.** `tests/census_test.cpp` (CI, `build_census_test.bat`, linked with `wire_widen.cpp` WW_NO_D3D): fxc look-alikes --
  the reader (pixel-reader, slots t10 / t12), the same read from SV_Position (nothing), the phase-97 parity reader (pixel-reader
  + parity, covered by water_ps), an alpha test on t6 (cut-out, slot 6; covered exactly for patched / applied / no loss), a
  dither discard (not a cut-out), water-like, plain; truncated / garbage blobs and a VS do not parse; the Judge rules, thin rule,
  impact order, `ConstText`, `MipRows`, `DdsHeader`. Locally (skipped without `E:\ETS2-DLAA-Injector\captures\census_2026-11-14\`
  -- 65 game .dxbc copied from the 2026-11-14 RenderDoc dumps -- and `captures\*.dxbc`): the ten audited readers = pixel-reader
  and not water_ps; 9a5fca98 water-like; the 11 known wire / solid pairs (the real WireWiden sets): thin and VS always covered,
  solid pairs no suspect at all (pair D's alpha test until its texture is patched), the wires pixel-reader (+ cut-out for
  b97c44a3 while unpatched); ccd6b6d1 + b67da69f = unknown-VS; all 55 game PSs parse. 167 checks. `census_test.exe <folder>`
  prints every `*.dxbc`'s classification. settings_roundtrip `CensusRules`: defaults, clamps, the two key defaults + rebinding,
  the Hotkeys page lines, Save / Reset keep the census lines.
- **Not verified (nothing in game yet):** the cost figures; the tint's look in the G-buffer (lit albedo) and forward (HDR x2) in
  flat and VR; that the game's state is intact after every tint re-draw; occlusion queries overlapping the game's own; the DDS
  files in a viewer; `D3DDisassemble` under Proton; the back-buffer picture in VR (mirror window) and in present-layer mode (no
  swap chain there: no picture); the cut-out reasons against the phase-77 log lines; how many pairs a long drive produces (4096
  cap).
- **Known limits.** Shaders created before the hooks are not classified (counted). Pair key = the two bytecode checksums, so one
  pair can mix different meshes; IndexCount range and pixels are per pair. Thin = triangles from IndexCount / 3 (strips count
  high). The census sees DrawIndexed / DrawIndexedInstanced only. With `cutout_mips = 0` (the default) every alpha-tested draw is
  an orange suspect (weight 1: they sort last).

### Phase 109: the 2026-11-14 RenderDoc audits -- pixel readers, power lines, old water VRS, thin poles, more solid pairs, leaf rim

Source: five read-only RenderDoc audits of the user's ETS2 flat captures `eurotrucks2_2026.11.14_19.23.22_frame*` (town, forest,
water, causeway, village; NGX was failing under RenderDoc, so the frames are raw / unjittered). Shader bytecode + disassembly used
by the tests: `captures\phase109_2026-11-14\` (and the five new blobs copied to `captures\`; game data, outside git).

#### 109a: the forward pixel readers read their own texel under the overscan (`pixel_reader_fix`, default 1, startup only)

- **Bug.** Forward re-draws (road / water decals 1a104d6e / b0852ebe / 9c062880, lane markings + the long wire PS a5aa1c2d, the
  old SCS water forward PS 9a5fca98, 0a3c1386, 079791a9, 19f12dc2, 31586e4b, fd5e16e5, ...) find their pixel in the lighting
  (t10 / t11) and G-buffer (t12..t15) targets as `ftoi(vN.yz / vN.x * cbA.xy * cbB.xy / cbB.zw)` -- the interpolated clip position
  times the viewport size (captured: cbA = (1, 1, 1, 1), cbB = (W, H, 1, 1) for the 2880x2160 pass and the 256 / 512 probe passes),
  not SV_Position. Under the phase-23 (W+1) x (H+1) viewport that is the left / upper neighbour wherever `x > (0.5 - s) W`
  (about half the jitter phases mid-screen, always at the right / bottom): thin lit edges change colour per frame, the old water
  reads the shore's normals. Phases 25 / 78 / 97 had fixed the same class for fog / lighting / the new water only.
- **Fix = a bytecode TWIN** (`src/pixel_reader.h`, pure; `inject.cpp` block after `WaterOnDrawEnd`): at `CreatePixelShader`
  `PixelReader::Make` proves the shape (a `div` of an input register's .y / .z by its .x, then only multiplies / divides by
  constant-buffer data, `ftoi` / `ftou` of both axes from a temp without modifiers, every use of the integer pixel an `ld` / `ld_ms`
  address with x = axis 0 and y = axis 1, no parity, and `Census::ScanPs`' wider walk must count exactly the same pixel loads),
  then patches ONE operand per index: the `ftoi` source becomes the SV_Position register (v0 / v1: in every audited input
  signature, unused), swizzled per axis. SV_Position.xy = p + 0.5 whatever the viewport, so `ftoi` = p = what the game computes
  at its own W x H viewport (`floor(p + 0.5 - s)` for |s| < 0.5). If the shader never declared SV_Position, a 4-token
  `dcl_input_ps_siv linear noperspective vN.xy, position` is inserted (register order), the ISGN element's used-mask gets xy, the
  chunk / program sizes and the chunk table move, and the DXBC checksum (MD5 variant, `PixelReader::Checksum`; verified against
  every game and fxc blob, both padding branches, and accepted by the D3D runtime) is recomputed. The perspective divide and its
  multiplies stay as dead code. Chosen over a per-shader HLSL port because one proven generic patch covers all 21 readers found
  (the census will add new ones automatically) and keeps every other instruction of the game's bytecode.
- **Assumption** (not checkable from the bytecode): cbA x cbB.xy / cbB.zw = the viewport size (the game reads the texel of the
  pixel it shades). True in every audited draw. The swap therefore only happens when the overscan is really applied (`g_vpOver`:
  jittered world / mirror pass at the pass size) and the game's viewport 0 starts at 0, 0 (flat multi-view screens with an offset
  origin keep the game's shader: SV_Position would be off by the origin).
- **Draw path** (`PrOnDrawBegin` / `PrOnDrawEnd` in `hkDrawIndexed` / `hkDrawIndexedInstanced`, right before / after the game's
  draw): the twin of `g_lodPsCur` (an open-addressing table keyed by the game's shader object, 1024 slots, lock-free reads, memo
  per PS + generation; replaced twins are kept alive in a graveyard) is bound with `t_inDlaa.Quiet` (the DidShadow PS bank hears it
  through the hook; `g_lodPsCur` stays the game's), then the game's PS again right after the draw, before anything reads the PS
  back (census tint, forward record, glow bias). Skipped: no PSSetShader hook, no overscan, viewport origin != 0, a WireWiden PS
  copy already bound (pole hardware), class instances. VRS / census / draw ids see the game's PS. Cost: 2 extra PSSetShader per
  pixel-reader draw (~50-300 per frame in dense scenes; not measured), 0 GPU.
- **Census**: `Cover::pixelFix` = the PS has a twin -> the pixel-reader and water-like kinds are KNOWN (`Census::Judge`).
- **Log**: start `pixel reader fix (phase 109a): pixel_reader_fix=N (...)`; per shader `PS <ptr> <sum> -> twin <ptr> (n index
  conversion(s) from SV_Position vN, declaration added, m pixel load(s))` or `... gets NO twin: <why>` (48 lines max); once `first
  draw with a twin (...)`; level 4: the lighting-redraw stats line ends with `| phase 109a pixel_reader_fix N: draws with a twin A,
  twin NOT bound: no overscan B, viewport origin C, PS copy D, class instances E; twins T (shaders: ...)`.
- **Test** `tests/pixel_reader_test.cpp` (CI; `build_pixel_reader_test.bat`): checksum of every fxc / game blob, a changed byte
  fails, both MD5 tail branches accepted by `CreatePixelShader`; `Make` on look-alikes (the audited chain -> twin with the dcl
  inserted and `ftoi r0.xy, v1.xyxx`; SV_Position reader, plain shader -> none; parity reader, an offset before the conversion, a
  neighbour read -> no twin; truncated / wrong checksum -> no twin; the twin itself is no reader any more). WARP for the look-alike
  and (locally) every game reader: (b) the twin vs the game's bytecode at the game's W x H viewport shifted by the 8 Halton phases,
  perspective quad + varying interpolants: **0 differing words** on all 21 twins; (c) with every other interpolant constant the
  twin under the (W+1) x (H+1) viewport = the game at W x H on every pixel both draw (17 shaders whose projected position feeds only
  the index; 4 also use it for a projective reflection lookup: (c) skipped for them), and the game's own shader under the overscan
  differs (the bug) for 20 of 21. All 10 audited readers get a twin.
- **Not verified in game**: the look of the decals / lines / old water; the swap counts; flat multi-view (skipped by the origin
  rule), mirrors and VR (should work: their passes start at 0, 0); the 95cb3ab8-style readers whose projected position also feeds
  other maths.

#### 109b: the game-widened power lines in the forward depth without alpha-to-coverage (`power_line_fix`, default 1, startup only)

- **Bug** (village audit, 4 of 6 frames): the ETS2 power lines are drawn by the game ~1.1 px wide (G-buffer VS 7e42d0ff + PS
  848f389f collapse to nothing far away; forward VS 277d2302 + PS 69dcaf36 widen to max(clip w x cb0[13].x, radius) with alpha =
  radius / width, SrcAlpha / InvSrcAlpha, depth GREATER, no write). They qualify for the forward-depth replay, which with
  `mv_fwd_conservative = 1` uses alpha-to-coverage -> alpha < 0.5 pixels get no depth / MV -> smear and dashes while driving.
- **Fix**: `WireWiden::IsGameWirePs / IsGameWireVs` (identity sets by checksum); `PowerLineStamp` (inject.cpp, next to
  `WireOnDraw`) stamps the forward record `DrawIdRecord::kGsNoA2c` (0x40); the replay (`draw_ids.cpp` ReplayImpl) binds no GS for
  it but the depth batch's no-A2C blend state (`g_replayNoA2c`), and back to the A2C state for the next unstamped draw (the blend
  switch is now tracked separately from the GS: `boundNoA2c`). ~12 draws per frame.
- **Harness** S64 (+3 checks): a 1.1 px alpha-0.3 line: unstamped (A2C) 27 / 108 columns of depth (WARP dithers A2C at 1x),
  stamped 108 / 108, <= 2 rows, no GS bound; [stamped, unstamped] -> the second draw back on A2C. Census: the pair's thin kind is
  KNOWN (`Cover::gameWire`).

#### 109c: the old SCS water's G-buffer at full VRS rate (VR)

- `WaterPs::kRuleVrsOnly` (5): PS d093c12a (river) and 9917e274 (causeway sea) by checksum, in the phase-97 table -> `VrsOnDraw`
  runs them at full rate (the phase-98 rule; phase 98b also keeps that eye pass's lighting at full rate). `WaterOnDrawBegin` skips
  them (`WaterPs::OverscanExempt`: rules 1..4 only) -- no overscan exemption (no checkerboard; the depth must stay on the ground's
  overscanned grid). Census: the VRS-only rule covers nothing. No own ini key (as phase 98). Test: `water_ps_test` (patched
  checksums + the real blobs locally). Not verified in VR; cost = full rate for those draws (+ that pass's lighting) when old water
  is in view.

#### 109d: Thin pole fix (`pole_aa`, default 0; key `key_pole_aa` Ctrl+Shift+F4; menu row "Thin pole fix", Picture)

- **Target** (forest audit): the ETS2 red / white road poles: body VS 3847be86 + PS 2d7ed0e6 (pair D), 198 / 18 indices near / far;
  stripe band VS 07dfaa00 + PS e19e0136 (also road-sign faces). 1.885 m tall, ~3.5 cm wide = 1 px at ~55 m.
- **Why not the wire dither**: every triangle gets its own tent on the SAME per-pixel noise, so overlapping face bands keep the max
  of their shares, not the sum: 40 .. 60 % of the pole's ink.
- **Pole mode** (GS `g_q.z = 1`, `BindSolid(..., pole = true)`): each widened triangle is a BOX `pole_min_px` (W, default 1.5) wide
  (no tent, no floor). The PS keeps a band pixel when its noise falls in the triangle's ACROSS INTERVAL seen from that pixel: the GS
  gives the triangle's two long edges as lines (normals oriented by one rule), the band vertices carry the signed distances to them
  (`noperspective float2 dl : TEXCOORD8`, exact at the pixel centre), and `Dropped` keeps when `frac(ign + 0.618 frame - lo / W) <
  (hi - lo) / W` (kf = (W, frame, 1, -1) marks pole mode). The two triangles of a face share the diagonal, neighbouring faces their
  corner line, so at every pixel the windows are disjoint and add up to the pole's width / W. A first design with one offset per
  face (`frac(u_min / W)` along an axis) failed the harness: the two triangles of a face got different offsets (the screen position
  times the triangles' +-h / L tilt), 1.5 - 2 x the ink.
- **Gate** `PoleOnDraw` (inject.cpp, before `SolidOnDraw` in both draw hooks; independent of `wire_widen`): `pole_aa`, kinds D /
  H with their VS sets, DLAA running, not passive, the world viewport layer, the phase-80 `SolidDitherOk` static gate for
  non-instanced draws, full VRS rate for the draw, the band recorded for the forward depth (as phase 64). Kind H (e19e0136,
  `PSSolidH`, 13-instruction port: 2 x t6.rgb x COLOR.rgb, o1.xyz = t6.a x COLOR.a x 0x3e4cc000, o1.w = 60, o2.w = 0, o3.w =
  bfi(1, 13, ftou(cb0[3].x), 8064)) is pole_aa's ONLY: `SolidOnDraw` skips it (road signs are never wire-dithered). The solid kind is
  looked up once per PS change (`SolidKindCur`: memo on `g_lodPsCur` + `WireWiden::PsGeneration()`), not per draw.
- **Menu / keys**: row `MR_POLE` after Steady own shadow, hidden (phase 87) without the PS hooks or while the main scene runs no
  DLAA; Left / Right = `TogglePoleAa` (beeps); Save writes `pole_aa`, Reset removes it (0); `key_pole_aa` on the Hotkeys page
  ("Thin pole fix on / off"). `pole_min_px` 1.0 .. 4.0, startup only.
- **Harness** S107 (e): three adjacent 0.4 px faces: pole mode 1.191 rows of ink per column (want 1.2), one face 0.368 (0.4); the
  wire mode on the same pole 0.583. `PSSolidH` bit-exact vs e19e0136. settings_roundtrip `Phase109Rules`.
- **Not verified in game**: everything (look, flicker, cost; the replay band is the wire mode's 2 W tent, not the W box -- fixed in 109r).

#### 109e: more solid pairs for the opt-in wire_widen family (`wire_widen = 1` only)

- Pair A's VS set + **ccd6b6d1** (Norway / town lamp posts; OSGN byte-identical to 07dfaa00's -- harness check).
- **Kind F** = fences / ETS2 town street lights: VS e5a4956d (= 3847be86's OSGN with a float4 TEXCOORD5) + PS 2cc0a6fa -> new
  **GSolidF** (VF / VFK) + **PSSolidF** (37-instruction port, the pair-D normal / AO, the t1 detail blend by COLOR.w, t6 x t0).
- **Kind G** = PS cfc52d43 with pair A's VSs (far bridge railings, chain-link posts, rigging): **PSSolidG** keeps the game's
  `t6.a x COLOR.w < 0x3d4cc000` discard FIRST, then the dither; o3.z = q << 2 | 1.
- Kinds now 8 (A..H), GS 4 (A, B, D, F); `SolidReplayKind` 2..5; ShaderCache ids `kSolidGsF`, `kSolidPsF / G / H` (+ CMake fxc
  validation / embedding); `WireWiden::SolidPsKindOfCode` (census + tests). The GS bodies are one shared code shape for A / B / D / F
  (the kSolidGs raw string is split for MSVC's 16 KB literal cap). Optional ade56cbc / fa191fed: NOT built (each needs
  another bit-exact port + harness pair; left for later -- the census keeps listing them).
- **Harness** S107: F / G / H copies vs the game's bytecode at k = 1: **bit-exact** (G with discards), the signature checks, the
  0.06 px ribbons through GSolidF / GSolidA (mean coverage 0.060), 3 px ribbons unchanged.

#### 109f: cut-out mips rim radius 2 -> 3 (`src/cutout_mips.h` kRimR)

- Over 1466 BC3 textures of the town / forest / water dumps: 9 decisions change, all soft -> patched: the leaf textures of the
  discard PSs 438d1a63 (R18072 / R19440 / R20675, 3-4 texel rims) and a9d39be8 (R20237) + 5 textures of non-discard PSs (a5aa1c2d,
  9c062880 masks, one unlabelled 128x64) that phase 77b never patches (mips go up only at a discard draw). Gloss 12291 and the wire
  alpha 13224 stay soft. `cutout_mips_test` section 9 + the two leaf textures (`captures\ets2_cutout_2026-11-14\leaf_*`): soft at
  radius 2, patched at kRimR. (`cutout_mips` itself stays default 0.)

#### Phase 109 test run (2026-11-14, local, with the game bytecode under captures\)

drawid_harness 160308 / 160308 (plain), 160354 / 160354 (did_shadow + verify), 160354 / 160354 (+ the PS / OM bank) -- S64 9 / 9
(+ 109b), S107 61 / 61 (+ F / G / H copies, GSolidF, pole mode); pixel_reader_test 320 checks; census_test 202; cutout_mips_test 390;
water_ps_test all passed; settings_roundtrip 105615 (from an empty folder); hotkey_scan 42; lod_scope 239; every other CI test
passes unchanged. Nothing tested in game.

### Phase 109r review fixes (2026-11-15, the code review of phases 101-109)

- **Draw-id static bitmask** (`src/draw_ids.cpp` ResolveDraw): phase 106 had broken the `if (oFree) ... else if (state == 2 ...)`
  chain -- the static branch hung off `if (oSmall)`, so LARGE origin-free paired draws (grass, cabin) also set their bit in the
  static skip bitmask (dwords 384..511) / Cnt [210] while being reset. Restored (one chain; the kOFreeS mark stays a separate
  statement). New `Stats::statConflict` (a draw in both the static and the reset bitmask, must stay 0); drawid_harness S15 checks
  it (0 over 88 feeds) and the mutation `mut109` (FoldU.w bit 7, SetParentMutation 256) brings the bug back: S15 FAILS (1408).
- **Log formats**: `TogglePoleAa` passed the double to `%llu`. `src/log.h` now has a check-only mode (`cl /Zs /DDLAA_FMT_CHECK`):
  every Log* also goes through `printf` in a dead branch, so MSVC's C4477 / C4473 check every format string. All of `src\*.cpp`
  (inject.cpp with census_run.h, cutout_mips.h, pixel_reader.h...) is clean; the one other hit (xr_hook.cpp EgFailLocked: `%p`
  session without its argument, an older phase) is fixed.
- **Census** (phase 108): `census` and `census_dump` default to **0** (a dev tool). The tint runs ONLY while the census view is on:
  a dump taken with the view off no longer tints its pair for 8 Presents (random magenta / orange flashes for every player) and
  its picture.png is untinted. G-buffer draws tint **RT2** (o2 = albedo; o0 normal, o1 specular -- checked against the bit-exact
  ports PSSolidA..H) with a second PS `PSGbuf` (SV_Target2; ShaderCache `kCensusTintGbufPs`, fxc-validated + embedded) and a
  blend state that writes RT2 only; forward draws keep RT0. The tint saves / restores PS cb13 with its D3D11.1 window
  (`PSGetConstantBuffers1` / `PSSetConstantBuffers1`). No write at process exit any more (`CensusAtExit` is a no-op: the loader
  lock after the other threads were killed could find g_pairs half-updated or the heap lock held); instead the file is written
  ~5 s after each NEW suspect, plus every 60 s and at a mark.
- **Steady own shadow** (phase 103): the slices are shifted only while `MainDlaaRuns()` (the row's own condition) -- DLAA off /
  passive / "DLAA off to compare" show the game's own shadow (an unshifted set leaves every reader alone; stats field "main DLAA
  not running"). `ShadowLockUsable()` = draw hooks AND `g_didShadowOn` AND (once known) `g_slNoOvw != 0`: the row hides when the
  lock cannot work. The periodic window lines (1-2 KB each, every 600 Presents with `shadow_lock_diag = 1`) are LogDbg (level 4);
  arm / disarm lines and the one-time warnings stay at level 3.
- **Thin pole fix** (109d): `PoleAaUsable()` also needs the solid shaders (`WireWiden::SolidDead()`: a GS / PS / cb creation
  failure, until Reset) -- the row hides. The forward record of a pole-mode draw is stamped `kind | DrawIdRecord::kGsPole` (0x80 =
  `WireWiden::kReplayPole`): `BindReplay` binds the GS in POLE mode with `pole_min_px` (`SetReplayPoleMinPx`), so the depth / id band
  is the colour's W box, not wire_min_px's 2 W tent (harness S64: the stamp reaches the replay callback with its bit, 108 / 108
  columns). **Scope NOT narrowed (known risk)**: `PoleOnDraw` takes every kind-D draw (PS 2d7ed0e6 with VS 3847be86 / 9d2904cd /
  d87f5280); the phase-107b railings use the same PS and VS 3847be86 too (DEVELOPMENT 107b: "21 draws of VS 3847be86"), so a
  VS-only filter cannot separate them -- with `pole_aa = 1` far railings also get the pole-mode dither.
- **Pixel-reader twin** (109a): `PrOnDrawBegin` AddRefs the game's PS before the swap, `PrOnDrawEnd` binds exactly that one back and
  releases it. `g_prPsStale` (set by ClearState / ExecuteCommandList / SwapDeviceContextState on the game context and by a context
  reset, cleared by the game's PSSetShader or a resync) stops a swap while `g_lodPsCur` may not be the bound PS. `PrOnDeviceReset`
  (game device change) releases every twin + the grave.
- **SaveSettings**: `kIniMaxKeys` 96 -> 128 (87 keys in use); `add()` is bounds-checked (refuses + one LogErr).
- **Cut-out mips loader back-pressure** (107a): a TOTAL budget of 100 ms of waiting per second over all textures / loader threads
  (reserved before each wait); "not waited (budget spent)" counted in the level-4 cut-out stats line.
- **CPU profiler**: a thread's worst-frame breakdown is cleared with its window maxima, and not printed for a window without own
  frames (no stale worst frame). Stale comments fixed (`g_cPoleGate` order = SolidDitherOk's why, the replay kinds 1..8 -> 2..5).
- **Not done**: the optional census slow-path cut (a logged + captured + sampled pair still runs the slow path for its counters;
  no cheap test). The 109d pole design and `pixel_reader.h` are unchanged.
- **Tests (local)**: drawid_harness 160316 / 160316 (plain), 160362 / 160362 (did_shadow + verify), 160362 / 160362 (+ the PS / OM
  bank); `15 0.1 mut109` FAILS as it must (4151 / 4152); settings_roundtrip 105619 (census defaults 0, ShadowLockUsable gates);
  every other CI test passes. **Not verified in game**: the census RT2 tint, the shadow-lock gate, the pole replay band, the
  twin AddRef / stale path, the loader budget.

### Phase 110: the census in the menu (live) + its part of the double-Insert bug report

- **Why.** The user's flow: open the Delete menu, switch the census on, drive; anything the mod does not handle yet shows in a
  colour; press Insert twice on it; that ONE capture must hold everything needed to fix the shader later (like a RenderDoc
  capture) -- no ini editing, no extra keys.
- **Menu row "Show unfixed shaders"** (`MR_CENSUS`, group **Bug report**, between Keep captures and Capture now; both modes).
  Off / on, Left = off, Right = on, LIVE (no restart). Keys column = `key_census_view` (`Ctrl+Shift+F5`), the same switch
  (`CensusToggleView` -> `CensusSetLive`); the Hotkeys page line is now called "Show unfixed shaders" too. HIDDEN (never greyed)
  when it cannot work: `CensusUsable()` = `CensusStart` ran (the CreatePixelShader + PSSetShader hooks are in) and the game's device
  never changed. Cost column "off" while off. The 10 s colour legend in the status box shows at every switch-on.
- **`census` in dlaa.ini = the row** (default 0). 1 = on from the game's start (and every shader's bytecode is kept from the first
  one, `g_codeAll`). **Save** writes `census` (the row's state), **Reset** removes it and switches the census off live.
  `census_dump` / `census_max_mb` stay startup-only ini keys (Save / Reset keep them).
- **Why it was startup-only, and what changed** (`src/census_run.h`):
  1. `CensusNotePs` / `CensusNoteVs` ran only with `census = 1`: a later switch-on knew no shader created before (most are made
     at load). Now EVERY created shader is classified at Create*Shader (`CensusRun::Note`: checksum read from the DXBC header,
     `ScanPs`, water_ps rule, pixel-reader twin check for pixel-reader shapes only, wire / solid kind) -- measured offline over the
     91 local game shaders: **3.4 us per distinct bytecode** (census_test prints it), once per bytecode on the game's loader thread.
  2. The bytecode copy (for the dumps) is now capped while the census was never on: every VS / plain PS below **24 MB**
     (`kCodeCapIdle`), an interesting PS (a structural kind / a wire or solid PS) always (up to the old 96 MB); once the census is
     on (or `census = 1`) every new bytecode is kept (96 MB). A dump of a shader that was not kept says so in draw.txt.
  3. `g_censusOn` was set once by `CensusStart`. Now `CensusStart` only makes it ready (`g_censusReady`) and switches it on when
     `census = 1`; `CensusSetLive` sets `g_censusCfg` / `g_censusOn` / the view together. View and census are one switch now (the
     phase-108 "census on, view off" state is gone: off = nothing collected, nothing tinted -- the 109r rule holds).
  4. Off after on: `CensusOnPresent` still drains what is in flight (grabs, a picture, a capture's census part: `Draining()`) and
     writes no census file; the pairs found stay for the next switch-on.
- **Normal-play cost with the row off** (estimated from the code, not measured in game): per DrawIndexed / DrawIndexedInstanced
  the existing `CensusGate` flag test (`g_censusOn` first: one load + branch, as since phase 108); per Present one flag + four
  empty-container checks; per created shader ~3.4 us (once per distinct bytecode, loader thread) + one SRW lock + a map insert; per
  CreateInputLayout one short text (~1-2 us). Memory: one `ShInfo` (~150 B) per distinct bytecode, bytecode up to 24 MB (+ the
  interesting PSs), the layout texts (a few hundred B each, at most 16384), the existing static tables (~0.7 MB). No draw-time state
  read, no query, no tint while off.
- **New hook: `CreateInputLayout`** (device vtable 11, `hkCreateInputLayout`, WITH_DLAA only): the layout's element list
  (semantic, format, slot, offset, per vertex / instance, step) as text per layout object (`CensusNoteLayout`, an SRW-locked map,
  16384 max) -- D3D11 cannot read a layout's elements back from the object; draw.txt prints it for the bound layout.
- **The double Insert with the view ON** (`CaptureRequest` -> `CensusOnCapture`; also the Capture now row). View OFF: nothing
  changes (exactly as before). ON:
  1. The capture's folder name is fixed AT THE KEY (`Cap::g_nextSub`, `shimmer_<date>_<time>\`; `SelfTestStep` uses it) so the
     census can write into it from the next frame on: `<capture>\census\`.
  2. A census **MARK** (as Ctrl+Shift+F6; `MarkNow`) whose picture is `census\tinted.png` = the frame right after the key with
     every suspect tinted.
  3. The **armed frames** = the 3 frames after the key (`kCapArmFrames`): every suspect pair drawn there, at its FIRST draw
     (its state bound; `CapFirstDraw`), gets `census\<vs8>_<ps8>\` -- `CapDecide`: a FULL dump (`DumpPair`: `vs.dxbc` / `ps.dxbc`
     + `vs.txt` / `ps.txt` = D3DDisassemble, `tex_tN.dds` for every declared PS t-slot, `ps_cb0..7.bin` / `vs_cb0..7.bin` = the
     bound D3D11.1 windows, `draw.txt`), or a LINK when the pair was fully dumped earlier this session and that folder still exists
     (`draw.txt` with the state at this draw + the earlier folder; a capture_keep-deleted folder = dumped again), or TEXT ONLY past
     the budget (48 full dumps per capture, `census_max_mb` for all census dumps of the session). An occlusion query around EVERY
     draw of a suspect pair in the armed frames = its coverage (pixels, both eyes in VR); the query ring is 512 now.
  4. `draw.txt` (every dump, also the census_dump ones now): the census entry, **WHY** it is a suspect (`Census::WhyText`, one line
     per suspect kind with the facts), the state AT THIS DRAW: blend / depth-stencil / rasterizer / topology, every declared PS
     t-slot (format, size, mips, role) + samplers, then `DrawText`: the draw call with all its arguments, pass flags + the overscan
     shift, viewports, scissors, RT0..7 + the depth target (view + resource), the input layout elements, vertex buffers (stride,
     offset, size), the index buffer, VS textures / samplers, every PS / VS constant buffer b0..b13 (window + size). Geometry
     contents are NOT saved (said in the file).
  5. Textures refused only because the staging in flight is full (192 MB) are grabbed at a LATER draw of the pair within 90
     Presents (`CapLateTextures`; noted per slot in index.txt: it can be another mesh's texture).
  6. The capture's own frames are **untinted** (`TintHeld()` = `g_testRunning && g_testShimmer`): on_N / off_N show the real
     picture. After its sets: one **picture.png** per pair with ONLY that pair tinted (kHiFrames Presents each, the biggest
     coverage first, at most 16: `CapPictureOrder`); taken after the capture's frames, so a pair that left the screen shows nothing
     (index.txt says when each was taken). None in present-layer mode or when the view was switched off.
  7. Then `census\index.txt` (`CapIndexText`: the head explains every file; per pair the folder, VS / PS constants, suspect kinds,
     draws + coverage in the armed frames, the action / link, the picture, WHY, the per-slot texture status) and
     `census\dlaa_census.txt` (the whole census at that moment), written by the census writer AFTER every file job of the capture
     (FIFO; stage 3 waits until every capture grab is mapped = queued).
  8. `CaptureFinishTick` waits for `CensusCaptureBusy()` before the zip (hard stop: 3600 + 300 Presents after the key; a device
     change ends it). `Cap::FinishJob` now packs the `census\` subtree too, entries `census/<pair>/<file>`; `BugReport::PackGroup`
     puts every `census/` file into the **_main** zip (the one the player always attaches; more parts when big). README.txt in the
     capture explains the folder.
  9. The writer queue (256 jobs) is protected: `PumpGrabs` maps a grab only while fewer than 192 jobs wait (a capture makes
     hundreds of grabs in one frame); the rest stays in flight for a later Present.
- **Files.** `src/census.h` (`WhyText`, `CapAction` / `CapDecide`, `CapRank` / `CapPictureOrder`, `CapRow` / `CapIndexText`),
  `src/census_run.h` (live switch, code caps, `DrawArgs` / `DrawText` / `ResText`, the layout table, `DumpPair` shared by both
  dump paths, `CapRun` / `CapFirstDraw` / `CapLateTextures` / `CapTick`, `MarkNow`, the new entry points), `src/inject.cpp` (the
  row, Save / Reset, the CreateInputLayout hook, the full draw arguments into `CensusRun::Before`, `CaptureRequest` /
  `SelfTestStep` / `CaptureFinishTick` / `FinishJob`, README.txt text), `src/bug_report.h` (PackGroup), tests (below),
  `tests/menu_shot.cpp` (the row + `tuning-menu-bug-report.png`), `lang/template.pot`, README / KEYS / dlaa.ini.sample.
- **Tests (local).** census_test 223 checks (+ WhyText, CapDecide, CapPictureOrder, CapIndexText; the create-time cost
  print); bug_report_test (+ census/ -> _main); settings_roundtrip 107906 checks from an empty folder (`CensusLiveRules`: hidden
  + refused without the PS hooks, Right / Left / key live, the row follows the key, view off = no census part at the double
  Insert, view on = armed frames n+1..n+3 + the folder inside the capture + a MARK with tinted.png + the zip waits (and stops at
  the deadline) + a second capture is left alone, TintHeld, CaptureRequest names the folder at the key; `CensusRules`: census = 1
  shows on, Save writes census 1 / 0 after Left / Right flat + VR, Reset removes it and keeps census_dump / census_max_mb);
  drawid_harness 160316 / 160362 / 160362, cutout_mips 390, pixel_reader 320, water_ps, shadow_lock 68, sharpen_nis 62,
  hotkey_scan 42, lod_scope 239, bug_report 100 and every other CI test pass; settings_check.py, feature_check_test.py (42), lang
  extract --check + check pass; menu_shot writes the row (tuning-menu-bug-report.png). Release DLL CRC32 C4111F50, 5578240 bytes. Log formats: `cl /Zs /DDLAA_FMT_CHECK` on inject.cpp clean.
- **Not verified (nothing in game yet):** switching on live mid-drive (do the pairs fill in, does the tint appear at once); the
  census part of a real capture (folder layout, file count, the zip parts, the time it adds before the zip); the per-pair pictures
  (tint alone, after the sets); `tinted.png` timing (the frame after the key); the CreateInputLayout hook in both games (and with
  other overlays hooking the device); `DrawText` getters on the game context; the create-time cost and the idle bytecode size on a
  real session (the level-4 census line now prints "bytecode kept .. MB (not kept N), input layouts N"); VR (both eyes'
  coverage, the mirror-window pictures).

### Phase 110b: census noise fix -- cut-out verdict per drawn texture, fixes count only while ON, cheaper tint

The user's first real drive with the census on (ETS2 flat, Norway, 2026-11-15, `cutout_mips = 1`, `wire_widen = 0`, `pole_aa = 0`)
tinted almost all vegetation, grass, bushes, trees, far forest and fences orange: 31 suspects, 16 of them cut-out pairs whose
reason was "patched", "waiting for the first discard draw", "game mips keep coverage", "soft alpha", "coverage outside 2..60 %"
or "worker queue full". The GPU-per-pass line went from mod 3.27 ms to 11.56 ms / forward 5 -> 12 ms with the view on.

- **The bug.** `FirstSight` set `cover.cutReason` from the texture bound at the pair's first draw but never re-judged; the
  verdict stayed the one made at the pair's creation (reason "not seen by the uploader" = suspect). The three later re-checks
  re-judged only when the reason differed from the (never judged) first one, so a pair that read "patched" at first sight kept
  its suspect verdict forever (even "no loss (game mips keep coverage)" pairs were listed). And one texture's reason was the
  pair's reason, while a tree PS (a9d39be8, 438d1a63) draws hundreds of textures.
- **The new cut-out rule (`census.h`: `CutClassOf`, `CutTrack`).** Each phase-77 decision is OK, WAIT or BAD:
  - OK: patched (waiting for its discard draw), applied, no loss, **soft alpha**, **coverage over 60 %**, no texture bound.
  - WAIT: analysis pending, **worker queue full** -- re-checked at later draws, never tinted, listed as known with the reason.
  - BAD: cutout_mips = 0, not BC3, the shape rule, never seen by the uploader, and the new **coverage under 2 %** (`kCutSparse`:
    `WhyOfReason` now splits phase 77's "coverage" by cov0).
  A pair is a cut-out SUSPECT only while a BAD texture was DRAWN in the last `kCutWindow` = 300 Presents (`CutTrack` per pair:
  per class the last reason, its Present and a count). Every checked draw notes its own texture (`CutReasonDraw`: view on =
  every draw of a cut-out pair, view off = 1 in 8; a view-pointer memo answers for 30 Presents, then the phase-77 table is asked
  again). The tint follows the DRAW: a cut-out pair's draw is orange only when ITS texture is BAD. Live: a texture the loader
  patches later is OK at its next check (its tint stops within ~30 Presents); the pair verdict follows after the window (pairs
  that left the screen are re-checked at Present every 30 Presents).
- **Why soft alpha and coverage over 60 % are OK (evidence).** The capture `captures\census_2026-11-15\shimmer_20261115_104831\
  census\` holds the alpha texture of every cut-out pair (DDS read back from the GPU, every mip). Measured coverage at the PSs'
  discard cut (alpha < 0.049988, `lt ... l(0x3d4cc000)`) per mip, worst mip relative to mip 0, down to the 4 px mip:
  soft alpha 07dfaa00_cfc52d43 / 0dfced74_180589ca / 9d73eba3_3c3197f0 (256x2048, cov 28 %, 27 % soft texels) 1.09;
  0dfced74_a710b6a2 (512x256, 79 %) 1.02; 3847be86_2d7ed0e6 (63 %) 1.00; 9d2904cd / d87f5280_2d7ed0e6 (96-97 %) 1.01; coverage
  over 60 % 07dfaa00_c55c787d / 4186dac5_b97c44a3 (69 %) 1.07, c8dddb32_438d1a63 (100 %) 1.00; no loss 5e03b1ca_41c3064e 1.05,
  c2ec5608_a9d39be8 1.04. The game builds soft alpha mips with a box average, and an average only spreads alpha past a low cut;
  a texture over 60 % is mostly solid. None loses coverage, so they count as "game mips OK", in line with the phase 77 / 107a /
  109f analysis (soft alphas skipped on purpose). A sparse alpha under 2 % is the opposite case (1-texel lines that the game's
  0.5-threshold mips drop) and stays a suspect. For comparison the not-yet-applied leaves keep 0.93 with the game's mips, and
  the one queue-full texture (8fcd62e3_a9d39be8, 1024x1024, 29 %) keeps >= 0.93 down to 8x8 and 0.65 at 4x4: a mild loss in the
  last mips only (it keeps the game's mips until the game uploads it again: a missed patch, not a census verdict problem).
- **Fixes count only while ON (`Cover` switches, `ThinFixOn`).** thin: wire pairs and solid kinds A..G = wire_widen (its live
  Alt+F12 state), kind D = wire_widen or pole_aa, kind H = pole_aa only (SolidOnDraw skips H), the game-widened power line =
  power_line_fix; pixel-reader / water-like: the phase-97 rule = water_overscan_fix, the 109a twin = pixel_reader_fix, and
  `jitter_overscan = 0` covers them (no off-by-one read). `FixMaskNow` at every Present: a switch re-judges every pair (one log
  line). The why text says "its fix wire_widen is OFF". d87f5280_2d7ed0e6 (pole body, kind D) was "covered thin" in the user's
  file although wire_widen and pole_aa were both 0; it is a thin suspect now.
- **Replay of the user's 31 suspects (census_test, `Phase110b`)**: 16 remain -- 15 thin (2a9f326e_e19e0136 also unknown-VS) and
  7fcd07d6_b67da69f unknown-VS; all 16 cut-out-only pairs are KNOWN (6 patched / applied, 2 no loss, 5 soft, 2 coverage over
  60 %, 1 queue full = waiting). Note for phase 111: 4 of the thin pairs are cut-out pairs (0dfced74_180589ca 0.36 px/tri,
  c8dddb32_438d1a63, 2f9ff4a3_438d1a63, d87f5280_2d7ed0e6 0.15); their occlusion pixels count only the samples that survive the
  discard, so px per triangle under-reads them by the alpha coverage (28 % for 180589ca: ~1.3 px/tri rasterised).
- **Tint cost.** The tint re-drew every draw of every suspect pair: 2.93 M re-draws in 6304 frames = 465 per frame, mostly
  vegetation (sum of the pairs' average occlusion pixels per draw 75.9 k). The user's file under the new rule: 154 draws per
  frame (33 %), ~29 % of the triangles and ~4 % of the pixels (the remaining suspects are thin). The per-class GPU numbers are
  bind-to-bind spans with GPU waiting time (post fell 3.8 -> 0.1 ms while forward rose 5 -> 12 ms; the scene span rose only
  12.4 -> 13.4 ms), so the real tint cost was nearer 1 ms than 8 ms; expected after 110b: well under 0.5 ms (not measured in game
  yet). New: the periodic census line prints the tint GPU time, sampled (one frame in 120: up to 256 tint re-draws bracketed by
  timestamp pairs inside a disjoint query, scaled by re-draws / timed; an upper-bound estimate), tint re-draws per Present, a
  safety cap of 4000 re-draws per Present (counted when it bites), cut-out texture checks + memo share and the waiting cut-out
  pairs. The occlusion queries stay at <= 8 per Present (32 samples per suspect pair, 8 per thin candidate).
- **Also.** `HeadText`'s buffer 1024 -> 4096 bytes (the KINDS line of the 2026-11-15 file was cut: "...with a VS outsid");
  the header names pole_aa, power_line_fix, pixel_reader_fix and the new rules; the per-pair entry prints "cut-out textures
  (checked draws): OK n (last ...), waiting n, BAD n"; the KNOWN list prints the cut-out reason. `inject.cpp` `kWhyN` 8192 ->
  65536 (a town streams 1500+ BC3 textures; at 8192 about one in six collided -> a false "not seen by the uploader" = BAD).
- **Files.** `src/census.h`, `src/census_run.h`, `src/inject.cpp` (WhyOfReason + cov0, kWhyN), `tests/census_test.cpp`,
  README "Finding flicker", this section. No menu string changed.
- **Tests (local).** census_test 279 checks (+ `Phase110b`: reason classes, CutWorse, mixed textures per pair, the live window,
  fixes off / on per kind, WhyText names the fix that is off, the Norway replay 31 -> 16); every CI test, settings_check.py,
  feature_check_test.py, lang extract --check + check.
- **Not verified (nothing in game yet):** the tint following each draw's texture (trees with mixed textures), the live un-tint
  when a texture is patched, the sampled tint GPU figure, the cut-out check cost with the view on (the CPU slow-path figure).

### Phase 111: the census suspects of the user's Norway capture triaged and fixed + the census in VR

Source: the user's double-Insert census capture `captures\census_2026-11-15\shimmer_20261115_104831\` (ETS2 flat, Norway coast
road, `wire_widen 0`, `pole_aa 0`, `cutout_mips 1`; taken with the phase-110 build: the tint was still the pre-110b one). The 110b
replay left 16 real suspects. The user: "it flickered on and off, those are all things not added to the DLAA mod yet".

#### 111a: triage (evidence, not guesses)

Per pair: its `picture.png` (the pair alone tinted; the camera was nearly still, so the pictures line up with the capture frames),
its textures (DDS read back), the PS disassembly, `draw.txt`. Flicker was measured on the 12 consecutive `rewind_*` frames (the real
play stream before the key): a pixel whose luma repeats with the 8 jitter phases (frame i = frame i + 8) but changes inside a cycle
is flicker the JITTER causes ("J" = within-cycle std minus the same-phase difference; the whole frame 0.035). Pair masks were eroded
to separate a pair's interior from its edges against sky / grass.

| pair | what it is (evidence) | flickers? | action |
|---|---|---|---|
| d87f5280_2d7ed0e6 | road delineator / pole BODY, 57 instances in 1 draw, 312 indices (pole texture) | **yes**: the far post's luma follows the jitter cycle 119-144 (period 8 exactly), J max 8.7 | already fixed by `pole_aa` (kind D) -- it is OFF in the user's ini |
| 2a9f326e_e19e0136 | the posts' reflector / stripe BAND, same 57 instances (sign atlas t6); VS 2a9f326e was not in kind H's set | yes (same posts; cyan reflector dots in tinted.png) | VS added to pair A's VS set (OSGN byte-identical to 07dfaa00's) -> `pole_aa` covers it |
| db9404ad_a761133a | forward re-light of that band (same instances; reads t10/t11/t13..15 at the pixel, writes RT0 without blending: the deferred colour + a headlight glint) | follows the band | known pair, covered while `pole_aa` is on |
| 7fcd07d6_b67da69f | skinned mesh (BLENDINDICES) with the far-wire PS (kind A; red painted wood texture); 0 px in the capture (off screen) | unclear (never on screen) | VS added to pair A's VS set (OSGN byte-identical); `wire_widen` covers it; the phase-80 static gate keeps animated draws undithered |
| 07dfaa00_2585159b | sign / road-furniture atlas (same t6 as e19e0136), 2 draws, 144..2664 indices, 0.08 px/tri; pair A's maths without the gloss | unclear (not located: ~42 px per draw, no picture) | **kind I**: new bit-exact port `PSSolidI` + GSolidA, `wire_widen` only |
| 0dfced74_180589ca | roof ladders / snow guards (256x2048 lattice alpha, 28 % coverage, the orange dots along the green house's eaves) | slight at its edges only (eroded interior J 0.12) | not thin: the occlusion query counted only the 28 % that survive the discard (0.36 -> ~1.3 px/tri rasterised) -> the thin measure is now alpha-corrected (111c) |
| 07dfaa00_c92c7c22 | far building facades on the hill (window / wall atlas) | no (interior J 0.03) | known pair (dense far mesh, no gaps) |
| 9d73eba3_5396e5a9 | far industrial building / roof | no (0.03) | known pair |
| 5ebed025_7c55acee | far town houses, instanced low-poly boxes (12..174 indices) | no (0.02) | known pair |
| 97d9c72d_0a1ed38a | the window-light forward pass of those houses | no (0.02) | known pair |
| 3c957c7c_18e8e355 | ground strips: the path on the bank, the kerb edge, the shore line (rock-grass texture) | not the strip: the flicker there is the grass blades over it | known pair |
| 07dfaa00_ad165830 | grass-on-ground blend strips (grass albedo + BC4 noise mask; cyan on the shore / boathouse ground) | no | known pair |
| 1ec77518_b8636556 | far AI / parked cars (car atlas + reflection cube, 2400..3700 indices) | no (only the building's window edges behind) | known pair |
| 8ba7d8da_fd5e16e5 | far car glass / lamp overlay (additive forward, ~1 px per draw) | no measurable | known pair |
| 2f9ff4a3_438d1a63 | far grass / hedge cards (4096x1024 grass alpha, ~7 px per draw) | no measurable | known pair |
| c8dddb32_438d1a63 | flower clumps (instanced cards, alpha fully opaque) | no on the flower patch (white flower pixels d2 1.7 vs the post next to them 17) | known pair (judgment: the least certain entry) |

What the capture shows really flickering with the jitter (J map): the **power lines** (game wires: `wire_widen`), the far **lamp
posts** (ccd6b6d1 + b67da69f: `wire_widen`), the **delineator posts** (`pole_aa`), the skyline tree tops (far cut-out trees, outside
the 16) and wind-blown grass. Almost all of it is ALREADY handled by the two opt-in fixes the user had off.

#### 111b: the fixes (all opt-in, as before; no default changes)

- `src/wire_widen.cpp` / `.h`: pair A's VS set + `kSolidVsA3` 2a9f326e and `kSolidVsA4` 7fcd07d6 (kinds A, C, G, H and I use that
  set). Kind **I** (`kSolidI` = 9, `kSolidKinds` 9): PS 2585159b, `PSSolidI` (pair A without the gloss: `o1 = cb0[1]`), GSolidA,
  replay kind 2. ShaderCache `kSolidPsI` (appended after `kCensusTintGbufPs`), CMake fxc validation + embedding, `EnsureSolid`
  creates it, inject.cpp's first-draw log names it ("sign / road-furniture atlas").
- Enable: `wire_widen = 1` (Alt+F12 live) for kinds A / I and 7fcd07d6; `pole_aa = 1` (row "Thin pole fix", Ctrl+Shift+F4) for the
  delineator band (kind H with VS 2a9f326e) and the body (kind D).
- Risk: kind H with 2a9f326e dithers every e19e0136 draw of that VS under `pole_aa` (road-sign faces drawn instanced through it too,
  as already for 07dfaa00 since 109d). Kind I is a sign atlas: if far sign frames look fainter with `wire_widen`, that is the dither.

#### 111c: the census

- **Known pairs** (`census.h` `KnownPairs` / `KnownPairIndex`, `Cover::knownPair`): 11 entries by full VS + PS checksum, each with the
  kinds it covers (thin only), the switch it needs (`kKnownFixNone`, or `kKnownFixPole` for the reflector re-light) and the reason
  with the evidence (the file prints `known pair (phase 111): ...` under the KNOWN list; a pole one with `pole_aa` off says "its fix
  pole_aa is OFF"). A known entry never covers a BAD cut-out.
- **Alpha-corrected thin measure** (`Census::ThinPixels`): a sampled query of a cut-out pair records the coverage at the 0.05 cut of
  the alpha texture drawn (`CutCovDraw`: the lowest over the discard slots), from phase 77's analysis: `CutoutMips::Plan::covCut`
  (new: the share of decoded mip-0 texels >= the cut, also for soft alphas, over the decoded rows at an early stop), kept per texture
  next to the reason (`Cutout::g_whyCov`, 0 = unknown; `CensusWhy(r, &cov)`). The thin rule then counts px / max(cov, 0.05). Unknown
  coverage (cutout_mips = 0, not BC3, not analysed yet) = as measured. The file says how many samples were corrected.
- **Replay** (`census_test` `Phase111`): the 31 suspects of the 2026-11-15 file -> with the user's ini (wire_widen 0, pole_aa 0)
  **4 remain**: 2a9f326e_e19e0136, d87f5280_2d7ed0e6, db9404ad_a761133a (pole_aa off) and 07dfaa00_2585159b (wire_widen off); with
  `wire_widen = 1` + `pole_aa = 1`: **0**.

#### 111d: the census in VR (audit + fixes)

Checked in the code (no VR session): what holds already, what was wrong.
- **Menu row / key**: "Show unfixed shaders" hides only when `CensusUsable()` is false (no PS hooks / device change), in both modes;
  the VR panel (quad layer or in the eye pictures) builds the same rows; `key_census_view` is read in the shared debug-key block.
  settings_roundtrip: the row is SHOWN in VR with `menu_show_all` off and the key switches it on / off in flat and VR.
- **Legend**: the status box (`CaptureStatus` -> `CensusStatus`) is drawn into each eye picture in VR (`drawCapStatus`, also with
  the quad layer, which carries only the panel and fps box) -- the 10 s legend shows in the headset.
- **Tint in both eyes** -- FIXED: the safety cap (`kTintMaxPerFrame` 4000) counted per Present, so in VR a cap that bit in the second
  eye pass tinted the first eye only (binocular flicker). Now counted per WORLD PASS (`g_passSeq`), VR `kTintMaxPerFrame / 2` per eye
  pass: the same draws are tinted in both eyes. The tint decision itself is per draw from per-pair state (identical in both passes);
  G-buffer RT2 / forward RT0 as before.
- **Thin measure per eye**: each occlusion query brackets ONE draw in ONE eye pass at that eye's render size, so px per triangle is
  per eye (not doubled / halved). The 8 queries per Present are shared by both eyes (the cap is per frame). FIXED: thin samples are
  no longer taken in a MIRROR pass (a mirror view is smaller: the same mesh read thinner there; flat too).
- **Counting**: frames seen = Presents; draws per frame count both eyes in VR (now said in the file). New per pair: the world passes
  it was drawn in (1st / 2nd / later; VR = the two eyes) printed as "world passes drawn in".
- **Capture (double Insert)**: the armed frames are Presents, so both eye passes of each are armed; coverage sums both eyes (as
  documented). `draw.txt` now says the VR world pass and its eye (`VrsDecideEye`: certain sources only, "eye 0 = RIGHT eye", else "eye
  not certain"). Pictures -- FIXED: in VR they were the desktop mirror window (back buffer, the runtime's choice of eye) and none at
  all in present-layer mode; now a due picture is taken at **eye 0's blit** (the RIGHT eye's picture after DLAA, before the status box
  / panel are drawn on it: `CensusOnEyeBlit` -> `PicAtEyeBlit`), the back buffer only when that eye texture cannot be saved (format not
  RGBA8 / BGRA8 / R10G10B10A2, MSAA or an array: one warning, then the old way) or no eye blit served it within 3 Presents.
  index.txt names the source ("Pictures ... are taken from: VR eye 0 (the RIGHT eye) after DLAA, at its blit").
- **Per-eye rules**: cut-out reasons are per texture (the same in both eyes); the 109a twin is bound only when viewport 0 starts at 0,0
  -- the VR eye passes render into their own eye targets (the eye map is keyed by the RT), so they start at 0,0; the census still
  counts a PS with a twin as covered when a draw skipped it (no per-draw record). The overscan rule (`jitter_overscan`) is global.
- **Cost (VR, view on)**: per draw as flat x two eye passes; the queries (8 / Present) and the tint cap (now 2000 per eye pass = 4000
  per Present) stay per frame. Not measured in the headset.

#### Phase 111 tests

See the report numbers below; harness S107: the two VS OSGNs vs 07dfaa00 (field compare + byte for byte), PS 2585159b's input = pair
A's, `PSSolidI` vs the game bytecode bit-exact on 4 targets, GSolidA + PSSolidI 0.06 px ribbon, kind -> GS / replay mapping incl. I
(game blobs `captures\vs_2a9f326e.dxbc`, `vs_7fcd07d6.dxbc`, `ps_2585159b.dxbc`, copied from the census dump). census_test
`Phase111`: ThinPixels, the 180589ca correction, the known list (lookup, a changed checksum is not known, switch, why text, never a bad
cut-out), the new set entries / kind I by checksum, the real capture's checksums (local), the Norway replay both ways.
settings_roundtrip `CensusLiveRules`: the VR / flat row + key, the tint cap per pass, the VR picture queue rule.

#### Not verified (needs the game)

- Flat: with `pole_aa = 1` the delineator posts (body + reflector band) stop blinking; with `wire_widen = 1` the far lamp posts and
  power lines; kind I's look (sign frames); the census file listing the known pairs; the alpha-corrected thin samples count.
- VR (headset): the row + Delete key + legend in the headset; the tint identical in both eyes (no eye-only colour); tinted.png /
  picture.png from the right eye (format accepted? else the log warning); draw.txt's eye line; the cost line with the view on.

### Phase 112: one "Picture fixes" preset row (Standard / Off / Custom) + key_picture_fixes

The user (2026-11-15): "There are so many fixes and menu items now -- thin pole fix, wire widening, this fix, that fix. It's getting
overwhelming. There needs to be a standard: this improves this; if you have issues, disable it. Good for live comparison in game."
So every fix the mod adds against an artefact (flicker, ghost / trail, shimmer) is ONE preset, built like the phase 105b Sharpen
preset (`src/sharp_preset.h`): `src/pic_fixes.h` (pure logic, both builds) + inject.cpp (row, key, LoadConfig / Save / Reset).

- **Standard** (default) = every fix at its TESTED default = exactly the code defaults of phase 111 (no behaviour change for a player
  who never touched a fix). **Off** = every fix in the set off, LIVE, for comparison (DLAA / DLSS itself stays on: that is Mode).
  **Custom** = the player's own value per fix; the fix rows are shown only then (as Halo limit / Sharpen colour under Sharpen preset).
- ONE table, `PicFixes::kDefs` (key, Standard value, Off value, range, live). A fix whose Standard value equals its Off value is not
  in Standard yet (an opt-in); moving it in = its `standard` value there, one line. `pole_aa` and `wire_widen` move into Standard
  after the user's flat + VR test (comment in the table); `cutout_mips` too once decided (its default has been 0 since the 77b car
  sparkles).
- A hand change of ONE fix -- its row, its own hotkey (`key_shadow_lock`, `key_pole_aa`, `key_mv_dilate`, `key_mv_conservative`,
  `key_wire_widen`) or a fix line in dlaa.ini that differs from Standard -- makes the preset Custom (`PicFixTouched`: the values shown
  before the change become the Custom set). With the menu closed (a hotkey) a 3 s note in the status box (the bug report's box,
  flat and VR) says "Picture fixes: Custom / <row> changed".
- **key_picture_fixes** (default `Ctrl+Shift+F7`; free: Ctrl+Shift+F1..F6 are taken, F7..F12 were not; not Home / Delete / Insert /
  End / PageUp / PageDown): Standard <-> Off; from Custom -> Off and the next press back to the SAME Custom values (`g_picBack`,
  `g_picCustom`). Beeps: Standard one high, Custom two high, Off one low. A 3 s note "Picture fixes: Off / Ctrl+Shift+F7: back to
  Standard". On the Hotkeys page ("Picture fixes Standard / Off").
- **The row** "Picture fixes" is the first row of the Picture group (`MR_PICFIX`); Left / Right: Standard -> Off -> Custom -> Standard.
  The fix rows follow it (`MR_BIAS` .. `MR_FXCUTOUT`; the three wire rows moved here from Compare and test), each with its own hide
  rule on top of "Custom only" (phase 87: hidden, never grey). The row (and so its fix rows) hides while the main scene runs no
  DLAA, like the other DLAA quality rows: every fix acts on the jittered / DLAA'd picture; the key still works. `kMaxRows` 96 -> 112
  (104 rows).
- **dlaa.ini** `picture_fixes = standard | off | custom`. LOAD (`PicFixes::Resolve`): no key -> standard when every fix value in the
  file (the default where a key is absent) is the Standard one, else custom; `standard` with a differing fix key -> custom (the value
  kept, a WARN); `off` -> Off, and the file's values are the set the key returns to (standard when they match it, else custom).
  SAVE writes `picture_fixes` and the 13 fix keys only for a Custom set (Custom, or Off over Custom); Standard / Off over Standard
  REMOVE them (an empty value), so a later change of a Standard value reaches the player. RESET = Standard (all 14 keys removed).
  LoadConfig first sets every fix to its Standard value (a key absent = Standard), then applies the preset (`PicFixApplyRaw`).
- **Live switching** (`PicFixApplyLive`, one log line `picture fixes now <preset> (<via>, Present #N): key=value ...` that
  `scripts/feature_check.py` takes as a live change): each switch through the path its own row / key uses -- the shadow lock via
  `SetShadowLock` (from the next slice set), Wire fix: motion via `SetMvDilate` (the DLAA features recreate: a short history reset,
  like a model change), the bias strength / outside AA into SceneDlaa; the rest are the per-draw / per-pass switches their render
  code already read every draw (verified per fix below).
- **Startup-only parts**: `cutout_mips` patches the game's textures when they load (77b: once drawn see-through), so it cannot be
  undone live: the row / preset change the SETTING (`g_cutoutCfg`), the running value `g_cutoutMips` is fixed at the start; the row
  reads "on (next start)" / "off (next start)" until then. `pixel_reader_fix`'s twins are made when the game creates its shaders:
  they are built at the start unless the start is Custom with the fix off (`g_prFixBuild`); its draws gate on the live switch, so
  Off / Standard work live; on after such a start = the next start (the row reads "on (next start)", the live log line says so).
- **Census** (phases 108-111): `CensusRun::FixMaskNow` reads the live switches, so with Off the pairs those fixes cover are suspects
  again (re-judged at the next Present) -- correct and useful for "is this flicker one of ours?". The reader bit also needs the twins
  (`g_prFixCfg && g_prFixBuild`).

#### The inventory (every per-fix key / row / hotkey of phases 49-111), and the decision per key

In the preset (`PicFixes::kDefs` order = the fix rows' order):

| fix (menu row) | dlaa.ini key | phase | in Standard | Standard | Off | live | row hidden also when |
|---|---|---|---|---|---|---|---|
| Light trail fix | `dlss_bias_mask` | 49 | yes | 100 | 0 | yes (SceneDlaa bias strength) | the main scene runs no DLAA |
| Steady own shadow | `shadow_lock` (+ `key_shadow_lock`) | 103 / 105a | yes | 1 | 0 | yes (next slice set) | no draw hooks / did_shadow / NO_OVERWRITE map, no DLAA |
| Thin pole fix | `pole_aa` (+ `key_pole_aa`) | 109d | **no** (test feature) | 0 | 0 | yes | no PS hooks / solid shaders dead, no DLAA |
| Wire fix: motion | `dlaa_mv_dilate` (+ `key_mv_dilate`) | 60 | yes | 1 | 0 | yes (DLAA features recreated) | - |
| Wire fix: depth | `mv_fwd_conservative` (+ `key_mv_conservative`) | 60 | yes | 1 | 0 | yes | the Glass and fence fix is off |
| Thicker wires (test) | `wire_widen` (+ `key_wire_widen`) | 61-68, 107b | **no** (experimental) | 0 | 0 | yes | - |
| Power line fix (new row) | `power_line_fix` | 109b | yes | 1 | 0 | yes (per forward draw) | the Glass and fence fix is off |
| Lit edge fix (new row) | `pixel_reader_fix` | 109a | yes | 1 | 0 | yes while its twins exist | `jitter_overscan` = 0 |
| Lit surface fix (new row) | `light_redraw_jitter` | 55 | yes | 1 | 0 | yes (per lighting bind / draw) | - |
| Roof shadow fix (new row) | `light_fs_jitter` | 78 | yes | 1 | 0 | yes (per full-screen light draw) | - |
| Water block fix (new row) | `water_overscan_fix` | 97 | yes | 1 | 0 | yes (per water draw; the classifier always runs) | `jitter_overscan` = 0 |
| Outside the DLAA area (new row, VR) | `outside_aa` (0 / 1 / 2) | 81 | yes | 2 | 0 | yes (per Run; shaders made lazily) | flat, or DLAA area 100 % |
| Far fence and leaf fix (new row) | `cutout_mips` | 77 / 107a | **no** (code default 0) | 0 | 0 | **no: next start** | - |

NOT in the preset (core settings, sub-knobs, tools), with the reason:

| key / row | why it stays outside |
|---|---|
| `mode`, `dlss_upscale`, `dlss_preset` (Mode, DLAA model) | the main DLAA / DLSS itself -- Off is about the extra fixes, not Mode |
| `perf_profile` (Quality preset) and what it owns: `mv_fwd_depth` (Glass and fence fix, `Ctrl+F3`), `mirror_dlaa` / `mirror_*_mode` / `mirror_mv` (Smooth mirrors), `dlaa_area` defaults | performance tiers: `low` switches the see-through depth off, the VR budget can auto-off it; one owner per key. The Glass and fence fix is the base the wire depth / power line fixes ride on (their rows hide without it) |
| `mv_objects` (Track moving parts, `Alt+F5`), `mirror_turns` | core motion / performance, not an artefact fix |
| `sharpness`, `sharp_radius`, `sharpen_type`, `sharp_halo`, `sharp_luma`, `sharp_preset` | a look, with its own preset (phase 105b) |
| `tex_lod_bias`, `tex_lod_bias_cutout`, `tex_aniso` (+ scopes) | sharpness knobs (negative bias = more shimmer, never a default) |
| `motion_blur`, `motion_blur_show` | an effect, not a fix |
| `dlaa_pre_tonemap` (Run DLAA earlier, `Alt+F7`) | where DLAA runs in the pipeline (a compare switch of its own, flat, ~1 s rebuild); a candidate for a later phase |
| `game_taa*` | the game's TAA compare tool |
| `jitter_enabled` / `jitter_phases` / `jitter_sign_*` / `jitter_overscan` | the jitter itself (water / pixel-reader fixes are the corrections of `jitter_overscan`) |
| `wire_min_px`, `wire_solid_min_share`, `wire_solid_static_only` (phase 80 dither gate), `pole_min_px`, `shadow_lock_phase`, `shadow_lock_diag`, `cutout_max_dim` | sub-knobs of a fix (startup only, ini) |
| the `mv_*` internals (draw-id twin / parent / consensus / instanced / replay / area clip ...), `did_shadow*` | motion-vector machinery and performance, not player-facing |
| `preview_*` | the profile / truck-preview screen and its debug switches |
| `census`, `census_dump`, `census_max_mb` | the tool that finds unfixed flicker (its "fix counts only while on" follows the preset) |
| VRS / turbo / fps / CPU / panel / log / bug report keys | settings, not picture fixes |
| phase 98 / 109c water at full VRS rate, phase 102 / 106 plate motion | no switch (always on inside VRS / the motion vectors) |
| `steady_edge*` (phase 89) | removed in phase 89 (old lines ignored) |

**The user's dlaa.ini (read only, 2026-11-15)**: both games' `bin\win_x64\dlaa.ini` set `dlss_bias_mask = 100`, `shadow_lock = 1`, `wire_widen = 0`, ETS2 also
`pole_aa = 0` -- all Standard -- and `cutout_mips = 1`, which is not in Standard: both resolve to **Custom** (fix rows shown,
everything as before; `settings_roundtrip_test.exe --rows-at <ini>` prints it). If `cutout_mips` moves into Standard both become
Standard.

#### Phase 112 tests

settings_roundtrip `PicFixRules` (in-process + children): the table (Standard = the phase 111 defaults, Off = all 0, the three
opt-ins), parsing / the row cycle / the key cycle / the load rule (8 cases), Off LIVE (every switch, SceneDlaa bias / outside AA,
the shadow lock's pending state) and the census fix mask Standard vs Off, every one of the 13 fix rows from Standard and from Off
-> Custom with exactly that fix changed, the fixes' own hotkey functions -> Custom (+ the note), the key Standard <-> Off and Custom
-> Off -> the SAME Custom values, the row back to the kept Custom set, the default key free (no two default bindings equal) and on
the Hotkeys page; dlaa.ini starts (8 cases flat + VR incl. the user's fix keys -> Custom, `off` over a custom set), Save (Standard
removes all fix keys, Custom writes all, Off over Custom keeps them, the key at an Off start brings the Custom set back), Reset
(removes picture_fixes + every fix key -> Standard), "on (next start)" for cutout_mips. GateCheck (every press of every row, four
rounds): the row names the preset, Standard / Off = exactly their values, every fix row hidden outside Custom and its own hide rule,
each new row = its switch. MenuRules: preset row always shown, fix rows only with Custom, flat and VR. The generic round trip covers
the 8 new rows (a "(next start)" suffix is the same choice across the restart). feature_check_test `TestPictureFixes`.

### Phase 112b: a clear census legend (what each colour means, how to capture it)

User screenshot 2026-11-15: the census view's two-line status box read "Census view: magenta pixel-reader, ora..." (title cut
off) + "cyan thin, blue water-like, yellow unknown VS" -- jargon, cut, and no word on what to do. Now:

- **Its own overlay box** (`TuningMenu::DrawLegend`, `src/menu.cpp`; text in `src/census_legend.h` `CensusLegendFill`, shared
  with `tests/menu_shot.cpp`): title "Unfixed shaders are coloured", one line per tint kind -- a swatch and the colour word in
  the tint table's own RGB (`Census::KindColour` x 255: magenta 255,0,255 / orange 255,115,0 / cyan 0,255,255 / blue 26,77,255 /
  yellow 255,255,0), then the plain meaning (lit edges read the wrong pixel / see-through leaves and fences that fade or sparkle /
  very thin objects smaller than a pixel / water the mod does not handle yet / a known object drawn in a new way) -- and two
  footer lines with the player's OWN bindings (`KeyNameUi(KA_SHIMMER_CAP)` "Press <key> twice to save it for a fix",
  `KeyNameUi(KA_CENSUS_VIEW)` "Colours off: <key>"; unbound = the menu rows' names). Dark background at 75 %, the panel's face.
- **Nothing cut**: the box width is GDI-measured from the very glyphs it draws at the build scale (`LegendMeasure`), the height
  follows the lines; `DrawLegend` only ever shrinks it to fit `maxW` / `maxH` and keeps it inside the target. menu_shot renders
  it at 1080p (1.25) and 4K (2.5) scale and fails if it had to shrink.
- **When**: 15 s (`kLegendSecs`, was 10) after every switch-on (row or key: `CensusSetLive`), and again for as long as the menu
  is open on the row "Show unfixed shaders" (`CensusLegendNow`). Not while a bug report capture runs / writes (the status box has
  the word then; `CensusOnCapture` also ends the 15 s). The mark note ("MARK n saved", 4 s) stays in the status box, with its
  OWN timer now (`g_markNoteUntil`; one timer for both used to cut the legend short).
- **Where**: flat (and the VR desktop mirror) top centre under the status box; with the menu open, beside the panel (right, else
  below, else left; no room = top centre). VR: drawn into each eye picture with the status box's stereo shift -- above the status
  box / 16 % above the optical centre, with the menu open above (else under) the panel's eye-picture rectangle (an approximation
  for the quad-layer panel: the quad covers the eye picture, so the legend must not sit under it).
- **Fix found on the way**: `MenuDrawsIntoEyes` (phase 57) did not know the bug report status box (phase 89e). With the menu
  closed (or a quad) and the fps box off (or a quad) nothing armed the eye picture, so the status box never showed in VR in that
  setup. `g_capStatusOn` (status OR legend) now arms it.
- Cost: one GDI build per text / scale change (two slots: eyes, flat), then one textured quad per eye while shown.

Tests: settings_roundtrip (shown on key / row switch-on, tint-table colours, footer = the bindings incl. unbound, the mark note
does not cut it, gone after its time, back while the menu is on the row, not on another row, not while a capture runs, off with
the view); menu_shot `census-legend.png`, `census-legend-4k.png`, `census-legend-unbound.png`.

### Phase 112c: presets everywhere -- Picture preset, a tidy sharpen block, Foveated / Panel presets

The user, 2026-11-15: "Picture fixes 'Standard' make 'Recommended'. Picture fixes = Picture preset. Glass and fence fix is still
visible and should be in Picture preset Custom. Sharpen strength and type under the preset. Try and make as many preset areas as
possible. And if there's something for sharpen, keep that neat and tidy."

- **Picture preset** (was Picture fixes): dlaa.ini `picture_preset = recommended | off | custom`; the old key `picture_fixes` and
  the old value `standard` are still read (the new key wins when both are in the file); Save writes `picture_preset` and removes
  `picture_fixes`; `key_picture_preset` (old `key_picture_fixes` read as an alias; the Hotkeys page removes the old line when it
  writes the new one). Notes / log: "Picture preset: Recommended / Off / Custom".
- **Glass and fence fix** (`mv_fwd_depth`) joined the set (`PicFixes::kFwd`, row `MR_FWD` moved right under the preset, Custom
  only). Its Recommended value is the active Quality preset's (`PicFixes::g_stdFwd`, set by `ApplyProfile` and before the load
  rule: high / medium 1, low 0 -- exactly what `perf_profile` gave it before). Ownership: Custom = `g_profExplicit[PK_FWD_DEPTH]`
  (Save writes the line, a profile change leaves it); Recommended = not explicit (the profile sets it, Save removes the line);
  Off = 0 and `ApplyProfile` skips the key while Off. The VR budget auto-off is not a hand change (`PicFixRead` ignores it).
  Ctrl+F3 / the row = a hand change -> Custom.
- **Far fence and leaf fix** (`cutout_mips`) is in Recommended (code default 1): the user confirmed far fences OK 2026-11-01;
  the risk is loader stutter on streaming bursts, which the 109r wait budget caps; it still needs a restart to change, and Off
  switches the setting off (from the next start).
- **Sharpen block**: Sharpen preset first (`off | soft | balanced | crisp | extra | custom`, Off added), then Sharpen strength,
  Sharpen type, Sharpness size, Halo limit, Sharpen colour -- those five shown ONLY with Custom. Every named preset now fully
  defines the sharpening: RCAS at 1.5 px (the code defaults; the halo / colour values were tuned on RCAS, NIS has no size / halo
  / colour knob -- pick Custom for NIS); Off = strength 0 only. A hand change of any of the five (row or Shift+F7..F10) -> Custom.
  Load rule as 105b plus `sharpen_type` / `sharp_radius` (have bits); no key + strength 0 = Off.
- **Picture group order**: Picture preset (+ Glass and fence fix and the 13 other fix rows with Custom), Sharpen preset (+ its
  five rows with Custom), Texture sharpness, Leaves and fences sharpness, DLAA area. Texture sharpness got no preset: it is one
  value (0 = off by default) and Leaves and fences already follows it ("same") and hides at 0.
- **Group presets** (`src/group_preset.h`, Recommended / Custom, one constexpr table each, the 105/112 load / Save / Custom rules):
  - Performance (VR): **Foveated preset** (`vrs_preset`): `vrs_inner` / `vrs_outer` / `vrs_passes` / `vrs_strength` = 55 / 80 / 0 / 0;
    Custom shows Foveated size, Foveated: lighting too, Foveated strength. Not in it: `vrs` (the group's main switch) and `vrs_eye`
    (a headset capability the player must see).
  - Menu panel (VR): **Panel preset** (`panel_preset`): `menu_vr_depth` / `menu_vr_dist` / `menu_vr_lock_dist` / `menu_vr_face` =
    12 / 100 / 80 / 1; Custom shows Panel depth and Panel faces you. Position / size / lock stay visible (every player places it).
  - No preset, and why: **Motion and mirrors** -- Track moving parts / Smooth mirrors / Mirrors take turns are already preset by
    the Quality preset (perf_profile); a second preset would fight it. **Frame rate** -- CPU tuning, AMD cache cores, FPS caps,
    Reflex are single independent hardware choices. **In-game UI** -- the values are the game's own config.cfg, the group already
    has "Reset to config.cfg". **FPS counter** -- turn / tilt / rotate / distance / brightness / opacity are stored per vehicle
    by the fps_profile lines (phase 51): a preset would be overwritten on every vehicle change. **Compare and test**, **Bug
    report** -- switches / actions, nothing to preset.
- The user's two dlaa.ini (read-only check 2026-11-15): Picture preset Recommended (cutout_mips 1, mv_fwd_depth 1 at
  perf_profile high, the rest absent / default); Sharpen preset ETS2 Custom (`sharp_preset = custom`, sharpness 0.0), ATS Custom
  (sharpness 0.6, no key); Foveated preset Custom in both (their own ring sizes / strength); Panel preset ETS2 Custom
  (menu_vr_dist 300), ATS Recommended.

Tests: settings_roundtrip `PresetRules` (sharpen load rule incl. type / size / Off, every built-in preset RCAS 1.5, hand changes
of all five -> Custom), `PicFixRules` (Recommended table incl. cutout_mips 1 and g_stdFwd, old key / value aliases, new key wins,
key alias, the Glass and fence fix against the Quality preset incl. Off through a profile change, user inis -> Recommended, Save
writes picture_preset and removes picture_fixes), `GroupPresetRules` (tables = code defaults, load rule, the row keeps the Custom
values, ini cases incl. the user's VRS / panel keys, Save / Reset), GateCheck (every row's hide rule); menu_shot
`tuning-menu-picture(-custom).png`, `tuning-menu-vr-performance(-custom).png`, `tuning-menu-panel(-custom).png`.

### Phase 112r: audit + performance fixes (phases 101-112c review)

Confirmed audit findings and the perf pass that cutout_mips (default ON since 112c) made necessary: the render thread is CPU-bound
in VR, so every per-draw cost that now reaches every player matters.

**Bugs**
1. **mv_fwd_depth explicit flag.** 112c set `g_profExplicit[PK_FWD_DEPTH] = (preset == Custom)` at load and on every preset switch,
   so the user's `mv_fwd_depth = 1` + Recommended armed the VR budget auto-off, hid the request and Save dropped the line. New
   `g_fwdAsked` (the ini line, Ctrl+F3, the Glass and fence fix row; cleared by LoadConfig / Reset): explicit = Custom || asked.
   Save writes `mv_fwd_depth` whenever explicit (the live value; with Off the value of the set Off returns to). The guard is split
   into `FwdGuardJudge` (testable) and its log text now says what "not set" means (not in dlaa.ini, not by the key / row, not
   Custom). The batch log line names why the budget is not applied (asked vs Custom).
2. **Census tint in a mirror G-buffer pass**: `t.hdr = !(g_gbufPass || g_mirGbuf)` (it tinted the mirror's RT0 with the HDR PS);
   passMask bit 8 = mirror G-buffer; draw.txt says "mirror G-buffer" / "mirror forward".
3. **PicFixTouched from Off**: a fix hotkey / row while Off replaced the kept Custom set with "all off + one fix". Now the change
   goes on top of `Live(g_picBack, g_picCustom)` (the fix itself keeps the value the player saw; the caller changes it from there).
4. `PicAtEyeBlit`: `if (!g_dev) return;`.
5. **Device change while the census is off**: `CensusSetLive(true)` compares the game context's device with the census `g_dev`;
   a mismatch sets `g_devBad` and refuses (no old-device tint / query / staging object is ever used).
6. **Sharpen preset kept Custom set**: `g_sharpCustom` taken when the row leaves Custom, applied when it returns (load: the
   file's values when they resolve to Custom). Session only (Save writes the values in use).
7. **Capture that never starts**: `CensusCancelCapture` (SelfTestStep's refusals: device changed / no folder) and a
   `kCapStartWait` = 120-Present timeout in the census Present (request still pending) cancel `g_cap` and clear `Cap::g_nextSub`;
   capture stage 1 also waits while the request is pending (it used to run on and write a census folder for no capture).
8. `CensusSetLive(false)` ends a Begun disjoint query and resets `g_ts.state`.
9. Smaller: the "picture fixes now" line adds `mv_fwd_depth=` and "cut-out mips setting N" (no `=`: feature_check.py reads
   key=value as a live change, and cutout_mips is startup only); DumpPair checks `Queue()` -> "not written (queue full)" in
   index.txt + a warning; a kept Custom set that is only a copy of Recommended follows a Quality preset change (Off -> Custom
   brought the old mv_fwd_depth); the sharp_preset warning lists `off`; `key_picture_preset` wins over `key_picture_fixes` in any
   order (`g_picKeyNewSeen`); a busy phase-77 lock in the census per-draw check reuses the pair's last answer (both VR eyes tinted
   alike).

**Performance** (estimates from the code paths; NOT measured in game)
- P1 `Cutout::OnDraw` -- was: while anything waited (the whole session: patched textures never drawn with a discard stay
  pending) every discard draw of every pass incl. the shadow cascades did `PSGetShaderResources(0, 8)` + 8 AddRef / Release +
  8 probes, ~130 ns x 700-1100 draws per VR frame = 0.09-0.14 ms. Now: (a) the PS's discard-alpha t-slots (census `ScanPs`
  `discardTex`, handed to `LodPsNote` at CreatePixelShader in a parallel `g_lodPsSlots` table, memoised with the class) -> one
  `PSGetShaderResources(slot, 1)` per alpha slot (usually 1; unknown = the old 0..7 batch); (b) depth-only binds are skipped
  (`g_omColorless`, set in hkOMSetRenderTargets, reset by ClearState / ExecuteCommandList / SwapDeviceContextState); (c)
  pending entries older than 60 s are dropped (`kPendMaxAgeMs`, `CutoutMips::AgedPrefix`), so `g_pendN` returns to 0 between
  streaming bursts. Estimate: ~0.01-0.03 ms per VR frame while something waits, ~0 otherwise. The SRV memo is still cleared once
  per Drain with new entries (cheaper than a selective forget: a memoised view's resource is unknown without GetResource).
  Stats line: aged out, draws by slot mask / by 0..7, depth-only skips.
- P2 loader wait: 100 ms per texture / 100 ms per s -> 4 ms / 20 ms per s; never on the render thread, the presenting thread
  (`g_plPresentTid`) or the present-layer game thread; the first waiting thread id is logged once (level 4).
- P3 `hkUpdateSubresource(1)`: `CutoutWants()` = the resource type (one virtual call) before the TLS reads, the OFXR return-address
  check and the scratch vector (constant-buffer updates no longer enter the cut-out path).
- P4 `dlaa_mv_dilate` is no longer switched by the live Off (`PicFixes::OffKeeps` / `OffOver` / `LiveOver`): every Recommended <->
  Off press recreated every NGX feature (46 ms per unit flat, 100+ ms VR, + a history reset). Off keeps its current value (also a
  start with picture_preset = off: the value of the set Off returns to); it is changed in Custom. `Off()` itself stays all-zero.
- P5 `PowerLineStamp` / `WireOnDraw`: the game-wire PS and the wire PS kind join the per-PS memo of `SolidKindCur` (`PsKindMemo`):
  one compare per draw instead of a 64-entry atomic scan.
- P6 `hkVSSetShader`: the census note only while `g_censusOn` (one bool before the TLS read); switch-on marks the VS note unknown.
- P7 create time: the DXBC checksum once for the census, PrNotePs's `PixelReader::Make` verdict handed to `CensusRun::Note`, the
  ShInfo of a new bytecode built outside the exclusive `g_lk` (lookup under a shared lock; a racing twin is dropped).
- P8 not changed: the legend is drawn only into the eye pictures (never a quad), so the eye arm while it shows is needed; it is
  bounded to the 15 s after a switch-on and the census row.

**Tests**: settings_roundtrip `Phase112rRules` (mv_fwd_depth = 1 + Recommended: explicit, the guard does not trip, Recommended ->
Off -> Custom -> Recommended keeps it, Save keeps the line; no line: the guard trips; Ctrl+F3 then Recommended stays explicit;
the kept sharpen set; the kept Recommended copy after a Quality preset change; key_picture_preset wins both orders + a file with
both); `PicFixRules` updated (hand change from Off = the set Off returns to + that fix, for back = Recommended and Custom; Off
keeps dlaa_mv_dilate; GateCheck allows Off's kept dilation); census_test `Cutout3` (colour t0 / normal t2 / alpha t1 -> discard
slots 0x2 only); cutout_mips_test `DrawSlots` + `AgedPrefix`; menu_shot `LegendFitShot` (1080p, 2160p, two VR eye sizes with the
DLL's own max width / height: fails when the legend would shrink or clip); CI smoke requires the seven census-legend PNGs.

**Needs an in-game check**: far fences / leaves still get their mips with the slot mask (a PS whose alpha the scan misses falls
back to 0..7 only when its mask is 0 -- a WRONG non-zero mask would leave that texture on the game's mips); the age-out (60 s)
does not leave near fences unpatched; the loader stays smooth with the 4 ms cap ("queue full" count in the level-4 stats line);
Recommended <-> Off no longer hitches; census tint in mirrors.

### Phase 113: the Volvo Trucks Center census capture -- 7 suspects fixed or judged, cut-out late read-back, sparse alphas, pole_aa visibility, plain-words legend

Source: the user's double-Insert census capture `captures\census_2026-11-15\shimmer_20261115_145426\` (+ `..._145520\`, the same
spot, links only; ETS2 flat, Norway, the Volvo Trucks Center by the coast road; `wire_widen 0`, `pole_aa 0`, `cutout_mips 1`). The
user: "I expect the next time I go back there those issues will be gone". 11 suspects in the file: 4 are the phase-111 pairs whose
fix was off (d87f5280_2d7ed0e6, 2a9f326e_e19e0136, db9404ad_a761133a: `pole_aa`; 07dfaa00_2585159b: `wire_widen`), 7 are new work.

**Flicker measure.** The phase-111 jitter measure (12 consecutive rewind frames; J = within-cycle std minus the same-phase
difference) does not work here: the truck was moving (whole frame: same-phase difference 0.23, within-cycle 0.10, J -0.12; phase
111's still capture had J 0.035), so every pair mask reads motion (J negative everywhere). The rewind frames were also recorded with
the census tint on. The verdicts below are therefore from the shaders, the state, the pictures and the textures (DDS of every mip),
not from a flicker number -- said so in each known-list entry.

| # | pair | what it is (evidence) | action |
|---|---|---|---|
| 1 | bdce664b_2585159b | kind I's sign-atlas PS 2585159b drawn by a new VS over the dealership's signage / facade (yellow in tinted.png, ~1 k px per draw, 54..4284 indices); 0.60 px per triangle = NOT thin, only "unknown VS" | VS added to pair A's set (`kSolidVsA5`): OSGN byte-identical to 07dfaa00's (harness S107). No suspect any more with `wire_widen` off (not thin); with it on, kind I dithers only its sub-W triangles |
| 2 | 4186dac5_9c062880 | NOT a decal here: 9c062880 is a forward RE-LIGHT + reflection of opaque meshes (reads t10..t15 at its pixel -- the 109a pixel-reader class, twinned --, adds env cube t3 x mask t4, writes RT0 without blending, depth GREATER_EQUAL, no depth write). picture.png: the whole far white house (cyan) and building parts; ~23 px per draw, 70 draws per frame, 0.12 px per triangle over only 8 samples = a dense far LOD mesh | known pair (thin): it re-colours pixels its G-buffer mesh already drew, it adds no coverage of its own |
| 3 | 07dfaa00_f8ac351d | forward GLASS: lit + fogged, dual-source blend ONE x src + SRC1_COLOR x dst, no depth write; far window / shelter panes, ~6 px per draw | known pair (thin): a transparent tint over a frame the G-buffer drew; a solid dither would punch holes in glass |
| 4 | faf4c362_e2128488 | additive glow sprites (SRC_ALPHA + ONE; texture x vertex colour, alpha squared; dynamic-indexed VS cb); 0..6 px per draw. "0.00 px per triangle" = most sprites of a draw are hidden (32..888 triangles, 0..6 samples), not a thin mesh | known pair (thin) |
| 5 | 6d2c4e63_438d1a63 | the birch / aspen trees on the right bank: 19 % of its checked draws drew a texture with NO phase-77 decision ("not seen by the uploader") | the LATE READ-BACK (113a) |
| 6 | 8fcd62e3_a9d39be8 | the tall grass along the guard rail: 14 % of its checked draws "not seen" (+ 9848 draws of "worker queue full") | the LATE READ-BACK (113a) |
| 7 | c2ec5608_a9d39be8 | far roof details on the hill (picture.png); its texture 2048 x 1024 has cov0 1.55 % | SPARSE RULE (113b): its real game mips keep the coverage -> "no loss" |

#### 113a: the cut-out LATE READ-BACK -- textures the uploader never saw, and full queues

- **Why "not seen".** The census asks the phase-77 table (resource pointer -> last decision) at each draw; "not seen" = that texture's
  mip 0 never went through the hooked `UpdateSubresource(1)`. Measured: the DUMPED tree / grass textures carry binary,
  coverage-preserving mips (6d2c4e63 t6 4096 x 1024: 37.4 % at mip 0, 35.1 .. 37.5 % on mips 1..9) and phase 77 would PATCH both
  (cutout_mips_test, the real DDS) -- so the textures the census called "not seen" are other textures of the same pairs, drawn by the
  trees on the right (orange in tinted.png) while the left bank's grass (same pair) stayed uncoloured. The paths the hook cannot see:
  (1) the game's **deferred context** -- its `UpdateSubresource` / `UpdateSubresource1` are different code in d3d11.dll (measured on
  this PC: immediate vs deferred vtable 48 / ctx1 116 point to different functions; the mod hooks the immediate one; the ATS RenderDoc
  capture shows the game creates a deferred context), (2) `CreateTexture2D` with initial data (not hooked; the ATS capture's 567
  textures are all DEFAULT without initial data, so this is the less likely one), (3) a GPU copy into the drawn texture. A full worker
  queue ("worker queue full", 88 in the 0.6 s world-load burst of this log: `loader waited for room 0 times` = the uploads ran on the
  render / present thread, which never waits) dropped the texture for good: never offered again.
- **The fix does not depend on which path**: a BC3 texture drawn by a discard PS in a colour pass whose decision is "not seen" or
  "queue full" is copied ONCE to a staging texture (`CopyResource` through the trampoline) and mapped `DO_NOT_WAIT` 2 Presents later
  (no stall; given up after 240), then mip 0 and every mip go into `OnMip0` / `OnMipL` exactly like a game upload: the worker
  analyses it, phase 77b applies our mips at its next discard draw. `src/inject.cpp` `Cutout::LateStart / LateView / LateOnDraw /
  LatePoll / CensusLate` (WITH_DLAA builds), `src/cutout_mips.h` `LateShape` (BC3, DEFAULT usage -- a late patch is an
  UpdateSubresource --, one slice, no MSAA, the phase-77 shape rule, `cutout_max_dim`).
- **Cost bounds**: one discard draw in 4 looked at (`kLateStride`; a texture is drawn every frame, found within frames), one
  `PSGetShaderResources` per discard-alpha slot + a view memo (cleared every 900 Presents: a reused view pointer is looked at again);
  at most 4 copies in flight, 96 MB copied per second; textures with a decision cost one memo probe. `Cutout::Busy()` is now true
  whenever `cutout_mips` is on (the late check needs the draw hook); the check itself starts with a counter test.
- **Census**: new reasons `kCutLate` ("being read back from the GPU for the cut-out mips (phase 113)", WAIT: never tinted) and
  `kCutNoWrite` ("cannot be patched (not a DEFAULT-usage texture)", BAD). The census's own per-draw check (`CutReasonOfView`) starts
  the read-back at once for a "not seen" / "queue full" texture (`Cutout::CensusLate`), so the view does not flash orange for them.
- **Log** (level 4 stats line): `phase 113: sparse alphas by their real mips: no loss N, rebuilt N, left N; late read-back: views
  looked at, started (unseen U, queue full Q), fed, cannot be patched, shape, busy, gave up, failed, MB copied`; one level-3 line at
  the first late read-back. **How many textures the new path covers is measured in the game only**: this capture's log has no
  per-texture count (the census counted DRAWS: 28424 of 145970 checked tree draws and 10565 of 64572 grass draws drew a "not seen"
  texture; 25344 / 9848 / 10430 checked draws of c2ec5608 / 8fcd62e3 / 6d2c4e63 drew a "queue full" one).

#### 113b: sparse alphas (cov0 under 2 %) are judged on the game's REAL mips

- c2ec5608's texture (census DDS, every mip): cov0 1.55 %, and the coverage at the 0.05 cut RISES on the game's own mips (x 1.09 /
  1.16 / 1.26 / 1.44 / 1.90 on mips 1..5, soft texels 0.2 -> 12.5 %): a box-filtered alpha, nothing lost. Phase 110b's "sparse: the
  game's mips lose it" was a guess from the 0.5-threshold rule; for 1-texel lines with threshold mips it is true.
- `src/cutout_mips.h` `SparseCandidate / RealMinRatio / SparseDecide`, used by the worker (it holds the game's mips of a cache miss):
  the worst cov_L / cov0 of the REAL mips over the mips with cov0 x texels >= 4 (`kSparseMinTexels`; smaller ones are quantisation).
  >= `kLossGate` (0.7) -> "no loss" (census OK); lower -> rebuilt like any cut-out (`Analyse(..., covMin = kCovMinSparse (0),
  lossKnown = true)`: our K_L = round(cov0 x texels) binary mips; 77b applies them only on discard draws, as always); an empty alpha
  -> no loss; fewer than 4 passing texels at mip 0 or a real mip missing -> stays "coverage" (census "sparse", BAD). The final plan is
  what the hash cache keeps.

#### 113c: `pole_aa` -- can the band make a post vanish? Yes: fixed

The user turned the Thin pole fix on after this capture: "the poles disappeared". The cyan tint going away is expected (covered), but
harness S107 (f) (new) measured the real thing: a delineator post (3.5 cm: 1.0 px at 55 m, 0.55 px at 100 m, 0.37 px at 150 m; two
faces of w / 2, the game's 8 jitter phases on both paths, 64 frames, per column: the ink, the share of frames the column shows the
post, the longest run of frames with nothing):

| post | game raster: shown / longest gap | 109d pole mode (W 1.5, per-pixel noise): shown / gap | phase 113 (W 1.0): shown / gap (95 % of columns) |
|---|---|---|---|
| 1.00 px (55 m) | 100 % / 0 | **69 % / 4** | 100 % / 0 (0) |
| 0.55 px (100 m) | 56 % / 2 | 54 % / 7 | 55 % / 2 (2) |
| 0.37 px (150 m) | 38 % / 4 | 37 % / **18** | 37 % / 7 (2) |

The ink was always right (1.00 / 0.55 / 0.37 rows per column), but 109d's per-pixel noise left whole columns of a post empty for up
to 18 frames and blanked a 1 px post (which the game's raster draws perfectly) in 31 % of its frames: DLAA's history then lets a far
post fade out. Three causes, three fixes (`src/wire_widen.cpp` MakeBand pole branch, `Dropped`, `BindSolid`):
1. **The window moved with the jitter** and a golden-ratio time term BEAT against the 8-phase jitter sequence (0.618 r - jy_r
   clusters in [0.72, 0.85] for r = 0..7: a column was either on for a long run or never). The GS now moves the face's lines by the
   pass's jitter (`g_p.w` / `g_q.w`, from `BindSolid(..., jitX, jitY)` = `g_jx`, `g_jy`): the window is measured from the
   UN-jittered pixel.
2. **One noise value per pixel line along the pole** (`floor` of the pixel coordinate along the band, picked from the gradient of
   the edge distance, i.e. the across direction; spread by the plastic constant), the same for every pixel across it -- the faces'
   and rows' windows stay disjoint -- and in time an **8-frame rank-1 lattice** `(frame mod 8) x 3 / 8`: a line with share k is
   shown in round(8 k) of every 8 frames, evenly spread (simulated: the longest gap for k = 0.2 / 0.37 / 0.55 / 0.8 is 7 / 4 / 2 / 1
   frames; the golden ratio 8 / 5 / 3 / 2).
3. **Both halves of a face use the same box**: centred on the triangle's LONGEST edge (the diagonal the two triangles share) instead
   of each triangle's short-edge-to-far-vertex line (the window is periodic in W, so any W-wide box holds exactly one period).

And **`pole_min_px` default 1.5 -> 1.0**: a 1.5 px box holds two pixel rows half of the time, so with the new rules a 1.5 px band
still gives far posts longer gaps (S107 f at W 1.5: 0.55 px post longest gap 4, 95 % of columns <= 3; 0.37 px 7 / 4) than the 1 px
band (2 / 2 and 7 / 2); 1 px matches the game's own raster on every measure but the single worst column. The sample and README say
so; an ini line keeps the old width. A post wider than the band passes through bit-exactly (S107 f: a 2 px face, 0 words differ). The GS / PS never drop a post's
pixels without drawing the band: a pass-through triangle has k = 1, BindSolid binds the GS and the PS copy together or nothing
(EnsureSolid failure = the game's shaders). Not measured in the game: whether DLAA now keeps far posts visible (the user's check at
that spot).

#### 113d: the census legend in plain words

`src/census_legend.h` (the user's text): title **"Census: coloured = no fix in the mod yet"**; "Each colour is a different kind of
problem (thin, see-through, water, ...). You do not need to know which."; "Something coloured? Press <capture key> twice. That saves
it so it can be fixed."; "Already saved objects are not saved twice. Colours off: <census key>." (unbound keys: the menu rows); and
ONLY while a draw was tinted in the last 120 Presents because a fix of the mod is switched off (`Census::FixOffKinds`: a kind the mod
would cover with wire_widen / pole_aa / power_line_fix / pixel_reader_fix / water_overscan_fix on, or cutout_mips = 0;
`CensusRun::g_fixOffTintAt`): "Some colours mean a fix is switched off: see Picture preset." Then one small colour-key row: a swatch +
one word each, in the asked order **thin / see-through / pixel / water / new** (the tint table's RGB). `TuningMenu::Legend` is now
title + 5 plain lines + key entries (`menu.cpp` LegendMeasure / RenderLegend: lines 14 px white, key row 13 px bold words in their
colour). Strings English only (lang/template.pot regenerated).

#### 113e: the census

- Known list (`census.h` `KnownPairs`): + 4186dac5_9c062880, 07dfaa00_f8ac351d, faf4c362_e2128488 (thin, no switch), each with its
  evidence (14 entries). Pair A's VS set: + bdce664b (`wire_widen.cpp` `kSolidVsA5`).
- The census file header names the new cut-out rules (late read-back = waiting; "cannot be patched"; sparse only when its real mips
  were not judged).
- **Replay of the 14:54 file** (census_test `Phase113`): 11 suspects -> with the ini at the capture (`wire_widen 0`, `pole_aa 0`)
  **4** (d87f5280_2d7ed0e6, db9404ad_a761133a, 2a9f326e_e19e0136: pole_aa; 07dfaa00_2585159b: wire_widen); with **`pole_aa 1` (the
  user's ini now) 1** (07dfaa00_2585159b, the sign atlas of kind I: wire_widen); with both on **0**. Every remaining one is a fix that
  is switched off (the legend line shows).

#### Phase 113 tests

harness S107 (VS bdce664b: checksum, OSGN = 07dfaa00's field by field AND byte for byte, loads, in pair A's set not pair D's; (f) the
post visibility table above for W 1.0 and 1.5 + the wide post pass-through); census_test `Phase113` (reasons, VS set, the three
known pairs + their real bytecode, FixOffKinds, the replay three ways; updated: 14 known pairs, kCutLate covered); cutout_mips_test
(synthetic sparse lines with threshold mips -> rebuilt, our mips keep >= 0.85 cov0; with line-keeping mips -> no loss; empty / two
texels / a missing mip / only coverage rejections are candidates; LateShape for every refusal; local: the three real census textures
-- c2ec5608 -> no loss, 6d2c4e63 / 8fcd62e3 -> patched); settings_roundtrip (legend text, key order and RGB, the bindings in the
lines, the fix-off line on / off; pole_min_px default 1.0); menu_shot `census-legend*.png` + new `census-legend-fixoff.png`,
LegendFitShot with the tallest form (fix-off line) at 1080p / 2160p / two VR eye sizes.

**Not verified in the game**: how many textures the late read-back covers at that spot (stats line) and that the right-bank trees /
guard-rail grass are no longer orange; the far delineator posts with pole_aa on (visible, steady); the legend's look in the headset;
the cost of the late check (estimated well under 0.01 ms per frame once every drawn texture has a decision).

### Phase 113b: a census thin test that finds real flicker, not dense meshes

Source: the user's screenshot after installing phase 113 (ETS2 flat, the Volvo Trucks Center, `pole_aa 1`, `wire_widen 0`) and its
capture `captures\census_2026-11-15\shimmer_20261115_163350\` (copied from the game folder's `dlaa_selftest\`): with the census view on,
the building's windows and glass doors, the tops of the far hill forest and a strip at the water edge were CYAN ("thin") -- big,
plainly visible surfaces. The 16:34 `dlaa_census.txt` had 12 suspects, all thin: #1 bdce664b_2585159b (the windows / doors, 18 444 px
average, 0.05 px per triangle -- phase 113's VS in pair A made it "thin, wire_widen OFF" instead of "unknown VS"), #2 9d73eba3_38542285
(the hill-forest band + the water-edge strip, IndexCount 1536..72969), #3 7fcd07d6_b67da69f (a solid 8 x 10 px far billboard, its
picture.png), then nine pairs of 2..111 px average.

**Root cause.** "Thin" was occlusion-query pixels per triangle < 0.50 over a whole draw. A DENSE mesh (many sub-pixel triangles and
no gaps: a facade atlas, a far LOD forest, terrain, a car) passes that while its surface is solid and steady, and the tint then
coloured the whole draw. Phase 111 / 113 hand-listed 14 such pairs (`Census::KnownPairs`); that does not scale.

#### The jitter probe (`src/census_probe.h`, new; WITH_DLAA via `src/census_run.h`)

The question asked is "does this draw's coverage flicker under the jitter?". The probe answers it per PIXEL in one frame:

- Right after the game's draw (its state bound, after the mod's own work on it -- `CensusRun::Probe`, called in both indexed draw
  hooks before the tint), the same draw is re-issued **depth-only** (null PS, no colour target, depth test off) into the mod's own
  render-size **D24S8 stencil** buffer, once at each of the mod's 8 Halton(2,3) offsets around the draw's un-jittered viewport
  (`TopLeft - g_vpShiftX / Y + Offset(k)`). Pass k uses stencil NOT_EQUAL on bit k + REPLACE: a pixel counts once per pass however
  many triangles cover it (so a dense or self-overlapping mesh is not counted per triangle). One occlusion query over the 8 passes =
  the summed coverage = 8 x the mean coverage M. A 9th pass (offset 0, EQUAL 0xFF, op ZERO) counts the pixels covered at ALL 8
  offsets = I. **Stable fraction S = I / M.** A clear of the mod's buffer ends the probe; the game's targets (UAVs kept),
  depth-stencil state + ref, viewports and PS + class instances are restored exactly (WARP test). Every call runs with `t_inDlaa`
  quiet (the hooks pass through; DidShadow notes the DSS / PS it sees and gets the game's back); the clear goes through the original
  `oClearDSV`; the target swap uses the un-hooked `OMSetRenderTargetsAndUnorderedAccessViews(..., KEEP_UNORDERED_ACCESS_VIEWS)`.
- Geometry: a solid w x h region has S ~ (w - 0.81)(h - 0.78) / (w h) (the 8 offsets span 0.81 x 0.78 px), whatever its
  triangles; a post / wire / rail under ~1 px has S = 0 (no pixel is covered at every offset); the 57 posts of one instanced
  delineator draw keep S low because it is per pixel (a scalar count averages them out).
- **Thin = S < 0.35** (`kStableThin`) for a probe with a mean coverage of at least 8 px (`kProbeMinPx`; smaller = "too small", no
  evidence either way). A PAIR is **thin** once it has >= 3 probes with enough pixels and >= 2 of them AND >= 25 % are thin; else
  **steady**; before that **measuring** (never a suspect, never tinted). Judge's `thin` = the px-per-triangle PRE-FILTER (kept,
  unchanged: it picks the candidates) AND the probe's THIN.
- **Per draw** (`CensusProbe::KeyTable`, 16384 direct-mapped slots): key = pair + IndexCount, StartIndex, BaseVertex, instances,
  StartInstance + world-pass position (VR: the eye pass) + the ordinal among same-key draws of the pass (up to 4). The tint colours a
  thin (or unknown-VS) pair's draw ONLY when that draw's own last probe was thin: a PS that draws big windows and thin posts tints the
  posts; a draw not probed yet stays uncoloured. A draw's verdict is fresh for 900 Presents (no new probe of it before).
- **Unknown-VS needs a confirmed thin pair** (`Census::Judge`): a known wire / solid PS with a new VS drawing a big steady surface is
  nothing for wire_widen to fix. The "a fix is switched off" legend line follows (FixOffKinds uses the confirmed `thin`).
- **When**: thin candidates' draws in the jittered world / eye passes (never a mirror pass, never a preview), one probe per pair per
  Present, `kProbesPerPresent` = 2 per Present (2 occlusion queries each, out of the existing 8 per Present shared by the eyes; the 4
  are reserved only while a draw waited for a probe in the last Present -- the px-per-triangle samples get the rest). A pair whose
  thinness a fix covers (wire_widen, pole_aa, power_line_fix, the known list) is probed only until it has a verdict (the file shows
  it); any other until 48 probes, then only while the view is on and the pair is thin (its new draws get their own verdict).
- **Text**: `dlaa_census.txt` per pair "jitter probe (phase 113b): N probe(s), T thin, S too small; X % of its pixels covered at all
  8 jitter offsets (lowest Y %) -> verdict", a new section "THIN CANDIDATES the jitter probe cleared or is still measuring" (with "on
  the known list" marks: in-game evidence for the list entries), the KINDS header, the header's probe counters (made / failed /
  lost), the census `why thin` line of draw.txt / index.txt, and the level-4 periodic line (probes, CPU ms per Present, candidates
  thin / steady / measuring).

#### Evidence (census_test `Phase113b`, WARP: the real `CensusProbe::Run` on real rasterisation, the game's phase 3 as "current")

| mesh | tris | px / tri | mean px | per-phase wobble | stable S | probe (old px/tri rule) |
|---|---|---|---|---|---|---|
| post 0.4 x 60 px | 2 | 0.00 | 22.5 | 2.67 | 0.00 | THIN (thin) |
| post 1.0 x 60 px | 2 | 30.0 | 60.0 | **0.00** | 0.00 | THIN (not thin) |
| pole 3.0 x 60 px | 2 | 90.0 | 180 | 0.00 | 0.67 | steady (not thin) |
| 57 posts 0.3..1.2 px in ONE draw | 114 | 14.8 | 1664 | **0.24** | 0.18 | THIN (not thin) |
| power line 0.35 px, 3 deg / 30 deg | 2 | 69.5 / 50.0 | 140 / 105 | **0.01 / 0.10** | 0.00 | THIN (not thin) |
| 4 sagging power lines 0.5 px | 320 | 2.74 | 892 | **0.05** | 0.00 | THIN (not thin) |
| dense facade 120 x 60 px, 0.125 px^2 triangles | 57600 | 0.12 | 7200 | 0.00 | 0.98 | steady (**thin**) |
| the same drawn twice (overlapping) | 24682 | 0.58 | 7200 | 0.00 | 0.98 | steady (not thin) |
| far forest band 300 x 8 px + crowns | 19275 | 0.15 | 3101 | 0.09 | 0.87 | steady (**thin**) |
| glass panes 12 x (18 x 24 px) | 41472 | 0.12 | 5184 | 0.00 | 0.91 | steady (**thin**) |
| 40 far houses 3..6 px | 480 | 1.42 | 665 | 0.09 | 0.62 | steady (not thin) |
| 8 x 10 px block (the 7fcd07d6 billboard) | 800 | 0.10 | 80 | 0.00 | 0.79 | steady (**thin**) |
| window lattice, 1 px frames (reported only) | 22 | 41.1 | 883 | 0.00 | 0.00 | THIN (not thin) |

- The thin cases sit at S 0.00..0.18, the steady ones at 0.62..0.98: 0.35 is in the gap. The 4 dense steady meshes the old rule
  called thin are all cleared.
- **Why not the coverage wobble** (one occlusion count per jitter phase while the draw is static, (max - min) / mean -- the idea in the
  task): 5 of the 7 thin cases have a wobble under 0.25 (a 1 px post: 0.00 -- it jumps columns, its count stays 60; the 57-post draw
  0.24; the wires 0.01..0.10): a scalar count averages a draw's many sub-pixel features out and cannot see a dash pattern move along
  a wire. It also needs the camera still across 8 frames. The probe needs neither.
- A 1 px frame lattice is thin by this measure (S 0): a draw made mostly of 1 px lines does crawl. A facade whose draw is big panes +
  thin frames stays steady (pooled per draw: the panes dominate).

#### Replays (census_test `Phase113bReplays`)

The captures hold no per-draw jitter data, so each thin candidate gets the outcome its mesh predicts from the WARP cases above
('T' the delineator posts d87f5280 / 2a9f326e + their reflector band db9404ad, 'S' the dense facades / houses / cars / terrain /
cards / glass / the hill band / the billboard, 'U' unknown -- measuring in the replay, the in-game probe decides):
- **10:48 Norway** (31 suspects; 14 candidates: 9 cleared, 2 unknown): `wire_widen 0 + pole_aa 0` **3** (the posts + band),
  `pole_aa 1` **0**, both on **0** -- the same WITHOUT the known list, except that the reflector-band re-light db9404ad_a761133a
  stays (1) while pole_aa is on: its list entry is still needed.
- **14:54 Volvo** (11 suspects; phase 113: 4 / 1 / 0): **3 / 0 / 0** (no list: 3 / 1 / 1, db9404ad again).
- **16:33 Volvo, the screenshot** (12 suspects, `wire_widen 0 + pole_aa 1`): **0** confirmed suspects -- #1 windows, #2 hill band +
  water strip, #3 billboard cleared ('S'); the other 9 (2..111 px average, no picture of their mesh) are left to the in-game probe
  (measuring = uncoloured until it says thin).

#### The 14 known pairs

Kept. What the probe should clear by itself (from their geometry + the WARP analogues; the census file's new candidates section
shows each one's real verdict in the game): the far facades 07dfaa00_c92c7c22, industrial roof 9d73eba3_5396e5a9, town houses
5ebed025_7c55acee and their window-light pass 97d9c72d_0a1ed38a, terrain strips 3c957c7c_18e8e355, grass strips 07dfaa00_ad165830, far
cars 1ec77518_b8636556, grass / hedge cards 2f9ff4a3_438d1a63, flower clumps c8dddb32_438d1a63, the forward re-light 4186dac5_9c062880,
forward glass 07dfaa00_f8ac351d (11: dense / solid, S well above 0.35); the far car glass 8ba7d8da_fd5e16e5 (~1 px per draw) and the
glow sprites faf4c362_e2128488 (0..6 px per draw) are most likely "too small" (never confirmed thin). **Still needed**: the reflector
band re-light db9404ad_a761133a -- it IS a thin band on the posts; its entry makes pole_aa count as its fix.

#### Cost

Only while the census is on and a candidate's draw has no fresh verdict. CPU: per probe ~25 state calls + 9 draw calls + 2 queries
(estimate 15..30 us; measured by the periodic line `phase 113b: ... ms CPU per Present`), at most 2 per Present. GPU: 9 depth-only
re-draws of that one mesh + one stencil clear of the render-size buffer (2880 x 2160 D24S8 = 25 MB; one buffer per size, VR eyes of
two sizes keep one each); not measured in the game. Queries: no more than before (8 per Present). Memory: the stencil buffer(s) +
the 512 KB key table, made at the first probe.

#### Phase 113b tests

census_test `Phase113b` (Offset = the mod's JitterOfPhase; Result / PairProbe verdicts incl. measuring-forever on small probes and
"one thin probe is never enough"; KeyTable ordinals, eyes, the kOrdMax limit, freshness, a replaced key; WARP: the 14 meshes above
with the one-query sum = the per-phase counts, the probe at the game's own phase = the game's pixels (each once for overlapping
meshes), the game's targets / DSS + ref / viewport / PS restored, one stencil buffer for every probe), `Phase113bReplays` (3 files,
with and without the known list); updated: unknown-VS only with a confirmed thin pair (Synthetic, the 110b Norway replay 16 -> 15).

**Not verified in the game**: that the windows / hill band / water strip are no longer cyan at the Volvo Trucks Center, that real
posts / wires turn cyan after their probes (about a second of driving with them on screen), the probe's GPU cost and whether a game
draw path breaks the depth-only re-draw (a game GS / tessellation would be re-run too; none are known in ETS2 / ATS world passes).

### Phase 114: the census objects of the user's evening VR captures (bus, car, flags) + the VR legend in stereo

Source: the user's VR drives after phase 113b (DLL A7EB8CED), `captures\census_2026-11-15_evening\` -- ETS2 `shimmer_20261115_172644`
(in a bus; `wire_widen 0`, `pole_aa 1`) and ATS `shimmer_20261115_173946 / 174005 / 174038 / 174852 / 174905` (an oncoming Charger at a
dealership with pennant flags, then a perforated wall at dusk; `wire_widen 0`, `pole_aa 0`), each game's `dlaa_census.txt` (4 / 16
suspects) and log. The user: "YELLOW on the bus itself ... things not captured, like on a CAR. Lots of yellows, and some FLAGS".

**What "yellow" was.** Almost none of it was the unknown-VS yellow. The cut-out tint is linear (1, 0.45, 0) -- in the sRGB picture
(255, 179, 0), a gold that reads as yellow (the bus's tinted pixels: (112, 80, 0)). Measured in every tinted.png: 0..114 cyan pixels and
0..294 true-yellow pixels per frame; the coloured areas are ORANGE cut-out draws: the bus's window seals, the Charger's grille and plate,
the pennant flags, the perforated wall band.

| pair | game | what it is (evidence) | verdict | fix |
|---|---|---|---|---|
| 7fcd07d6_c55c787d, 07dfaa00_c55c787d | ETS2 | the BUS window rubber seals (picture.png: the window frames orange; 7fcd07d6 = the skinned VS); t6 BC3 32 x 128, 8 mips, a blocky 64 % alpha whose real mips keep 64 / 64 / 66 / 63 % | "shape / size rule" = min(W, H) < 64: never analysed | `kMinDim` 64 -> 8: phase 77 decides it ("coverage over 60 %": the game's mips keep it = OK) |
| 9d73eba3_9762bfe0 | ATS | the Charger's GRILLE (picture.png: the grille alone orange); t6 BC3 32 x 16, a hexagon ring pattern, 37.7 % | the same size rule | analysed now: **patched** (the 0.5-threshold game rule thins it to 0.66 x at mip 2) |
| 07dfaa00_cfc52d43 (ATS), 4186dac5_8c187c6b (both) | both | the plate / sign ATLAS: t6 = a 2048 x 2048 RGBA8 **render target** with 12 mips (the plates; the perforated wall band at 17:48 -- picture.png of cfc52d43 = that band alone) | "format not BC3" | **render target = OK** (`kCutRenderTarget`): the game draws that alpha; there is no stored alpha to rebuild |
| c2ec5608_a9d39be8 (17:39 captures) | ATS | the PENNANT FLAGS over the dealership canopy (picture.png: the bunting alone gold); t6 = BC1 256 x 256 | "format not BC3" | decoded: **0 see-through texels on every mip** -- an opaque BC1, the discard never fires -> `kCutOpaque` = OK (the flag shape is geometry). The uploader / late read-back now scan BC1 mip 0 (114a) |
| 07dfaa00_7770320b, 102d6301_18de7f8b | ATS | BC1 cut-outs in the forward pass (0 / 16 px per draw), never dumped | "format not BC3" | decided in the game by the new BC1 check: opaque = OK; with see-through texels = `kCutBc1Alpha` (still a suspect: phase 77 rebuilds BC3 only -- the stats line counts them) |
| 07dfaa00_cfc52d43 | ETS2 | kind G PS; the "shape / size rule" texture of its BAD draws was not dumped | unknown | likely a small / one-mip texture now handled; left to the game |
| 07dfaa00_6ff10d0c | ATS | AI CAR body / trims (car atlas + reflection cube; picture.png: the whole Charger; tinted.png: none of its body -- only some trims were probe-thin) | thin (probe 341 / 374) | **known, no dither on purpose**: moving cars -- phase 80 keeps moving draws undithered (a new coverage every frame = no DLSS history); their motion is the per-draw MVs' |
| 07dfaa00_a5577dee | ETS2 | truck / trailer CHASSIS atlas (reefer unit, wheels, frame parts + reflection cube; ~13 px per draw) | thin (73 / 160) | **known**, the same reason (moving AI trucks / trailers) |
| 4186dac5_68ad6bcb | ATS | forward ADDITIVE reflection (SRC_ALPHA + ONE, no depth write, env cube x BC4 mask; G-buffer read twinned) | thin (8 / 28) | **known**: it adds light to pixels the G-buffer drew -- the 4186dac5_9c062880 case |
| 4a6b7f2a_73c69246 | ATS | ground / terrain strips (dirt-grass 2048 x 2048, 42..432 indices, ~5 px per draw) | thin (316 / 386) | **known**: ground on ground of the same look -- the 3c957c7c_18e8e355 case |
| 6c53c441_34860eed | ATS | pair B's PS (lattice towers / street lights / fences) with a NEW VS; first seen +414 s, never in a capture: no bytecode | thin + **unknown-VS** (the one real yellow) | the VS set rule now runs in the game: **OSGN join** (114b) |
| 6c157c5f_34860eed, 9d2904cd_d3af2ebb | ATS | pair B (the chain-link fence frame, cyan in its picture) / pair E | thin, fix OFF | `wire_widen` (the legend's fix-off line says so) |
| 2a9f326e_e19e0136, db9404ad_a761133a | ATS | the delineator band + its re-light | thin, fix OFF | `pole_aa` (OFF in the ATS ini) |
| 3847be86_36af737f | ATS | a plain grey concrete material (512 x 512 BC3 + BC4 / BC5) with pair D's static VS; ~5 px per draw | thin (284 / 380, 27 % stable) | NOT fixed: needs its own bit-exact solid port (a kind J with GSolidD) -- left as a suspect |
| 115d4014_9026a063 | ATS | an UNTEXTURED vertex-colour mesh (COLOR0 albedo, COLOR1 material; 169 draws per frame, ~52 px); no picture shows it | thin (353 / 384, 75 % stable pooled) | NOT identified -- left as a suspect |
| 0dfced74_c447bb43 | ATS | forward soft-alpha cards, 0 px average, not in a capture | thin (6 / 19) | left (no evidence) |

#### 114a: cut-out rules

- `src/cutout_mips.h`: `kMinDim` 64 -> **8** (mip 1 still >= 4 px; the fallback gate judges 8..15 px textures on mip 1). The analysis
  is size-independent; small textures cost nothing. `Bc1SeeThrough` (new): the see-through texels of a BC1 mip (3-colour blocks,
  index 3; c0 <= c1 as integers).
- `src/census.h`: reasons `kCutOneMip` (one mip level: no smaller mip can lose coverage), `kCutRenderTarget`, `kCutOpaque` (all OK) and
  `kCutBc1Alpha` (BAD).
- `src/census_run.h` `CutReasonOfView`: a render-target texture -> `kCutRenderTarget`; one mip (one slice) -> `kCutOneMip`; BC1 -> the
  uploader's BC1 verdict, a never-seen BC1 is read back (`Cutout::CensusLate`), else "format not BC3" as before.
- `src/inject.cpp` `Cutout::Bc1Check` (the hooked mip-0 upload of a BC1 with a mip chain, whole mip only) and the LATE path for BC1
  (`LateJob::bc1`: any usage, mip 0 mapped, no patch, 8-byte blocks in `LateBytes`). Stats line: `phase 114 BC1 cut-out check: opaque
  N, with see-through texels N (read back N)`.
- Pictures (`picture.png`) now tint their pair's draws by the SAME per-draw rules as the live view (the cut-out's own texture, the
  thin draw's own probe): the 17:39 picture of 07dfaa00_6ff10d0c coloured a whole car the view never coloured.

#### 114b: a VS joins a solid VS set by its output signature (wire_widen, pole_aa and the census)

Every VS added to a set by hand (66 a484ef85, 107b 9d2904cd / d87f5280, 109e ccd6b6d1, 111 2a9f326e / 7fcd07d6, 113 bdce664b) was added on
one piece of evidence: its OSGN chunk is byte-identical to the set's first VS. `WireWiden::OsgnSet` / `NoteVs` now do that check at
CreateVertexShader: the OSGN payloads of 07dfaa00 (A), 6c157c5f (B), 3847be86 (D), e5a4956d (F) are embedded; a VS on no checksum
list with one of them joins that set (`NoteVs` returns the letter; inject.cpp logs `wire_widen (phase 114): VS xxxxxxxx joins solid VS
set X`, 32 lines max). On the 50-VS corpus under `captures\` the rule reproduces every hand-made set exactly and adds two VSs
(5e03b1ca -> A, 9d3fd72b -> D). Moving draws stay undithered (phase 80's static gate is per draw, whatever the VS). Risk: an
instanced draw skips the static gate (as it already did for the hand-added VSs); with `pole_aa 1` (the user's ETS2 ini) kind D / H
draws of a joined VS get the pole mode too.

#### 114c: the census legend / status box in VR -- one stereo placement (`src/census_legend.h` LegendVr, inject.cpp drawCapStatus)

The video analysis of the user's clips ("seeing duplicates"): with the menu open the legend was placed over the eye-picture panel's
centre (u W + menu_vr_x W); with ATS's `menu_vr_x = -18` and the Quest 3 optical centres u = 0.379 (eye 0, right) / 0.621 the right
eye's box started left of its picture, and `DrawLegend` clamped it back in THAT eye only -> uncrossed disparity (beyond infinity),
double vision. With the panel as an OpenXR quad (`menu_vr_layer 1`, `menu_vr_lock 1`) the legend aligned to an invisible panel.
- Both eyes now use ONE offset dx from their own optical centre (`LegendVr::SharedDx`: clamped once so the box fits BOTH pictures,
  computed from both eyes' centres / scales -- the same inputs in both eyes' calls) and differ only by the depth shift of a
  head-locked point at **0.8 m** (`LegendVr::DepthShiftPx` = ipd x fx / (2 d); the located views' ipd, each eye's |P00|;
  `menu_vr_depth` only while no scale is known) -- the cab / panel distance instead of a few metres behind the A-pillar. The status
  box the same; one height for both eyes (the two centres' mean v). The legend's size is measured once per text (`LegendRefSize`) and
  shrunk before the draw, so DrawLegend's own clamp never moves one eye.
- Menu open: over the eye-picture panel only while the panel IS in the eye picture; a quad panel -> 20 % above the optical centre.
- The legend shows again for 15 s when a double-Insert capture finishes with the view on (and, as before, while the menu is on the
  census row).
- Measured in settings_roundtrip (W 3448, the legend box 1484 px, the user's u / menu_vr_x -18): the OLD placement's disparity error
  vs the intended one **-67.8 px** (one eye clamped; uncrossed), NEW **0.00 px**; 0.8 m = 67.9 px inward per eye at |P00| 1 (was
  menu_vr_depth 12 px). (The video measured -20..-22 px: its frames are the downscaled mirror, and the box width there differs.) NOT done: the quad-layer legend (preferred, larger) -- the legend is still
  head-locked in the eye pictures.

#### 114d: VR check of phases 113 / 113b from the logs

`phase 113b: jitter probes 624 (failed 0, lost 0)` (ETS2), `5000 (failed 0, lost 0)` (ATS), 0.0003..0.0005 ms CPU per Present. The 113
late read-back ran: ETS2 2 textures fed, ATS 225 fed (302.5 MB copied over ~20 min), 0 failed / gave up.

#### Phase 114 tests

census_test `Phase114` (the new reasons, the 4 known entries -- 18 now --, the replays below); cutout_mips_test (Bc1SeeThrough, the
shape rule at 8 / 32 px, local: the bus seal -> coverage, the grille -> patched, the flags -> 0 see-through texels on every mip);
drawid_harness S114 (the embedded OSGNs = the game's, every hand-added member found by the rule, other families not, NoteVs join /
forget, the corpus); settings_roundtrip (the legend again after a capture; the VR stereo placement OLD vs NEW).

Replays (census_test `Phase114`; rows = every suspect of the two files + the capture-only pairs, BEFORE = the file's reasons and the
14-entry list, AFTER = the reasons phase 114 gives the same textures; a texture never dumped keeps its reason):
- ETS2 bus (5 rows): the ini (wire 0, pole 1) **5 -> 1** (07dfaa00_cfc52d43, texture unknown); both fixes on 5 -> 1.
- ATS (17 rows): the ini (wire 0, pole 0) **17 -> 10**; pole_aa 1: 15 -> 8; both on: 13 -> 6 (115d4014_9026a063, 3847be86_36af737f,
  6c53c441_34860eed until its VS joins in the game, the two never-dumped BC1 pairs until their check, 0dfced74_c447bb43).

**Not verified in the game**: that the bus seals / grille / plates / flags / perforated wall are no longer orange; the BC1 check's
counts; which VSs join by OSGN in each game (log lines) and that 6c53c441 is one of them; the legend in the headset (one image at
~0.8 m, also with the menu open).

### Phase 115: the census view in your face -- a flashing checkerboard after DLAA, "captured this session", the bug icon

The user's VR + flat drives after phase 114: "I hardly noticed the yellows. Flags were yellow and I thought they were just normal flags
until I toggled it off and on. It must be IN YOUR FACE so people capture it. Don't worry about comfort, debugging is about getting
attention." And: "I captured flags, drove on, and the next same flags were still coloured as uncaptured." The user chose three options:
A1 (a flashing missing-texture checkerboard), B1 (captured this session = not highlighted until the next start), C1 (a bug icon with a
live count).

#### 115a (A1): the checkerboard, painted AFTER DLAA

- **Why the old tint was weak.** The tint re-drew a suspect with one colour at 70 % into the game's own targets: the G-buffer ALBEDO
  (RT2; then lit by the sun / fog / exposure / tonemap) or the forward HDR colour (x2). On screen that was a dim, lit wash, and DLAA
  averaged it with its history. The cut-out orange was linear (1, 0.45, 0) = sRGB (255, 179, 0) on screen: hue 42 deg, a gold the
  user read as yellow (phase 114 measured (112, 80, 0) on the bus).
- **How now** (`src/census_paint.h` new, `src/census_run.h` MaskTint / PaintAtBlit, `src/census.h` the shader block):
  1. **Mask.** In the main world passes (not mirrors) every suspect draw is re-drawn into the census MASK instead of the game's
     colour: an R32_UINT render target of the pass's depth size, one per FIFO pass slot (`MaskSlot g_mask[kRing]`, cleared at the
     pass's first suspect draw), bound ALONE with the game's depth buffer and the depth-state twin (EQUAL for a draw that wrote depth,
     else the game's own test). The game's targets (UAVs kept), PS + class instances, cb13 (+ its D3D11.1 window), blend and depth
     state come back exactly (as the probe / the old tint did).
  2. **Mask word** (`Census::MaskWord`): bits 0..2 = kind + 1, bit 3 = no depth check, bits 4..31 = the draw's depth (SV_Position.z
     float bits, the low 4 mantissa bits dropped: 2^-19 relative, the far range keeps its precision). The PAINT shows a word with a
     depth only where the pass's final depth (its snapshot `slot.twin`; R32_FLOAT_X8X24 / R32_FLOAT views only) still has that value
     (+-2 steps): a later draw in front hides it -- no X-ray through buildings. A word without a depth (bit 3) always shows.
  3. **The mask PS must link to the game's VS.** A PS that reads SV_Position must find it at the register the VS writes it to (D3D11
     linkage; the debug layer: "Semantic 'SV_Position' is defined for mismatched hardware registers"). Measured over every game VS
     under `captures\` (68 files): 62 write `COLOR0` float4 to o0 + SV_Position to o1, 6 SV_Position to o0, 0 anything else.
     `Census::VsPosLayout` reads the VS's OSGN at CreateVertexShader (`ShInfo::vsLayout`) and the draw picks `PSMask2` (`float4 COLOR0
     : v0, SV_Position : v1`; COLOR0 declared but never read -- fxc keeps it in the ISGN), `PSMask1` (SV_Position v0) or `PSMask0` (no
     inputs = no depth in the word: links with anything). census_test proves the check on WARP with the debug layer: the matching
     pairs give no error, the two swapped pairs give 2 linkage errors.
  4. **Paint** (`CensusPaint::Paint`, at every eye / screen blit: `inject.cpp` lambda `censusPaint`): one full-screen triangle into the
     BLIT SOURCE (the tonemapped picture the game's blit draw is about to read) -- after the HDR unit ran before the tonemap
     (`dlaa_pre_tonemap = 1`, the user's setting) and after the blit unit's copy-back (it is called after the DLAA chain). Where the
     mask shows: the kind's colour or black by a screen-space checker; else nothing is written. The game's blit then scales it into
     the eye / back buffer like the rest of the picture. Every touched state is saved and restored (render targets with the UAVs
     kept, VS / HS / DS / GS / PS + class instances, PS t0..t15 and b0, input layout + topology, rasterizer + viewports, blend,
     depth-stencil + ref; binding the blit source as a target unbinds it as the game's t0: it is put back).
  5. **DLAA never sees it** -- that is the "survive DLAA" method chosen over the phase-49 bias mask: painted after DLAA (the HDR unit)
     or after the copy-back (the blit unit), there is no history to smooth or trail it and no NGX input to change. With
     `dlss_upscale` the unit draws its result over its rect AFTER the game's blit (Composite): then the mask is painted into the blit
     source BEFORE the Run too (DLSS sees the checker; no bias mask -- it may look softer inside the DLSS rect) and again after (the
     outside). With a `game_taa` mix (a composite-out run) the mod's share is drawn over the rect after the blit: the checker there is
     the mix's picture of it.
  6. **Colours** = screen bytes (`Census::KindColour` is sRGB now): magenta (255, 0, 255), **orange (255, 112, 0)** hue 26 deg, cyan
     (0, 255, 255), blue (32, 64, 255) hue 231 (cyan 180), yellow (255, 255, 0). The paint writes sRGB bytes into an 8 / 10-bit UNORM
     view (a TYPELESS blit source gets a UNORM view), linear values into an _SRGB-typed target (its view encodes them: the same bytes)
     or a float target. Measured on WARP (census_test): the rendered orange square reads (255, 112, 0), hue 26.4, the black square
     (0, 0, 0), also through an _SRGB target; every pair of kinds >= 25 deg apart. The legend swatches are the same bytes.
  7. **Squares and flash**: `Census::PaintCell` = width / 240 clamped to 8..12 render px (flat 1920 = 8, 4K = 12, VR 2064 = 9, a 2900
     px VR eye = 12 = ~0.43 deg = ~8 Quest 3 display px). `PaintPhase` swaps the checker 4 times a second (2 Hz on / off, full
     contrast), taken ONCE per Present (`g_paintPhase`, census OnPresent): both VR eyes of a frame have the same phase. VR: the squares
     are anchored at each eye's optical centre (`g_optC`), so both eyes' squares meet at infinity; flat at (0, 0).
  8. **Mirrors** keep the old in-place tint (their passes are no main pass slot; the colour is converted sRGB -> linear).
  9. **Capture**: the capture's own frames stay untinted (TintHeld: no mask words, no paint); `tinted.png` and the per-pair
     `picture.png` come from the painted picture (VR: eye 0's blit source after the paint; flat: the back buffer) -- one frame of the
     checker. menu_shot `census-checker.png` / `census-checker-phase1.png`: the real Paint + PSPaint over the road picture, one object
     per kind, both phases.
- **Shaders** (`src/census.h` block `kCensusTintPs`, fxc-validated + embedded): + PSMask0 / PSMask1 / PSMask2 / VSPaint / PSPaint;
  `ShaderCache` ids kCensusMaskPs0..2, kCensusPaintVs, kCensusPaintPs. Until they are ready (or if they cannot be made: one log line)
  the view uses the old in-place tint.
- **Log**: `census (phase 115): mask + paint objects created ...` once; the level-4 census line adds `phase 115: mask draws N (no depth /
  SV_Position v0 / COLOR0 + SV_Position; other target size N), paints N (failed N), paint CPU .. ms per Present, bug icon ..`.

#### 115b (B1): captured this session = not highlighted until the next start

- `Pair::capSession` = the number of the double-Insert capture that SAVED the pair (`CapFirstDraw`; `Census::CapSaves` = a full dump or
  a link to its earlier dump; text only (budget spent) does not count). `Census::CapturedHidden`: hidden from the live view once that
  capture has finished; while it still runs the pair stays highlighted (tinted.png, its own picture.png). A dump picture (`g_hiLeft`)
  still shows its pair. Memory only: the next game start shows it again unless the mod then has a fix.
- `dlaa_census.txt`: the head counts "captured this session", a section "CAPTURED THIS SESSION" (VS / PS / kinds / capture number /
  folder), and the pair's entry says "captured this session (bug report capture N, folder): not highlighted again until the next game
  start".

#### 115c (C1): the bug icon + its live count

- **Count** (census OnPresent, every 0.25 s at most, `Census::CountBug`): "N to capture" = distinct suspect pairs not captured this
  session that were SHOWN in the live view within the last ~1 s (`Pair::shownAt` = Present + 1 of its last shown draw; the window's
  first Present from a 256-entry Present -> time ring; both eyes count once: per pair); "N captured" = pairs with `capSession`.
  `CensusBugNow` hands them to CaptureAtPresent, `CensusBugLines` (census_legend.h) makes "3 to capture" / "5 captured".
- **The icon** (`src/menu.cpp` RenderBug): a dark rounded plate (alpha ~67 %), a bug DRAWN with GDI shapes (legs, antennae, a red body
  with a white rim, a dark head, a back line and spots: no font glyph, no emoji, no download), line 1 bold yellow, line 2 white,
  outlined like the fps box; the font shrinks 13 -> 7 ref px until both lines fit (menu_shot `census-bug-big-counts.png`: "128 to
  capture" / "999 captured").
- **Flat** (`TuningMenu::DrawBug`, 128 x 34 ref px, x 1.25 per 1080 px): a top corner away from the fps box (`FlatBugPlace`: right, or
  left when the fps box's centre is right of the middle; the status box and the legend are top centre), under the open menu panel
  when the panel covers that corner. Not on the Present whose back buffer the capture saves (`g_testFinalPending`).
- **VR**: a 30 ref px STRIP under the fps box INSIDE the fps box's own texture (`TuningMenu::SetWidgetBug`; `WidgetRefH` grows by
  `kWidgetBugH`, `kWidgetRefHMax` 64 -> 94 for the OpenXR quad image). So it has every placement of the fps box -- drawn into the eyes
  with its stereo shift, turned, fixed in the cab, attached to the vehicle, the OpenXR quad layer -- the same layer, depth and picture
  in both eyes by construction. With the fps box OFF: its own box in each eye picture where the head-locked fps box would be
  (`fps_vr_x` / `fps_vr_y`), with the status box's one stereo placement (`LegendVr::SharedDx` + the 0.8 m depth shift, phase 114c);
  22 % below the centre while the legend shows. Hidden when the view is off; `g_capStatusOn` includes it (flat; the VR fallback) so the
  overlay paths draw.
- **Legend** (`CensusLegendFill`): title "Census: flashing colours = no fix in the mod yet"; line 3 "Saved objects stop flashing until
  the next game start. Colours off: <key>."; line 4 "The bug icon counts what is left to capture here."; the fix-off line moved to line
  5. LegendFitShot (1080p / 2160p / both VR eye sizes, with the fix-off line) passes. Strings English only (template.pot regenerated).

#### Cost (estimated from the code; NOT measured in the game)

View off: nothing new (the census gates are unchanged; the paint call = one flag test per blit). View on:
- Mask draw (CPU): the old tint's saves + OMGetRenderTargets + two OMSetRenderTargetsAndUnorderedAccessViews + the reference releases:
  ~1-2 us more per tinted draw (50..150 tinted draws per frame in the 2026-11-15 files -> ~0.1-0.3 ms per frame; capped as before at
  4000 per Present). GPU: the same re-draw into a 4-byte target without blending (no more than the old RGBA16F blend).
- Paint: one full-screen triangle per eye / screen; it reads the 4-byte mask (+ the depth where marked) and writes only marked pixels.
  VR ~2 x 10-13 M px -> ~0.2-0.4 ms GPU per frame (estimate), flat 1440p ~0.05 ms. CPU ~35 state calls per blit (~15-30 us).
- Memory (only while the view is on; released at switch-off and at a device change): one R32_UINT mask per pass slot in use, at the
  pass's depth size -- flat 1440p 14.7 MB, a VR eye of 3448 x 3700 ~51 MB, up to 4 slots (VR worst case ~200 MB). The paint keeps up to
  8 render target views on blit sources (each holds its texture; dropped at switch-off).
- Bug icon: one GDI build per text change (at most 4 per second) + one textured quad (flat), or the fps box rebuild per change (VR).

#### Phase 115 tests

census_test 581 checks (+ `Phase115`: the kind colours as screen bytes + hues (orange 26 deg; the old on-screen orange 42 = gold),
pairwise >= 25 deg; MaskWord / MaskShows (depth precision near and far); 4 swaps per second; PaintCell 8..12; PaintColour + the anchor;
CapturedHidden / CapSaves / CountBug; VsPosLayout on synthetic VSs and on every game VS under captures\ (62 COLOR0 + SV_Position, 6
SV_Position o0, 0 other); WARP with the debug layer: the three mask PSs link to their VSs (0 errors) and the swapped pairs are refused (2
errors); a G-buffer-like pass (a suspect, a nearer plain draw over part of it, a no-depth forward suspect, an SV_Position-o0 suspect)
and the real `CensusPaint::Paint` into an R8G8B8A8_TYPELESS blit source with the game's blit state bound: orange (255, 112, 0) and black
squares of 8 px, phase 1 swapped, the covered part NOT painted (and painted without the depth snapshot), the outside untouched, the
anchor moves the squares, an _SRGB target gives the same bytes, the game's RT0 / t0 / shaders / viewport / DSS + ref back, no D3D11
error). settings_roundtrip 136367 checks from an empty folder (+ the legend's new lines and colours; the bug icon only with the view on:
flat = its own box, VR = the fps box strip (+30 ref px, within kWidgetRefHMax) or its own eye box with the fps box off, off again with
the view; FlatBugPlace corners). menu_shot: `census-bug.png`, `census-bug-big-counts.png`, `census-bug-vr.png` (the fps box with the
strip at a VR eye's scale), `census-checker.png` / `census-checker-phase1.png` (measured: the bush pixel orange / black), the legend
PNGs (LegendFitShot passes with 5 lines); the CI menu_shot step requires the five new PNGs. drawid_harness 160372 / 160418 / 160418,
every other CI test, settings_check.py, feature_check_test.py (44), lang extract --check + check, log formats (`cl /Zs
/DDLAA_FMT_CHECK`) clean. Release DLL CRC32 CCB26F5F, 5690368 bytes.

#### Not verified (nothing in the game yet)

- That the checkerboard is in the right place in every pass of both games (G-buffer and forward, flat and both VR eyes), with the
  user's pre-tonemap HDR path and with the blit unit; that the depth check hides covered suspects and keeps visible ones (a game draw
  with a rasterizer depth bias may fail the check and stay unpainted, if SV_Position.z differs from the biased depth); the cost lines.
- That the flash reads well in the headset (2 Hz, 9..12 px squares) and that the optical-centre anchor keeps the squares fused.
- The bug strip under the fps box in each VR placement (quad layer, fixed in the cab, attached to the vehicle) and the eye-picture
  fallback; the flat corner with the user's menu / fps box positions.
- That a captured pair stops flashing after its capture and comes back at the next start; the count in a busy scene.

### Phase 115r: audit fixes for phases 101-115 (Fable + Sonnet audits) -- normal players first, then the census

Source: two audits of the uncommitted phases 101-115 (Fable + Sonnet), the top findings re-checked against the code. Normal players
(census off, `cutout_mips` on by default since 112c) come first: their cost and correctness. Nothing here was tried in the game.

#### Normal players (census off)

| # | finding | fix |
|---|---|---|
| P1 | `LatePoll` (render thread) fed up to 4 WHOLE late read-backs per Present: OnMip0's hash + copy of mip 0, then a copy of every mip. A 4096 x 4096 BC3 = ~21 MB = 6..10 ms in one Present (a dropped VR frame) | ONE job per Present, at most `kLateFeedBytes` = 2 MB (the job in progress, else the smallest due one). Block rows of one mip per map, mip 0 hashed WHILE it is copied (`CutoutMips::HashAlphaBegin` / `HashAlphaRows` = `HashAlpha` in pieces); every map `DO_NOT_WAIT` (still drawing = next Present, never a stall). The finished set goes to `Cutout::LateFinish`: the record is built from the copies (moved: no second copy, no second hash) and handed to the worker like a game upload's last mip (`FinishRecord`, the render thread never waits for room) |
| P2 | `Bc1Check` scanned every mip-chained BC1 upload with the census off (its verdict is for the census alone) | only while the census is on (`CensusOnNow()`); a BC1 uploaded while it is off is read back by the census itself when it draws it (`CensusLate`, unchanged). The scan: one mask per block (`bits & bits >> 1` & the edge-valid mask, popcount) instead of 16 texel tests, and `Bc1AnySeeThrough` stops at the FIRST see-through texel |
| B1 / A4 | the phase-77 "why" table `g_whyRes` (65536, direct-mapped) is the census's AND the late path's memory: a colliding upload turned a decided / patched texture back to "unknown" -> `LateView` started a late read-back again (pairs could ping-pong) | the decision is stored ON the resource (`kWhyTag` private data: reason + coverage byte); the table is its cache (`WhyOf`: table hit, else the tag, which refreshes the slot). Loader / render threads tag at `NoteWhy`; the worker makes no D3D call -- its decision rides on the `Done` and `Drain` tags it (only when the texture's `kSeqTag` is still that upload's) |
| P3 | 77b's `OnDraw` and the late path's `LateOnDraw` each fetched the discard draw's views (PSGetShaderResources + Release per slot); `Cutout::Busy()` is always true with `cutout_mips` | `DrawViews` fetches them ONCE per discard draw (colour pass) for both. The late stride (1 discard draw in 4) backs off x 2 per 120 Presents in which no read-back started, up to 1 in 64 (`LateStrideNext`), and is back at 4 at the next start |
| P4 | `kMinDim` 64 -> 8 (phase 114) let every tiny BC3 (decals, UI) into the hash / record / worker queue | the game's uploads (and the normal late read-back) also need `W x H >= kMinArea` = **512** texels (`UploadShapeOk`). Chosen from the real textures in `captures\` (cutout_mips_test): the ATS Charger grille 32 x 16 = 512 is the smallest that needs the fix (patched), the bus seal 32 x 128 = 4096. A texture refused for its area alone gets NO decision (stays "unknown"); with the census ON the uploader takes it as before, and a census switched on later reads it back itself (`LateStart(..., census = true)`: no floor). Counted: the stats line's "phase 115r: under 512 texels N" |
| A3 / B13 | a late copy whose texture got a new upload meanwhile was fed with stale data | the job keeps the texture's `kSeqTag` at copy time; `LatePoll` drops it when the tag changed ("stale copies dropped") |
| A7 | `RealMinRatio` returned 1.0 when no mip qualified -> `SparseDecide` "no loss" without a measurement | -1 (not judged) when no mip was measured -> the sparse texture keeps "coverage" |
| A8 | a mip L map failure after mip 0 was fed left a half record until its age-out | gone by design: the late path feeds nothing before every mip is copied (`LateFinish`); a failure drops the whole job |

**Cost, census off (estimates from the code; not measured in the game):** the worst late read-back Present goes from ~6-10 ms (a
4096 x 4096 BC3, up to 4 such per Present) to <= 2 MB of copy + hash = ~0.2-0.4 ms; a 4096^2 texture now takes ~11 Presents. The BC1
scan (~0.3-1 ms per 1024^2 BC1 on the loader thread, at every mip-chained BC1 upload) is gone. Per discard draw while idle: one view
fetch instead of two, and only on 1 in 64 discard draws once nothing new starts (was 1 in 4). Tiny BC3s: no hash / record / job.
New per-decision cost: one `SetPrivateData` (loader / render thread) + one in `Drain` per worker decision (~1 us each).

#### Census on

| # | finding | fix |
|---|---|---|
| B5 / A1 | `MaskTint` bound PS / cb13 / blend / DSS and re-drew WITHOUT `t_inDlaa.Quiet(true)`: hkOMSetDepthStencilState recorded the census twin as the game's DSS and bound an object-id twin of it (wrong ids -> ghosting while the view is on, `mv_objects` 1) | binds, re-draw and restore inside `Quiet(true)` ... `Quiet(previous)` (as Tint / Probe). census_test `Phase115r` reads `census_run.h` and checks that every OMSet / PSSet / redraw() of MaskTint is inside that window |
| B3 / A5 | the probe's `DrawKey` included the world-pass position: in VR eye 0 spent the probe budget and the flash came in one eye only | `CensusProbe::KeyPos(g_vrMode, pos)` = 0 in VR (the per-pass ordinal stays): both eyes share one verdict. census_test: the "other eye = another draw" check is now "flat: another pass", + "VR: both eyes one slot" |
| B6 | the probe `KeyTable` was direct-mapped with eviction: ~11 % of 2000 live keys collided, evicted each other every pass and never flashed | 2-way buckets; a new key takes a free way, else the way not drawn for `kKeyKeepPasses` = 240 passes; two live keys never evict each other (a third gets no slot until one goes stale). census_test: the mutual-eviction case |
| B2 | the VR fps-box quad's content hash (`MenuOvFpsGen`) did not include the bug strip -> missing / stale / stuck strip | + the strip's on / off and its two lines |
| B7 | "captured this session" was set at the pair's first ARMED draw -- a capture that never started hid the pair with no report | `CapUnsave(no)` clears it on every cancel path (did not start within `kCapStartWait`, `CensusCancelCapture`, a device change) |
| B10 / A6 | the probe's render-size stencil buffers (`g_kit[2]`, VR up to ~2 x 51 MB) lived until exit; `g_keys` across a device change | released with the masks at view off and at a device change; `g_keys` deleted at a device change (kept across a view toggle: its verdicts, 512 KB). `g_late` jobs of an old device were already dropped by `LatePoll` (device check); `cutout_mips` cannot go off live (startup only) |
| B8 | mask words without a depth (a draw without depth write: glass, glow) showed through every later NEARER surface (cab, mirrors) | `Census::MaskMode`: a no-depth-write draw with a LESS* / GREATER* test and a linkable VS stores its depth in a TEST word (bit 31; bit 30 = "nearer is larger", reversed Z; z in [0, 1] leaves both float bits free): painted unless the final depth is nearer. `g_maskCb[kind][4]`, `PSMask*` / `PSPaint` updated. census_test: MaskShows per mode + a WARP case (a no-depth-write suspect with a later nearer draw over half of it: only the open half is painted) |
| B9 | `MaskNow` sized the mask from the pass's first suspect draw (a smaller target first = every full-size draw skipped) | the mask has the pass's scene-depth size (`g_sceneW / H`; the draw's target size only before a scene depth is known); a draw into another size is skipped as before |
| B11 | the paint kit held up to 8 blit-source textures until view off | a view not painted through for 600 paints is dropped |
| B12 | a VR legend wider than the two eyes' overlap fell back to SharedDx's middle and DrawLegend clamped it per eye (double image) | shrunk to `min(0.8 W, 0.98 x LegendVr::OverlapW)` first |
| B4 / A2 | OSGN-joined VSs went into the 64-slot hand-listed sets (a join flood silently dropped later hand-listed members); instanced draws skip the phase-80 gate, so a joined VS on a moving instanced mesh could be dithered (`pole_aa` is on in the user's ETS2 ini) | joined VSs live in their own 256-slot sets (`g_vsJoinA/B/D/F`; overflow counted: `JoinFull`, one warning); `IsSolidVs(vs, kind, &joined)`; `JoinedVsTrusted`: a joined VS only for a NOT instanced draw with a fresh static verdict (SolidOnDraw + PoleOnDraw; refusals counted in the wire stats); a full hand set's warning names the set (`SetFullNames`); each distinct joined VS logged once (up to 256, then one line). drawid_harness S114: a 300-VS join flood keeps 256, counts 44, and a hand-listed VS made after it is still in its set |
| P5 | probe: stencil-only clear; MaskNow's TargetSize per draw; RenderBug measured with up to 24 font creations per text change at 4 Hz | depth + stencil cleared together (fast clear; the probe never tests depth); the target size cached per (pass, view); RenderBug's fitted size memoised by (scale, size, lines with digits as '0'); the bug count every 0.5 s (was 0.25) |

#### Phase 115r tests

cutout_mips_test 445 (+ BC1 mask scan == the per-texel reference on 169 random sizes, first-texel stop; `UploadShapeOk` / the late
floor; HashAlpha in pieces; RealMinRatio -1 without a judged mip). census_test 599 (+ KeyPos / VR shared slot, the 2-way mutual
eviction, MaskWord / MaskShows test modes + MaskModeOf, the WARP no-depth-write case, the MaskTint Quiet source check).
settings_roundtrip 136381 checks from an empty folder (+ `Phase115rRules`: OverlapW + the shrunk legend fits both eyes, JoinedVsTrusted, LateStrideNext,
LateFeedRows; WARP: the why tag survives a table collision, a 2048 x 2048 BC3 read back over several Presents at <= 2 MB each and fed,
a stale copy dropped). drawid_harness 160376 / 160422 / 160422 (+ the S114 join flood). Every other CI test, settings_check.py, feature_check_test.py, lang
extract --check + check, log formats (`cl /Zs /DDLAA_FMT_CHECK`) clean. Release DLL CRC32 19B064C3, 5702144 bytes.

#### Not verified (nothing in the game yet)

- The late read-back's real cost per Present (the stats line: "late feed max .. ms per Present") and that trees / grass the uploader
  never saw still get their mips (now ~11 Presents later for a 4096^2 texture); the stride back-off finding new textures fast enough.
- That `kMinArea` 512 loses no cut-out that matters (decals / small signs under 512 texels keep the game's mips unless the census is on).
- Census: no ghosting from the mask re-draw with `mv_objects` on; both VR eyes flash together; glass / glow suspects hidden behind the
  cab; the bug strip refreshes; the VR legend at its width.

### Phase 116: fix-off objects are not coloured

The user: a player with a fix switched off (Picture preset **Off**, `pole_aa` / `wire_widen` / `pixel_reader_fix` off, ...) saw
those objects flash (phase 113 kept them tinted and added a legend line) and captured them -- but the fix is already known, so that
wasted the player's time and filled bug reports with noise. Option 2 of the proposal:

- **Not shown** (`census_run.h` Slow, the tint block): a draw whose tint kinds are ALL in `Pair::fixOff` (`Census::FixOffKinds`,
  phase 113) is not tinted, not masked, not painted (`Census::ShownKinds(k, fixOff) == 0`); `Pair::fixOffAt` notes the Present.
  A draw that also has a kind no fix covers is still tinted, in the colour of the kinds left (`TintKind(ShownKinds(k, fixOff))`).
  Per draw this is one AND on the existing mask (no new allocation, no new lookup). Both VR eyes take the same per-draw kinds, so
  both hide alike; hidden draws do not use the tint cap.
- **Not captured**: the bug report's census part takes a pair only when `Census::CapWanted(suspect, fixOff)` (a kind no switch fixes).
- **Bug icon** (`Census::CountBug(..., fixOffAt)`): `toCapture` counts only `CapWanted` pairs; the new `fixOff` = distinct pairs
  hidden in the same 1 s window only because a fix is off (a pair also shown in the window counts "to capture" only; a pair captured
  earlier this session stays "captured"). `CensusRun::g_bugFixOff` -> `CensusBugNow(.., &fixOff)` -> `CensusBugLines(.., fixOff, l3)`
  -> a small third line **"N: fix is off"** (light grey, 2.5 px smaller) in the SAME box / VR strip size: `RenderBug` shares the
  height among three rows and its font fit counts all three (memo key + line 3). 0 = no line. Flat `DrawBug`, the VR eye box
  (`DrawBug(.., kStatusEyes, g_bugL3)`) and the VR fps-box strip (`SetWidgetBug(l1, l2, l3)`; `MenuOvFpsGen` hashes `g_bugL3`)
  all get it. The count vectors at Present are static now (no allocation per count).
- **Legend**: line 4 is "Objects with a fix that is switched off are not coloured: see Picture preset > Custom." while the fix-off
  count is live (replaces `g_fixOffTintAt` / `kFixOffRecent`, removed). Audit S2: the line is **latched** -- `g_bugFixOff` blinks to
  0 and back frame-to-frame as the player drives, so `CensusLegendNow` holds the line for `kLegendSecs` after the last frame the
  count read > 0 (`g_fixOffLineUntil`), and clears it only when the census view is switched off, so it never flickers.
- **dlaa_census.txt** still lists these pairs among the suspects, with a `fix off: <kinds> ...` line (not coloured / not counted /
  not captured, or "the other kinds still are"), and the head line counts "N of them only because a fix is switched off". The
  periodic LogDbg line adds "%d fix off".
- `census_dump = 1` (dev, startup only) still dumps such a pair at first sight; its dump picture tints it (unchanged).
- **Two startup-only edges** (audit N1 / N2). With `cutout_mips = 0` at the game start the cut-out analyser never runs, so every
  cut-out draw keeps `cutReason = kCutOff` ("not analysed") and `FixOffKinds` reports the cut-out kind fix-off -- no cut-out flashes
  at all until `cutout_mips` is raised and the game restarted. `pixel_reader_fix` switched ON **live** (it was off at a Custom start,
  so `g_prFixBuild = 0`) keeps those pairs fix-off, not flashing, until a restart: the SV_Position twins that actually apply the fix
  are built at shader creation (`g_prFixBuild`), whereas `FixOffKinds` already sees `Cover::pixelFix` (the shader *can* be twinned,
  computed regardless of the build flag) and so treats the kind as "a fix exists, switched off".

Tests: census_test 609 (+10: a pair whose kinds are all fix-off -> not tinted, not to-capture, fix-off counted, not in the capture
list; fix-off + uncovered cut-out -> tinted in the cut-out colour, counted, captured; mixed shown / hidden in one window; the window
edge; old callers; fix on again; captured earlier). Mutation: `ShownKinds` returning `k` (the old rule) -> 5 checks fail.
settings_roundtrip: the legend line follows `g_bugFixOff`; flat + VR: `g_bugL3` = "4: fix is off" and empty at 0, the VR strip keeps
its size. menu_shot: + `census-bug-fixoff.png`, `census-bug-fixoff-big.png`, `census-bug-vr-fixoff.png` (build\menu_shot_out; CI
checks the first and the VR one); `census-legend-fixoff.png` shows the new line.

Not verified in the game: the third line's legibility in the headset; that a Picture preset **Off** drive shows no flashes for
covered objects and the right count.

### Phase 117: the DLAA area follows the eyes (dlaa_area_gaze) + 117b red outline

The user picked this over a full quad-view build (QUAD_VIEW_PLAN.md: no fps gain on the CPU-bound open road). VR only.

- **Centre** (`inject.cpp` `DlaaAreaCentre`): one value per eye per Present -- the optical centre (`g_optC`) when off / unknown /
  flat / area 100, else a box centre DRAGGED by the gaze: it stays while the gaze is within `kAreaGazeDead` (0.5) of the box's half
  size, and moves just enough to keep the gaze at that edge beyond (no jumps), clamped so the box stays inside the image. The gaze is
  read through `VrsGazeCentre` (key = the frame with the top bit set, never a pass sequence: the same eye -> OpenXR view map and
  smoothing as the VRS ring; `vrs_eye_fake` drives it without a tracker). Used by the blit unit's `SetOpticalCentre`,
  `PassViewSetup`'s clip and `TaaUnitRect` (the Mix scissor), so all three agree within a frame.
- **History kept across moves** (`SceneDlaa::SetMoveKeep`): a moved rect of the same size whose old and new windows overlap by at
  least half per axis no longer resets. Run adds the origin delta to every MV (`CameraMv::SetMvBias` -> pass B's `DimsCB.MvBias`,
  cbuffer 80 -> 96 bytes): crop pixel c of this frame was at c + mv + (O_new - O_old) in the old window. A larger jump, a resize, a
  menu unit or a Run without MVs (`!mvDone` -> reset) resets as before. `KeptMoves()` counts them.
- **Eye tracking start**: `g_vrsEyeAtStart` / `EyeGazeRequest` / `VrsEyeApply` / `HmNoteBlit` now also follow `g_areaGaze`.
- **Menu**: "DLAA area follows eyes" after DLAA area (Picture group, VR only, hidden at area 100); value off / on / on (restart the
  game). Saved, reset, read like the others (settings_check: 100 keys).
- **117b** `dlaa_area_outline` (debug, dlaa.ini only): `AreaDrawOutline` -- 4 `ClearView` rects (~h/600 px) into RT0 right after
  the blit's Draw (and its composite), armed per eye with the unit's rect mapped to the blit's output pixels.

The user's Quest 3 has no eye tracker (`supportsEyeGazeInteraction = 0`): the test runs on `vrs_eye_fake = 1` + the outline.
Not verified in the game yet.

### Phase 118: render-thread CPU pass (three independent audits: Fable, Sonnet, Opus)

All three: the hot paths are already lean; the 2026-11-16 profile overstated the mod (profiler ~0.3-0.4 ms + GPU timers 0.08 ms
are level 4 only; census and shadow_lock were on). A normal player pays about 1.1-1.7 ms/frame. Built (each audit agreed on it):

- **Record's jitter fraction memo** (`draw_ids.cpp`): the viewport origin's bits -> `Key::jit` recomputed only when they change
  (2 floor + 2 lround per record before). Bit-identical.
- **Forward MVP copy throttle** (`FwdJudgeDue`): the 64-byte MVP copy only refreshes an identity's near-camera verdict (read back
  1-2 frames late anyway) -- now at first sight and then at most once every 8 frames (was every qualifying forward draw, ~380 driver
  copies + `VSGetConstantBuffers1` per VR frame). The forward-depth log line shows the skipped count.
- **OutCap memo** (`draw_ids.cpp`): bind flags never change -> one `GetDesc` per buffer pointer per arm (direct-mapped 256 table,
  cleared in `ArmAndSeed`).
- **Viewport / scissor cache**: `DidShadow::g_rsGen` is bumped by `hkRSSetViewports` (entry, every caller and context), a new
  `hkRSSetScissorRects` (vtable 45), the mod's three direct `oRSSetViewports` calls (`RsBump`), `ReplayImpl` entry and exit (its raw
  trampoline viewports), `Invalidate` (unconditional: ClearState / ExecuteCommandList / SwapDeviceContextState), `Drop` and
  `FrameStart`. `CaptureShadow` copies the last getter result while the generation is unchanged instead of `RSGetViewports` +
  `RSGetScissorRects` per record. On only when both hooks are in; 44 and 45 join the liveness targets. `did_shadow_verify` also
  compares the cache with the getters (`RsCacheMismatch`, logged). The state-shadow log line adds "viewport cache (phase 118)".

Tried and reverted: scanning the liveness vtable only every 16th call -- harness S19 (swapped state, a foreign vtable entry) needs
the per-call check.

Tests: drawid_harness all three modes pass; the harness hooks 44 / 45 too (and re-applies them after a swap in `Rehook`) and checks
the cache was used and never disagreed: 168 463 cached records with `shverify=1` (every record compared), 0 mismatches. fps_cab,
census, flat_views, light_fs, water_ps, outside_aa, bias_mask, lod_scope, settings round trip pass.

Not done (medium / high risk, small): key-only records for static-skipped draws, a per-PS feature mask in hkDrawIndexed, dropping
the shadow's own AddRef. Not measured in the game yet (expected ~0.25 ms/frame).
