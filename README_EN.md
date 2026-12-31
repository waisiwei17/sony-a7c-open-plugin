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
| Tiny `72.4 KiB` boot shell; loads the 7th **`Mods`** tab automatically 10–20 s after boot | Zero `/usr` writes; swap `/mods/` and `/ZVC/` packs via card reader; battery pull switches cleanly | All 10 core stable mods + optional `OpenGate32` ship in pure ASCII English and Chinese | **Flip-out LCD auto-left**, continuous drag, **Top/Rear dual dials**, and **true pinch-to-zoom playback** |

### 10 Core Stable Plugins (`v1.2.0` — `198.1 KiB` EN / `198.8 KiB` ZH)

| Plugin File | Version · Menu Name | What It Does | Size |
| --- | --- | --- | --- |
| **`MenuTouchFull.mod`** | `v3.5.4` · `Menu Touch Full` | **Full Native Menu Touch**: live model sync, 1,500+ popups, `Fn` 12-grid, left lists & confirm dialogs | `11.3 KiB` |
| **`LookPicker.mod`** | `v2.4.0` · `Look Picker` | **Creative Looks & Film Sims**: 18 calibrated looks, 6-axis tuning, unlimited `/ZVC/` swaps, `LOOK_LOG.TSV`, dual dials | `63.8 KiB` |
| **`AspectCrop.mod`** | **`v1.3`** · `Aspect Crop` | **Framing Masks & Lossless Crop** (MIT): glass UI, 3-row ratio wheel, tri-state mode, dual dials, faster crop to `SD:/CROP/` | `29.3 KiB` |
| **`FocusBracket.mod`** | `v2.5` · `Focus Bracket` | **In-Camera Focus Bracketing** (MIT): closed-loop `A->B` / `Here->Far` + open-loop `Step`, bottom Dock + Touch AF | `34.5 KiB` |
| **`ScreenCal.mod`** | `v2.3.1` · `Screen Cal` | **Hardware LCD Calibration**: sRGB D65 presets + `[RGB]` 8-axis drag, dual dials, close flush (zero JPG/RAW impact) | `17.5 KiB` |
| **`ShutterSound.mod`** | `v2.3` · `Shutter Sound` | **Custom Electronic Shutter Sounds**: 3 voices + pitch-preserving volume + `/SOUNDS/*.bin` + offline Sound Studio | `14.6 KiB` |
| **[`GalleryTouch.mod`](experimental/gallery_touch_fw200/README.md)** | **🆕 `v1.1.1`** · `Gallery Touch` | Proportional pinch zoom, optional double tap, 9/25 index page/row swipes, **MR 1/2/3 & EV dial** fix (PR #25). Starts **OFF**. | `19.5 KiB` |
| **`HistLevel.mod`** | **🆕 `v1.0`** · `Hist + Level` | **Level + Live Histogram** (MIT): bottom-right 64-bar luminance histogram alongside `DISP = Level` | `4.3 KiB` |
| **`RecTally.mod`** | **🆕 `v1.0`** · `Rec Frame` | **FX3-Style REC Red Border** (MIT): Movie/S&Q/Direct REC border, LCD/EVF adaptive, `AUTO_ON` | `2.4 KiB` |
| **`RearLcd60fps.mod`** | `v2.2` · `Rear LCD 60fps` | **60 fps Rear LCD Live-View** (MIT): true `59.94` (NTSC) / `50.00` (PAL) standby refresh, zero `Backup.bin` writes | `944 B` |

<details>
<summary><strong>📖 Expand: Detailed Plugin Features, Shooting Tips & <code>v1.2.0</code> Highlights</strong></summary>

#### 1. `RecTally.mod` v1.0 (🆕 New in `v1.2.0`, Clean-Room MIT)
- Inspired by Sony FX3 / A7IV REC Emphasis Display: automatically draws a crisp outer red border during active Movie / S&Q / Direct REC recording while keeping all shooting info 100% visible.
- Adapts between LCD and EVF, automatically hides in `Menu` / `Fn` / Playback / Cautions, auto-enables (`AUTO_ON`), and makes zero settings writes or hooks.

#### 2. `HistLevel.mod` v1.0 (🆕 New in `v1.2.0`, Clean-Room MIT)
- Enable **`Level Sync`** in `Mods` to co-display Sony's live 64-bar luminance histogram in the bottom-right corner whenever still-shooting `DISP` is set to the electronic level (~12.5 Hz adaptive scaling).
- Supports both LCD and EVF viewports with 100% Touch AF pass-through; auto-hides in Movie mode, other `DISP` layouts, Menu, Playback, or when any of the 5 interactive overlays is active.

#### 3. `GalleryTouch.mod` v1.1.1 (🆕 Core in `v1.2.0`, by `@reproducepark`, PR #20 / #25 + MR 1/2/3 & EV dial fix)
- Swipe to browse photos or change DISP. Pinch to zoom in proportion to finger spacing, start at the lowest level or keep Sony’s initial magnification. You can still pan with one finger when double tap is off.
- In the 9- or 25-image index, tap or hold a thumbnail. Swipe up for the next page or down for the previous one. Choose `Index swipe → Rows` to move by rows or drag the left sidebar to browse several pages.
- **Starts OFF by default**: enable via **`MENU → Mods → Gallery Touch → Mod Status → ON`**. Full gesture table and notes: [`experimental/gallery_touch_fw200/README.md`](experimental/gallery_touch_fw200/README.md). *(Note: dragging a `ScreenCal` slider over a playback photo may move the photo; pressing any button refreshes the main list if `< Back` temporarily shows 3 rows.)*

#### 4. `AspectCrop.mod` v1.3 (Redesigned & Optimized in `v1.2.0`, Clean-Room MIT)
- **Minimalist Dark-Gray Glass UI + 3-Row Wrapping Ratio Wheel**: Airy translucent layout, unified **`[ Off ] [ Mask ] [ +Crop ]`** tri-state control, rear wheel rolls ratios, top dial adjusts dimming/focused row, EVF D-pad covers all 5 zones (zero Aperture leak), flip-out auto-left docking.
- **Rock-Solid & Faster Auto-Crop (`CardPick` Compatible)**: Auto-resumes crops interrupted by Playback/Menu, queues up to 6 burst shots in DCF order, skips corrupt files, and speeds up lossless MCU cropping (`-42%` ARMv7 instructions, `-73%` 24MP reads, `-50%` SD writes, adaptive idle backoff).
- **Usage note**: Masks need no folder. **Create `SD:/CROP/` before enabling `+Crop`.** Outputs keep `SD:/CROP/<original_name>` (leaves `DCIM/`, `.ARW`, and `AVF_INFO` untouched).

#### 5. `FocusBracket.mod` v2.5 (Clean-Room MIT)
- Dual-mode **Closed-Loop** (`A->B` / `Here->Far` diopter stepping with `FocusDist` learning & pre-shutter settle) and **Open-Loop** (`Step` presets for non-reporting lenses/adapters), with a thumb-friendly Bottom Dock and 100% native Touch AF pass-through.

#### 6. `LookPicker.mod` v2.4.0 (+ Optional `zvc_fl4.ko` EVF Fix)
- Ships 18 α7C-calibrated JPEG looks + 6-axis pure-RAM tuning, unlimited `/ZVC/*.bin` hot-swaps, and fail-silent `SD:/ZVC/LOOK_LOG.TSV` logging.
- **Optional boot-shell fix (`zvc_fl4.ko` `17,240 B`)**: Switches Live-View 3D-LUT grid updates to one-shot writes, eliminating EVF horizontal flickering lines under high-contrast/high-strength looks. Existing `v1.0`/`v1.1.0` users only need to run a USB `sd-boot` refresh **on demand** if they want this fix.

#### 7. `ScreenCal.mod` v2.3.1, `ShutterSound.mod` v2.3, `MenuTouchFull.mod` v3.5.4 & `RearLcd60fps.mod` v2.2
- **`ScreenCal.mod`**: sRGB D65 default `01 sRGB Std`, `[Tune]`/`[RGB]` 8-axis drag, dual dials, zero JPG/RAW/Backup.bin impact.
- **`ShutterSound.mod`**: 3 built-in voices + `SD:/SOUNDS/*.bin` + 4 pitch-preserving volume levels + silent row drag + offline `a7c_sound_studio_en.html` / `a7c_sound_studio.html`.
- **`MenuTouchFull.mod`**: Live model sync across all tabs, 1,500+ draggable popups, `Fn` 12-grid, left lists, and 2-tap confirm dialogs.
- **`RearLcd60fps.mod`**: Instant true `59.94` (NTSC) / `50.00` (PAL) fps standby rear LCD live-view toggle.

</details>

---

<a id="color-showcase"></a>

## 🎨 Full 18+11 Look Showcase by Brand (Real-Camera SOOC)

All 4 boards below were shot on the same **Sony α7C Mark I (FW `2.00`) at locked exposure** (`1/200s · F1.8 · ISO 400`, zero EXIF/ICC/XMP metadata; **far left = ungraded `Stock` reference, orange badge = built-in 18-look pack, blue badge = bundled 11-look extension `a7c_extra_11.bin`**). Click any board to view full `2400px` resolution (tuning notes in [`docs/COLOR_OPTIMIZATION.md`](docs/COLOR_OPTIMIZATION.md)):

**Sony Creative Looks · Built-in 01–08 (`ST / PT / NT / FL / FL2 / FL3 / IN / SH`)**
![Sony Creative Looks Built-in 01-08](docs/assets/look_board_sony_builtin.jpg)

**Sony Extension Pack · E01–E06 (`FL2_Warm / FL3_Warm / VV / VV2 / BW / SE`)**
![Sony Extension Pack E01-E06](docs/assets/look_board_sony_extra.jpg)

**Fujifilm Simulations · Built-in 09–16 (`ClassicChrome / ClassicNeg / NostalgicNeg / Astia / Velvia / ProNegHi / ProNegStd / Provia`)**
![Fujifilm Simulations Built-in 09-16](docs/assets/look_board_fuji_builtin.jpg)

**Ricoh GR Profiles · Built-in 17–18 + Extension E07–E11 (`GR_Positive / GR_Negative / GR_Vivid / GR_Standard / GR_HardMono / GR_Monotone / GR_SoftMono`)**
![Ricoh GR Profiles Built-in and Extension](docs/assets/look_board_ricoh_gr.jpg)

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

### Step 1: Pick the Right `v1.2.0` Bundle

| Who It's For | Direct Download | What's Inside |
| --- | --- | --- |
| **Already on `v1.0` / `v1.1.0`**<br>*(Mod update only — no USB!)* | 🌍 [`update-only-en.zip`](https://github.com/waisiwei17/sony-a7c-open-plugin/releases/download/v1.2.0/a7c-open-plugin-v1.2.0-update-only-en.zip)<br>🇨🇳 [`update-only-zh.zip`](https://github.com/waisiwei17/sony-a7c-open-plugin/releases/download/v1.2.0/a7c-open-plugin-v1.2.0-update-only-zh.zip) | Extracts straight to `mods/` (**only the 4 new/updated `.mod`s**). Overwrite `SD:/mods/` and **pull battery `>= 30s`**. |
| **Brand-New / `v0.3–v0.5` Upgrade**<br>**or Optional EVF Line Fix** | 🌍 [`sd-boot-en.zip`](https://github.com/waisiwei17/sony-a7c-open-plugin/releases/download/v1.2.0/a7c-open-plugin-v1.2.0-sd-boot-en.zip)<br>🇨🇳 [`sd-boot.zip`](https://github.com/waisiwei17/sony-a7c-open-plugin/releases/download/v1.2.0/a7c-open-plugin-v1.2.0-sd-boot.zip) | Full installer bundle: updated 6-file boot shell (`74,148 B`, incl. `zvc_fl4.ko` EVF fix) + 10 core `.mod`s + `a7c_extra_11.bin` + offline Sound Studio HTML |
| **Switch Language / All 10 Core Mods** | 🌍 [`all-mods-en.zip`](https://github.com/waisiwei17/sony-a7c-open-plugin/releases/download/v1.2.0/a7c-open-plugin-v1.2.0-all-mods-en.zip)<br>🇨🇳 [`all-mods-zh.zip`](https://github.com/waisiwei17/sony-a7c-open-plugin/releases/download/v1.2.0/a7c-open-plugin-v1.2.0-all-mods-zh.zip) | Extracts straight to `mods/` with all 10 latest core `.mod`s. *(For experimental mods, see [Optional Mods](#optional-mods) below — read the notice guide first.)* |

> [!TIP]
> **Optional boot-shell update for `v1.0` / `v1.1.0` users**: Only `zvc_fl4.ko` changed in the boot shell (fixing EVF horizontal flickering lines under high-contrast looks). Existing users do **not** have to reconnect USB — use `update-only-en.zip` for the 4 mod upgrades, and run `sd-boot-en.zip` `--mode install` once only if you want the EVF fix.

### Step 2: Choose Your Setup Method

#### Option 1: AI-Assisted Zero-Mistake Deploy (Recommended)
Extract **`sd-boot-en.zip`** (or `sd-boot.zip`) and send this prompt to your AI coding assistant:

> **"Please read `DEPLOY_FOR_AGENT_EN.md`, confirm which user category matches my camera, and follow every step using `deploy_a7c_sd_boot.py` to safely prepare my SD card, verify my camera, and install/upgrade Sony α7C (FW 2.00) v1.2.0."**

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
| **0. Existing `v1.0` / `v1.1.0` SD-boot** | **Mod update only (no USB)**: download `update-only-en.zip` or `update-only-zh.zip` (or full `all-mods-*.zip`), overwrite `SD:/mods/`, pull battery `>= 30s`. **Optional EVF line fix**: run `sd-boot-en.zip` `--mode prepare-sd` + `--mode install --confirm-install`. |
| **0b. Existing `v0.3.x` / `v0.4.0` / `v0.5.x`** | **No uninstall / no Zadig reinstall!** Download `sd-boot-en.zip` (or `sd-boot.zip`), run `--mode prepare-sd` (keeps `/ZVC/` & `/SOUNDS/`), then `--mode install --confirm-install`, then pull battery `>= 30s`. |
| **1. Brand-new user** | Verify **α7C Mark I FW `2.00`**, Bluetooth ON, Airplane Mode OFF, USB = Mass Storage → `prepare-sd` → two-stage Zadig `libusb-win32` (`054C:0D29` & `054C:0336`) → `install --confirm-install` → pull battery `>= 30s`. |
| **2. Legacy pure-RAM (`v0.1.x` / `v0.2.x`)** | No Zadig reinstall! Pull battery `>= 30s` → `prepare-sd` (keeps `/ZVC/`) → `install --confirm-install`. |
| **3. Other third-party persistent mod** | ⚠️ **Uninstall it first and cold-boot to stock 6-tab menus!** The installer blocks unknown preload/boot hooks (exit code `3`). |

- **Switching Cards / Bypass**: Pull and reinsert the battery once to switch cleanly between a plugin card and a stock SD card; drop an empty `A7C_OFF` file in the SD root (or turn Bluetooth OFF) to temporarily boot stock.
- **Legacy Pure-RAM Trial**: `v0.2.2-beta` remains preserved in [`release/beta-stage1-ram/`](release/beta-stage1-ram/) and historical git tags.

</details>

---

<a id="optional-mods"></a>

## 🧩 Optional & Experimental Mods (Not Bundled · Read Notice Guide First)

> [!NOTE]
> The mods below require specific shooting-mode discipline or carry card/persistent-setting caveats, so they are **not included in default ZIPs and are not direct-linked from the homepage**. Open each mod's guide first, read all warnings, and download from the **bottom of that page**.

| Mod | Source / License | Summary | Guide & Download |
| --- | --- | --- | --- |
| **`OpenGate32.mod`** | `jerry / @jbera123` (MIT) | 4K 24p NTSC 4000-line 3:2 Open Gate + SAR 27:32 + `tkhd` 3840×2560 | [**Read Notice Guide → Download at Bottom**](experimental/open_gate_fw200/README.md) |
| **`SoftSkinMenu.mod`** | `@reproducepark` (PR #5) | Unlocks hidden Soft Skin Effect at Camera Settings 1 (14/14); set back to `Off` before removing | [**Read Notice Guide → Download at Bottom**](experimental/soft_skin_menu_fw200/README.md) |
| **`NativeT.mod`** | `@reproducepark` (PR #12) | Control camera & read SD files in one USB session (`CrSdkControlMode_RemoteTransfer`) | [**Read Notice Guide → Download at Bottom**](experimental/remote_transfer_fw200/README.md) |
| **`MiShare.mod`** | `@loochard` (**GPL-2.0-only**) | Original JPEG transfer to Xiaomi phones (same-Wi-Fi mDNS + NFC WSC tap-to-hotspot without Sony app, no Mi account) | [**Read Notice Guide → Download at Bottom**](experimental/mishare_fw200/README.md) |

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
│   ├── gallery_touch_fw200/     # GalleryTouch.mod (v1.1.1, PR #20 / #25 + MR 1/2/3 & EV dial, default core in v1.2.0)
│   ├── mishare_fw200/           # MiShare.mod (Xiaomi MiShare transfer + NFC WSC hotspot, GPL-2.0-only)
│   ├── open_gate_fw200/         # OpenGate32.mod (notice guide + bottom download)
│   ├── remote_transfer_fw200/   # NativeT.mod (notice guide + bottom download)
│   └── soft_skin_menu_fw200/    # SoftSkinMenu.mod (notice guide + bottom download)
└── release/
    ├── v0.3-sd-boot/            # Main: v1.2.0 shell + 10 core (EN & ZH)
    │   ├── deploy_a7c_sd_boot.py / install_windows.bat
    │   ├── a7c_pack_lut_bundle.py
    │   ├── a7c_sound_studio.html / a7c_sound_studio_en.html
    │   ├── MANIFEST.sha256      # Locked SHA-256 for 27 payloads
    │   ├── payloads/boot_shell/ # 6-file boot shell (74,148 B)
    │   ├── sd_card_files/       # 10 ZH core .mod + a7c_extra_11.bin
    │   └── sd_card_files_en/    # 10 EN core .mod
    └── beta-stage1-ram/         # Legacy pure-RAM trial (v0.2.2-beta)
```

</details>

---

## 🙏 Acknowledgements & Legal Notice

Built with gratitude to the Sony BIONZ X open-source community and contributors:
- **[@reproducepark](https://github.com/reproducepark)** — `GalleryTouch.mod` (v1.1.1, PR #20 / #25 + MR 1/2/3 & EV dial), `SoftSkinMenu.mod` (PR #5), English UI & offline English Sound Studio (PR #13), and `NativeT.mod` (PR #12)
- **`@yj455211`** & **[`zxc8023xiao-cell/a7c-look-focus-dualexp`](https://github.com/zxc8023xiao-cell/a7c-look-focus-dualexp)** — `FocusBracket.mod` protocol verification & closed-loop `FocusDist` approach
- **`jerry` ([@jbera123](https://github.com/jbera123))** — upgraded MIT `zvc_fl4.ko` (Issue #2 fix & zero-stack HDR gamma) and `OpenGate32.mod`
- **[@niubima948-ctrl](https://github.com/niubima948-ctrl)** — companion Android app **[CardPick](https://github.com/niubima948-ctrl/CardPick)**
- **[@yyffqq261020-yu](https://github.com/yyffqq261020-yu)** — independently maintained **[FW `2.03` community port](https://github.com/yyffqq261020-yu/sony-a7c-fw203-adapter)**

Thanks also to every upstream foundation repo listed in [`THIRD_PARTY_NOTICES.md`](THIRD_PARTY_NOTICES.md) (`ivica00/bionz-x-research`, `harrisonzhenghanyu-web/a7c-look-picker`, `dino2048/ZV-E10-Custom-LUT`, `dino2048/zv-e10-toolkit`, `ma1co/Sony-PMCA-RE`, `nolan2628/ZVE10-Plugin`, `PCIEARIA/A6400-Extra-Menu`, `AlphaPrism-dev/prism-mods`, `751K/sony-look-bridge`, `abpy/FujifilmCameraProfiles`, etc.).

> **Legal Notice**: Free for personal photography and research under [`LICENSE`](LICENSE) (PolyForm Noncommercial 1.0.0) and [`NOTICE`](NOTICE). Commercial resale, paid installation, bundling, or stripping attribution is strictly prohibited. `RecTally.mod`, `HistLevel.mod`, `AspectCrop.mod`, `FocusBracket.mod`, `OpenGate32.mod`, `RearLcd60fps.mod`, and `zvc_fl4.ko` are **MIT License**. `experimental/mishare_fw200/` (`MiShare.mod`) is **GPL-2.0-only** under its own `LICENSE` and `NOTICE`. Sony / α7C / ILCE-7C are trademarks of Sony Corporation; this independent community project is not affiliated with Sony.

---

<a id="community-group"></a>

## 💬 Bug Reports & Discussion Group

- **GitHub Issues (Recommended)**: [Open an Issue](https://github.com/waisiwei17/sony-a7c-open-plugin/issues) (please include firmware version, deployment stage, and symptoms/logs)
- **WeChat Discussion Group (Group 1 is full — please join Group 2)**:

<p align="center"><strong><code>a7c-open-plugin (2)</code></strong><br><img src="docs/assets/wechat_group_2_qr.jpg" width="220" alt="WeChat Group a7c-open-plugin (2)"></p>

<p align="center"><sub>Current QR code valid until <strong>01/01</strong>. If expired or full, please leave a message in GitHub Issues for an updated invite.</sub></p>
