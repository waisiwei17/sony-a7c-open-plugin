# Playback AF for the original α7C

`PlaybackAF.mod` draws four corners around the focus position
recorded in an original JPG or ARW. It runs on the built-in LCD during
single-photo playback on **ILCE-7C firmware 2.00** (`39119_05.2021111501`)
with the [v1.1.0+ SD loader](../../README_EN.md#quick-start).
It starts **OFF**. The camera buttons are sufficient. You can build and use
Playback AF without [Gallery Touch (PR #20)](https://github.com/waisiwei17/sony-a7c-open-plugin/pull/20).
See [credits and redistribution](#credits-and-redistribution) before sharing the file.

**R4** keeps the marker visible in MR 1/2/3 and with the exposure
compensation dial away from zero. It also pins the worker to CPU 0 to
reduce the risk of a freeze when switching OFF. R4 has been tested
offline only. The [camera results](#r3-camera-results) apply to R3.
Read the setup notes and limitations before downloading the module at the
bottom of this page.

| Green, upper left | Yellow, lower right |
| --- | --- |
| ![Green corners at the upper left of a test chart](green.png) | ![Yellow corners near the lower right of a test chart](yellow.png) |

Both examples are from the FW 2.00 emulator using synthetic photos. The
lower-right marker leaves space for Sony's on-screen text.

## Setup and removal

1. Check the model, firmware and existing **Mods** tab. Back up the card.
   Disconnect USB, turn the camera off, wait for the access lamp to go out
   and remove the battery for at least 30 seconds.
2. Use a card reader to add only `PlaybackAF.mod` at
   `SD:/mods/PlaybackAF.mod`. If upgrading, save the previous file on your PC
   and replace it. Keep only one copy on the card. Keep the existing loader.
   Eject the card safely, insert it, reinstall the battery and power on.
3. Open **Mods → Playback AF → Mod Status → ON**. Choose **Frame color**
   (Green or Yellow). For live rotation, set the camera's **Playback →
   Display Rotation → Auto** and the module's **Rotation → Follow Camera**.
   Select **`< Back`** with the center button, then press MENU from Mods.
4. Press playback and use DISP to show a single full-size photo. Try two
   landscape shots taken with a small focus spot in different places.
   The marker should move between shots and disappear in zoom, the index,
   histogram view, menus and shooting mode.
5. To stop, set **Mod Status → OFF**. To remove it, repeat the shutdown
   procedure and take only `PlaybackAF.mod` off the card. An empty file
   named `A7C_OFF` at the card root temporarily disables all mods.

**File Format in the emulator.** After closing the submenu directly with
MENU and switching to S mode, selecting RAW sometimes left JPEG selected.
This also occurred with Gallery Touch alone. Returning via **`< Back`**
first worked in the emulator. Check the displayed format before shooting
and reopen the menu if necessary. This behavior is unconfirmed on hardware.

## Rotation

| Playback AF → Rotation | Behavior |
| --- | --- |
| **Follow Camera** (default) | Combines recorded orientation with the angle requested by Sony's single-photo view. The same photo can move between landscape and portrait without another card read. |
| **Unrotated** | Keeps the raw file axes. Use this with Sony's **Display Rotation → Off**. |
| **Use EXIF** | Keeps the recorded orientation regardless of body movement. Use this with **Display Rotation → Manual** or to compare against R2. |

The module only reads the playback view. It leaves sensor subscriptions,
image files and Sony settings alone. If the view reports an invalid angle,
Follow Camera hides the marker until the view is valid again.

## R3 camera checks

Use two original photos that show markers in different places. Start with
Playback AF alone. Confirm each marker first, then repeat these steps.

1. Select **Auto** and **Follow Camera**. Use a landscape shot and a portrait
   shot with a distinct off-center subject. Hold the same photo on screen,
   rotate the body in both directions, then return to landscape. Check that
   the corners stay on the same subject and leave no trail. Change photos
   while upright and sideways. Verify that menus still open.
2. Return to shooting, open Fn and press Playback without changing a setting.
   Check both photos. Repeat after closing Fn and half-pressing the shutter.
3. From shooting, turn the dial to Movie and wait for standby. Without
   recording, play the same stills. Check that the marker follows each photo.
   Return to shooting, turn the dial to P and check playback again.
4. Check that zoom, index and live view hide the marker. Switch the module
   OFF and confirm the corners disappear. If needed, restore the previous
   file using the shutdown procedure above.

**Movie to P in the emulator.** Returning to P and entering playback produced
a completely black LCD in both the R2 run and a control run without any
modules. The camera completed this sequence with R3 without freezing.

**Advancing while turned.** In a separate R3 run, arrow keys after a
simulated turn left the photo counter and display angle stuck. The same
thing happened with only the virtual orientation input and no Playback AF.
Continuing to the Movie dial and menu in the R3 run produced a black LCD,
so that run could not confirm deactivation. On the camera, navigation
while turned and opening MENU after returning to landscape both worked.

## 中文速查

仅限初代 α7C（ILCE-7C）固件 **2.00**，需已安装 [v1.1.0 或更高版本的 SD 加载器](../../README.md#quick-start)。
备份卡内文件，断开 USB，关机并等读写灯熄灭，取下电池至少 30 秒。
请先阅读注意事项，再从本页底部下载。用读卡器将 `PlaybackAF.mod` 放入 `SD:/mods/`，保留原有文件。
安全弹出后插卡、装回电池并开机。插件默认关闭，编译和使用均不依赖
[Gallery Touch（PR #20）](https://github.com/waisiwei17/sony-a7c-open-plugin/pull/20)。

R4 修复了 MR 1/2/3 档或曝光补偿拨盘不在零位时对焦框消失的问题。
后台线程仅在 CPU 0 上运行，以降低关闭插件时卡死的风险。R4 仅完成离线测试。
贡献者已在初代 α7C（固件 2.00）上完成 R3 真机测试。转动机身时对焦框始终跟随原来的主体，
竖握切换照片、回正后打开 MENU 均正常，测试期间未出现卡死。
升级时请将旧版备份到电脑，再替换同名文件。用两张对焦位置不同的照片，分别在
打开 Fn 后直接回放、视频档待机时回放、切回 P 档后回放，确认标记跟随照片移动。
在模拟器中，从视频档切回 P 档后进入回放曾出现全黑画面，不加载任何插件时也能复现。
真机使用 R3 从视频档切回 P 档后回放正常。

进入 **Mods → Playback AF → Mod Status → ON**，用 **Frame color** 选择绿色或黄色。
将相机的回放显示旋转设为自动，插件 **Rotation** 选 **Follow Camera**（默认）。
分别用横拍、竖拍的照片，保持单张回放并向两侧转动机身，确认标记跟随原来的主体，
回正后无残影。侧握时检查能否切换照片并打开菜单。相机关闭旋转时可选
**Unrotated**，只按照片记录的方向显示时选 **Use EXIF**。
模拟器中的背景色条不会旋转，标记与主体的对齐情况已在真机上确认。
模拟转动后按方向键时，照片编号和角度有时不再更新，移除 Playback AF 后也能复现。
继续切换至视频档并打开菜单时出现过黑屏。若真机回放无响应，请停止测试。
用中键选 **`< Back`** 返回
Mods 再按 MENU 退出。模拟器中直接按 MENU 退出后切到 S 档，首次选择 RAW 有时
仍显示 JPEG，请在拍摄前核对。此现象尚未在真机上确认。

单张回放原机 JPG 或 ARW 时，四角标记显示相机记录的对焦位置。相机有时会记录
画面中心作为替代值，因此不能仅凭标记判断是否合焦。缺少有效坐标、放大、
索引或直方图界面时不显示。卸载前设为 **OFF**，按上述关机步骤仅移除该文件。

回放对焦框的功能和默认尺寸参考了 [nolan2628/ZVE10-Plugin](https://github.com/nolan2628/ZVE10-Plugin/tree/7214ac9c56267d2d6a95f0b501ff3da73f89c5e0)（GPLv3）。
非商业分享时请使用下方带有 `--with-notices` 的打包命令，保留署名、许可和校验文件。
相机只需 `mods/PlaybackAF.mod`。

## What the marker means

- [The decoder](focus.c) reads the Sony MakerNote **FocusLocation** field
  (`0x2027`). The camera may record the center as a fallback. The marker
  cannot confirm sharpness or eye tracking. A usable **FocusFrameSize**
  (`0x2037`) sets the dimensions, otherwise the corners use a fixed size.
  A missing, zero or out-of-range location produces no marker.
- [The worker](track.c) waits for a stable selection, opens the selected
  DCF file read-only, reads at most 128 KiB and rechecks the selection.
  It retries a failed read at most twice. It makes no changes to photos
  or shooting settings.
- [The renderer](overlay.c) uses two existing 640 × 480 LCD surfaces.
  It skips opaque pixels and restores only unchanged marks that it drew.
  The display can change between checks. EVF, HDMI, edited images, other
  firmware versions and other camera models are unverified.
- The SMOD v2 module registers no loader hooks. [Activation](runtime.c)
  checks three library headers and twelve API fingerprints. If a check
  fails or the worker cannot run on CPU 0, the marker stays hidden even
  if the menu shows ON.

## Verification

### R3 camera results

`@reproducepark` tested the **6,948-byte R3 build** on an original ILCE-7C
running FW 2.00 with the v1.1.0 SD loader. No freezes occurred during these
checks.

- With **Display Rotation → Auto** and **Rotation → Follow Camera**, the
  marker stayed on the same subject as the body turned in either direction.
  Advancing to another photo while turned, returning to landscape and
  opening MENU all worked.
- Playback remained responsive after Fn, a shutter half-press, Movie standby
  and switching back to P. The checks also covered Gallery Touch swipes,
  zoom, index view and returning to a single photo.
- The contributor checked JPG and ARW playback, both marker colors and
  switching the module OFF.

### Offline checks

- R4 adopts the Gallery Touch checks for
  [MR 1/2/3](https://github.com/waisiwei17/sony-a7c-open-plugin/commit/7f420d4ed0245655814513d8cfe518f4dcc5dfc3)
  and [nonzero EV](https://github.com/waisiwei17/sony-a7c-open-plugin/commit/e5b4844a3a836bab29901b1e1c1f0758c4b44d85).
  The ARM tests cover each MR slot with and without exposure compensation,
  reject multiple MR bits and verify that a failed CPU affinity request
  skips polling and sleep while still allowing OFF to join the worker.
- In the FW 2.00 emulator, R3 lost the marker in MR 1 and with the EV dial
  one step above zero. R4 kept it visible in MR 1, 2 and 3 and followed
  two photos with the EV dial one step above and below zero. Four ON/OFF
  cycles each restored the original LCD pixels. The 32 photos on the
  virtual card were unchanged.
- A separate, emulator-only input fixture supplied four body orientations
  to Sony's input service on FW 2.00. The original single-photo view reported
  quarter-turns 0 → 3 → 2 → 1 → 0. R2 stayed at the top left. R3 moved
  through all four expected locations on the same still. The first and last
  LCD captures matched byte for byte. The emulator's color bars stayed fixed,
  so the contributor checked subject alignment on the camera.
- The ARM tests check all eight EXIF directions at all four display angles,
  portrait ARW and JPG selection, a turn during I/O, and restoration of
  both LCD surfaces. The emulator input fixture is absent from the package.
- With only R3 installed and no simulated turns, both stills showed their
  own markers on the Movie dial. Switching OFF restored the original LCD
  pixels. All 32 original photos were unchanged.
- In the R2 emulator checks, the marker followed two photos after opening Fn
  and while the mode dial was set to Movie. The old module hid it in both
  cases. R2 ignores a cached shutter setting and only accepts a recording
  view behind a still when the mode flag and suspended view state agree.
- With [Gallery Touch at 6f60f95](https://github.com/reproducepark/sony-a7c-open-plugin/tree/6f60f95a5f401e36ae440f19e2344114bbf13bb3/experimental/gallery_touch_fw200)
  and Menu Touch Full enabled, swiping after Fn moved the marker. Index,
  zoom and live view hid it. Single-photo playback restored it.
- A separate R2 emulator run with the seven English v1.1.0 modules present
  and only R2 active checked both colors, missing coordinates, histogram
  view and switching OFF. All 32 original photos were unchanged in both runs.
- The packaged ARM decoder was checked against the
  [ExifTool sample JPEG](https://exiftool.org/sample_images.html) and
  [raw.pixls.us](https://raw.pixls.us/) ARW samples 4144 and 4145.
  The included tests generate synthetic metadata locally.

| R4 file | SHA-256 before use |
| --- | --- |
| `PlaybackAF.mod` | `f69f6fe9e40131ab6e81161fc150f52a16191b083eca80cff3320f3267784bf5` |
| `PlaybackAF-ILCE7C-FW200-R4.zip` | `b2945c948f79e8f010b450521a44b275ab47e6d70e58cc20f425516053fac6d1` |
| `PlaybackAF-ILCE7C-FW200-R4-with-notices.zip` | `1d68d7b71164cf7841838fe0f2b23c5a1b58661619416e7541aa4909f8dd513d` |

## Test and rebuild

From this directory, use Python 3.12 with Unicorn 2.1.4 for the packaged
ARM tests. With no firmware files, 34 tests run and the library fingerprint
test is skipped. The second command uses Clang with ASan and UBSan to
check 32,320 combinations of image size, orientation, location and zone.

```sh
python3 -m unittest discover -s tests -v
bash tests/check_bounds.sh
```

For a byte-identical rebuild on Linux, use `arm-linux-gnueabi-gcc` 13.3.0,
binutils 2.42 and the linker script and SMOD v2 packer from the
[Prism loader SDK](https://github.com/AlphaPrism-dev/prism-loader/tree/9db8837e238831e6dcabfca34293832d643fb744).
Point `ALPHAPRISM_MOD_LIBS` at a private directory containing the original
FW 2.00 `libObj.so`, `viewUnified2.so` and `libInfraFsys.so`. The packer
checks their SHA-256 digests. No Sony libraries are distributed here.

```sh
export PRISM_ROOT=/path/to/prism-loader
export ALPHAPRISM_MOD_LIBS=/path/to/ilce-7c-2.00/lib
bash build.sh --test
python3 release.py build/staged
```

The build compares the module and [test manifest](tests/manifest.json)
with the checked-in copies before running all 35 tests. The last command
recreates the single-entry trial ZIP for local comparison with the hashes above.

## Credits and redistribution

Playback AF is a contribution by `@reproducepark` to
[sony-a7c-open-plugin](https://github.com/waisiwei17/sony-a7c-open-plugin).

- **Playback behavior.** Thanks to `@nolan2628` and the contributors to
  [ZVE10-Plugin](https://github.com/nolan2628/ZVE10-Plugin/tree/7214ac9c56267d2d6a95f0b501ff3da73f89c5e0)
  ([GPLv3](https://github.com/nolan2628/ZVE10-Plugin/blob/7214ac9c56267d2d6a95f0b501ff3da73f89c5e0/LICENSE)).
  Playback AF follows their [single-photo focus frame](https://github.com/nolan2628/ZVE10-Plugin/blob/7214ac9c56267d2d6a95f0b501ff3da73f89c5e0/src/zvp_pb_focus.c)
  and [44 × 32 fallback with swapped dimensions for portrait display](https://github.com/nolan2628/ZVE10-Plugin/blob/7214ac9c56267d2d6a95f0b501ff3da73f89c5e0/include/zvp_pb_focus.h#L26-L29).
  The α7C module polls the playback model, reads JPG and ARW headers and
  draws four corners on the existing LCD surfaces.
- **Sony metadata.** Phil Harvey's ExifTool documents
  [FocusLocation](https://github.com/exiftool/exiftool/blob/1d9781837a899e285f3ee4a44929e0bfda5d1abf/lib/Image/ExifTool/Sony.pm#L1555-L1564)
  and [FocusFrameSize](https://github.com/exiftool/exiftool/blob/1d9781837a899e285f3ee4a44929e0bfda5d1abf/lib/Image/ExifTool/Sony.pm#L1738-L1748).
  [Sony.pm](https://github.com/exiftool/exiftool/blob/1d9781837a899e285f3ee4a44929e0bfda5d1abf/lib/Image/ExifTool/Sony.pm#L11972-L11977)
  uses the same terms as Perl. The module contains its own C decoder.
- **Reused α7C code.** [firmware.h](firmware.h) and [playback.c](playback.c)
  adapt the view constants and Fn and Movie playback checks from
  [Gallery Touch at fd9ccbf](https://github.com/reproducepark/sony-a7c-open-plugin/tree/fd9ccbf242cd556138d16186c7a4825ee84169a7/experimental/gallery_touch_fw200).
  The photo layout, geometry, file helpers and
  synthetic Exif generator come from the contributor's Shooting Tools prototype.
- **Build tools.** The external Prism loader SDK provides the linker script
  and SMOD v2 packer under the [MIT License](https://github.com/AlphaPrism-dev/prism-loader/blob/9db8837e238831e6dcabfca34293832d643fb744/LICENSE)
  (copyright 2026 ivica00). The SDK, ExifTool and sample files stay outside the archive.

For noncommercial redistribution, use the following command after the build.

```sh
python3 release.py build/staged --with-notices
```

Share `PlaybackAF-ILCE7C-FW200-R4-with-notices.zip` intact. It includes the
same module, the project's [PolyForm Noncommercial 1.0.0 license](../../LICENSE),
[NOTICE](../../NOTICE), [third-party credits](../../THIRD_PARTY_NOTICES.md)
and a package-specific `MANIFEST.sha256`. Only the module goes on the SD card.

```text
Required Notice: Copyright (c) 2026 Sony a7C (ILCE-7C) Open Plugin Project Contributors (https://github.com/waisiwei17/sony-a7c-open-plugin).
Required Notice: Source repository https://github.com/waisiwei17/sony-a7c-open-plugin MUST be explicitly credited whenever any part of this project (scripts, tools, UI designs, documentation, reverse-engineering findings, or precompiled binaries) is referenced, adapted, or redistributed.
```

## 下载 / Download

仅限初代 ILCE-7C 固件 2.00。请先备份存储卡。插件默认关闭。
Back up the card first. Use only on the original ILCE-7C with FW 2.00.
The module starts OFF.

[**下载 / Download `PlaybackAF.mod`**](PlaybackAF.mod?raw=true) · R4 · 7,004 B
