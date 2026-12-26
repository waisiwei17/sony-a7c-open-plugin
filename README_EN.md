<div align="center">

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/assets/hero_banner_dark.svg">
  <source media="(prefers-color-scheme: light)" srcset="docs/assets/hero_banner_light.svg">
  <img src="docs/assets/hero_banner_dark.svg" width="100%" alt="Sony α7C Open Plugin Suite">
</picture>

<p>
  <a href="README.md">简体中文</a> | <strong>English</strong>
  &nbsp;·&nbsp;
  <a href="#features">Features</a> &nbsp;|&nbsp;
  <a href="#color-showcase">Color Compare</a> &nbsp;|&nbsp;
  <a href="#quick-start">Quick Start</a> &nbsp;|&nbsp;
  <a href="#optional-mods">Optional Mods</a> &nbsp;|&nbsp;
  <a href="#community-fw203">Ecosystem</a> &nbsp;|&nbsp;
  <a href="#community-group">Community</a>
</p>

<p>
  <a href="https://github.com/waisiwei17/sony-a7c-open-plugin/releases/latest"><img src="https://img.shields.io/github/v/release/waisiwei17/sony-a7c-open-plugin?style=flat-square&color=FF6A00&label=Release" alt="Latest Release"></a>
  <img src="https://img.shields.io/badge/Target-Sony%20%CE%B17C%20FW%202.00-1E293B?style=flat-square" alt="Sony a7C FW 2.00">
  <img src="https://img.shields.io/badge/Firmware%20Writes-ZERO-16A34A?style=flat-square" alt="Zero Firmware Writes">
  <img src="https://img.shields.io/badge/UI-%E4%B8%AD%E6%96%87%20%2F%20English-2563EB?style=flat-square" alt="Bilingual ZH/EN">
  <a href="LICENSE"><img src="https://img.shields.io/badge/License-PolyForm%20NC%201.0.0-64748B?style=flat-square" alt="PolyForm Noncommercial 1.0.0"></a>
  <a href="https://github.com/waisiwei17/sony-a7c-open-plugin/stargazers"><img src="https://img.shields.io/github/stars/waisiwei17/sony-a7c-open-plugin?style=flat-square&color=EAB308" alt="GitHub Stars"></a>
</p>

<p>
  An open-source, SD-card auto-loading plugin suite built exclusively for <strong>Sony α7C Mark I (<code>ILCE-7C</code>, <code>Ver. 2.00</code>)</strong> —<br>
  <strong>Zero Firmware Writes · Install Once, Boot From SD · 1:1 Bilingual ZH/EN · One-Step Revert to Stock</strong>
</p>

</div>

> [!CAUTION]
> **Target Lock**: **Sony α7C Mark I (`ILCE-7C`) + Stock Firmware `Ver. 2.00` ONLY** (`/version.txt == 39119_05.2021111501`).
> - **Zero Firmware Partition Writes**: Never touches `/usr`, hibernation, or stock firmware partitions. Place an empty `A7C_OFF` file in the SD root to bypass temporarily, or run `--mode uninstall` over USB to remove completely.
> - **Noncommercial License**: Released under **PolyForm Noncommercial 1.0.0** ([`LICENSE`](LICENSE) / [`NOTICE`](NOTICE)). **Commercial resale, paid installation, or stripping attribution is strictly prohibited.**

> [!NOTE]
> **Running firmware `Ver. 2.03`?** Releases in this repository target **`Ver. 2.00` ONLY**. For `Ver. 2.03`, see the [Community Firmware Port](#community-fw203) below (independently maintained; **never mix files between `Ver. 2.00` and `Ver. 2.03`**).

---

<a id="features"></a>

## ✨ Core Highlights in 30 Seconds

| ⚡ Standalone SD-Boot | 🛡️ Zero Firmware Risk | 🌍 1:1 Bilingual Edition | 👆 Modern Touch & Dials |
| --- | --- | --- | --- |
| Tiny `71.7 KiB` boot shell; loads the 7th **`Mods`** tab automatically 10–20 s after boot | Zero `/usr` writes; swap `/mods/` and `/ZVC/` packs via card reader; battery pull switches cleanly | All 7 core stable mods + optional `OpenGate32` ship in both pure ASCII English and Chinese | **Flip-out LCD auto-left**, continuous drag, true `drag-cancel`, and **Top/Rear dual dials** |

### 7 Core Stable Plugins (`v1.1.0` — `170.0 KiB` EN / `170.7 KiB` ZH)

| Plugin File | Version · Menu Name | What It Does | Size |
| --- | --- | --- | --- |
| **`MenuTouchFull.mod`** | `v3.5.4` · `Menu Touch Full` | **Full Native Menu Touch**: live model sync, 1,500+ popups, `Fn` 12-grid, left lists & confirm dialogs | `11.3 KiB` |
| **`LookPicker.mod`** | **`v2.4.0`** · `Look Picker` | **Creative Looks & Film Sims**: 18 calibrated looks, 6-axis tuning, unlimited `/ZVC/` swaps, `LOOK_LOG.TSV`, dual dials | `63.8 KiB` |
| **`FocusBracket.mod`** | **🆕 `v2.5`** · `Focus Bracket` | **In-Camera Focus Bracketing** (MIT): closed-loop `A->B` / `Here->Far` + open-loop `Step`, bottom Dock + Touch AF | `34.5 KiB` |
| **`ScreenCal.mod`** | **`v2.3.1`** · `Screen Cal` | **Hardware LCD Calibration**: sRGB D65 presets + `[RGB]` 8-axis drag, dual dials, close flush (zero JPG/RAW impact) | `17.5 KiB` |
| **`AspectCrop.mod`** | **`v1.2`** · `Aspect Crop` | **Framing Masks & Lossless Cropping**: 9 ratios (incl. `65:24` XPan) + MCU lossless JPEG crop to `SD:/CROP/` | `27.4 KiB` |
| **`ShutterSound.mod`** | **`v2.3`** · `Shutter Sound` | **Custom Electronic Shutter Sounds**: 3 voices + pitch-preserving volume + `/SOUNDS/*.bin` + offline Sound Studio | `14.6 KiB` |
| **`RearLcd60fps.mod`** | `v2.2` · `Rear LCD 60fps` | **60 fps Rear LCD Live-View**: true `59.94` (NTSC) / `50.00` (PAL) standby refresh, instant toggle, zero `Backup.bin` writes | `944 B` |

<details>
<summary><strong>📖 Expand: Detailed Plugin Features, Shooting Tips & <code>v1.1.0</code> Interaction Upgrades</strong></summary>

#### 1. `FocusBracket.mod` v2.5 (🆕 New in `v1.1.0`, Clean-Room MIT)
- **Dual-Mode In-Camera Focus Bracketing (no phone or PC required)**:
  - **Closed-Loop (`A->B Points` / `Here->Far`)**: Reads live lens `FocusDist` and steps evenly in diopter (`1/distance`) space, auto-learning step response and deadzone, preventing in-flight pulse stacking, and settling the lens before releasing the shutter (~`2–3 s` per frame after learning).
  - **Open-Loop `Step`**: Includes `Macro / Still / Land.` presets, `Near>Far`, `Far>Near`, and `0->- ->+` 3-shot orders, plus step-test nudges for lenses or AF adapters that do not report `FocusDist`.
- **Bottom Floating Touch Dock + Native Touch AF Pass-Through**: Upper-left Live-View passes touches 100% through to native Touch AF; large thumb buttons along the bottom provide **`[Set Pt A]` `[Set Pt B]` `[End inf]`** (auto `0.35 s` MF peek in AF mode), 4 one-tap `Here->Far` spans (`25%` / `50%` / `75%` / `To inf`), and step nudges; tap screen or press `MENU` anytime to cancel safely.
- **Tips**: Compatible with Sony native and most motorized E-mount AF lenses (no manual-only lenses). Recommended aperture **`F5.6–F8`** (`A->B` or `75%` with `7–9` frames indoors; `20+` frames at `F1.8`), then stack in Photoshop, Lightroom, or Helicon Focus.

#### 2. `LookPicker.mod` v2.4.0 (Creative Looks & Film Simulations)
- Ships 18 α7C-calibrated JPEG looks + 6-axis pure-RAM live tuning, paired with the upgraded `zvc_fl4.ko` supporting **unlimited `/ZVC/*.bin` hot-swaps** (fixing the legacy 8-swap `-28` limit) and zero-stack Auto HDR/DRO gamma paths.
- When `SD:/ZVC/` already exists, closing the panel after an effective change appends an 11-column row to `SD:/ZVC/LOOK_LOG.TSV` (zero writes while browsing/tuning, 64 KiB auto-rotation, never creates `/ZVC/`, fail-silent for EXIF-matching tools).

#### 3. `ScreenCal.mod` v2.3.1 (Hardware LCD Color Calibration)
- Fixed column-major (`M^T`) VPH 3×3 matrix packing to eliminate green/magenta shifts during saturation tuning and pinkish white walls. All presets use subtractive white balance; cold-boot default is **`01 sRGB Std`** (flat 1-D LUT, zero shadow crush), alongside `02 sRGB Soft`, `03 Natural`, `04 Outdoor`, `00 Stock`, `Compare`, and `Reset`.
- `[Tune]` offers `Warmth / Tint / Saturation` (`-10..+10`) and `Contrast` (`-8..+8`); the 3rd **`[RGB]`** tab adds `Red / Green / Blue` (`-15..+15`) and `Luma` (`-10..+10`). **Never alters `Backup.bin` or captured JPG/RAW files**; rear LCD only by default with automatic stock EVF restoration.

#### 4. `AspectCrop.mod` v1.2 (Framing Masks & Lossless Cropping)
- 9 custom framing ratios: `17:6`, `65:24` (XPan, default), `2.39:1`, `2.35:1`, `21:9`, `7:6`, `5:4`, `4:5`, `9:16`, with 4 dimming styles, 3 guides (`None / Frame / Rule of Thirds`), and 2 view areas; suppresses Sony's native grid line in RAM only, auto-hides in Menu/Fn/Playback, and adapts between EVF and LCD.
- **Usage note**: Masks need no special folder. **Create `SD:/CROP/` before using `Crop Last` or `Auto Crop JPEG`.** Outputs lossless frequency-domain MCU crops to `SD:/CROP/` with updated EXIF dimensions (leaves `DCIM/`, `.ARW`, and `AVF_INFO` untouched; view crops via card reader).
- **Why cropping takes several to ~15 seconds (not frozen)**: Software lossless MCU bitstream re-packing deliberately throttles itself to ~`8 ms` CPU slices per UI frame so Live-View stays smooth and watchdog-safe. Watch the top-left percentage badge (use a U3/V30+ card and disable `Auto Crop JPEG` during bursts).

#### 5. `ShutterSound.mod` v2.3 (Custom Electronic Shutter Sounds)
- Choose `Stock`, `Mech Click`, `Soft Tap`, or any `.bin` in `SD:/SOUNDS/`. Offers 4 pitch-preserving volume levels (`25/50/75/100%`) and `25–300 ms` debounce interval. Includes the zero-upload offline English Sound Studio (`a7c_sound_studio_en.html`; Chinese `a7c_sound_studio.html`) to convert MP3/WAV/M4A/OGG/FLAC into Sony 24 kHz SDS ADPCM `.bin`.

#### 6. `MenuTouchFull.mod` v3.5.4 & `RearLcd60fps.mod` v2.2
- **`MenuTouchFull.mod`**: Live model value sync across tabs/swipes/page dots (incl. Tab 1 Page 4 & empty My Menu), 1,500+ draggable popups, `Fn` 12-grid right-column fix, left-side vertical lists, and safe 2-tap confirm dialogs (yields cleanly when overlay rails are active).
- **`RearLcd60fps.mod`**: Unlocks true **59.94 fps (NTSC) / 50.00 fps (PAL)** standby Rear LCD Live-View across High/Standard Display Quality and Battery/External power; instant ON/OFF toggle (slightly higher standby draw while ON).

#### 7. `v1.1.0` Interaction Overhaul (Flip-Out + Touch + Dual Dials)
- **Flip-Out LCD Auto-Dock-Left**: When the rear LCD is flipped out facing backward, `LookPicker`, `AspectCrop`, `ShutterSound`, `ScreenCal`, and `FocusBracket` automatically dock to the **left** for effortless left-thumb reach (`FocusBracket` mirrors Rail, Dock, and badge together). Stowed LCD, 180° selfie, and EVF stay on the right.
- **Continuous Touch**: Zero polling drops, vertical list drag (`LookPicker`, `AspectCrop`), horizontal slider/row drag (`LookPicker`, silent `ShutterSound`, `ScreenCal`), long-press repeat (stops if dragged off), true `drag-cancel`, and bezel-extended hitboxes.
- **Dual-Dial Control**: While `LookPicker` v2.4.0 or `ScreenCal` v2.3.1 is open, both the **Top Dial** and **Rear Wheel** switch looks/presets and tune values — dial events are swallowed so **Aperture/ISO never change accidentally**.

</details>

---

<a id="color-showcase"></a>

## 🎨 Full 18+11 Look Showcase by Brand (Real-Camera SOOC)

All 4 boards below were shot on the same **Sony α7C Mark I (FW `2.00`) at locked exposure** (`1/200s · F1.8 · ISO 400`, zero EXIF/ICC/XMP metadata; **far left = ungraded `Stock` reference, orange badge = built-in 18-look pack, blue badge = bundled 11-look extension `a7c_extra_11.bin`**). Click any board to view full `2400px` resolution (tuning notes in [`docs/COLOR_OPTIMIZATION.md`](docs/COLOR_OPTIMIZATION.md)):

**Sony Creative Looks · Built-in 01–08 (`ST / PT / NT / FL / FL2 / FL3 / IN / SH`)**
![Sony Creative Looks Built-in 01-08](docs/assets/color_compare_01_08_sony.jpg)

**Sony Extension Pack · E01–E06 (`FL2_Warm / FL3_Warm / VV / VV2 / BW / SE`)**
![Sony Extension Pack E01-E06](docs/assets/color_compare_sony_extra.jpg)

**Fujifilm Simulations · Built-in 09–16 (`ClassicChrome / ClassicNeg / NostalgicNeg / Astia / Velvia / ProNegHi / ProNegStd / Provia`)**
![Fujifilm Simulations Built-in 09-16](docs/assets/color_compare_09_16_fuji.jpg)

**Ricoh GR Profiles · Built-in 17–18 + Extension E07–E11 (`GR_Positive / GR_Negative / GR_Vivid / GR_Standard / GR_HardMono / GR_Monotone / GR_SoftMono`)**
![Ricoh GR Profiles Built-in and Extension](docs/assets/color_compare_17_18_ricoh.jpg)

<details>
<summary><strong>🎁 Bundled 11-Look Extension Pack (<code>a7c_extra_11.bin</code>) & Daylight vs Warm <code>FL2 / FL3</code></strong></summary>

Copy `a7c_extra_11.bin` to `SD:/ZVC/`, then open **Look Picker → Packs → Scan → Load**:
- **Indoor Warm-Light Presets**: `FL2_Warm`, `FL3_Warm` — Built-in `FL2 / FL3` are tuned for daylight and neutral WB; under warm indoor tungsten/LED lighting (`< 4700K`), try `FL2_Warm / FL3_Warm` (your camera's WB Kelvin and `A-B / G-M` shift remain active upstream).
- **Extra Sony Looks**: `VV`, `VV2`, `BW`, `SE`
- **Extra Ricoh GR Looks**: `GR_HardMono` (pure neutral high-contrast monochrome), `GR_Monotone`, `GR_SoftMono`, `GR_Vivid`, `GR_Standard`

</details>

---

<a id="quick-start"></a>

## 🚀 Downloads & Quick Start

### Step 1: Pick the Right `v1.1.0` Bundle

| Who It's For | Direct Download | What's Inside |
| --- | --- | --- |
| **Already on `v1.0` / `v1.0.1`**<br>*(No USB needed!)* | 🌍 [`update-only-en.zip`](https://github.com/waisiwei17/sony-a7c-open-plugin/releases/download/v1.1.0/a7c-open-plugin-v1.1.0-update-only-en.zip)<br>🇨🇳 [`update-only-zh.zip`](https://github.com/waisiwei17/sony-a7c-open-plugin/releases/download/v1.1.0/a7c-open-plugin-v1.1.0-update-only-zh.zip) | Extracts straight to `mods/` (**only the 5 new/updated `.mod`s**). Overwrite `SD:/mods/` and **pull battery `>= 30s`**. |
| **Brand-New / `v0.3–v0.5` Upgrade**<br>*(Boot shell + 7 core mods)* | 🌍 [`sd-boot-en.zip`](https://github.com/waisiwei17/sony-a7c-open-plugin/releases/download/v1.1.0/a7c-open-plugin-v1.1.0-sd-boot-en.zip)<br>🇨🇳 [`sd-boot.zip`](https://github.com/waisiwei17/sony-a7c-open-plugin/releases/download/v1.1.0/a7c-open-plugin-v1.1.0-sd-boot.zip) | Full installer bundle: hardened 6-file boot shell (`zvc_fl4.ko` Issue #2 fix) + 7 core `.mod`s + `a7c_extra_11.bin` + offline Sound Studio HTML |
| **Switch Language / All 7 Mods**<br>**or Optional Extras** | 🌍 [`all-mods-en.zip`](https://github.com/waisiwei17/sony-a7c-open-plugin/releases/download/v1.1.0/a7c-open-plugin-v1.1.0-all-mods-en.zip) / 🇨🇳 [`all-mods-zh.zip`](https://github.com/waisiwei17/sony-a7c-open-plugin/releases/download/v1.1.0/a7c-open-plugin-v1.1.0-all-mods-zh.zip)<br>🧩 [`optional-mods.zip`](https://github.com/waisiwei17/sony-a7c-open-plugin/releases/download/v1.1.0/a7c-open-plugin-v1.1.0-optional-mods.zip) | `all-mods-*` has all 7 latest core `.mod`s; `optional-mods` includes `OpenGate32` (EN/ZH) & `SoftSkinMenu` |

### Step 2: Choose Your Setup Method

#### Option 1: AI-Assisted Zero-Mistake Deploy (Recommended)
Extract **`sd-boot-en.zip`** (or `sd-boot.zip`) and send this prompt to your AI coding assistant:

> **"Please read `DEPLOY_FOR_AGENT_EN.md`, confirm which user category matches my camera, and follow every step using `deploy_a7c_sd_boot.py` to safely prepare my SD card, verify my camera, and install/upgrade Sony α7C (FW 2.00) v1.1.0."**

- English Guide: **[`DEPLOY_FOR_AGENT_EN.md`](DEPLOY_FOR_AGENT_EN.md)** ｜ 中文手册: **[`DEPLOY_FOR_AGENT.md`](DEPLOY_FOR_AGENT.md)** ｜ FAQ: **[`docs/UPGRADE_AND_FAQ.md`](docs/UPGRADE_AND_FAQ.md)**

#### Option 2: Manual Install (Windows Interactive Menu / macOS / Linux)
- Extract `sd-boot-en.zip` and double-click **`install_windows.bat`** on Windows: follow **`[1] verify-local → [2] prepare-sd → [3] check-only → [4] install`**, then unplug USB and **pull battery `>= 30s`**.
- Step-by-step guide (two-stage Zadig `libusb-win32`, macOS/Linux CLI, troubleshooting): **[`docs/MANUAL_INSTALL.md`](docs/MANUAL_INSTALL.md)**

#### Option 3: Custom `.cube` LUTs & Sound Studio
- `.cube` → `SD:/ZVC/*.bin`: [`docs/LUT_IMPORT_GUIDE.md`](docs/LUT_IMPORT_GUIDE.md) (uses zero-dependency `a7c_pack_lut_bundle.py`)
- Color tuning notes: [`docs/COLOR_OPTIMIZATION.md`](docs/COLOR_OPTIMIZATION.md)
- Custom shutter sounds: open `a7c_sound_studio_en.html` (or `a7c_sound_studio.html`) locally in any browser — zero uploads.

<details>
<summary><strong>🔄 Expand: Full 5-Scenario Upgrade Matrix, Card Switching & Legacy Pure-RAM</strong></summary>

| Your Current Setup | How to Upgrade |
| --- | --- |
| **0. Existing `v1.0` / `v1.0.1` SD-boot** | **No USB needed!** Download `update-only-en.zip` or `update-only-zh.zip` (or full `all-mods-*.zip`), overwrite `SD:/mods/`, and pull battery `>= 30s`. |
| **0b. Existing `v0.3.x` / `v0.4.0` / `v0.5.x`** | **No uninstall / no Zadig reinstall!** Download `sd-boot-en.zip` (or `sd-boot.zip`), run `--mode prepare-sd` (keeps `/ZVC/` & `/SOUNDS/`), then `--mode install --confirm-install`, then pull battery `>= 30s`. |
| **1. Brand-new user** | Verify **α7C Mark I FW `2.00`**, Bluetooth ON, Airplane Mode OFF, USB = Mass Storage → `prepare-sd` → two-stage Zadig `libusb-win32` (`054C:0D29` & `054C:0336`) → `install --confirm-install` → pull battery `>= 30s`. |
| **2. Legacy pure-RAM (`v0.1.x` / `v0.2.x`)** | No Zadig reinstall! Pull battery `>= 30s` → `prepare-sd` (keeps `/ZVC/`) → `install --confirm-install`. |
| **3. Other third-party persistent mod** | ⚠️ **Uninstall it first and cold-boot to stock 6-tab menus!** The installer blocks unknown preload/boot hooks (exit code `3`). |

- **Switching Cards / Bypass**: Pull and reinsert the battery once to switch cleanly between a plugin card and a stock SD card; drop an empty `A7C_OFF` file in the SD root (or turn Bluetooth OFF) to temporarily boot stock.
- **Legacy Pure-RAM Trial**: `v0.2.2-beta` remains preserved in [`release/beta-stage1-ram/`](release/beta-stage1-ram/) and historical git tags.

</details>

---

<a id="optional-mods"></a>

## 🧩 Optional & Standalone Experimental Mods (Not Bundled by Default)

| Mod | Source / Bundle | Summary | Must-Read Notes |
| --- | --- | --- | --- |
| **`OpenGate32.mod`** | `jerry / @jbera123` (MIT)<br>`optional-mods.zip` (EN & ZH) | 4K 24p NTSC 4000-line 3:2 Open Gate + SAR 27:32 + `tkhd` 3840×2560 | **4K 24p NTSC ONLY**; toggle in **Full-Frame photo Live-View**. If powered off while ON, do **not** hit Record — switch to FF photo and click once (`OFF(130)` restores stock). See [`README`](experimental/open_gate_fw200/README.md). |
| **`SoftSkinMenu.mod`** | `@reproducepark` (PR #5)<br>`optional-mods.zip` (`288 B`) | Unlocks hidden Soft Skin Effect at Camera Settings 1 (14/14), still JPEGs only | Exit and reopen `MENU` once after enabling; **set Soft Skin back to `Off` before removing this mod**. See [`README`](experimental/soft_skin_menu_fw200/README.md). |
| **[`NativeT.mod`](experimental/remote_transfer_fw200/NativeT.mod)** | `@reproducepark` (PR #12)<br>Standalone (outside ZIPs) | Control camera & read SD files in one USB session (`CrSdkControlMode_RemoteTransfer`) | Back up card first; starts **OFF** and saves to its own file; open/close `MENU` once after cold boot before USB; unplug USB before toggling. See [`README`](experimental/remote_transfer_fw200/README.md#setup-and-removal). |

---

<a id="community-fw203"></a>

## 🌐 Community Ecosystem & Firmware Ports

> The projects below are independently maintained under **PolyForm Noncommercial 1.0.0** (noncommercial, attribution preserved). Please open questions or bug reports in their respective repositories.

- **🔧 Firmware Port: [Sony α7C FW `2.03` Community Adapter](https://github.com/yyffqq261020-yu/sony-a7c-fw203-adapter)** (`@yyffqq261020-yu`)
  Targets **α7C Mark I + Stock FW `Ver. 2.03` ONLY**. **`Ver. 2.00` and `Ver. 2.03` files are NOT interchangeable — never mix them!** This main repo has not hardware-verified the `Ver. 2.03` port; read its validation notes, `KNOWN_ISSUES.md`, and verify SHA-256 before installing.
- **📱 Companion App: [CardPick](https://github.com/niubima948-ctrl/CardPick)** (`@niubima948-ctrl`)
  Native Android card-reader culling & SD plugin manager for Sony α7C photographers: fast photo import, `AspectCrop` preview, `LOOK_LOG.TSV` integration, SHA-256 verified plugin updates with backup/rollback, and mobile LUT pack management.

---

<details>
<summary><strong>📁 Expand: Repository Layout</strong></summary>

```text
.
├── README.md                    # Chinese homepage (default)
├── README_EN.md                 # English homepage (this file)
├── DEPLOY_FOR_AGENT.md          # AI Agent deploy guide (Chinese)
├── DEPLOY_FOR_AGENT_EN.md       # AI Agent deploy guide (English)
├── LICENSE / NOTICE             # PolyForm NC 1.0.0 & attribution notice
├── THIRD_PARTY_NOTICES.md       # Upstream acknowledgements & licenses
├── docs/
│   ├── COLOR_OPTIMIZATION.md    # Color tuning overview & DIY tips
│   ├── LUT_IMPORT_GUIDE.md      # .cube -> .bin packing & /ZVC/ guide
│   ├── MANUAL_INSTALL.md        # Manual install (Win / macOS / Linux)
│   ├── UPGRADE_AND_FAQ.md       # Upgrade matrix & FAQ
│   └── assets/                  # Hero SVGs & 4 EXIF-free look boards
├── experimental/
│   ├── open_gate_fw200/         # OpenGate32.mod (EN/ZH + bilingual docs)
│   ├── remote_transfer_fw200/   # NativeT.mod (standalone experiment)
│   └── soft_skin_menu_fw200/    # SoftSkinMenu.mod (PR #5)
└── release/
    ├── v0.3-sd-boot/            # Main: v1.1.0 shell + 7 core (EN & ZH)
    │   ├── deploy_a7c_sd_boot.py / install_windows.bat
    │   ├── a7c_pack_lut_bundle.py
    │   ├── a7c_sound_studio.html / a7c_sound_studio_en.html
    │   ├── MANIFEST.sha256      # Locked SHA-256 for 21 payloads
    │   ├── payloads/boot_shell/ # 6-file boot shell (73,392 B)
    │   ├── sd_card_files/       # 7 ZH core .mod + a7c_extra_11.bin
    │   └── sd_card_files_en/    # 7 EN core .mod
    └── beta-stage1-ram/         # Legacy pure-RAM trial (v0.2.2-beta)
```

</details>

---

## 🙏 Acknowledgements & Legal Notice

Built with gratitude to the Sony BIONZ X open-source community and contributors:
- **`@yj455211`** & **[`zxc8023xiao-cell/a7c-look-focus-dualexp`](https://github.com/zxc8023xiao-cell/a7c-look-focus-dualexp)** — `FocusBracket.mod` protocol verification & closed-loop `FocusDist` approach
- **`jerry` ([@jbera123](https://github.com/jbera123))** — upgraded MIT `zvc_fl4.ko` (Issue #2 fix & zero-stack HDR gamma) and `OpenGate32.mod`
- **[@reproducepark](https://github.com/reproducepark)** — `SoftSkinMenu.mod` (PR #5), English UI & offline English Sound Studio (PR #13), and `NativeT.mod` (PR #12)
- **[@niubima948-ctrl](https://github.com/niubima948-ctrl)** — companion Android app **[CardPick](https://github.com/niubima948-ctrl/CardPick)**
- **[@yyffqq261020-yu](https://github.com/yyffqq261020-yu)** — independently maintained **[FW `2.03` community port](https://github.com/yyffqq261020-yu/sony-a7c-fw203-adapter)**

Thanks also to every upstream foundation repo listed in [`THIRD_PARTY_NOTICES.md`](THIRD_PARTY_NOTICES.md) (`ivica00/bionz-x-research`, `harrisonzhenghanyu-web/a7c-look-picker`, `dino2048/ZV-E10-Custom-LUT`, `dino2048/zv-e10-toolkit`, `ma1co/Sony-PMCA-RE`, `nolan2628/ZVE10-Plugin`, `PCIEARIA/A6400-Extra-Menu`, `AlphaPrism-dev/prism-mods`, `751K/sony-look-bridge`, `abpy/FujifilmCameraProfiles`, etc.).

> **Legal Notice**: Free for personal photography and research under [`LICENSE`](LICENSE) (PolyForm Noncommercial 1.0.0) and [`NOTICE`](NOTICE). Commercial resale, paid installation, bundling, or stripping attribution is strictly prohibited. `FocusBracket.mod`, `OpenGate32.mod`, `RearLcd60fps.mod`, and `zvc_fl4.ko` are **MIT License**. Sony / α7C / ILCE-7C are trademarks of Sony Corporation; this independent community project is not affiliated with Sony.

---

<a id="community-group"></a>

## 💬 Bug Reports & Discussion Group

- **GitHub Issues (Recommended)**: [Open an Issue](https://github.com/waisiwei17/sony-a7c-open-plugin/issues) (please include firmware version, deployment stage, and symptoms/logs)
- **WeChat Discussion Group (Group 1 is full — please join Group 2)**:

<p align="center"><strong><code>a7c-open-plugin (2)</code></strong><br><img src="docs/assets/wechat_group_2_qr.jpg" width="220" alt="WeChat Group a7c-open-plugin (2)"></p>

<p align="center"><sub>Current QR code valid until <strong>01/01</strong>. If expired or full, please leave a message in GitHub Issues for an updated invite.</sub></p>
