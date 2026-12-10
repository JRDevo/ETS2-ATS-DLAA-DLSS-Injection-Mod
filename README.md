> [!CAUTION]
> ## THIS GITHUB PAGE IS THE ONLY PLACE THIS MOD EXISTS
> **`https://github.com/JRDevo/ETS2-ATS-DLAA-DLSS-Injection-Mod` is the only source of truth for this mod: the only place it is
> published, the only place it is documented, and the only place to download it (its [Releases](https://github.com/JRDevo/ETS2-ATS-DLAA-DLSS-Injection-Mod/releases) page).**
>
> - There is **no website** for this mod. There **never will be** one. No Discord, no Patreon, no Nexus, no Steam Workshop, no app store.
> - **DO NOT DOWNLOAD THIS MOD FROM ANYWHERE ELSE.** Any other site, mirror, "launcher", "installer", video link or forum attachment that
>   offers it is not mine and may carry anything. If it did not come from this GitHub page, do not run it.
> - **Fake copies exist on GitHub too.** Other accounts have made repos with this mod's exact name. They do not contain this mod.
>   Check that the address starts with `github.com/JRDevo/`. If you find a copy, do not download from it. You can report it to
>   GitHub with **Report repository** on its page.
> - Updates, release notes, the hotkey list and the troubleshooting guide live here and only here. If someone tells you to get the mod
>   somewhere else, they are wrong.

![ETS2 & ATS DLAA & DLSS Mod: a sharper, steadier picture, flat and VR, with an in-game menu in 43 languages](docs/images/banner.jpg)

# ETS2 & ATS: DLAA & DLSS Injection Mod

An **ETS2 DLSS mod** and **ATS DLSS mod**: NVIDIA DLAA and DLSS for
**Euro Truck Simulator 2** and **American Truck Simulator**, on a flat screen and in VR, with Windows HDR.
It replaces the game's own anti-aliasing with DLAA (anti-aliasing at native resolution) and can
upscale with DLSS for more frame rate.

It is one small `dinput8.dll` in the game folder. No launcher, no account: a few hotkeys,
an in-game menu (`Delete`) and an optional text config.

**An NVIDIA RTX GPU is required** (DLAA and DLSS only run on RTX cards).

**Short guide in your language:** [Български](docs/readme/README.bg_bg.md) · [Català](docs/readme/README.ca_es.md) · [Česky](docs/readme/README.cs_cz.md) · [Dansk](docs/readme/README.da_dk.md) · [Deutsch](docs/readme/README.de_de.md) · [Ελληνικά](docs/readme/README.el_gr.md) · [Español](docs/readme/README.es_es.md) · [Español (Am. Latina)](docs/readme/README.es_la.md) · [Eesti](docs/readme/README.et_ee.md) · [Euskara](docs/readme/README.eu_es.md) · [Suomi](docs/readme/README.fi_fi.md) · [Français (Québec)](docs/readme/README.fr_ca.md) · [Français (France)](docs/readme/README.fr_fr.md) · [Galego](docs/readme/README.gl_es.md) · [Hrvatski](docs/readme/README.hr_hr.md) · [Magyar](docs/readme/README.hu_hu.md) · [Italiano](docs/readme/README.it_it.md) · [日本語](docs/readme/README.ja_jp.md) · [ქართული](docs/readme/README.ka_ge.md) · [한국어](docs/readme/README.ko_kr.md) · [Lietuviškai](docs/readme/README.lt_lt.md) · [Latviešu](docs/readme/README.lv_lv.md) · [Македонски](docs/readme/README.mk_mk.md) · [Nederlands](docs/readme/README.nl_nl.md) · [Norsk (bokmål)](docs/readme/README.no_no.md) · [Polski](docs/readme/README.pl_pl.md) · [Ślōnskŏ gŏdka](docs/readme/README.pl_si.md) · [Português (Brasil)](docs/readme/README.pt_br.md) · [Português (Portugal)](docs/readme/README.pt_pt.md) · [Română](docs/readme/README.ro_ro.md) · [Русский](docs/readme/README.ru_ru.md) · [Slovenčina](docs/readme/README.sk_sk.md) · [Slovenščina](docs/readme/README.sl_sl.md) · [Srpski (latinica)](docs/readme/README.sr_sp.md) · [Српски (ћирилица)](docs/readme/README.sr_sr.md) · [Svenska](docs/readme/README.sv_se.md) · [Türkçe](docs/readme/README.tr_tr.md) · [Українська](docs/readme/README.uk_uk.md) · [Tiếng Việt](docs/readme/README.vi_vn.md) · [简体中文](docs/readme/README.zh_cn.md) · [繁體中文](docs/readme/README.zh_tw.md)

**Menu:** [Features](#features) · [Download](#-download) · [Requirements](#requirements) · [Install](#install) · [Modes](#modes--the-end-key) · [Flat or VR](#flat-or-vr) · [OFXR Bridge](#ofxr-bridge-vr-frame-generation) · [VectorXR](#vectorxr-vr-layer-suite) · [Render scale](#how-render-scale-works) · [Models](#models-presets--which-one-to-use) · [Controls](#controls) · [Tuning menu](#the-tuning-menu) · [Translations](#translations) · [dlaa.ini](#dlaaini) · [Performance](#performance) · [Troubleshooting](#troubleshooting) · [Multiplayer](#multiplayer) · [Build](#build-from-source) · [Report a problem](#reporting-a-problem-what-to-upload) · [Contributing](CONTRIBUTING.md) · [License](#license-and-credits)

> **Where the project stands.** A lot of features have been added. From here on the work is about
> **performance tuning and optimization** (your logs help: see [Contributing](CONTRIBUTING.md)). More
> enhancements may come in time. If you have a suggestion, please [open a new issue](../../issues/new/choose)
> (Feature request) and ask for it: I'll be happy to take a look.

## Features

**Picture quality**
- **DLAA / DLSS** on the whole picture: no shimmer on fences, wires, road marks and shadows.
- **Calm edges outside the DLAA area**: thin dark edges against the sky (bridge rails, sign gantries, street-light heads) stay steady, not just inside the processed square.
- **Mirrors anti-aliased too**, trailer included.
- **Exact motion for traffic**, wheels, trailers and plates: sharp, no ghosting.
- Menu and truck-preview screens get anti-aliasing as well.
- **Steadier near wires**: telephone and power wires stay calm while you drive.
- **Sharper far fences**: distant chain-link fences keep their wires.
- **Mix with the game's own TAA**: blend DLAA / DLSS with TAA, or split the screen to compare.
- Four DLSS models, switched live with a key.
- Sharper texture text and adjustable sharpening.
- **Choose your sharpener**: AMD RCAS or NVIDIA Image Scaling (NIS); RCAS also has a halo limit and a brightness-only option against coloured edge fringes (new in v0.17.0).
- **Steady own shadow**: your own truck's or bus's shadow on the road no longer steps and crawls while you drive (new in v0.17.0).
- **Motion blur** (flat, off by default): fast traffic and the world passing by get a film-like smear; your own truck stays sharp (new in v0.17.0).

**Flat and VR**
- One DLL and one `dlaa.ini` for both; VR renders one pass per eye (OpenXR).
- **Triple screens** in flat: every screen gets its own DLAA.
- Windows HDR and NVIDIA Smooth Motion work in flat mode.
- OFXR Bridge (VR frame generation) and **VectorXR** (VR layer suite) work alongside.
- Drivable cars (ATS) get DLAA / DLSS too.

**VR extras and speed**
- **Eye-tracked foveated rendering**: the sharp area follows your eyes (eye-tracked headsets, experimental).
- **Foveated strength**: Normal / Strong / Max outer ring for more GPU saving.
- **VR fps counter attached to the vehicle**: rides with the cab; 20 colours.
- **Move the game's own VR UI** (In-game UI): height, side, distance, tilt, turn, size and curve, live.
- Three VR speed-ups: hidden area mask, foveated lighting, mirrors in turns.
- DLAA area: process only the middle of each eye.
- **Frame rate limits**: NVIDIA Reflex and an FPS cap in flat, a half / third rate VR FPS cap.
- **AMD cache cores (X3D)**: keep the game on the big-cache cores on an AMD X3D CPU.

**Menu**
- **In-game menu** (`Delete`): every setting, its hotkey, its GPU cost, a short description.
- **A simple menu**: plain row names, grouped most-used first, rows that cannot work in your setup hidden.
- **Presets instead of many rows**: a **Picture preset**, **Sharpen preset**, Foveated preset and Panel preset each set a whole group with one row; the detail rows show only in Custom (new in v0.17.0).
- Panel and fps counter can be moved and resized, flat and VR.
- **VR panel fixed in the cab**: stays still while you look around; sharper text.
- **FPS graph**: a small bar graph of the slowest frame over the last 2 / 5 / 10 / 30 / 60 s.
- **The menu in your language**: all 43 languages of the game, picked from the game's own setting.
- **Key names for your keyboard**: `Strg+F9` / `Entf` on a German keyboard, `Suppr` on a French one.
- Live CPU and GPU cost per part, and what limits your frame rate.

**Setup**
- A single `dinput8.dll`; delete it to uninstall.
- Hotkeys with beeps, usable blind in a headset; every key can be re-bound.
- Drop in a newer `nvngx_dlss.dll` any time for NVIDIA's newer models.
- **One-press bug report**: press `Insert` twice and the mod packs the logs, settings and before/after pictures into ready-to-upload zips.
- **Show unfixed shaders** (census): a developer tool that flashes the objects the mod does not fix yet, so flicker is easy to find and report; off by default, costs nothing when off (new in v0.17.0).
- Debug log for bug reports (off by default).

<details><summary><h3>More detail on each feature</h3></summary>

- **DLAA** — NVIDIA anti-aliasing at the game's render resolution. It removes the shimmer and flicker on
  fences, power lines, road markings and shadows that the game's own AA leaves behind.
- **DLSS upscaling** — render fewer pixels and let DLSS rebuild the full picture, for more frame rate.
- **Flat and VR** — one DLL and one `dlaa.ini` for both. VR runs one pass per eye (OpenXR).
- **In-game tuning menu** — press `Delete` for a panel with every setting, its value, its hotkey, what it
  costs on the GPU and a short description; `Up` / `Down` select, `Left` / `Right` change. Flat and VR (both eyes); the game does
  not see those keys while the menu is open. See [The tuning menu](#the-tuning-menu).
- **Movable widgets** — the tuning panel and the live fps counter can both be moved and resized from the menu
  (position X / Y and size), flat and VR each with their own place. In VR the panel turns to face you, and it
  can stay fixed in the cab (`Panel lock`); its text is drawn sharp.
- **Calm edges outside the DLAA area** — outside the processed `dlaa_area` square the picture would be the raw
  shaking frame; thin dark edges against the sky (bridge rails, sign gantries, street-light heads) steady and
  smooth instead, with DLAA and with DLSS (`outside_aa`, on by default).
- **Eye-tracked foveated rendering (VR, experimental)** — on a headset with eye tracking (OpenXR eye gaze, tested on
  Varjo Aero) the sharp centre of `Foveated rendering` follows where you look; `Foveated strength` sets how coarse the outer
  ring is. See [the test guide](docs/EYE_TRACKING_TEST.md). Varjo testing by
  [ejaypeppy-source](https://github.com/ejaypeppy-source), thank you!
- **Steadier thin wires** — near telephone and power wires no longer break up while you drive (`Wire fix: motion`,
  `Wire fix: depth`, both on; `Thicker wires (test)` is experimental and off). Far wires thinner than 1 pixel can still
  break up.
- **Sharper far fences** — distant chain-link fences keep their wires: the mod rebuilds the small texture versions
  the game would otherwise drop (`cutout_mips`, on in the Picture preset `Recommended`).
- **Live CPU and GPU cost** — the menu shows what each part of this mod costs on the CPU and the GPU, in ms, and what
  limits your frame rate right now (CPU, GPU or the headset).
- **Triple screens (flat)** — with the game's multi-monitor mode every screen gets its own DLAA.
- **VR speed-ups** — hidden area mask (the lens corners are not drawn), foveated rendering also on the lighting pass,
  mirrors in turns; all off by default, each a menu row.
- **AMD cache cores (X3D)** — on an AMD X3D CPU where only one half of the cores has the big cache, the game can be kept
  on those cores (`cpu_cache_pin`, a menu row in `Frame rate`, off by default).
- **VR fps counter attached to the vehicle** — rides with the cab on bumps, braking and hills; 20 colours, brightness,
  distance and turn. The box sits on the cab itself and keeps its place after menus and recentring, every vehicle keeps its own box (place, size, colour, brightness, text, opacity), and the text has 7 choices.
- **FPS graph** — a small bar graph under the fps box shows the last 2 / 5 / 10 / 30 / 60 s; each bar is the slowest
  frame of its slice, so a single hitch stays visible (green = on target, yellow = slow, red = very slow). The `FPS counter`
  row has every text mode with and without the graph, and `graph only`.
- **Frame rate limits** — in flat, NVIDIA Reflex (less input lag when the GPU is the limit) and an FPS cap (a steady
  frame time, less heat). In VR, a cap at half or a third of the headset rate, so the headset's reprojection (ASW /
  Motion Smoothing) fills the frames in between at a steady rhythm. All off by default, each a menu row.
- **In-game UI (VR)** — move the game's own VR HUD and menus live: height, side, distance, tilt, turn, size and curve,
  for driving and for menus. A menu group; the mod types the commands into the game console, so the game console must be on
  (`g_developer "1"` and `g_console "1"` in `config.cfg`). The values are not saved in `dlaa.ini`.
- **Night light glow fix** — street lamp and car light glows no longer leave a trail behind them at night; a menu row
  (`Light trail fix`, `dlss_bias_mask`) sets the strength.
- **Lit areas under canopies** — the game's lighting pass draws some meshes a second time (sunlight through a tent
  canopy); they now match the DLAA picture and no longer flicker on and off (`light_redraw_jitter`).
- **Steady shadow edges** — sun-shadow edges on flat roofs and wooden fence planks no longer flicker with the jitter
  (`light_fs_jitter`, on by default).
- **CPU tuning** — optional: Intel P-cores for the game's main threads, Above normal priority, no power throttling;
  one menu row, off by default.
- **Hotkeys page** — bind every menu hotkey in the menu itself with one press; only the five menu keys are kept from the
  game while the menu is open.
- **Windows HDR** — works with HDR on in flat mode.
- **NVIDIA Smooth Motion** — works with the driver's frame generation switched on, in flat mode.
- **OFXR Bridge (VR frame generation)** — runs together with the bridge, which adds in-between frames to the
  finished eye pictures (see [OFXR Bridge](#ofxr-bridge-vr-frame-generation)).
- **VectorXR (VR layer suite)** — runs together with VectorXR (Turbo, Depth, frame generation, on-screen display); the mod leaves
  its work inside the game alone (see [VectorXR](#vectorxr-vr-layer-suite); tested on a Quest 3).
- **Low CPU cost** — the VR panel and fps box are only redrawn when their text changes, and the per-part motion work in
  busy scenes is cheap on the CPU.
- **Mix with the game's own TAA** — the `Mode` row (and the `End` key) can blend the game's TAA with DLAA or DLSS
  (`Mix (TAA + DLAA)` / `Mix (TAA + DLSS)`); `Mix amount` sets how much is TAA. `Split with game TAA` shows the mod on
  one side of a line and the game's TAA on the other, to compare. The mod switches the game's `Anti-aliasing` (`r_aa`)
  through the game console for you, so the game console must be on (`g_developer "1"` and `g_console "1"` in `config.cfg`;
  without the console, set the game's `Anti-aliasing` to TAA yourself). Default is DLAA, no Mix.
- **One-press bug report** — press `Insert` twice (or the menu's `Bug report > Capture now`) where something looks wrong
  and the mod packs the logs, system info, your `dlaa.ini` and before/after pictures into a `shimmer_<time>_main.zip` (plus
  optional extra zips), ready to drop on a GitHub issue; your Windows user name and folders are removed from the text files.
- **Drivable cars (ATS)** — DLAA / DLSS also runs while you drive a car.
- **Menu and truck-preview screens** get anti-aliasing too, not only the drive.
- **Four DLSS models** to pick from, switched live with a key, from light to heavy.
- **Exact motion for moving traffic** — every part of the 3-D world is matched with the
  previous frame, so traffic, wheels, trailers and licence plates get their own motion vectors and stay
  sharp under DLAA / DLSS instead of ghosting; everything static keeps the camera motion, which is taken from
  the scenery as a whole (a moving truck can no longer pass for the camera). See-through parts drawn after
  the scene (plates, decals, glass, wires) get their own motion too, and parts the game rebuilds every frame
  (licence plates) take the motion of the vehicle they sit on. On by default (`mv_objects = 2`).
- **Mirrors anti-aliased too** — every truck / car mirror gets its own DLAA with its own
  jitter and motion vectors (your trailer in the mirror stays sharp), on by default (`mirror_dlaa = 1`,
  `Alt+F6` switches it live).
- **DLAA on the game's HDR colours** — in flat DLAA mode the main picture is anti-aliased
  before the game's own tone-mapping, the input NGX is made for, so thin bright lines shimmer less. On by
  default (`dlaa_pre_tonemap = 1`, `Alt+F7` switches it live); DLSS upscaling, VR and Windows HDR keep the
  end-of-frame path.
- **Sharper texture text** — texture LOD bias: road signs, dashboard, GPS and truck decals
  get sharper textures while DLAA / DLSS keeps them from shimmering. Off by default, adjust live with
  `Ctrl+F1` / `Ctrl+F2`.
- **Adjustable sharpening** — strength and width, live.
- **DLAA area** — process only the middle of each eye to save GPU time.
- **Hotkeys with beeps** — made to use blind in a headset; every key can be re-bound in `dlaa.ini`.
- **Bring your own `nvngx_dlss.dll`** — drop in a newer one at any time to get NVIDIA's newer models.
- **Small and simple** — a single `dinput8.dll`. No launcher, no account. Delete the file
  to uninstall.
- **Debug log** for bug reports (off by default).

</details>

| Tuning menu — Flat screen (every group open) | Tuning menu — VR (every group open) | FPS counter + graph |
|---|---|---|
| ![The tuning menu on a flat screen, every group open](docs/images/tuning-menu-all-open.png) | ![The tuning menu in VR, every group open](docs/images/tuning-menu-all-open-vr.png) | ![The fps counter with its graph](docs/images/fps-counter.png) ![The fps counter in its 20 colours](docs/images/fps-counter-colours.png) |

The menu pictures show every row the mod has. Some rows show only on some PCs, for example `AMD cache cores (X3D)` on an AMD X3D CPU.

## ⬇ Download

**[Download the latest release here](https://github.com/JRDevo/ETS2-ATS-DLAA-DLSS-Injection-Mod/releases/latest)**
— get the `.zip` under **Assets**, then follow [Install](#install) below.
(The green **Code** button downloads the source code, not the mod.)

This is an unofficial fan project. It is not affiliated with, or endorsed by, SCS
Software or NVIDIA. Euro Truck Simulator 2 and American Truck Simulator are
trademarks of SCS Software; DLSS and DLAA are trademarks of NVIDIA Corporation.

> **Status (v0.17.0-rc4, pre-release).** This test build makes VR foveated rendering work with Mode None (DLAA off) and makes the mod work with VectorXR frame generation on. It also has everything from rc3 (thin dashboard text at night, triple-screen right view, road smear with moving parts off, gentler NIS) and from rc2: a choice of sharpener (RCAS or NIS), one-switch presets, Steady own shadow, more picture fixes and a developer tool to find flicker.
> The mod replaces the game's anti-aliasing with DLAA, or upscales with DLSS, on a flat screen and in VR,
> and can blend with the game's own TAA. Thin edges stay steady inside and outside the processed area; mirrors, traffic,
> wires and plates are handled. The tuning menu is in all 43 game languages (AI translations, best effort, fixes welcome:
> [Translations](#translations)). Eye-tracked foveated rendering is experimental (tested on Varjo); see the eye tracking
> test guide: [docs/EYE_TRACKING_TEST.md](docs/EYE_TRACKING_TEST.md).
> The feature set is settled; the main work from here is performance tuning, from your logs, and new ideas are welcome. See [Contributing](CONTRIBUTING.md).
> See the [Releases page](https://github.com/JRDevo/ETS2-ATS-DLAA-DLSS-Injection-Mod/releases) for every version.
> DLSS upscaling in VR is still being tuned; treat it as experimental.

The OFXR Bridge handling is not yet tested in a headset with the bridge armed.

---

<a name="requirements"></a>
<details>
<summary><h2>Requirements</h2></summary>

- Euro Truck Simulator 2 or American Truck Simulator (64-bit, DirectX 11).
- An **NVIDIA RTX** GPU with a current driver.
- `nvngx_dlss.dll` — the NVIDIA DLSS runtime. **This mod does not ship it**; see
  Install below.
- For VR: an OpenXR runtime (for example Virtual Desktop), launched with the game's `-openxr`
  option.

</details>

<a name="install"></a>
<details>
<summary><h2>Install</h2></summary>

1. **Make a backup** of the game's `bin\win_x64\` folder first.
2. [Download the latest release zip](https://github.com/JRDevo/ETS2-ATS-DLAA-DLSS-Injection-Mod/releases/latest)
   and unzip it.
3. Find the game's executable folder, e.g.
   `...\steamapps\common\Euro Truck Simulator 2\bin\win_x64\`
   (or `...\American Truck Simulator\bin\win_x64\`).
4. **Remove any other proxy mod first.** Only one `dinput8.dll` / `dxgi.dll` proxy
   can load — delete any other mod's `dinput8.dll` or `dxgi.dll` from that
   folder before continuing.
5. Copy **`dinput8.dll`** into `bin\win_x64\`. Optionally also copy **`dlaa.ini`**
   there to change settings or keys (see below) — it is not required.
6. **Add the NVIDIA DLSS runtime yourself.** This mod ships **no** NVIDIA files.
   Put your own **`nvngx_dlss.dll`** in the same `bin\win_x64\` folder, next to
   `dinput8.dll`. You can get it from:
   - the NVIDIA DLSS SDK on GitHub — <https://github.com/NVIDIA/DLSS>, file
     `lib/Windows_x86_64/rel/nvngx_dlss.dll`, **or**
   - any game that already ships `nvngx_dlss.dll` (copy that file).

   You can drop in a **newer** `nvngx_dlss.dll` at any time to update the DLSS model
   — just replace the file.
7. Launch the game. DLAA starts on. The log file only gets errors unless you set
   `log_level = 4` in `dlaa.ini` (see Troubleshooting).

To uninstall, delete `dinput8.dll` (and `dlaa.ini`) from `bin\win_x64\`.

</details>

<a name="linux--proton"></a>
<details>
<summary><h2>Linux / Proton</h2></summary>

Install the files the same way as on Windows (see Install above). Then tell Proton to load
the mod's `dinput8.dll` instead of its own. In Steam, open the game's **Properties** and set
the **Launch Options** to:

```
WINEDLLOVERRIDES="dinput8=n,b" %command%
```

From this version on, the C++ runtime and the shaders are built into `dinput8.dll`. You do
**not** need `vcrun2026` or `d3dcompiler_47` any more.

Older versions need both. If you use an older version, install them with protontricks
(227300 = ETS2, 270880 = ATS):

```
protontricks 227300 vcrun2026
protontricks 227300 d3dcompiler_47
```

<a name="languages-and-fonts"></a>
**Menu languages and fonts.** The menu uses the game's language. Most languages work at once. **Chinese,
Japanese and Korean** need fonts that Proton does not have. Without them, the menu shows English, and the
Language row says `font missing`. Install them once per game:

```
protontricks 227300 cjkfonts
protontricks 270880 cjkfonts
```

**AMD cards** work through [OptiScaler](https://github.com/optiscaler/OptiScaler). Rename
OptiScaler's DLL to `winmm.dll` and add `winmm=n,b` to the override:

```
WINEDLLOVERRIDES="dinput8=n,b;winmm=n,b" %command%
```

Thanks to **rimaille** for the Linux testing and these steps.

</details>

<a name="modes--the-end-key"></a>
<details>
<summary><h2>Modes — the <code>End</code> key</h2></summary>

Press **`End`** in game (no modifier) to cycle the mode. The choice is saved to
`dlaa.ini` immediately and used again next launch.

| Mode | What it does | Beep |
|------|--------------|------|
| **DLAA** | NVIDIA AA at the game's render resolution; the game stretches the result to the output size | 1 high beep |
| **DLSS** | NVIDIA reconstructs from the render resolution **up** to the output size (upscaling) | 2 high beeps |
| **Mix (TAA + DLAA)** | DLAA blended with the game's own TAA on the same frame: calmer, a bit softer | 3 high beeps |
| **Mix (TAA + DLSS)** | DLSS blended with the game's own TAA | 4 high beeps |
| **off** | the game's own picture, no injection | 1 low beep |

At 100 % render scale DLAA and DLSS produce the same picture; the difference only
shows once you render below native (see render scale below).

**Mix** blends the mod with the game's own TAA. `Mix amount` (right under `Mode` in the menu) sets how much is TAA,
in 10 % steps; calmer and softer with more TAA, sharper with less. For Mix (and the split view) the mod switches the
game's `Anti-aliasing` to TAA for you through the game console, so **the game console must be on**: set `g_developer "1"`
and `g_console "1"` in `config.cfg` (game closed). Without the console, set `Anti-aliasing` to **TAA** in the game's
graphics settings yourself. To compare side by side, use `Split with game TAA` in the `Compare and test` group (`Split
line position` moves the dividing line; `Split: left | right` picks what each side shows).

</details>

<a name="flat-or-vr"></a>
<details>
<summary><h2>Flat or VR</h2></summary>

The mod reads the game's launch options at start. With `-openxr` or `-oculus` it runs in VR mode
(one DLAA / DLSS pass per eye; the desktop mirror window is left alone). Without them it runs in flat mode.
The log says which: `launch mode: VR` or `launch mode: FLAT`. One `dlaa.ini` serves both.

If the launch options say VR but no headset session starts (the game then runs on the monitor), the mod
notices after about one second of driving and switches to flat mode by itself (`launch mode FALLBACK` in the log).

</details>

<a name="ofxr-bridge-vr-frame-generation"></a>
<details>
<summary><h2>OFXR Bridge (VR frame generation)</h2></summary>

[OFXR Bridge](https://github.com/djules75/OFXR-Bridge) is a separate program that adds in-between frames in VR: it takes the finished
picture of each eye and generates the frames between them from optical flow. The mod runs together with it. The mod
anti-aliases / upscales each eye as usual; the bridge then works on the finished eye pictures. It needs no motion vectors from
the mod. The mod only makes sure the bridge's own copies inside the game are left alone (they are not counted as game drawing).

- **Order:** install the mod as usual. Start `OFXRBridgeTray.exe` and arm it **before** you launch the game with `-openxr`.
  Nothing to change in `dlaa.ini`.
- **Never run the game as administrator.** The bridge installs a per-user layer, and Windows ignores per-user layers for a
  program that runs as administrator, so the bridge would silently do nothing.
- **Switch off:** `ofxr_bridge = 0` in `dlaa.ini` switches the mod's handling off (default 1). It does nothing when the bridge is not
  there.
- **In the log** (`log_level = 3` or `4`): `OFXR Bridge: layer module ... loaded` when the bridge's layer shows up in the game (it loads when the
  game starts its VR session, so it can appear a little after start), `OFXR Bridge: tray.ini found` / `not installed`, and
  `OFXR Bridge: N calls passed through so far`.

Status: the handling is built but not yet tested in a headset with the bridge armed; report what you see with `log_level = 4`.

</details>

<a name="vectorxr-vr-layer-suite"></a>
<details>
<summary><h2>VectorXR (VR layer suite)</h2></summary>

[VectorXR](https://github.com/DienerTech/vectorxr) (by DienerTech) is a separate OpenXR layer plus a desktop app that adds Depth, Pivot,
Quadviews, a Turbo mode (its own frame pacing), experimental Frame Generation (optical flow) and an on-screen display. The mod runs
together with it. For a D3D11 game, VectorXR's frame generation shares the game's swapchain images with a D3D12 device, runs its
work on the game's own immediate context and presents from its own thread; its on-screen display also draws on the game's context.
The mod makes sure those calls are left alone: they are not counted as game drawing, and the OpenXR calls VectorXR makes from its
own thread are not mistaken for the game's.

- **Order:** install the mod as usual, install VectorXR with its own installer and switch it on for the game in its app. Nothing to
  change in `dlaa.ini`.
- **No administrator note:** VectorXR registers its layer machine-wide, so the "never run the game as administrator" rule of the
  OFXR Bridge does not apply.
- **Turbo:** VectorXR has its own Turbo and so has the mod (`xr_turbo`). Run only one. If both are on, the log warns once
  (`VectorXR found with the mod's Turbo mode on`); set `xr_turbo = 0` in `dlaa.ini`, or switch Turbo off for the game in VectorXR.
- **FPS cap:** VectorXR Frame Generation wants no frame-rate limit. Keep `vr_fps_cap = 0` (the default) while it is on; the log
  warns once when both are on.
- **Switch off:** `vectorxr = 0` in `dlaa.ini` switches the mod's handling off (default 1). It does nothing when VectorXR is not
  in the game.
- **In the log** (`log_level = 3` or `4`): `VectorXR: layer module ... loaded` when VectorXR's layer shows up in the game (it loads
  when the game creates its OpenXR instance, so it can appear a little after start), `VectorXR: settings found` / `not installed`
  at start, `VectorXR: layer found in the game` once, and `OFXR Bridge / VectorXR: N calls passed through so far`. The tuning
  menu's `VectorXR (VR layer)` row (group `Performance`) shows `found` / `not found` / `off`.

Status: tested on a Quest 3 (Virtual Desktop): the game and the mod run with VectorXR's layer loaded. With VectorXR's frame
generation on, the game itself runs at half the frame rate and VectorXR fills the rest, as SSW / ASW do: on that PC it was no
gain. Since v0.17.0-rc4 the mod also works with VectorXR's frame generation ON (#43: before, the log said `no scene pass
seen` and DLAA never ran). Report what you see with `log_level = 4`.

</details>

<a name="how-render-scale-works"></a>
<details>
<summary><h2>How render scale works</h2></summary>

The game renders the 3-D scene at `r_scale_x` × `r_scale_y` of the output size and
then stretches it up. In **DLSS** mode this injector replaces that stretch with DLSS
reconstruction, so lowering the render scale buys performance with little quality
loss.

Set **both** `r_scale_x` and `r_scale_y` (game closed) in
`Documents\Euro Truck Simulator 2\config.cfg` (or `Documents\American Truck
Simulator\config.cfg`), e.g. `uset r_scale_x "0.667"` and `uset r_scale_y "0.667"`:

| DLSS mode | `r_scale_x` = `r_scale_y` | pixels rendered |
|-----------|---------------------------|-----------------|
| Quality | `0.667` | ~44 % |
| Balanced | `0.58` | ~34 % |
| Performance | `0.5` | ~25 % |

The injector picks the matching DLSS quality level automatically from the ratio.
In **DLAA** mode the render scale just sets the resolution DLAA runs at (no
upscaling).

**VR:** the per-eye output size is set by the game's VR supersampling cvar
`r_manual_stereo_buffer_scale` (and your headset/runtime resolution); `r_scale_x` /
`r_scale_y` then shrink the render below that eye size for DLSS to reconstruct back
up to it.

</details>

<a name="models-presets--which-one-to-use"></a>
<details>
<summary><h2>Models (presets) — which one to use</h2></summary>

A "model" (NVIDIA calls it a *render preset*) is the neural network that cleans
the picture. All four remove jagged edges. They differ in detail, in how they
treat thin and moving things, and in GPU time. Switch live with `Shift+F1`..`F4`
(1 to 4 beeps) or in the tuning menu (`Delete`), look for a few seconds, then save
with `Shift+F12`.

| Key | Model | What it does | When to use it | GPU per eye, VR 3064x3248 |
|-----|-------|--------------|----------------|---------------------------|
| `Shift+F1` | **1** (preset `K`) | Most detail, sharpest text and far objects | Flat screen. VR only with frame rate to spare | 1.0 ms (measured) |
| `Shift+F2` | **2** (preset `E`) | Balanced: clean edges, least ghosting behind moving traffic | **Start here**, flat and VR | 0.6 ms (measured) |
| `Shift+F3` | **3** (preset `F`) | Softest and most stable on thin lines (fences, wires, blinds); can smear moving detail | When model 2 still shimmers on fences | 0.6 ms (measured) |
| `Shift+F4` | **4** (preset `M`) | NVIDIA's heaviest network, small gain over 1 | Flat screen tests only | about 3 ms (estimate from 9.4 ms at 4592x6496) |

The costs scale with the pixels the model works on: half the pixels, about half
the time. In VR the DLAA area (`Shift+F5` / `F6`) is the cheap way to afford a
heavier model: at area 40 % model 1 costs about what model 2 costs at 100 %.
The menu and truck-preview screens always use model 2, whatever you pick.

### Recommended settings

**Scaling** is the game's own slider: *Options → Graphics → Scaling*. **Stereo
buffer scale** is VR only and is not in the menu: with the game closed, set
`uset r_manual_stereo_buffer_scale "1.5"` (for example) in `config.cfg`.

| Your setup | Mode (`End`) | Model | Scaling (in game) | Stereo buffer scale |
|------------|--------------|-------|-------------------|---------------------|
| **Flat**, strong card | DLAA | 1 | 100 % | not used |
| **Flat**, need more frame rate | DLSS | 1 or 2 | 75 % (or 50 %) | not used |
| **VR**, top-end card | DLAA | 2 (1 if the frame rate holds) | 100 % | 1.0 to 1.25 |
| **VR**, mid-range card | DLSS | 2 | 75 % | 1.0 |

- **Flat:** do not set Scaling above 100 %. The mod already removes the jagged
  edges, so extra pixels only cost frame rate.
- **VR:** `1.0` is what the headset can show (Quest 3 through Virtual Desktop at
  its top setting gets about 3072 x 3216 per eye, and `1.0` in ATS / ETS2 is
  3064 x 3248). `1.25` is a little sharper for about 55 % more GPU. `2.0` draws
  four times the pixels and the headset never shows them: with DLAA on, that is
  wasted. Keep Scaling at 100 % in DLAA mode; use Scaling below 100 % only with
  **DLSS** mode, to win frame rate back.
- **Scaling below 100 % only makes sense in DLSS mode.** In DLAA mode the game
  just stretches the smaller picture and it looks soft.
- The slider has fixed steps. Values in between (for example `0.667`) can be set
  in `config.cfg`, see *How render scale works* above.
- These are starting points. Measured on an RTX 5090 with a Quest 3: model 2 at
  stereo buffer scale 1.0 and Scaling 100 % holds 72 fps with the GPU about 60 %
  busy; at 1.25 about 85 %. Watch your own frame rate and move one step up or down.

How to pick a model:

1. Start with **model 2**. Drive for a minute. Watch thin things in the distance:
   power lines, fences, lamp posts, road markings.
2. Frame rate is still fine and you want more detail? Try **model 1**. If the
   frame rate drops (in VR: stutter or reprojection), go back to 2 — or, in VR,
   make the DLAA area smaller with `Shift+F5` so model 1 only works on the middle
   of the view.
3. Still shimmer on model 2? Try **model 3**. If the road or fences look smeared
   while moving, go back to 2.
4. Press `Shift+F12` to save.

What to expect:

- **No model makes the picture sharper than what the game renders.** They remove
  crawling and flicker on edges. If the picture is soft, raise the render scale
  (see above) or the sharpening (`Shift+F7` / `F8`); do not look for a "sharper
  model".
- **Cost grows with resolution.** As an example, on a top-end card at a very high
  VR resolution (about 4600 × 6500 per eye) we measured per eye: model 2 and 3
  about 1 ms, model 1 about 2.5 ms, model 4 about 9 ms. At 72 Hz a frame has
  14 ms in total, for both eyes and the game. On a flat 1440p or 4K screen all
  of them are much cheaper.
- **Things that move on their own** (traffic, wheels, wipers) can show a little
  ghosting with any model. The mod knows how the camera moves, not how each
  object moves.
- **A model change takes one short hitch** (a few hundredths of a second) while
  the new network loads.
- **The menu and truck-preview screens always use model 2.** The model keys only
  change the picture while driving.
- Which models exist depends on the `nvngx_dlss.dll` you installed. `E` and `F`
  are older models that newer DLSS files may drop one day; if a model cannot be
  created the mod falls back to model 1 by itself. More letters (`J`, `L`) can be
  set with `dlss_preset` in `dlaa.ini`.
- The same model is used in **DLAA** and **DLSS** mode. The mode (`End` key)
  decides *what resolution* the model works from; the model decides *how* it
  cleans the picture.

</details>

<a name="controls"></a>
<details>
<summary><h2>Controls</h2></summary>

**You only need three keys** — or the `Delete` menu, which has every setting on one panel. Everything else is tuning,
and the defaults are tuned already.

### Daily keys

| Key | What it does |
|-----|--------------|
| `End` | Mode: DLAA → DLSS → Mix (TAA + DLAA) → Mix (TAA + DLSS) → off (saved at once) |
| `Alt+F9` | Performance profile: high → medium → low. high = everything on; medium = for mid-range GPUs (model E, cheaper mirror / see-through / plate work); low = for weak GPUs (also no mirror DLAA, no see-through depth, VR DLAA area 60 %) |
| `Shift+F12` | Save the current live settings to `dlaa.ini` |
| `Delete` | Tuning menu: every setting with its hotkey; arrow keys select and change, see [The tuning menu](#the-tuning-menu) |

Everything else is tuning. The defaults are tuned already; you can ignore the rest.

**Every key can be changed.** Open `dlaa.ini`, find the `key_<action>` line for the
action and edit the key, e.g. `key_dlaa_toggle = Ctrl+D` (or `none` to turn it
off). Restart the game. Full list: [`docs/KEYS.md`](docs/KEYS.md). A wheel / gamepad button or D-pad can be added after a
comma (`key_menu = Delete, Wheel10`), so the tuning menu can be driven from the wheel.

By default every control except `End` and the menu keys (`Delete`, arrows) is an **F-key with one modifier**, so it can be used
blind in a headset. The game window must be focused. Each key beeps to confirm (pitch tracks
the value); a long low tone means "already at the limit" or "save failed". Turn beeps off with
`beeps = 0` in `dlaa.ini`.

<a name="tuning-keys"></a>
<details>
<summary><h3>Tuning keys</h3></summary>

| Default key | What it changes, and when you would touch it |
|-----|--------|
| `Shift+F1`..`F4` | DLAA model / preset: 1 = default (driver pick), 2 = `E`, 3 = `F`, 4 = `M`. Touch it if the picture shows ghosting or smearing and you want to try another model |
| `Shift+F5` / `F6` | DLAA area − / + 10 %, `10`..`100` % (shrinks the processed region; VR only, flat always uses the whole picture). Touch it in VR to trade picture quality for GPU time |
| `Shift+F7` / `F8` | Sharpening strength − / + 0.1. Touch it if the picture looks too soft or too crunchy |
| `Shift+F9` / `F10` | Sharpening width − / + 0.5. Touch it together with strength, only if you changed the sharpening |
| `Shift+F11` | DLAA on / off. Touch it to compare with and without |
| `Ctrl+Shift+F7` | Picture preset `Recommended` ↔ `Off`: all the mod's flicker / trail / shimmer fixes off and on again at once (DLAA stays on); from `Custom` to `Off` and back to your own values. Touch it to compare: if something looks wrong only with the fixes on, report it |
| `Ctrl+F1` / `F2` | Texture sharpness: LOD bias − / + 0.25 on the solid surfaces (road signs, dashboard, GPS), `−3`..`0`; only while DLAA / DLSS is on. Touch it if sign and dashboard text looks soft; try −0.5 to −1 |
| `Ctrl+Shift+F1` / `F2` | Cut-out sharpness: LOD bias − / + 0.25 of the see-through draws (wire-mesh fences, grass, leaf cut-outs), `−3`..`0`. Touch it if fences moire or grass looks soft |
| `Alt+F5` | Per-part motion vectors on / off. Touch it only to compare traffic ghosting with and without |
| `Alt+F6` | Mirror DLAA on / off. Touch it if the mirrors look wrong or cost too much GPU time |
| `Alt+F7` | DLAA before / after the game's tone-mapping (flat mode). Touch it only to compare thin bright lines (lane paint, wires, rails) |
| `Ctrl+F3` | Wire depth (forward depth for the motion vectors) on / off. Touch it only to compare wires, fences and lane paint |
| `Ctrl+F4` | DLSS upscale on / off. Touch it to force DLAA-only while the render scale is below 100 % |

</details>

<a name="debug-keys"></a>
<details>
<summary><h3>Debug keys</h3></summary>

These need `log_level = 4` in `dlaa.ini`. They are for diagnostics and bug reports; you can ignore them when playing.

| Default key | Action |
|-----|--------|
| `Ctrl+F5` | Motion vectors on / off |
| `Ctrl+F6` | Motion-vector debug view (needs DLAA or DLSS on) |
| `Ctrl+F7` | Passive mode on / off |
| `Ctrl+F8` | Jitter-only debug on / off |
| `Ctrl+F9` | Self-test (dumps frames) |
| `Insert` (twice) | One-press bug report: press it **twice within 1 s** -- system info, the logs, `dlaa.ini` and PNG frames (DLAA on / off; with `capture_mode = 2` also what DLSS got, the motion-vector view, motion off, jitter only) into `dlaa_selftest\shimmer_<date>_<time>\`, split into zips by kind (each at most 24 MB): `shimmer_<time>_main.zip` (always attach), `shimmer_<time>_full.zip` (only with `Capture includes` = full) and `shimmer_<time>_rewind.zip` (only with Rewind before key on). Works at any log level (it raises it for its own duration). See [How to send a bug report](#how-to-send-a-bug-report) |
| `Ctrl+F10` | NGX input snapshot |
| `Ctrl+F11` | Frame trace |
| `Ctrl+F12` | Cycle NGX jitter sign |
| `Alt+F8` | Per-part motion dump of the next frame into the log |

</details>

The full sheet with every beep pattern is in [`docs/KEYS.md`](docs/KEYS.md).

</details>

<a name="the-tuning-menu"></a>
<details>
<summary><h2>The tuning menu</h2></summary>

| Flat screen, every group open | VR, every group open |
|---|---|
| ![The tuning menu on a flat screen with all groups open](docs/images/tuning-menu-all-open.png) | ![The tuning menu in VR with all groups open](docs/images/tuning-menu-all-open-vr.png) |

Press **`Delete`** in game and a panel with every setting opens over the picture: name, current
value, the hotkey for it, the CPU and GPU cost, and for the selected row a description: what it does, when you would change
it, what it costs or saves. **`Up` / `Down`** select a row,
**`Left` / `Right`** change it, `Delete` closes it again (two short beeps on open, one low beep on close).

**The columns:**

| Column | What it shows |
|--------|---------------|
| **Setting** | The name of the setting. Rows that do not apply right now are hidden (`menu_show_all = 1` shows them greyed). |
| **Value** | The current value. `Left` / `Right` change it. |
| **Hotkey** | The key that does the same thing without the menu, or the `dlaa.ini` key for rows that have no hotkey. |
| **CPU \| GPU ms** | What this row costs right now, in ms per frame: the CPU figure in **blue**, the GPU figure in **orange**, e.g. `0.12 \| 0.62` (`-` = that side does not apply or is not measured, `...` = still measuring, `off` = switched off, `same` / `no extra` = no extra cost). |

**Categories:** the menu is in groups you open and close, most-used first. `Mode`, `Quality preset` and
`DLAA model` are always shown. Then come the groups: `Picture` (Picture preset, Sharpen preset, texture sharpness,
DLAA area), `Motion and mirrors` (part motion, mirror DLAA, mirrors in turns), `Frame rate` (CPU tuning, AMD cache cores, FPS cap, Reflex, VR FPS
cap), `Performance` (Turbo, foveated rendering, hidden area mask, OFXR Bridge, VectorXR), `In-game UI` (the game's own VR
HUD / menus placement), then the `FPS counter` row with its `FPS counter` group, `Menu panel`, and `Compare and test` (DLAA off to
compare, the game's TAA mix / split, DLAA before tonemap -- nothing there is needed for normal driving).
**Rows of the other mode are hidden:** flat shows no VR rows and VR shows no flat-only rows (`dlaa.ini menu_show_all = 1` shows
everything, greyed). The panel's title line says which set you see (`VR settings` / `Flat settings`), so the
row and group titles carry no "(VR)" / "(flat)" (`menu_show_all = 1` keeps the old titles with the mode words). In VR
`In-game UI` is hidden while the game's console is off: set `g_developer "1"` and `g_console "1"` in the game's config.cfg (game
closed) to get it. **No greyed rows:** a row that cannot do anything in your setup right now is hidden too (no X3D CPU,
no VRS / Reflex support, Foveated off, sharpening 0, mirrors off, a Game TAA mode that does not use the row, no VR layer, the
main scene not running DLAA, OFXR Bridge / VectorXR not present); `menu_show_all = 1` shows everything greyed, for support. There is no DLSS upscale row: the `Mode` row (DLAA / DLSS / off) does the same; its hotkey stays.
After them: `Log detail`, `Language`,
`Save`, `Reset` and `Close`. Select a group and press `Right` to open it, `Left` to close it. A closed group shows `►` and
`closed (N)` (N = its rows); an open group shows `▼` and `open`, with its rows indented below it. All groups are closed again each time you open the menu.

| Flat screen, groups closed | VR, groups closed |
|---|---|
| ![The tuning menu on a flat screen](docs/images/tuning-menu.png) | ![The tuning menu in VR](docs/images/tuning-menu-vr.png) |

This is how the menu opens: every group closed. The pictures above show every row the mod has, including rows only some PCs see (for example `AMD cache cores (X3D)`, which appears only on an AMD X3D CPU).

(These pictures are rendered by the real menu code, see `tests/menu_shot.cpp`; the figures in them are examples.)

The three green lines under the title show the game's GPU time per frame, what this mod costs, and the fps. The line at the bottom explains the selected row.

- **Flat:** the panel sits near the top-left corner of the screen.
- **VR:** the panel shows in both eyes, centred in front of you, and on the desktop mirror window -- also on the
  VR main menu and the garage / truck dealer screens, before a save is loaded.
- **You can keep driving with the menu open:** only the five menu keys / buttons (by default `Delete` and the
  arrow keys) are kept from the game while the menu is open; every other key, wheel and gamepad button, your shifter, the
  steering and the pedals reach the game as usual. Closed,
  the menu keys belong to the game again.
- **Hotkeys page:** select **`Hotkeys...`** (near the bottom, above `Save`) and press `Right`: the panel shows
  one line per hotkey action (`Sharpen strength -` and `Sharpen strength +` are separate lines, so are the four models and
  the five menu keys) with its keyboard key and its wheel / gamepad button. `Up` / `Down` select a line, `Left` (or
  `Right` on `< Back`) goes back to the main menu.
- **Bind a key:** select a line and press `Right`. The line reads `Press a key or button...`: press the new key (hold
  `Ctrl` / `Shift` / `Alt` with it for a combination) or the new wheel / gamepad button or D-pad direction. Two rising
  beeps, and it is that action's hotkey from now on, written to `dlaa.ini` at once. A key replaces the keyboard key and
  keeps the wheel button, a wheel button the other way round. A key or button that already belongs to another hotkey is
  taken away from it (the line says `taken from key_...` for 3 s). `Left` or `Esc` cancels, **`Backspace` clears** the
  hotkey (`none`), and so does nothing for 10 s (cancel). Only a **new press** counts: a key or button that is already
  held when you press `Right` -- an H-shifter in gear, a held pedal button -- is ignored until you let it go and press it
  again (issue #16), and steering / pedal axes never bind. While the line waits (a few seconds at most) the game gets no
  keys or buttons, so the press you bind with does nothing in the game.
- **Menu keys:** the last five lines (`Menu: open / close`, `up`, `down`, `left`, `right`) are the keys that drive the
  menu. There every key counts, the menu keys too (so `Left` binds instead of cancelling): `Esc` or `Backspace` cancels,
  or wait 10 s. They cannot be cleared, and each of the five must keep a binding: a press that would take the only
  key of another menu action (give `Menu: left` the Right arrow) is refused. Swap two keys by giving one of them a third
  key first. The **Menu keys** row in the `Panel
  settings` group shows them; `Right` on it opens the Hotkeys page there. See
  [`docs/KEYS.md`](docs/KEYS.md#bind-a-key-in-the-menu).
- **Groups:** the panel rows (`Panel lock`, `Panel position X` / `Y`, `Panel size`, `Panel depth`, `Panel faces you`,
  `Menu keys`) sit in the **Menu panel** group and the fps box rows (`FPS counter lock`, `X`, `Y`, `turn`, `tilt`, `rotate`, `size`, `colour`,
  `brightness`, `distance`) in the
  **FPS counter** group, right under the `FPS counter` row. Both groups are closed every time the menu
  opens: select the group row and press `Right` to show its rows, `Left` to hide them again.
- Every row calls the same function as its hotkey: the hotkeys keep working while the menu is open, and every change
  beeps and logs exactly like its key. Number rows repeat while you hold `Left` / `Right`.
- **Move the widgets:** the panel and the fps counter both move. For the panel open `Menu panel` and use the `Panel position X`, `Panel position Y` and `Panel size` rows (and `Panel depth` in VR,
  which brings the panel nearer). Flat and VR keep their own position (`menu_x`, `menu_y`, `menu_scale`,
  `menu_vr_x`, `menu_vr_y`, `menu_vr_scale`, `menu_vr_dist` / `menu_vr_depth`, `menu_vr_face` in `dlaa.ini`).
- **VR: the panel faces you.** Move it to the side or up / down and it turns towards your eye like a real screen,
  keeping its size from every angle (`Panel faces you` row, `menu_vr_face`, on by default; off = a flat picture).
  **Panel preset** (VR, `panel_preset`, phase 112c): `Recommended` = depth and facing at their defaults; `Custom` shows
  **Panel depth** and **Panel faces you** to set them yourself.
  On the garage / truck dealer screens the panel and the fps box are drawn on top of the game's own menu, not under it
  (the mod finds where the game hands each eye picture to the headset in the first frames after the menu opens).
- **VR: rock-steady panel.** By default (`menu_vr_layer = 1`) the panel and the fps box are separate OpenXR
  layers: the headset's compositor shows them itself, on top of the game picture, so they do not swim or jitter with
  the reprojection, sit at a real distance (the panel 1 m away by default, the fps box 0.8 m) and are never covered by
  the game's menus. `Panel depth` then sets the panel's distance in metres (`menu_vr_dist`, 0.30 - 3.00 m, 5 cm
  steps; it keeps its size, only the depth changes) and `Panel faces you` turns the panel -- and the fps box when it
  follows your head -- towards you as a true 3-D layer. With `menu_vr_layer = 0` (the panel drawn into the picture, as
  before; also the automatic fallback when the layers are not possible) `Panel depth` is the inward shift in px
  (`menu_vr_depth`).
- **VR: panel fixed in the cab.** The `Panel lock` row: `Follow head` (default) = the panel moves
  with the headset; `Fixed in cab` = it stays at one spot in front of your seat and keeps still while you look around.
  While it is fixed, `Panel position X` / `Y` set the spot in degrees around your seat (Y: plus = down) and
  `Panel depth` its distance from the seat (`menu_vr_lock`, `menu_vr_lock_x`, `menu_vr_lock_y`, `menu_vr_lock_dist`;
  0.80 m by default). The head-locked position is kept for when you switch back. Needs the VR layer
  (`menu_vr_layer = 1`, the default); with `menu_vr_layer = 0` the panel always follows your head.
  The VR panel text is drawn with twice the pixels, so small panel sizes stay sharp.
- **Live fps counter:** ![fps counter](docs/images/fps-counter.png) the `FPS counter` row (Right / Left step `Off`, `72 fps + 13.9 ms`, `72 fps`, `13.9 ms`, and the same as plain numbers: `72 + 13.9`, `72`, `13.9`) switches on a small fps box: the fps and the frame time as text with a dark outline, no background (`60 fps` /
  `16.7 ms`, updated twice a second) that stays on screen also when the menu is closed (flat, and in VR in both eyes).
  Its own GPU cost is measured and shown in the row's cost column, per frame (all the pictures it is drawn into together).
  `FPS counter X`, `FPS counter Y` and `FPS counter size` (in the `FPS counter` group) move it; flat and VR keep their own position (`fps_show`,
  `fps_x`, `fps_y`, `fps_scale`, `fps_vr_x`, `fps_vr_y`, `fps_vr_scale` in `dlaa.ini`). Off, it costs nothing.
  The size goes from `0.2` to `3.0`; in VR it starts at `0.3` (small but readable in the headset).
  - **FPS colour:** 20 colours (white, yellow, amber, orange, red, pink, magenta, purple, violet, blue, sky blue, cyan,
    teal, mint, green, lime, olive, gold, silver, black on white). Each has an outline, so it reads on any picture
    (`fps_color`, 0 = white).

    ![The 20 fps colours](docs/images/fps-counter-colours.png)
  - **FPS brightness:** 10 - 100 % in 10 % steps (`fps_brightness`, default 100). Dims the colour toward black (the
    outline stays; `black on white` dims its white outline instead). Flat and VR, live.
  - **FPS opacity:** 10 - 100 % in 10 % steps (`fps_opacity`, default 100). Fades the whole box, text and outline together. Flat and VR, live.
  - **FPS distance (VR):** how far away the box floats, 0.30 - 3.00 m (`fps_vr_dist` in cm, default 80). It keeps the
    same size in your view at every distance; only the depth changes.
  - **FPS turn / tilt / rotate (VR):** turn the box itself, in 1 degree steps (hold the key to go faster): turn = left / right, tilt = lean it back
    like a sticker on the dashboard, rotate = in its own plane (`fps_vr_yaw`, `fps_vr_pitch`, `fps_vr_roll`; 0 = it
    faces you, as before).
  - **FPS counter lock (VR):** where the box stays (`fps_vr_lock`). Right / Left step through the three choices:
    - `Follow head`: the box moves with your headset, always in the same spot of your view.
    - `Fixed in play space`: the box stays at one spot around your seat. It does not move when the cab sways on bumps,
      hills or when you brake, so the cab moves under it.
    - `Attached to vehicle`: the box sits on the cab like a sticker and sways with it, in trucks and in cars. It is
      placed where it was when you picked this choice (`X` / `Y` / distance / turn still move it, inside the cab).
      With all turns at 0 it is square to the cab (upright with the cab, facing your seat along the cab's own axes),
      wherever you recentred the headset, so the same `X` / `Y` mean the same spot in every truck.
      It needs DLAA on with `Track moving parts` on (the defaults). Without them, in the outside camera, in menus
      and while loading it is exactly the `Fixed in play space` box (also as a quad layer) until you are steadily back
      in the cab. It only takes its spot when both eyes see the cab and the headset position is known. After a truck
      change it finds the new cab by itself after about a second.
      Every vehicle keeps its own placement, colour, brightness and text: when you get into a truck or car again (also
      after a game restart) the box goes back to exactly the spot in the cab where you put it in that vehicle; a new
      vehicle starts from the current values. Changes are saved automatically when the menu closes (`fps_profile` lines
      in `dlaa.ini`, one per vehicle; delete a line to forget that vehicle; the Reset row does not change them: the
      vehicle's own values come back when you attach the box again). A spot saved by an older version is squared to the
      cab once at the next lock-on, so the box may sit a little differently that one time.
  - **Re-measure cab spot (VR, attached only):** press Right while parked if the box sits off: the mod measures the cab
    again and keeps your position, turn, size and colour. Press Left to put just this vehicle's box back to the
    defaults (spot, turn, size, colour, brightness, text); other vehicles keep theirs.
  - **Position per vehicle (VR, attached only):** `On` (default) = the per-vehicle settings above; `Off` = one shared
    placement, colour, brightness and text for every vehicle (`fps_profiles` in `dlaa.ini`; the vehicle lines are kept).

    Which to pick: `Attached to vehicle` if you want it to look like part of the dashboard; `Fixed in play space` if
    you want it calm while the cab shakes; `Follow head` if you always want to see it.
- **Smooth mirrors** picks how many mirrors get DLAA and how they move: `off`, `1 mirror (largest)` (only the main mirror
  next to you), `1 mirror, camera`, `2 mirrors (largest)`, `2 mirrors, camera`, `all mirrors`, `all, camera motion`.
  Without `camera` each moving part moves exactly in the glass (about 0.4 ms per mirror in VR); with `camera` the mirror
  uses the camera motion only: the cheapest per mirror (about 0.15 ms), but moving traffic can ghost in the glass
  (`mirror_mv` in `dlaa.ini`). `Alt+F6` still switches it on / off.
- **Mirrors take turns (faster)** (`mirror_turns`, off by default): each mirror gets its DLAA only every 2nd frame and shows its
  last clean picture in between. That is about half the mirror cost. Edges in the glass stay clean; moving things in the
  glass update at half the frame rate (a slight judder on passing traffic). A reset or a big camera jump updates every
  mirror at once.
- **Motion blur** (`motion_blur`, off by default, flat only): things that move fast past you get a smear along their
  motion, like in films. `25 %` to `200 %` = a longer smear (`100 %` = one frame of motion). Your own truck and the cab
  stay sharp, and the game's UI is never blurred. It is a look, not a fix: it softens what DLAA made sharp. It never runs
  in VR. The last step, `200 % + pink (test)`, colours every blurred pixel pink, so you can see where it works.
- **Picture preset** (`picture_preset`, `Recommended` by default; `Ctrl+Shift+F7`; was called *Picture fixes* /
  `Standard` -- the old `picture_fixes` line and the value `standard` are still read) is one switch for all the small fixes
  the mod adds against flicker, trails and shimmer (glass and fences, light trails, your own shadow, thin wires and poles,
  power lines, lit edges, lit surfaces, roof shadows, the new water, the picture outside the VR DLAA area, far fences).
  You do not need to know them:
  - `Recommended` = every fix that has been tested is on. Leave it there. The `Glass and fence fix` follows the
    `Quality preset` here (on with `high` / `medium`, off with `low`).
  - `Off` = all of them off, at once, while you drive (only `Wire fix: motion` stays as it is: switching it restarts DLSS's
    history with a short hitch, so you change it in `Custom`). Use it to compare. If something looks wrong only with `Recommended`,
    that is a bug in one of the fixes: please report it. `Ctrl+Shift+F7` switches between `Recommended` and `Off` (a short note
    on screen says which), so you can flick back and forth while you look at the same spot.
  - `Custom` = for experts: the rows of the single fixes appear under it and you set each one yourself. Changing one fix
    by hand (its row, its own hotkey, or its line in `dlaa.ini`) makes it `Custom` by itself. From `Custom`, `Ctrl+Shift+F7`
    goes to `Off` and back to your own values.

  The DLAA / DLSS itself stays on in every case (that is the `Mode` row). Test features that are off by default (`Thin pole
  fix`, `Thicker wires`) stay off in `Recommended` until they are tested; turn them on in `Custom`. `Far fence and leaf fix`
  is on in `Recommended`; switching it on or off works from the next game start (the textures are rebuilt while the game
  loads them).
- **Sharpen preset** (`sharp_preset`, `Soft` by default) comes first in the sharpening part of the Picture group and sets
  ALL the sharpening: `Off`, `Soft`, `Balanced`, `Crisp`, `Extra crisp` (every one of them RCAS at size 1.5 px) or `Custom`.
  Only with `Custom` do the rows **Sharpen strength**, **Sharpen type** (RCAS / NIS), **Sharpness size**, **Halo limit** and
  **Sharpen colour** appear, right under it. Changing one of them by hand (also with the sharpen hotkeys) makes it `Custom`.
- **Thin wires** (3 rows of the Picture preset, shown with `Custom`; also on the Hotkeys page): **Wire fix: motion** (`dlaa_mv_dilate`, on,
  `Alt+F10`) and **Wire fix: depth** (`mv_fwd_conservative`, on, `Alt+F11`) keep near telephone and power wires steady
  while you drive. Switch them off only to compare. **Thicker wires (test)** (`wire_widen`, off, `Alt+F12`) is experimental:
  it draws far wires thinner than 1 pixel as a 1-pixel line. Far wires may look darker or flicker more with it.
- **Turbo mode** (`xr_turbo`, off by default; from OpenXR Toolkit): the game stops waiting for the headset each
  frame. More fps only when the CPU is the limit. Warning: frame smoothing (ASW, Motion Smoothing, Motion Reprojection,
  SSW) does not work while it is on. Switch it off again if the picture judders.
- **Foveated rendering** (`vrs`, off by default; VR only, NVIDIA RTX only; from OpenXR Toolkit): sharp centre, lower detail
  at the edge. The outer ring of each eye picture is shaded once per 2 x 2 pixels, which saves GPU time at a high in-game
  Scaling. Fences, grass and leaves keep full detail, and so does everything the mod draws itself. **Foveated size** sets
  how big the sharp centre is, from 100 % down to 10 % in 5 % steps (`Right` = bigger). 80 % is the default (`balanced`);
  90 % = `wide`, 65 % = `narrow` (`vrs_outer` = the size, `vrs_inner` = 25 less, at least 10). On another GPU the
  row says `not supported`. Look for blocky edges at the side of your view; switch it off if they bother you.
  **Foveated preset** (`vrs_preset`, phase 112c): `Recommended` = size, lighting and strength at their tested defaults
  (80 %, scene, Normal); `Custom` shows the three rows below it (**Foveated size**, **Foveated: lighting too**,
  **Foveated strength**) so you set them yourself. **Foveated eye tracking** stays visible either way.
  **Foveated: lighting too** (`vrs_passes`) picks what it acts on: `scene` (default) = the 3D world only; `scene + lighting`
  = also the game's lighting pass, at the very edge only, for more saving. Test it before you keep it: look for blocky
  light or shadow edges at the side of your view.
  **Foveated strength** (`vrs_strength`) sets how coarse the outer ring is: `Normal` (default, 1 colour per 2 x 2
  pixels), `Strong` (4 x 2) or `Max` (4 x 4), also for the lighting pass when Foveated: lighting too is `scene + lighting`.
  More saving, blockier edges; best with eye tracking.
  **Foveated eye tracking** (`vrs_eye`, off by default; **experimental**): on a headset with eye tracking
  that the VR runtime reports through OpenXR (`XR_EXT_eye_gaze_interaction`, for example Varjo; other
  eye-tracked headsets may work too), the sharp centre follows where you look instead of staying at the lens centre. Without an eye tracker the row
  says `no eye tracker` and nothing changes. The mod asks the runtime for eye gaze when the game starts, so the first
  switch-on needs a save (`Shift+F12`) and a game restart. To SEE it work, set `log_level = 4` and `vrs_debug = 1`: the
  blocky outer ring in the desktop mirror then moves with your eyes. The log's `Eye tracking` lines say whether the
  headset sent a gaze (send that log when you test it).
- **Skip hidden edges** (`xr_hidden_mask`, off by default; VR only): the game stops drawing the corners of each eye
  picture that the headset lenses never show (the VR runtime reports them). Fewer pixels drawn = more GPU headroom; what
  you see stays the same. The first time you switch it on, save (`Shift+F12`) and restart the game; after that the row
  switches it live. If your VR runtime has no such mask the row says `not supported`.
- **Frame rate** group (all off by default, all live):
  - **Low delay (Reflex)** (`reflex`): `off`, `on`, `on + boost`. NVIDIA only. The game's frames wait less in the GPU queue,
    so the input lag drops when the GPU is the limit. `on + boost` also keeps the GPU clocks up. On another GPU, or a
    driver that refuses it, the row says `not supported`. Not used in VR.
  - **FPS cap** (`fps_cap`): `off` or 30 - 360 fps (`dlaa.ini` takes any value from 20 to 1000). The game never
    runs faster than this. A cap a bit below what your PC holds in a busy city gives a steady frame time, less heat and
    less power. With Reflex on, the NVIDIA driver does the limiting; otherwise the mod waits after each frame (a precise
    timer, no drift).
  - **FPS cap** (`vr_fps_cap`): `off`, `half` or `third` of the headset rate (72 Hz: 36 or 24 fps; 90 Hz: 45 or 30).
    The game draws every 2nd (or 3rd) headset frame and the headset's reprojection (ASW, Motion Smoothing, Motion
    Reprojection, SSW) fills the frames in between at a steady rhythm. Use it when your fps swings around the headset
    rate: a steady half rate judders less than a rate that jumps. Make sure the headset's reprojection is on. Turbo mode
    is off while the cap is on (the cap wins; the Turbo row then says `on (FPS cap wins)`).
  - **CPU tuning** (`cpu_pcore`, `cpu_priority`, `cpu_no_throttle`): `off` or `on` (all three together); `mixed (dlaa.ini)`
    when they differ in `dlaa.ini`. Flat and VR. The game runs at Above normal priority, Windows may not slow it down to
    save power, and on Intel CPUs with P-cores and E-cores the game's main and render thread prefer the P-cores.
- **Log detail** (`log_level`, `errors` by default): how much goes into `dlaa_inject.log` -- `off`, `errors`, `warnings`,
  `info` or `debug`, live. Its cost column shows what the logging costs on the CPU per frame (the description adds the
  lines per second; at `debug` also what the CPU profiler costs). `debug` also runs the mod's GPU timers and CPU
  profiler all the time; use it for bug reports, `errors` for play.
- **Language** (`language`, `auto` by default): the language of the menu. `auto` = the game's own language (the mod
  reads it from the game, not from Windows, so it also works under Proton). `Left` / `Right` pick another one; `Save`
  keeps it. The menu has all 43 languages of the game, translated by AI as a best effort, so fixes are welcome
  ([Translations](#translations)). A file `bin\win_x64\lang\<code>.po` next to `dinput8.dll` wins over the built-in
  text, so you can test your own fixes. Linux / Proton: Chinese, Japanese and Korean need fonts
  ([Linux / Proton](#languages-and-fonts)); without them the row says `font missing` and the menu is English.
- **Hotkeys...** opens the Hotkeys page: every hotkey of the menu with its key and wheel button; bind one by
  pressing `Right` on its line and then the new key or button (see above).
- **Save to dlaa.ini** (the same as `Shift+F12`) writes the live values, and the panel position / fps box once you
  changed them.
- **Reset to defaults** puts every row back to the fresh-install values, live and in `dlaa.ini` (the keys are removed
  from the file; your hotkeys and every other line stay). Use it when you have changed too much. It is a **hold**: keep
  `Right` held on the row for 5 s (`bind_hold_ms`; the Hotkey column reads `hold Right 5 s` and fills a progress bar);
  let go earlier and nothing happens, `Left` does nothing there.
- **Where your time goes:** three lines under the title.
  - Line 1: **`Limit:`** what holds your frame rate back right now -- `headset` (VR: the game already runs at the
    headset's rate), `GPU`, `CPU`, `CPU and GPU`, `vsync / fps cap` (flat), or `unknown` when the numbers do not say it
    clearly (the mod never guesses). Then the fps, and how busy the frame is: CPU (blue) | GPU (orange) ms per frame.
    How it decides is in [Performance](#performance).
  - Line 2: what this mod costs in total, CPU | GPU ms per frame, and the GPU part split into DLAA/DLSS itself (NGX),
    per-part motion, camera motion, see-through depth, mirrors, sharpen and copies.
  - Line 3: the colour key (**CPU blue, GPU orange** -- not red and green, so colour-blind players can tell them apart),
    what the CPU figure covers (the game's render thread; the mod's work on other threads is listed apart) and what the
    measuring itself costs (already taken out of every figure).

  The cost column shows each row's share: `Mode` and `DLAA on / off` show the whole mod, `DLSS upscale` `no extra`, the
  texture sharpness rows CPU only (no GPU pass of their own), the Foveated and Skip hidden edges rows CPU only (what they
  save shows up in the game's own GPU time, not in the mod's). All figures are milliseconds **per frame** (VR: the GPU
  figure covers both eyes), measured live and refreshed once a second; right after you open the menu they read `...` for
  about a second. **Measuring costs nothing while the menu is closed:** the mod's CPU profiler and GPU timers run only
  while it is open (or all the time at `log_level = 4`).
- Different keys: `key_menu`, `key_menu_up`, `key_menu_down`, `key_menu_left`, `key_menu_right` in `dlaa.ini`
  (see [`docs/KEYS.md`](docs/KEYS.md)).
- **From the wheel:** the menu (and every other hotkey) can also be driven from a wheel's D-pad and buttons, e.g.
  `key_menu = Delete, Wheel10` and `key_menu_up = Up, WheelUp`; see
  [`docs/KEYS.md`](docs/KEYS.md#wheel-gamepad-and-joystick-buttons) for how to find the button number.

</details>

<a name="translations"></a>

> [!NOTE]
> **The menu speaks your language: all 43 languages of ETS2 and ATS, as a best effort.** The translations were
> created by **Claude** (AI) and reviewed by **Grok**, **Google Gemini** and **ChatGPT**. An AI can never be as accurate
> as a native speaker, so some texts may still be wrong. If you have a change or a suggestion, please
> [open a new translation issue](../../issues/new?template=translation.yml): it helps every player of your language.

<details>
<summary><h2>Translations — help wanted</h2></summary>

The menu is available in **all 43 languages of ETS2 and ATS**. It uses the game's language by itself; the
menu's `Language` row (or `language =` in `dlaa.ini`) picks another one.

- **Found a wrong text?** [Report a translation problem](../../issues/new?template=translation.yml): the language,
  what is wrong, what it should say, and a screenshot of the spot in the menu. Please write the explanation in
  English, so that everybody can follow it; only the menu text itself is in your language.
- **The translations area: [`lang/README.md`](lang/README.md).** The list of languages, how a language is chosen,
  fonts on Linux / Proton, what to change in a language file, and how to test your fix in the game before you
  send it.

</details>

<a name="dlaaini"></a>
<details>
<summary><h2>dlaa.ini</h2></summary>

Optional, placed next to `dinput8.dll`. One `key = value` per line; `#` or `;` start
a comment. It is read once at launch (the `config (...)` line in the log shows what
was used). The full template with every key and its default is in
[`docs/dlaa.ini.sample`](docs/dlaa.ini.sample). The keys most users care about:

**The five settings that matter:** `mode`, `perf_profile`, `dlss_preset`, `dlaa_area` (VR), `log_level`.
Everything else has a tuned default; see [`docs/dlaa.ini.sample`](docs/dlaa.ini.sample) for the full list.

The table below lists the commonly used keys:

| key | default | meaning |
|-----|---------|---------|
| `mode` | *(set by `End`)* | start mode: `1` DLAA, `2` DLSS, `0` off |
| `dlss_upscale` | `1` | `1` = allow DLSS upscaling when the render scale is below 1; `0` = DLAA only |
| `dlss_preset` | `default` | DLSS model: `default`, `J`, `K`, `L`, `M`, `E`, `F` |
| `picture_preset` | `recommended` | all the mod's fixes against flicker, trails and shimmer in one switch (menu row **Picture preset**, Picture group; `key_picture_preset`, `Ctrl+Shift+F7`, switches `recommended` / `off` live): `recommended` = every tested fix on, `off` = all of them off (compare; DLAA / DLSS itself stays on; `dlaa_mv_dilate` is left as it is, phase 112r: switching it rebuilds every DLSS feature), `custom` = your own value per fix (the fix keys in this table marked "Picture preset"). Without the line: `recommended` when every fix line matches it, else `custom`. Changing one fix by hand makes it `custom`. Save writes the fix lines only with `custom`; Reset = `recommended`. Phase 112c: the old name `picture_fixes` (and `key_picture_fixes`, the value `standard`) is still read; Save writes `picture_preset` and removes `picture_fixes` |
| `sharpness` | `0.4` | sharpening after DLAA, `0`..`2` (`0` = off; above `1` RCAS pushes harder, NIS stays at `1`) |
| `sharp_radius` | `1.5` | sharpening width in texels, `1`..`4` |
| `sharpen_type` | `rcas` | sharpen filter: `rcas` (AMD) or `nis` (NVIDIA Image Scaling sharpen: along edges only, fewer halos; `sharp_radius` is not used). Menu row **Sharpen type** |
| `sharp_preset` | `soft` | all the sharpening in one choice: `off` (strength `0`), `soft` (strength `0.4`, halo `0`, colour), `balanced` (`0.8`, `0`, colour), `crisp` (`1.2`, `10`, brightness only), `extra` (`1.6`, `20`, brightness only) -- every named one with `sharpen_type = rcas` and `sharp_radius = 1.5` -- or `custom` (your own `sharpness` / `sharpen_type` / `sharp_radius` / `sharp_halo` / `sharp_luma`). Menu row **Sharpen preset**; the five value rows are shown only with Custom, and changing one by hand makes it Custom. Without the line the preset is picked from the values (else custom) |
| `sharp_halo` | `0` | RCAS only: how far sharpening may push an edge past its neighbours (a halo = a thin light or dark line next to an edge), `0`..`50` % of their range. `0` = no halos (but little visible sharpening); `10`..`25` = crisper edges with thin halos. Menu row **Halo limit** (preset Custom) |
| `sharp_luma` | `0` | RCAS only: `1` = sharpen brightness only (no coloured fringes on coloured edges), `0` = each colour on its own. Menu row **Sharpen colour** (preset Custom) |
| `dlaa_area` | `100` | run DLAA on the centre `N` % of each eye image (VR performance), `10`..`100`. VR only: in flat mode the whole picture is always used. Also used for the truck on the VR main menu / garage screens |
| `dlaa_area_gaze` | `0` | `1` = the `dlaa_area` square follows your eyes (VR headsets with an eye tracker: Quest Pro, Pimax Crystal, Varjo, Bigscreen Beyond 2e). It stays put while you look inside its middle and slides along when you look further out. Without an eye tracker it stays at the lens centre. Switched on after the game started: save and restart (row **DLAA area follows eyes**, VR) |
| `outside_aa` | `2` | calm the picture outside the `dlaa_area` square (so thin dark edges against the sky do not shake): `2` = steady the pixels and smooth them with FXAA (default, on), `1` = steady only, `0` = off. Works with DLAA and DLSS. A fix of the **Picture preset**: shown and set in `Custom`; with `Recommended` / `Off` the preset sets it (and Save removes the line) (row **Outside the DLAA area**, VR) |
| `mv_objects` | `2` | motion vectors for moving traffic: `2` = every moving part gets its own exact motion (default), `0` = camera motion only (`1` = the older method, for comparison) |
| `mirror_dlaa` | `1` | DLAA on the truck / car mirrors: `1` = each mirror gets its own DLAA (default), `0` = mirrors are left as the game draws them. `Alt+F6` switches it live, `Shift+F12` saves. With OptiScaler next to the game exe  it starts off by itself unless this key is set: its DLSS 5 bridge crashes on the mirror frames (issue #8). |
| `mirror_mv` | `parts` | motion in the mirrors (VR and flat): `parts` = each moving part gets its own exact motion in the glass (default, about 0.4 ms per mirror in VR), `camera` = camera motion only (about 0.15 ms per mirror, moving traffic can ghost in the glass). Used with `mirror_vr_mode` / `mirror_flat_mode` 1, 2 and 3; mode 4 is always camera motion. The menu's Smooth mirrors row sets it live, `Shift+F12` saves |
| `mirror_turns` | `0` | mirrors in turns (VR and flat): `1` = each mirror gets its DLAA every 2nd frame and shows its last clean picture in between (about half the mirror cost; moving things in the glass update at half rate), `0` = every mirror every frame (default). The menu's `Mirrors take turns (faster)` row switches it live, `Shift+F12` saves |
| `dlaa_mv_dilate` | `1` | thin wires: `1` = DLSS spreads the motion data over thin lines in DLAA mode, so near wires keep their motion while driving; `0` = off (compare only). Menu row `Wire fix: motion`, `Alt+F10`. A fix of the **Picture preset**: shown and set in `Custom`; with `Recommended` / `Off` the preset sets it (and Save removes the line) |
| `mv_fwd_conservative` | `1` | thin wires: `1` = a wire gets depth on every pixel it touches; `2` = the same without alpha-to-coverage; `0` = off (compare only). Menu row `Wire fix: depth`, `Alt+F11`. A fix of the **Picture preset**: shown and set in `Custom`; with `Recommended` / `Off` the preset sets it (and Save removes the line) |
| `wire_widen` | `0` | thin wires, experimental: `1` = far wires thinner than 1 pixel are drawn 1 pixel wide (`wire_min_px`). Menu row `Thicker wires (test)`, `Alt+F12`. A fix of the **Picture preset**: shown and set in `Custom`; with `Recommended` / `Off` the preset sets it (and Save removes the line) (not in `recommended` yet) |
| `dlaa_pre_tonemap` | `1` | DLAA before the game's tonemap (flat DLAA mode): `1` = on the game's HDR colours (default), `0` = on the finished picture at the end of the frame. `Alt+F7` switches it live, `Shift+F12` saves |
| `tex_lod_bias` | `0` | sharper texture text: texture mip LOD bias for the 3-D world while DLAA / DLSS runs, `-3`..`1`, `0` = off. Try `-0.5` to `-1`; more negative = sharper but more shimmer on fine patterns. `Ctrl+F1` / `F2` change it live, `Shift+F12` saves |
| `tex_lod_bias_auto` | `0` | `1` = while DLSS upscales, add log2(render width / output width) on top of `tex_lod_bias` (e.g. 75 % render width → −0.42) |
| `tex_aniso` | `0` | anisotropic filtering for the world textures: `0` = the game's own setting; `2`..`16` = at least this level (trilinear textures become anisotropic) |
| `cutout_mips` | `1` | sharper far fences: `1` = rebuild the small texture versions of alpha-tested cut-outs (chain-link fences, wire mesh) so distant wires keep their detail instead of fading away (default since phase 112c: in `recommended`); `0` = off. `cutout_max_dim` (default 4096) caps the texture size it rebuilds. Works from the next game start. A fix of the **Picture preset**: shown and set in `Custom`; with `Recommended` / `Off` the preset sets it (and Save removes the line) (row **Far fence and leaf fix**; in `recommended` since phase 112c) |
| `mv_fwd_depth` | *(Quality preset)* | the Glass and fence fix: `1` = wires, fences, glass and plates drawn without depth get their own depth for the motion vectors (no smear when you move); `0` = off. A fix of the **Picture preset** (phase 112c): its `recommended` value follows `perf_profile` (`high` / `medium` = `1`, `low` = `0`), `off` turns it off, `custom` = this line (row **Glass and fence fix**, `Ctrl+F3`). A line you write here (or the key / row) stays YOUR setting with any preset (phase 112r): the VR budget never switches it off and Save keeps it; without it, Save writes it only with `custom` |
| `preview_dlaa` | `1` | `1` = also anti-alias the profile / truck-preview screen (flat and VR); `0` = leave that screen untouched. VR at eye resolution needs a lot of GPU memory and time there, turn it off if that screen stutters. That screen always uses model 2 (preset E); the model keys change the drive only |
| `jitter_sign_x` / `jitter_sign_y` | `1` | flip if the image shimmers or looks doubled (try the 4 combinations) |
| `motion_blur` | `0` | motion blur, flat only: strength in % `0`..`200` (25 % steps, `100` = one frame of motion), `0` = off (default). Fast-moving things get a smear along their own motion; your own truck, the cab and the game's UI stay sharp. Never in VR. The menu's `Motion blur` row (Motion and mirrors) |
| `motion_blur_show` | `0` | test view for `motion_blur`: `1` = blurred pixels are tinted pink (stronger for a longer smear). The `Motion blur` row's last step (`200 % + pink (test)`) |
| `shadow_lock` | `1` | `1` = your own truck's shadow on the road stops stepping while you drive (the game's sun shadow maps are not snapped to their texel grid; the mod shifts each one by a fraction of a texel and corrects the shadow lookups to match). The world's shadows may step a little instead. Menu row **Steady own shadow** (Picture; also `key_shadow_lock`, `Ctrl+Shift+F3`) switches it live. A fix of the **Picture preset**: shown and set in `Custom`; with `Recommended` / `Off` the preset sets it (and Save removes the line) |
| `shadow_lock_phase` | `0.5` | for tests: the sub-texel spot (`0`..`1`) `shadow_lock` holds the truck on |
| `shadow_lock_diag` | `1` | `1` = find the shadow maps and write `shadow lock (phase 103)` lines to the log, also with `shadow_lock = 0`; `0` = off (no cost) |
| `dlss_bias_mask` | `100` | light glow ghosting fix: strength in % `0`..`100`, `0` = off. Street lamp and car light glows are told to DLSS as a mask so they leave no trail at night. Lower it (25 % steps) if glows flicker. The menu's `Light trail fix` row. A fix of the **Picture preset**: shown and set in `Custom`; with `Recommended` / `Off` the preset sets it (and Save removes the line) |
| `game_taa` | `0` | only with the game's Anti-aliasing = TAA: `0` = off (the mod alone; set the game's AA to Disabled), `1` = mix (the game's TAA and DLAA / DLSS on the same raw frame, blended), `2` = split (the mod left of `game_taa_split`, TAA right of it, a thin line and labels). Without the game's TAA running, `1`..`2` act as `0`; DLAA off = the game's TAA alone. Phase 90: Mix is on the menu's `Mode` row (`Mix (TAA + DLAA)` / `Mix (TAA + DLSS)`, with `Mix amount` right under it); the split is the `Split with game TAA` row in Compare and test. Both rows (with the game's console on -- `g_developer "1"` and `g_console "1"` in config.cfg -- changing the row also switches the game's Anti-aliasing: `off` types `uset r_aa "0"`, `mix` / `split` type `uset r_aa "5"` (TAA), only when the game's value differs, flat and VR, never at startup; Reset to defaults puts `r_aa "0"` back only if the mod switched it. The game window must have the focus. The row's line shows `Game AA: TAA` / `off` and whether the switch was confirmed in game.log.txt. `r_aa` is the game's setting, never saved in dlaa.ini; the game's TAA tuning / sharpening are not touched) |
| `game_taa_mix` | `50` | the game's TAA share of `game_taa = 1` (mix) in % `0`..`100`: more = calmer and softer, less = sharper. The menu's `Mix amount` row under Mode (10 % steps) |
| `game_taa_split` | `50` | where the line of `game_taa = 2` (split) is, in % of the width `0`..`100` (VR: of each eye). The menu's `Split line position` row (5 % steps) |
| `game_taa_pair` | `0` | what split compares: `0` = DLAA \| TAA (DLSS when upscaling), `1` = Mix \| TAA, `2` = DLAA \| Mix (Mix = blended at `game_taa_mix`). The menu's `Split: left | right` row |
| `vr_ui_keys` | `0` | startup only: how the menu's `In-game UI` rows (VR) type into the game's console. `0` = real keyboard input (SendInput: the console key and Enter by scan code, the text as characters), `1` = the same with the text as scan codes on your keyboard layout, `2` = console key + Enter as DirectInput keys and the text as window characters, `3` = window messages only, `4` = DirectInput only. With `0` / `1` **the game window must have the focus on the desktop** (click it once; the row says so while it waits). Each change is confirmed by its echo in the game's `game.log.txt` (the mod's log says `CONFIRMED` / `NOT confirmed`). Needs `g_developer "1"` and `g_console "1"` in the game's config.cfg |
| `game_taa_mvjit` | `-1` | startup only: tell DLSS the motion vectors carry the game's jitter: `-1` auto, `0` off, `1` on. Try the other value if mix / split wobbles |
| `light_redraw_jitter` | `1` | `1` = the lighting pass's mesh redraws (sunlight through canopies, emissive surfaces) use the same jittered viewport as the G-buffer; `0` = the game's viewport for the whole lighting pass (lit areas can flicker). A fix of the **Picture preset**: shown and set in `Custom`; with `Recommended` / `Off` the preset sets it (and Save removes the line) (row **Lit surface fix**) |
| `light_fs_jitter` | `1` | `1` = the lighting pass's full-screen sunlight draw uses the same jitter shift as the G-buffer, so shadow edges on sunlit surfaces seen at a grazing angle (roofs) no longer flicker darker / lighter with the jitter; `0` = the game's viewport for it. A fix of the **Picture preset**: shown and set in `Custom`; with `Recommended` / `Off` the preset sets it (and Save removes the line) (row **Roof shadow fix**) |
| `water_overscan_fix` | `1` | `1` = the new SCS water (Iceland and later) is drawn with the jitter shift at the game's size, so it no longer vanishes in big moving blocks; `0` = the 1 px larger jitter viewport for it too. A fix of the **Picture preset**: shown and set in `Custom`; with `Recommended` / `Off` the preset sets it (and Save removes the line) (row **Water block fix**) |
| `pixel_reader_fix` | `1` | `1` = road / water decals, lane markings, long wires and the old SCS water read the lighting of their own pixel under the jitter (before, thin lit edges changed colour from frame to frame); `0` = off. A fix of the **Picture preset**: shown and set in `Custom`; with `Recommended` / `Off` the preset sets it (and Save removes the line) (row **Lit edge fix**; switching it on needs a restart if the game started in `custom` with it off) |
| `power_line_fix` | `1` | `1` = far power lines get their own depth and motion on every pixel (no smear or dashes behind them while driving); `0` = off. A fix of the **Picture preset**: shown and set in `Custom`; with `Recommended` / `Off` the preset sets it (and Save removes the line) (row **Power line fix**) |
| `pole_aa` | `0` | test feature: `1` = far red / white road poles no longer break up into dashes (their thinnest faces are drawn as a faint even line of their real width). Menu row **Thin pole fix** (Picture; also `key_pole_aa`, `Ctrl+Shift+F4`) switches it live. A fix of the **Picture preset**: shown and set in `Custom`; with `Recommended` / `Off` the preset sets it (and Save removes the line) (not in `recommended` yet) |
| `pole_min_px` | `1.0` | the width of that line in pixels (`1.0`..`4.0`; `1.5` before phase 113: a 1 px line shows a far post as steadily as the game's own picture). Startup only |
| `census` | `0` | the shader census, a developer tool (see "Finding flicker"): `1` = on from the start = the menu row `Show unfixed shaders` (group Bug report, live, also `Ctrl+Shift+F5`): the draws likely to flicker flash (a checkerboard, phase 115) and are listed in `dlaa_census.txt`, and `Insert` twice also saves them into the bug report; `0` = off. The Save row writes it, Reset removes it |
| `census_dump` | `0` | `1` = save each new suspect's shaders, textures and one picture in `dlaa_census\` the moment it is first seen (at most 200, one every 2 s; needs the census on); `0` = only the text file (and the bug report's census part). Startup only |
| `census_max_mb` | `500` | disk budget of all census dumps per session (the bug report's census part too), 16..4096 MB. Startup only |
| `key_census_view` | `Ctrl+Shift+F5` | the hotkey of **Show unfixed shaders** (the census colours on / off, live). `none` = no key (the menu row still works). See [`docs/KEYS.md`](docs/KEYS.md) |
| `key_census_mark` | `Ctrl+Shift+F6` | the census mark key: "MARK n" with the suspects on screen into `dlaa_census.txt` + a picture. `none` = no key |
| `dlss_hdr` | `1` | HDR only: `1` = tell DLSS the picture is HDR (normal); `0` = try this if HDR brightness or colours look wrong with DLAA on |
| `beeps` | `1` | `0` = silence the hotkey beeps |
| `menu_x` / `menu_y` / `menu_scale` | `2` / `8` / `1.0` | tuning menu panel, flat: left / top edge in % of the picture, size `0.3`..`2.0`. The menu's Panel rows change them live |
| `menu_vr_x` / `menu_vr_y` / `menu_vr_scale` / `menu_vr_depth` | `0` / `-5` / `1.0` / `12` | tuning menu panel, VR: centre offset from the eye's centre in % (`-50`..`50`, negative y = up), size (1 = 54 % of the eye width), inward shift per eye in px |
| `menu_vr_dist` | `100` | tuning menu panel, VR layer (`menu_vr_layer = 1`): the panel's distance in cm (`30`..`300`); it keeps the same size at every distance, only the stereo depth changes. The menu's `Panel depth` row sets it in 5 cm steps on the layer path (`menu_vr_depth` is the in-picture shift) |
| `menu_vr_face` | `1` | tuning menu panel, VR: `1` = the panel turns to face your eye when moved off the centre (a tilted 3-D panel, same size from every angle), `0` = a flat picture. On the VR layer path (default) also the fps box when it follows your head, turned by the compositor. The menu's `Panel faces you` row switches it live |
| `panel_preset` | `recommended` | phase 112c, menu row **Panel preset** (VR): `recommended` = `menu_vr_depth` / `menu_vr_dist` / `menu_vr_lock_dist` / `menu_vr_face` at their defaults (12 / 100 / 80 / 1), `custom` = your own (Panel depth / Panel faces you shown). Without the line: picked from the values |
| `menu_vr_lock` | `0` | tuning menu panel, VR layer: `0` = follows the headset, `1` = fixed in the cab at one spot in front of your seat (steady while you look around). The menu's `Panel lock` row |
| `menu_vr_lock_x` / `menu_vr_lock_y` / `menu_vr_lock_dist` | `0` / `10` / `80` | the fixed panel's spot (`menu_vr_lock = 1`): degrees around your seat (x `-90`..`90`, + = right; y `-60`..`60`, + = down) and its distance from the seat in cm (`30`..`300`). The `Panel position X` / `Y` and `Panel depth` rows set them while the panel is fixed |
| `menu_vr_layer` | `1` | VR : `1` = the panel and the fps box are separate OpenXR quad layers the headset's compositor places itself: rock-steady (no swimming with the reprojection), at a real distance (panel `menu_vr_dist`, default 1 m; fps box 0.8 m), facing you with `menu_vr_face = 1`, never covered by the game's menus; `menu_vr_depth` is then unused. `0` = drawn into the eye picture as before (also the automatic fallback; `menu_vr_dist` unused) |
| `fps_show` | `0` | live fps box: `1` = a small fps / frame-time box stays on screen, also while the menu is closed. The menu's `FPS counter` row switches it live |
| `fps_text` | `0` | what the fps box shows: `0` = fps and frame time (two lines), `1` = fps only, `2` = frame time (ms) only, and the same as plain numbers without `fps` / `ms`: `3` = both, `4` = the fps number, `5` = the ms number. The menu's `FPS counter` row steps `Off` / `72 fps + 13.9 ms` / `72 fps` / `13.9 ms` / `72 + 13.9` / `72` / `13.9` |
| `fps_x` / `fps_y` / `fps_scale` | `1` / `1` / `1.0` | fps box, flat: left / top edge in % of the picture (`0`..`95`), size `0.2`..`3.0` (1 = 92 x 44 px at 1080 p) |
| `fps_vr_x` / `fps_vr_y` / `fps_vr_scale` | `0` / `-25` / `0.3` | fps box, VR: centre offset from the eye's centre in % (`-50`..`50`, negative y = up), size `0.2`..`3.0` (1 = 8 % of the eye width) |
| `fps_vr_lock` | `0` | fps box, VR : `0` = follows the headset, `1` = fixed in the play space, `fps_vr_dist` from your seat; `fps_vr_x` / `fps_vr_y` are then degrees around you (+ = right / down). It does not follow the cab's sway. `2` = attached to the vehicle: placed like `1` when picked, then it moves with the cab (needs DLAA + per-part motion vectors; otherwise it acts like `1`). The menu's `FPS counter lock` row switches it |
| `fps_color` | `0` | fps box colour: `0`..`19` = white, yellow, amber, orange, red, pink, magenta, purple, violet, blue, sky blue, cyan, teal, mint, green, lime, olive, gold, silver, black on white. The menu's `FPS colour` row |
| `fps_brightness` | `100` | fps box brightness in %: `10`..`100`, 100 = the colour as it is, lower dims it toward black. The menu's `FPS brightness` row |
| `fps_opacity` | `100` | fps box opacity in %: `10`..`100`, 100 = solid, lower fades the text AND its outline together (stored per vehicle in the `fps_profile` lines). The menu's `FPS opacity` row |
| `fps_vr_dist` | `80` | fps box, VR: distance in cm (`30`..`300`), same angular size at every distance. The menu's `FPS distance` row |
| `fps_vr_yaw` / `fps_vr_pitch` / `fps_vr_roll` | `0` / `0` / `0` | fps box, VR: the box's own turn in degrees: yaw `-90`..`90` (+ = its face turns right), pitch `-90`..`90` (+ = its top leans away), roll `-180`..`180` (+ = clockwise). The menu's `FPS turn` / `FPS tilt` / `FPS rotate` rows (1 degree steps) |
| `xr_turbo` | `0` | VR: `1` = **Turbo mode** (from OpenXR Toolkit): the game no longer waits for the headset each frame, so it can start the next frame sooner. **It turns off the headset's frame smoothing**: ASW (Meta / Oculus), Motion Smoothing, Motion Reprojection (Windows Mixed Reality) and SSW (Virtual Desktop) cannot work with it. It helps only when the CPU is the limit (busy cities, heavy traffic); when the GPU is the limit it gains nothing. The menu's `Turbo mode` row switches it live, `Shift+F12` saves |
| `vrs` | `0` | VR, NVIDIA RTX only: `1` = **foveated rendering** (from OpenXR Toolkit): the outer ring of each eye picture is shaded once per 2 x 2 pixels, the centre stays sharp; saves GPU time at a high in-game Scaling. Fences, grass, leaves and the mod's own passes keep full detail. The menu's `Foveated rendering` row switches it live, `Shift+F12` saves |
| `vrs_inner` / `vrs_outer` | `55` / `80` | foveated rendering: ring sizes in % of the half picture around each eye's centre (`10`..`150`); full detail inside `vrs_outer` (with `vrs_quality = 1`), 2 x 2 outside. The menu's `Foveated size` row sets `vrs_outer` 10..100 in 5 % steps and `vrs_inner` = max(10, `vrs_outer` - 25): `wide` = 65 / 90, `balanced` = 55 / 80, `narrow` = 40 / 65; other values from `dlaa.ini` keep working (shown as inner / outer) |
| `vrs_quality` | `1` | foveated rendering: `1` = full detail inside `vrs_outer`; `0` = the ring between `vrs_inner` and `vrs_outer` is shaded per 2 x 1 pixels too (more saving) |
| `vrs_passes` | `0` | foveated rendering: what it acts on. `0` = the 3D world only; `1` = also the game's lighting pass, outer ring only (the middle ring stays sharp even with `vrs_quality = 0`). More saving; test it first. The menu's `Foveated: lighting too` row switches it live, `Shift+F12` saves |
| `vrs_strength` | `0` | foveated rendering: how coarse the outer ring is. `0` = Normal (2 x 2), `1` = Strong (4 x 2), `2` = Max (4 x 4). More saving, blockier edges; best with `vrs_eye = 1`. The menu's `Foveated strength` row changes it live, `Shift+F12` saves |
| `vrs_preset` | `recommended` | phase 112c, menu row **Foveated preset** (VR): `recommended` = `vrs_inner` / `vrs_outer` / `vrs_passes` / `vrs_strength` at their defaults (55 / 80 / 0 / 0), `custom` = your own (the three rows shown). Without the line: picked from the values |
| `vrs_eye` | `0` | foveated rendering, **experimental**: `1` = the sharp centre follows your gaze on a headset with eye tracking (OpenXR `XR_EXT_eye_gaze_interaction`, for example Varjo); without one it stays at the lens centre. The mod asks the runtime for eye gaze at the game's start when this or `vrs` is on, so with `vrs = 1` the menu's `Foveated eye tracking` row switches it live with no restart (with `vrs = 0` at the start: restart once), `Shift+F12` saves. The log's `Eye tracking` lines show what the headset sent |
| `vrs_eye_smooth` | `20` | eye-tracked foveation: how calmly the sharp centre follows the gaze, a time constant in ms (`0`..`100`; `0` = every gaze sample at once). A big eye jump (a saccade) is followed four times faster |
| `vrs_eye_fake` | `0` | eye-tracked foveation, test only: `1` (with `vrs_eye = 1`) = a made-up gaze that circles slowly (about 14 degrees, one turn in 6 s) instead of the eye tracker, to check the moving sharp area on a headset without one. OpenXR eye gaze is then not requested |
| `vrs_debug` | `0` | foveated rendering, test only (needs `log_level = 4`): `1` = middle ring 2 x 2, outer ring 4 x 4, to see the pattern |
| `xr_hidden_mask` | `0` | VR: `1` = **hidden area mask**: the game skips the corners of each eye picture that the lenses never show (the VR runtime reports them), so it draws fewer pixels. What you see stays the same. Needs a game restart the first time (the mod asks the runtime for the mask when the game starts); after that the menu's `Skip hidden edges` row switches it live, `Shift+F12` saves |
| `reflex` | `0` | flat, NVIDIA only: `1` = **NVIDIA Reflex** low latency (the game's frames wait less in the GPU queue: less input lag when the GPU is the limit), `2` = the same + boost (the GPU clocks stay up). On another GPU or a driver that refuses it, it stays off and the menu row says `not supported`. Not used in VR. The menu's `Low delay (Reflex)` row switches it live, `Shift+F12` saves |
| `fps_cap` | `0` | flat: the most fps the game may run at, `20`..`1000` (`0` = no cap). With Reflex on, the NVIDIA driver limits; otherwise the mod waits after each frame (a precise timer, no drift). Not used in VR (see `vr_fps_cap`). The menu's `FPS cap` row steps through 30 - 360, `Shift+F12` saves |
| `vr_fps_cap` | `0` | VR: `2` = the game runs at **half** the headset rate (72 Hz: 36 fps), `3` = a **third** (72 Hz: 24 fps); the headset's reprojection (ASW, Motion Smoothing, Motion Reprojection, SSW) fills the frames in between at a steady rhythm. `0` = off. While it is on, `xr_turbo` is ignored (the cap wins). The menu's `FPS cap` row switches it live, `Shift+F12` saves |
| `cpu_cache_pin` | `0` | `1` = on AMD X3D CPUs with V-Cache on one half only (e.g. 7950X3D / 9950X3D) the game is kept on the V-Cache cores Does nothing on other CPUs. Off by default: no fps gain was measured yet, try it and compare. Phase 87: the menu's `AMD cache cores (X3D)` row (group Frame rate, shown only on such a CPU) switches it live; off gives the game its cores back |
| `cpu_pcore` | `0` | `1` = on Intel CPUs with P-cores and E-cores, the game's main thread and its render thread prefer the P-cores (a soft preference, other threads are not touched). Does nothing on other CPUs, and nothing when `cpu_cache_pin` or a launcher already narrowed the game's cores (that wins). The log says what it did. Read at game start; the menu's `CPU tuning` row switches it live |
| `cpu_priority` | `0` | `1` = the game runs at Above normal priority. Never High or Realtime. The menu's `CPU tuning` row switches it live |
| `cpu_no_throttle` | `0` | `1` = Windows may not slow the game down to save power (EcoQoS) and honours its timer requests while the window is minimized or hidden. Needs Windows 11 for the timer part. The menu's `CPU tuning` row switches it live |
| `did_shadow` | `1` | CPU saving for the per-part motion vectors (read at game start only): `1` = the mod remembers the game's drawing settings as the game sets them instead of asking the graphics driver for them at every draw (input layout, vertex shader, its constant buffers and samplers, rasterizer state); `2` = also the vertex / index buffers (faster only when the game reuses buffers between draws); `0` = ask at every draw (as before). The log's `did_shadow=` line at startup says which one ran |
| `did_shadow_ps` | `1` | with `did_shadow` on (read at game start only): `1` = the mod also remembers the pixel shader, its constant buffers and samplers and the depth / blend state of the forward-pass draws instead of asking the driver at every draw (CPU saving; the picture is the same); `0` = ask at every draw. The log's `did_shadow_ps=` line at startup says which one ran |
| `did_shadow_verify` | `-1` | test only: every Nth draw the remembered settings are compared with the driver's; a difference is logged (`MISMATCH`) and the mod asks the driver for the rest of that frame. `-1` = every 64th draw with `log_level = 4`, off otherwise; `0` = off |
| `menu_show_all` | `0` | tuning menu: `0` = hide rows that cannot do anything in your setup right now and the other mode's rows; `1` = show every row, greyed, with the "(VR)" / "(flat)" titles (for support) |
| `bind_hold_ms` | `5000` | tuning menu: how long (ms, `500`..`10000`) the menu `Right` must be held on the `Reset to defaults` row. It binds a hotkey on the Hotkeys page with one press, [`docs/KEYS.md`](docs/KEYS.md#bind-a-key-in-the-menu) |
| `controller_name` | *(empty)* | only read the wheels / gamepads whose name contains this text for `WheelN` / `WheelUp` hotkey bindings, e.g. `T300` when a shifter shares the wheel's button numbers; empty = every controller ([`docs/KEYS.md`](docs/KEYS.md#wheel-gamepad-and-joystick-buttons)) |
| `key_<action>` | *(see KEYS.md)* | re-bind any hotkey, e.g. `key_dlaa_toggle = Ctrl+D`, or `none` to disable it. Full list and format: [`docs/KEYS.md`](docs/KEYS.md) |
| `capture_mode` | `1` | the bug report capture (`Insert` twice): `1` = Quick (system info, logs, settings, your picture and DLAA off), `2` = Full (+ what DLSS got per frame and the A/B sets). The menu's `Capture includes` row |
| `capture_keep` | `5` | how many captures stay in `dlaa_selftest\` (`3`, `5`, `10`, `0` = all); older folders and zips are deleted when a new one is written. The menu's `Keep captures` row |
| `rewind_secs` | *(off)* | keep the last `0.5`, `1`, `2` or `3` s of frames on the graphics card so the capture also has the moment BEFORE the key (`0` = off). VR at a 2761 x 2928 DLAA area: about 32 MB per frame (72 fps: 1 s = about 2.3 GB, capped at 2.5 GB) + the diag planes below; one picture copy per frame. Applies live. The menu's `Rewind before key` row. Without this key the older `rewind_frames` (a frame count, startup only) decides |
| `rewind_diag_frames` | `8` | for the last N rewind frames also keep what DLSS got (colour, motion vectors, depth; about 72 MB per frame in VR, capped at 1 GB) |
| `report_all` | `0` | `1` = Send everything: log level debug, rewind 2 s and capture Full, LIVE; your own values stay in `dlaa.ini` and come back when it is off. The menu's `Send everything` row |
| `log_level` | `1` | how much goes into the log file `dlaa_inject.log`: `0` = off, `1` = errors only (without an error no file is created), `2` = + warnings (problems the mod works around), `3` = + info (start-up and every setting change), `4` = debug: + statistics every few seconds, and the mod's GPU timers and CPU profiler run. Bug reports need `4`. The names work too (`off`, `errors`, `warnings`, `info`, `debug`). The menu's `Log detail` row changes it live. The old `debug = 1` still means `4`, but only when there is no `log_level` line |
| `language` | `auto` | the menu's language: `auto` = the game's language, or a game language code (`de_de`, `ru_ru`, `ko_kr`, `pt_br`, `en_us` ...). The menu's `Language` row sets it; `Save` writes it |

</details>

<a name="performance"></a>
<details>
<summary><h2>Performance</h2></summary>

Measured with the mod's own GPU timers (`log_level = 4` writes a `perf eye` line to the log every 10 seconds). ETS2 flat,
render 2880x2160 (Scaling 75 % of 3840x2160), model E, sharpen on, texture LOD bias -1.0, 4 mirrors, dense traffic.
The game held its 72 fps cap the whole time.

| Part of the mod | GPU ms per frame | Switch it off with |
|---|---|---|
| DLAA itself (NVIDIA NGX, model E) | 1.5 - 1.7 | `End` (mode off) |
| Mirrors: own motion vectors + ids, 4 views | 1.3 | `mirror_dlaa = 0` / `Alt+F6` |
| Mirrors: DLAA (NGX) on the 4 views | 0.4 | `mirror_dlaa = 0` / `Alt+F6` |
| Depth for wires, fences, plates (forward redraw) | 0.5 | `mv_fwd_depth = 0` / `Ctrl+F3` |
| Per-part motion vectors: redraw into the id picture | 0.12 | `mv_objects = 0` / `Alt+F5` |
| Per-part motion vectors: pairing, camera consensus, plates | 0.7 | `mv_objects = 0` / `Alt+F5` |
| Motion-vector pass, depth copy, sharpen, copies | 0.6 | -- |
| CPU, all of it | 0.3 | -- |

### What changes the cost

| Setting | Effect on frame time | Notes |
|---|---|---|
| Render scale (`Scaling` in the game, `r_scale_x/y`) | biggest lever: everything scales with pixels | DLSS mode renders lower and upscales; DLAA mode = native |
| Model (`Shift+F1..F4`, `dlss_preset`) | 1 = 2.4 ms, 2 (E) = 1.0 ms, 3 (F) = 1.0 ms, 4 (M) = 9.4 ms per eye at 4592x6496 | measured in VR; E is the default |
| DLAA area (`dlaa_area`, `Shift+F5/F6`, VR only) | 40 % = about 0.45 ms per eye instead of 1.0 | NGX runs on the centre only; the edge keeps the raw picture. `10`..`100`; also applies to the VR main menu / garage truck picture |
| Mirror DLAA (`mirror_dlaa`, `Alt+F6`) | 1.7 ms per frame flat with 4 mirrors | the second-biggest item after DLAA itself |
| Mirrors in turns (`mirror_turns`, menu row) | expected: about half the mirror cost (~0.8 ms per frame flat with 4 mirrors) | not yet measured in game; each mirror updates every 2nd frame |
| Per-part motion vectors (`mv_objects`, `Alt+F5`) | about 0.8 ms per frame flat | 0 = camera-only motion: traffic ghosts again |
| Static redraw skip (`mv_replay_static_frames`, `mv_replay_static_every`) | saves most of the per-part `replay` (2-3 ms at 4K in ATS before it) | on by default; `mv_replay_static_frames = 0` = redraw everything every frame |
| Wire / plate depth (`mv_fwd_depth`, `Ctrl+F3`) | 0.5 ms per frame flat | off: wires and fences smear when you move |
| Sharpen (`sharpness`, `Shift+F7/F8`) | 0.1 ms | 0 = the pass is skipped |
| Texture LOD bias (`tex_lod_bias`, `Ctrl+F1/F2`) | none measurable | sharper textures can shimmer more on fine meshes |
| DLAA before the tone-map (`dlaa_pre_tonemap`, `Alt+F7`) | none measurable | same NGX work, different input |
| Debug log + timers (`log_level = 4`) | 0.1 - 0.3 ms CPU | `log_level = 1` for play, 4 for bug reports; the menu's `Log detail` row shows what it costs |
| Colour view (`Ctrl+F6`) | small | debug only |
| Stereo buffer scale 2.0 (VR, `r_manual_stereo_buffer_scale`) | 4x the pixels of 1.0 | the user setting that decides most of the VR cost |

Everything except DLAA itself adds up to about 4 ms per frame on this card in flat. VRAM: about 410 MB for the
per-frame textures in flat (pooled), roughly 2.5x that in VR.

**Frame rate limits** (the menu's `Frame rate` group) cost nothing measurable themselves; they change how the frame time is
spent. In flat, `fps_cap` makes the game wait after each frame (the waiting is not counted as mod time); with `reflex`
on, the NVIDIA driver does that wait instead and also keeps the GPU queue short. In VR, `vr_fps_cap` gives the GPU twice
(or three times) the time per frame, so a heavier setting (higher Scaling, a bigger DLAA area, model 1) can run without
dropping frames; the headset's reprojection makes up the other frames. At `log_level = 4` the `CPU prof` line in the log
shows how long the cap waited per frame (`frame pace`).

### Live figures in the menu

Open the tuning menu (`Delete`) while driving: every row shows its cost as **CPU | GPU** in ms per frame, CPU in blue,
GPU in orange (VR: GPU = both eyes). CPU means the game's render thread: the thread that sends every draw to the GPU,
where the mod does almost all of its work. The figures are live and refresh once a second.

**The `Limit:` line** tells you what to change first:

| It says | What it means | What helps |
|---|---|---|
| `headset (72 Hz)` | VR: the game already keeps the headset's rate | nothing needed; you have headroom |
| `GPU` | the GPU is busy for (almost) the whole frame | lower Scaling, DLAA area, a lighter model, fewer mirrors |
| `CPU` | the game's frame loop is busy the whole frame and never waits for the GPU | fewer mirrors, `Quality preset` medium / low, Turbo mode (VR), the `CPU tuning` row (Intel P-cores, Above normal priority, no power throttling; off by default, try it and compare) |
| `CPU (or a game fps cap)` | flat: the same, or the game's own fps limit (it looks the same from inside) | check the game's fps limit first |
| `CPU and GPU` | both are at the limit | either list above |
| `vsync / fps cap` | flat: the frame waits for the display, the GPU is not full | nothing; raise the cap if you want more fps |
| `unknown` | the numbers do not point at one side | -- |

How it decides: it compares the frame's CPU time (the time the game's frame threads work instead of waiting inside
Present / OpenXR) and the frame's GPU time with the frame budget (VR: the headset's frame time, e.g. 13.9 ms at 72 Hz).
CPU at 90 % of the budget or more = CPU; GPU at 85 % or more = GPU (the GPU figure misses a little of the frame, so its
bar is lower). In VR, first: if the game keeps the headset's rate, it says `headset`.

**What measuring costs:** while the menu is open the mod's CPU profiler and GPU timers run; the profiler costs about
27 ns per D3D11 call of the game (measured on a Ryzen 9 9950X3D), typically 0.1 - 0.3 ms per frame. The menu shows that figure
(`measuring costs ...`) and takes it out of every number. When the menu is closed (and `log_level` is below 4) nothing
is measured: each measuring point is then one skipped check. The `gpu_timing = -1` setting (the DLAA stage
timers in the log) runs only at `log_level = 4`, not always in VR.

**Static redraw skip:** the per-part motion vectors redraw every world object once more each frame to learn which
object owns which pixel; for road, buildings, trees and parked trucks that only ever says "it did not move". An object that was
static for `mv_replay_static_frames` frames in a row (default 6) is now redrawn only on 1 frame of every `mv_replay_static_every`
(default 4), staggered; its pixels keep the camera motion, exactly as before. Expected: the `replay` figure of the `perf eye` line
drops to roughly a third (measure it: not yet timed in game). A parked vehicle that starts moving is picked up within `every`
frames at most (4 = 1/18 s at 72 fps), usually after 1-2. Only objects that move exactly with the camera count (within
`mv_replay_static_eps_px`, default 0.02 px): a truck you follow at the same speed is never skipped. `mv_replay_static_frames = 0`
switches it off.

VR: not measured yet. Both eyes run the whole chain at 4592x6496 each (stereo buffer scale 2.0), so expect
roughly double. `mirror_vr_mode` (0 off, 1 all mirrors, 2 only the two largest, 3 every mirror every 2nd frame) and
`mirror_dlaa = 0` are the first knobs to turn if VR drops below the headset rate (the menu's Smooth mirrors row sets them live:
`1 mirror (largest)` is the cheapest clean choice; `1 mirror, camera` / `mirror_mv = camera` drops the per-part
motion in the mirrors, about 0.15 ms per mirror instead of 0.4 ms).

**Mirrors take turns (faster)** (`mirror_turns = 1`, the menu's `Mirrors take turns (faster)` row): every mirror still gets DLAA, but only
every 2nd frame; in between it shows its last clean picture. Each frame does about half of the mirrors (big and small
mirrors are split evenly), so the mirror cost per frame drops to about half, also at its peak. The game renders each
mirror once per frame, also in VR, so this is the only way to share the work. Watch for: moving traffic in the glass
moves at half the frame rate. With `log_level = 4` the `mirror units` lines show which mirror ran in each frame and the
ms saved.

**Test rig** (all numbers above): AMD Ryzen 9 9950X3D, 62 GB RAM, NVIDIA GeForce RTX 5090 (driver 32.0.16.1692),
Windows 11 Pro, 3840x2160 monitor; VR = Meta Quest 3 over Virtual Desktop (VDXR); ATS 1.61, ETS2 current.

</details>

<a name="troubleshooting"></a>
<details>
<summary><h2>Troubleshooting</h2></summary>

- **Traffic, trailers or buildings look wrong (wobble, smear, pink in the `Ctrl+F6`
  view)?** Press `Alt+F5` (or set `mv_objects = 0` in `dlaa.ini`). That turns off
  the per-object motion and leaves the camera motion only.
  Then please send the log, see *Reporting a problem*.

- **VR: foveated rendering does nothing with Mode None (DLAA off)** (#44, seen on a Pimax 8K-X)? Fixed in v0.17.0-rc4
  (test build): update. The old log showed `0 scene binds entered` and `no optical centre yet`. The mod now takes the
  centre of each eye from the headset when DLAA is off.

- **VR with VectorXR frame generation on: no DLAA, log says `no scene pass seen`** (#43)? Fixed in v0.17.0-rc4 (test
  build): update.

- **Dashboard screen text looks thin or dim at night with "Run DLAA earlier" on** (#42)? Should be fixed in v0.17.0-rc3
  (test build): update, and report if you still see it. The mod now tells DLSS the real brightness of the picture
  (`dlss_exposure = 1`, the default). `Ctrl+Shift+F8` switches back to the old way to compare.

- **Triple screen: the right screen has no DLAA (jagged), left and centre are fine** (#41)? Should be fixed in
  v0.17.0-rc3 (test build): update. Some view setups make the game draw one screen a few pixels narrower; the old log
  showed `secondary G-buffer view ... ignored (smaller than the scene)`. That screen now gets its own DLAA.

- **The road or grass smears when "Track moving parts" is off** (`mv_objects = 0`, #40)? Fixed in v0.17.0-rc3: update.
  The camera motion was taken from your own truck (about 0 motion); it now comes from the whole scene.

- **NIS sharpening looks blocky or too strong** (#34)? v0.17.0-rc3: NIS now gets half the sharpness value
  (1.0 = NVIDIA's default strength, 2.0 = its maximum). Before, any value from 1 up was NIS at full strength.

- **Number plates on trucks and trailers ghost or garble while you follow them?** Fixed in v0.17.0: update. Plates
  the game rebuilds each frame now take the motion of the vehicle they sit on, so they stay sharp while moving.

- **Far trees thin out and sparkle, or distant fences and railings lose their detail?** Should be fixed in v0.17.0 (test build): update, and report if you still see it.
  The fence / leaf fix (`cutout_mips`) is now in the `Recommended` Picture preset, so distant cut-out leaves and wire
  mesh keep their small texture versions instead of fading away.

- **Power lines smear or break into dashes while you drive?** Should be fixed in v0.17.0 (test build): update, and report if you still see it. Far power lines now get their
  own depth and motion on every pixel (`power_line_fix`), so they stay solid.

- **VR, coach / bus: the fps box set to "attached to the vehicle" turns with the steering wheel?** Fixed in
  v0.17.0: update. In the coaches almost no cab part could hold the box, so it held on to the steering wheel. It now
  only holds on to parts that sit straight with the cab.

- **VR: a faint second copy of near objects (the steering wheel) beside the real one?** Fixed in
  v0.16.0: update. On headsets whose two eye views have the same shape, one eye's DLAA could get
  the pictures of both eyes. Old log sign: `eye -> OpenXR view changes so far` growing all the time.

- **VR eye tracking stays at "waiting for gaze" in one game, with OpenXR Toolkit on?** Fixed in
  v0.16.0: update. When the game starts its VR session a second time, OpenXR Toolkit sends its eye
  tracker setup again, and the mod's own eye tracker link was lost. Old log sign: `Eye tracking: the eye
  gaze suggestion from above the runtime with ours appended FAILED (-47`.

- **New SCS water (Iceland and later) shows moving rectangular blocks, or the pond seems to switch off and
  on?** Fixed in v0.16.0: update. The new water stores its surface on a pixel checkerboard, and the
  mod's 1 px larger jitter viewport shifted that checkerboard by one pixel in big areas of the screen. In VR
  with foveated rendering, white specks at the shoreline at the edges of the view are fixed too. Flat,
  triple screen and VR.

- **VR: the game crashes when you close it (`0xc0000005`)?** Fixed in v0.16.0: update. The game
  unloaded the mod before it finished closing while the mod's hooks were still in place. The log now
  says `DLL pinned until the game exits` near the top.

- **The log has only errors by default.** Put `log_level = 4` in `dlaa.ini` (next to `dinput8.dll`)
  and start the game again: `dlaa_inject.log` is then written next to the DLL. It
  records the version, which hooks installed, and whether DLAA/DLSS started. It is
  opened share-read, so you can tail it while the game runs. Check it first.
- **Game won't start:** the `bin\win_x64\` folder may be read-only (run a Steam
  "verify files" and it reverts), or antivirus may have quarantined the unsigned
  DLL. A `dxgi.dll`/`dinput8.dll` from another mod still present will also conflict.
- **No DLAA, or a crash referencing NGX/DLSS:** `nvngx_dlss.dll` is missing or too
  old — add or update it (see Install step 6).
- **Windows HDR:** works in flat mode (driving and the menu / truck-preview screen). If brightness or colours change when you
  switch DLAA on and off in HDR, put `dlss_hdr = 0` in `dlaa.ini` and report it.
- **NVIDIA Smooth Motion:** works in flat mode (driving and the menu / truck-preview
  screen). Smooth Motion only adds frames on the monitor; it does nothing for
  the headset picture in VR, so switch it off for VR. The mod's `reflex` and `fps_cap` do not run while Smooth Motion is
  on (they would also hold back its generated frames); use the frame limit in the NVIDIA app / control panel instead.
- **OFXR Bridge (VR frame generation):** see the section above.
- **VectorXR (VR layer suite):** see the [VectorXR](#vectorxr-vr-layer-suite) section above (one Turbo only, `vr_fps_cap = 0` with its frame generation).
- **Most display or VR glitches from older builds are already fixed — update to the latest version first.** That covers
  night-time light trails behind lamps and headlights, lit areas under tent canopies flickering off, near telephone /
  power wires breaking up while driving, the VR fps box moving after a menu or recentre, VR eye-pairing problems on Varjo
  (wrong eye, no hidden area mask), a smear or wrong-eye foveated centre at the start of a drive, one eye staying black or
  flickering 1-2 seconds at a drive start, low fps in wire-heavy towns, stray `ERROR` log lines, Linux / Proton shader or
  start-up failures, and the old hold-to-bind hotkey problems. Grab the newest release and the issue is gone.
- **Picture freezes in the interior camera with OptiScaler:** OptiScaler's bridge loses its device on the small HDR
  mirror DLSS frames that appear with the mirrors in view. The mod sees OptiScaler next to the game exe and starts with
  mirror DLAA off (look for `env: OptiScaler detected` in the log); if it does not, set `mirror_dlaa = 0` in `dlaa.ini`
  or press `Alt+F6`. OptiScaler is not supported or tested by this mod; it happens to work for the main picture.
- **The VR menu panel shivers or jitters when you move your head (most with Turbo mode on):** set `Panel lock` to
  `Fixed in cab`.
- **Far telephone / power wires thinner than 1 pixel can still break up** — a limit of the game's own rendering, not a
  bug. `Thicker wires (test)` (`wire_widen`, `Alt+F12`) is an experimental attempt and off by default.
- **The menu is English although the game is in another language:** the `Language` row must be on `auto` (or delete the
  `language` line in `dlaa.ini`). Linux / Proton with Chinese, Japanese or Korean: the row says `font missing`, see
  [Linux / Proton](#languages-and-fonts).
- **No log file with `log_level = 4`:** the line must not start with `#`. The packaged `dlaa.ini` has a plain
  `log_level = 1` line: change the 1 to 4. An older `dlaa.ini` with `debug = 1` works too, as long as it has no
  `log_level` line.
- **Start with DLAA off** (detect + log only): put an empty file named
  `dlaa_off.txt` next to `dinput8.dll` before launch. `Shift+F11` / `End` still
  switch it on.
- **Shimmering / doubled image:** flip `jitter_sign_x` / `jitter_sign_y` in
  `dlaa.ini` (4 combinations).
- **Uninstall:** delete `dinput8.dll` (and `dlaa.ini`).

</details>

<a name="multiplayer"></a>
<details>
<summary><h2>Multiplayer</h2></summary>

ETS2/ATS single-player has no anti-cheat, so this works fine there. **TruckersMP and
Convoy multiplayer have their own rules about third-party DLLs — check what each
allows before using it online.**

</details>

<a name="build-from-source"></a>
<details>
<summary><h2>Build from source</h2></summary>

Visual Studio 2022 (MSVC, x64) and CMake ≥ 3.20. MinHook is fetched automatically by
CMake (needs git + internet on the first configure). DLAA is compiled in when the
NVIDIA DLSS SDK is present:

```bash
git clone --depth 1 https://github.com/NVIDIA/DLSS external/DLSS
git clone --depth 1 https://github.com/NVIDIA/nvapi external/nvapi
cmake -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
```

Output: `build/Release/dinput8.dll`. Without `external/DLSS` the build is a
logging-only injector (no DLAA). Without `external/nvapi` (NVIDIA NVAPI, MIT; its
`nvapi64.lib` is linked statically) the build has no VR foveated rendering (the
`Foveated rendering` row says `not supported`). `scripts/package.ps1` builds Release and assembles
the release zip. Architecture and internals: [`docs/DEVELOPMENT.md`](docs/DEVELOPMENT.md).

</details>

<a name="reporting-a-problem-what-to-upload"></a>
<details>
<summary><h2>Reporting a problem (what to upload)</h2></summary>

If something goes wrong, [open an issue](../../issues/new/choose) (**New issue** >
**Bug report**) and attach the files below. Without the log I usually can't tell what
happened.

**Please write in English**, so that everybody can read your issue and help. Not everyone understands
your language, but most people read English. A translation tool (DeepL, Google Translate) is fine. This is for
every issue: bug reports, feature requests and translation problems (there, only the menu text itself is in your language).

<a name="how-to-send-a-bug-report"></a>
**How to send a bug report (one press):** where the problem shows in game, press **`Insert` twice within
one second** (the first press only arms it: one short beep; or open the menu: **Bug report > Capture now**). Keep driving for
a second or two: one beep = started, two rising beeps = done. The mod writes the capture into
`dlaa_selftest\shimmer_<date>_<time>\` in the game's `bin\win_x64\` folder, split into zips by kind (each at most 24 MB,
so each opens on its own and fits a GitHub comment):

- **`shimmer_<time>_main.zip`** — the logs, your `dlaa.ini`, system info and the DLAA on / off frames. **Always attach this one** (a big VR capture can be `_main_part01.zip`, `_main_part02.zip` ...: then attach all `_main` parts).
- **`shimmer_<time>_full.zip`** — the extra views, only written when `Capture includes` is set to **full**. Attach only if asked.
- **`shimmer_<time>_rewind.zip`** — the frames from before the key, only written when **Rewind before key** is on. Attach only if asked.

So for most reports you attach just the `_main` zip; add the others only when I ask for them. You can also upload the whole
`shimmer_<date>_<time>` folder to Google Drive / OneDrive / Dropbox and paste the link. A file bigger than one part is cut into
`name.part01`, `name.part02` ... (joined again with `copy /b name.part01 + name.part02 name`).

What the main zip holds (its `README.txt` lists every file): `sysinfo.txt` (mod / game / Windows / graphics card / driver / DLSS
versions, VR runtime, resolutions, your settings, frame times, add-ons such as ReShade or OptiScaler, the game's render
settings), `dlaa_inject.log` (the capture switches the log to debug while it runs), `dlaa.ini`, the last 2000 lines of the
game's `game.log.txt`, `info.txt` (the jitter of every saved frame) and PNG frames of your picture with DLAA on and off,
the whole picture (in VR: the left eye). **Privacy:** your Windows user name (in paths), home folder and Steam library folder are replaced by
`<user>`, `%USERPROFILE%`, `<steam>` in every text file; per-vehicle fps box data is
left out.

The menu's **Bug report** group sets it up: **Send everything** (one switch: debug log, 2 s rewind, Full capture; off puts
your values back), **Log detail**, **Rewind before key** (off / 0.5 / 1 / 2 / 3 s: the frames *before* the key, kept on the
graphics card all the time -- the cost column shows the memory it really holds), **Capture includes** (Quick = the above, about
1 s; Full = + the colour / motion vectors / depth DLSS got per frame, raw motion and depth of one frame, the motion-vector view,
moving parts off, all motion vectors off, jitter only: about 1.5 - 2 s), **Capture key** (Right opens the
Hotkeys page), **Keep captures** (3 / 5 / 10 / all: older captures are deleted), **Show unfixed shaders** (a developer help, see "Finding flicker": with it on, the report also holds every suspect draw on screen) and **Capture now**. While it captures and writes, a small status line shows at the top of the picture (in VR: in front of you);
it is never in the saved frames. Pictures are the whole picture, not cut (signs and wires sit above and beside the road).
Size (estimates, flat 4K): Quick about 150 MB, Full with a 2 s rewind about 400 MB.

**By hand, the old way:** put `log_level = 4` in `dlaa.ini` (without it the log has errors only), start the game, reproduce the problem, then **quit the game** and
only then collect the files. Load a save and drive for about a minute before quitting, so the log covers the 3D scene and not just the menu. The log is written while the game runs, so grab it after
the game has exited (or at least after the problem has happened).

**Files to attach** — all of them live in the game's `bin\win_x64\` folder, next to
`dinput8.dll`, e.g.
`...\steamapps\common\Euro Truck Simulator 2\bin\win_x64\` or
`...\steamapps\common\American Truck Simulator\bin\win_x64\`:

- **`dlaa_inject.log`** — **required, always.** Use it with `log_level = 4` in `dlaa.ini`; if there is no
  log file, that line is missing.
- **`dlaa.ini`** — **required** (your settings).
- Only when asked, or for visual problems:
  - **`dlaa_trace.txt`** — frame trace, written after you press `Ctrl+F11` in game.
  - **`dlaa_selftest\`** folder — `Ctrl+F9` dumps lossless BMPs there (`final_*.bmp` = the same frames as they reached the screen). Zip the folder.
  - **`dlaa_snap\`** folder — `Ctrl+F10` writes an NGX input snapshot there. Zip the folder.
- A **screenshot or short video** of the problem. Video compression hides anti-aliasing
  detail, so for AA-quality problems the `Ctrl+F9` self-test files are far more useful.
- **Game `config.cfg`** lines `r_scale_x`, `r_scale_y` and
  `r_manual_stereo_buffer_scale`, or just the whole file — from
  `Documents\Euro Truck Simulator 2\config.cfg` or
  `Documents\American Truck Simulator\config.cfg`.

**Write in the issue:**

- Game (ETS2 or ATS) and game version.
- Mod version — near the top of the log:
  `=== ETS2/ATS DLAA injector v<version> loaded ... ===`.
- Flat or VR (the log line `launch mode: FLAT` / `launch mode: VR` shows what the mod
  detected) and your game launch options; if VR, the headset and runtime (e.g. Quest 3
  via Virtual Desktop / VDXR).
- GPU and driver version.
- `nvngx_dlss.dll` version (right-click > Properties > Details).
- Mode in use (`End` key: DLAA / DLSS / off) and the model (`Shift+F1`..`F4`).
- Other mods or injectors in the folder (ReShade, any other
  `dinput8.dll` / `dxgi.dll`).
- Steam overlay on or off.

**Privacy:** the log can contain folder paths with your Windows user name. Open it and
check (or edit it) before uploading.

**Never attach `nvngx_dlss.dll` or any other NVIDIA DLL** — their license doesn't allow
redistribution. Just give the version number.

</details>

<details>
<summary><h2>Finding flicker: the shader census</h2></summary>

While you drive, the mod can show you the game's draws it does **not** fix yet but that are likely to flicker with DLAA
/ DLSS, and save everything a developer needs to fix them. It is a developer tool and **off by default** — no `dlaa.ini`
editing needed:

| Unfixed objects flash a checkerboard | The bug-count icon | The legend |
|---|---|---|
| ![Objects the mod does not fix yet flashing a checkerboard](docs/images/census-flashing.png) | ![The bug icon counting objects to capture](docs/images/census-bug-icon.png) | ![The census colour legend](docs/images/census-legend-ingame.png) |

The legend in the picture reads "Colours off: **Delete**" because this player had rebound the key; the **default key is `Ctrl+Shift+F5`**.

1. Open the menu (`Delete`), open **Bug report**, set **Show unfixed shaders** to **on** (or press **`Ctrl+Shift+F5`**). It
   works at once, no restart. Every draw the mod has **no fix for yet** now **flashes** in the picture, flat and VR: a loud
   checkerboard of its colour and black that swaps 4 times a second (phase 115: it is painted after DLAA, so DLAA cannot
   smooth it away, and the colours are exactly the ones in the legend -- not lit or tone-mapped by the game). Each
   colour is a different kind of problem -- you do not need to know which one, the saved capture says it. The small key at
   the bottom of the legend: **cyan** thin (wires, posts smaller than a pixel), **orange** see-through (leaves, grass,
   fences), **magenta** pixel (lit edges that read the wrong pixel), **blue** water, **yellow** new (a known object drawn in
   a new way). In mirrors the old steady colour wash is used. Leaves, grass and fences the mod already handles stay uncoloured; a texture the mod has not seen loading yet is
   read back from the graphics card and checked a moment later (phase 113), so it does not stay orange. A thin thing is
   coloured only after the mod has measured that it really flickers -- each one is redrawn invisibly at the 8 jitter positions
   and must lose most of its pixels between them -- so it turns cyan a second or so after it comes into view, and big
   surfaces made of many tiny triangles (buildings, windows, far hillsides) stay uncoloured.

   Objects the mod **has** a fix for, but that fix is switched off (for example `Thin pole fix` off, or Picture preset
   **Off**), are **not** coloured: there is nothing to capture, the fix is already known. The bug icon then shows a small
   extra line, e.g. **"2: fix is off"**, and the legend adds "Objects with a fix that is switched off are not coloured: see
   Picture preset > Custom." An object that also has a problem no fix covers still flashes, in that problem's colour.
   `dlaa_census.txt` still lists these objects, with a "fix off" note. The
   legend (in plain words: what a colour means, press the capture key twice to save it, saved objects stop flashing until
   the next game start, what the bug icon counts, how to switch the colours off -- with your own keys) shows for 15 seconds
   every time you switch the colours on, and again while the menu sits on **Show unfixed shaders**.

   While the colours are on, a small **bug icon** stays on screen: **"3 to capture"** = how many different objects flashed
   in the last second, **"5 captured"** = how many you saved this session, and only while there are some, **"2: fix is
   off"** = how many objects were left uncoloured because their fix is switched off. Flat it sits in a top corner away from the fps
   box; in VR it is part of the fps box (under it, wherever you placed the box), or in front of you when the fps box is off.
2. Drive. When you see a coloured thing flicker, press the capture key **`Insert` twice**. The bug report then also holds a
   `census\` folder (in the `_main` zip you attach): `index.txt` (every suspect on screen right after the key, why it is one,
   how big it was on screen), `tinted.png` (that frame, with the checkerboard) and per suspect its shaders (with disassembly),
   textures, constant buffers, full draw state and a picture with it alone flashing. Everything the capture saved **stops
   flashing** for the rest of this game session (it is in memory only: after the next game start it flashes again, unless
   the mod has a fix for it by then), so what still flashes is what is left to capture; `dlaa_census.txt` lists the saved
   ones as "captured this session". The capture's own frames stay untinted -- but the
   **rewind** frames (Rewind before key: the moment before the key) were recorded while the colours were on, so they show
   the tint. To get a clean rewind, turn the colours off a few seconds before the key.
3. Turn the row off again: off costs nothing. **Save** keeps the choice (`census` in `dlaa.ini`), **Reset** turns it off.

The census also keeps **`dlaa_census.txt`** next to `dlaa_inject.log` up to date while it is on (every minute and a few
seconds after a new suspect): the whole list, sorted by how much each one matters.
**`Ctrl+Shift+F6`** — **mark**: "MARK n" with the time and the suspects on screen goes into `dlaa_census.txt`, plus a
picture `dlaa_census\marks\mark_NN.png`.

For developers: `census_dump = 1` in `dlaa.ini` (startup only) also saves each NEW suspect the moment it is first seen, in
`dlaa_census\<vs>_<ps>\` (at most 200, one every 2 s; `census_max_mb` = 500 MB budget for all census dumps per session).

</details>

## Contributing

Logs, flicker captures and code are welcome. How to send them: [CONTRIBUTING.md](CONTRIBUTING.md)
(also the **Contributing** tab at the top of this page).

## License and credits

**This mod** — [PolyForm Noncommercial License 1.0.0](LICENSE.md), Copyright (c) 2026 JRDevo.

- Free to use, copy, change and share for **noncommercial** purposes.
- **No commercial use** (no selling, no paid bundles) without written permission.
- If you share it, include the license and the copyright notice.
- No warranty: you use it at your own risk.

**How it was made** -- the ideas, the direction, every in-game test round and the verdicts are JRDevo's. The code, shaders and docs were written by Claude (Anthropic): Claude Fable 5.1 as
the lead, with Claude Opus 5.5, Opus 4.8 and Sonnet 5.5 agents doing the building, from v0.1 to today.
JRDevo gains nothing from this mod except a fixed problem and a shared solution: no money, no donations,
no paid versions. Made with love.

**Thanks** to [Breno Assis](https://github.com/breno-assis) for the idea of the draw-id state shadow (`did_shadow`, the cheaper per-part motion vector record): his pull request showed the way, the version in the mod is a rewrite with extra safety checks.

**Thanks** to [ejaypeppy-source](https://github.com/ejaypeppy-source) for testing eye-tracked foveated rendering on a Varjo Aero, round after round, with logs ([issue #21](https://github.com/JRDevo/ETS2-ATS-DLAA-DLSS-Injection-Mod/issues/21)): the Varjo eye pairing fixes exist because of those tests.

**Third-party parts** — each has its own terms, see [`THIRD_PARTY.md`](THIRD_PARTY.md):

| Part | License | Shipped with this mod? |
|------|---------|------------------------|
| MinHook (function hooking) | BSD 2-Clause | Compiled into `dinput8.dll` |
| NVIDIA DLSS / NGX SDK | NVIDIA RTX SDK license (proprietary) | Only the small SDK link stub inside `dinput8.dll`. **No NVIDIA DLL** — you supply your own `nvngx_dlss.dll` |
| RCAS sharpening method (AMD FidelityFX FSR 1.0) | MIT | Own implementation of the published method |
| NVIDIA NVAPI (VR foveated rendering, `vrs`) | MIT | Static `nvapi64.lib` compiled into `dinput8.dll`; it uses the driver's own `nvapi64.dll` |
| OpenXR Toolkit (Turbo mode and foveated rendering ideas) | MIT | Nothing shipped: the logic was rewritten for this mod |

Unofficial fan project: not affiliated with, or endorsed by, SCS Software, NVIDIA or AMD.
