# MiShare (`MiShare.mod`) for α7C FW 2.00

Optional community experimental mod by [`@loochard`](https://github.com/loochard) for the
original Sony α7C (`ILCE-7C`) with stock firmware **2.00** (`39119_05.2021111501`) and this
project's SD-card `mods/` loader. It transfers the full-resolution original JPEG you are
reviewing directly to a **Xiaomi / Redmi** phone using the **Mi Share (小米互传 / Lyra)**
public "Everyone" protocol — no Mi account, no PC, and no custom phone app required.

A single menu switch (**`A7C MiShare`**) integrates **both** network join paths in one `.mod`:

1. **NFC tap → straight to camera hotspot (no Sony app, no shared router Wi-Fi):** while the
   mod is ON, a RAM-only GOT hook on `create_ndef_data` inside `libInfraNfc.so` rewrites the
   camera's NFC NDEF message into a standard **WFA WSC** (`application/vnd.wfa.wsc`) credential
   record carrying the live hotspot SSID and the freshly decrypted passphrase. On Xiaomi
   HyperOS / MIUI, the system NFC service parses WSC tokens **before** AAR app links, so the
   phone joins the camera's `DIRECT-` hotspot via the native Android Wi-Fi prompt instead of
   launching Sony Imaging Edge.
2. **Same Wi-Fi via mDNS:** when the camera and phone are already on the same Wi-Fi LAN, it
   finds the phone over mDNS and sends directly (same flow as A7C MiShare v1.0.1).

The Lyra file-transfer state machine (`mDNS → KCP → P-256 ECDH / HKDF → AES-GCM → multi-lane
TCP`) is a C port of the public "Everyone" mode flow from GPL-2.0 `nekodrop` (`public.rs`).

> **中文速览（必读）**：仅限 **ILCE-7C 原厂固件 FW `2.00`**（NFC 部分偏移硬编码对应 27,216 字节的
> `libInfraNfc.so`）。本模块为**实验性可选插件**，不打进默认 ZIP；请读完所有注意事项后滑到**本页最底部**下载。
> 放入 `SD:/mods/MiShare.mod` 冷启动后默认 **`OFF`**，到 **`MENU → Mods → A7C MiShare`** 设为 `ON`。
> 想走「碰 NFC 直连相机热点发图」：**相机端必须先打开「使用智能手机控制」并开启「始终连接」**（漏开会连不上或放一会儿就断），
> 手机保持**亮屏解锁**去碰 NFC，在弹出的**系统 Wi-Fi 连接确认**里点「连接」（免掉的是索尼 App，系统自己的确认弹窗仍需点一下），
> 提示「无法访问互联网」时选**保持连接**。最后在小米互传设置里开启 **「所有人（10 分钟）」**，到相机回放页选中照片**长按 OK** → 「发送到手机」，
> 原图保存在手机 `内部存储/Download/MiShare`。仅保证小米手机（已在小米 15 Ultra HyperOS 实测）；其他互传联盟品牌不保证能收发 Lyra。

## Compatibility

| Item | Supported / Verified | Notes |
| --- | --- | --- |
| Camera body & firmware | **ILCE-7C (α7C Mark I) FW 2.00 only** | `libInfraNfc.so` GOT/code offsets and `Fsys_Open`/UI offsets are FW 2.00 specific. Do **not** load on FW 2.03. |
| Xiaomi / Redmi phones (HyperOS / MIUI) | **Verified** | Tested on Xiaomi 15 Ultra (HyperOS) with phone on the camera hotspot. |
| Other Wi-Fi Alliance NFC Android phones (OPPO / vivo / OnePlus / realme / Samsung, etc.) | WSC NFC join **likely**, MiShare transfer **unverified / not guaranteed** | NFC WSC is a Wi-Fi standard and handled by the phone's native NFC service. File transfer here speaks Xiaomi's Lyra service (`com.miui.mishare.connectivity:miLyraShareTransfer`), **not** the cross-brand MTA (互传联盟) BLE→P2P stack, so other brands may join the hotspot yet fail discovery or handshake. |
| Huawei / HarmonyOS, iPhone | **Not supported** | iOS does not natively act on NFC WSC tokens for Wi-Fi joining, and iPhone–Xiaomi transfer uses a separate app/LAN flow. |

## Required camera settings (for NFC direct-hotspot mode)

1. Enable **「使用智能手机控制」 (Control with Smartphone)** on the camera.
2. Enable **「始终连接」 (Always Connected)** in its settings. Without Always Connected,
   Sony's Wi-Fi connection manager may shut wireless down when idle, so the hotspot disappears
   before or shortly after an NFC tap.
3. Turn camera **NFC ON** and switch the `A7C MiShare` mod item to **ON** under `MENU → Mods`.
   - If you change camera Wi-Fi / Smartphone Control / NFC settings afterwards, toggle the mod
     OFF → ON once so hooks and interface IP selection start cleanly.

## Phone-side flow and native system limits

- Keep the phone **screen on and unlocked** before tapping NFC. HyperOS blocks NFC tag
  dispatch on the lock screen.
- Android/HyperOS shows its own **one-tap Wi-Fi connection confirmation** (dialog or notification)
  for NFC WSC tokens. This mod bypasses **Sony's app and password entry**, not Android's security
  confirmation dialog — expect to tap **「连接 / Connect」** once on the phone.
- When prompted that the `DIRECT-` network has no internet access, choose **保持连接 / Keep Wi-Fi Connection**.
- Turn on Mi Share visibility **「所有人（10 分钟）」 (Everyone — 10 minutes)**. It expires after
  10 minutes; reopen the Mi Share setting page to refresh it during longer shooting sessions.
- On the camera, go to **Playback**, select a photo, and **long-press OK**, then tap **「发送到手机 / Send」**.
  Received files are saved on the phone under **`Download/MiShare`**.

## Warnings, safety model, and side effects

> [!WARNING]
> - **Back up your SD card and prefer a spare card for first testing.** Only for **ILCE-7C FW 2.00**.
> - This is an **experimental optional mod**: it is **not** bundled into default SD-boot release ZIPs
>   and has no download link on the repository home page — download only from the bottom of this page.
> - **Default OFF on first load:** the binary sets `FLAG_RELOC` (4) only, with **`FLAG_AUTO_ON` (8) clear**.
>   It never auto-starts on its own.
> - **Do not run any legacy standalone `A7C NFC WiFi Direct.mod` alongside `MiShare.mod`.** Both hook the
>   same `libInfraNfc.so` GOT slot (`base + 0xE340`); two hooks chaining each other break clean OFF restoration.
> - **No firmware or system partition writes:** all hooks are in-memory inside `/usr/bin/im.elf`. It does
>   not write `/usr`, hibernation images, or `Backup.bin`. The two SMOD static hooks (`libObj.so` event and
>   `libInfraFsys.so` `Fsys_Open`) are removed/restored by the loader and OFF path; the NFC GOT entry is
>   saved on install and restored on OFF (checked by read-back). The UI teardown on OFF destroys labels,
>   panels, ticker and layers (prevents the ON → OFF → ON BSS re-init reboot fixed in v1.0.1).
> - **Logs and local UDP debug traffic (documented for transparency):**
>   - Appends MiShare diagnostic logs to `lyra.log` (tries `/mnt/mmca1`, `/media/mmca1`, `/mnt/sd`, `/mnt/sdcard1`, `/tmp`, etc.).
>   - Appends NFC WSC rewrite logs to `nfc_direct.log` on the same candidate storage paths (no plaintext Wi-Fi passwords logged).
>   - Sends small plaintext debug datagrams to **private RFC1918 LAN address `192.168.1.211` UDP port `55555`**
>     (originally the contributor's PC for `udp_log_listener.py`). It makes **no internet/cloud connections**.
>     If you do not want those local UDP datagrams, change/remove the `192.168.1.211` UDP destination in
>     `a7c_mishare.c` (`log_write`) and rebuild offline with `build.sh` (one-line edit, deterministic build).
> - **Camera hotspot capacity:** stock Sony smartphone-connect hotspot only serves **one STA client**.
> - **Prebuilt vs. merged on-device test status:** MiShare same-Wi-Fi transfer (v1.0.1, including ON → OFF → ON)
>   and the **split** pair of standalone NFC WSC mod + hotspot-adapted MiShare v1.0.2 were verified on a physical
>   ILCE-7C FW 2.00 + Xiaomi 15 Ultra (NFC tap skipped Sony's app and photo transfer succeeded). This single
>   combined `MiShare.mod` is byte-identical to the reproducible Zig build and passes host SMOD/NDEF unit tests;
>   full on-device regression of the combined binary is still welcome from community testers.

## Removal

1. On the camera, set `MENU → Mods → A7C MiShare` to **OFF** (restores the NFC GOT slot and unloads UI threads).
2. Power off fully, remove battery for ≥ 30 seconds, and delete `SD:/mods/MiShare.mod` from a computer if desired.
   Optional logs on the card (`lyra.log`, `nfc_direct.log`) can be deleted manually; the card's root empty marker
   file `A7C_OFF` of the main suite still bypasses SD boot normally.

## Offline build and tests

Requires **Zig** (tested with Zig 0.16.0; set `ZIG=/path/to/zig` if not in `PATH`) and **Python 3 + `pyelftools`**
(`pip install pyelftools` or point `PYTHONPATH` at it). No `PRISM_ROOT` checkout is needed — `pack_smod.py` and
`mod_v2.ld` are self-contained in this folder.

```bash
bash build.sh --test
```

`build.sh --test` builds into a temporary directory (no artifacts left in the working tree), then runs:

1. `test_mod.py`: verifies SMOD v2 header, default-OFF flags (`FLAG_AUTO_ON` clear), entry offsets, the two expected
   hook targets, FNV-1a code checksum and the trailing `RLC1` relocation table checksum/length.
2. `test_nfc_wsc.c` (compiled with host `cc -std=c11 -Wall -Wextra -Werror`, falling back to `zig cc`): unit-tests
   the pure WSC NDEF + Type 3 attribute builder on 20+8 typical (78 B, 5 blocks), 32+63 maximum (145 B, 10 blocks),
   checksum/length fields, buffer tail zeroing and invalid-length rejection.
3. `cmp` byte-for-byte against the checked-in `MiShare.mod` and prints its SHA-256.

To build to a custom file without comparing: `bash build.sh /path/to/MiShare.mod`.
Do not pass `-I` pointing at this folder when compiling host tests (the freestanding `stdio.h`/`string.h` shims
are only for ARM cross builds); `build.sh` already handles this.

## Files in this folder

- `MiShare.mod` — prebuilt SMOD v2 binary (menu name `A7C MiShare`, 37,700 bytes).
- `a7c_mishare.c`, `nfc_part.h` — MiShare UI / Fsys / mDNS / KCP / Lyra stack and NFC WSC hook (`#include "nfc_part.h"`).
- `bssaddr.c`, `a7c_hooks.S`, `div.c` — loader BSS base helper, SMOD trampolines, ARM division helper.
- `ikcp.c`, `ikcp.h`, `mdns_query.h`, `zvc_sd.h` — KCP, mDNS query, UI/widget definitions.
- `assert.h`, `stdio.h`, `stdlib.h`, `string.h` — freestanding declarations for ARM cross-compilation only.
- `mod_v2.ld`, `pack_smod.py`, `reference_layout_a7c200.txt` — linker script and SMOD v2 packer (MIT).
- `build.py`, `build.sh`, `test_mod.py`, `test_nfc_wsc.c` — offline build and verification scripts.
- `LICENSE` (GPL-2.0-only full text), `NOTICE`, `KCP-MIT.txt`, `LookPicker-NOTICE.txt` — module licensing.

Detailed reverse-engineering and exploration write-ups (WSC format, HyperOS `Nfc_st` dispatch order,
FW 2.00 `libInfraNfc.so` offsets and detours) are maintained in
[`loochard/a7c-mishare` `docs/`](https://github.com/loochard/a7c-mishare/tree/main/docs).

## Attribution & License

- Community contribution by [`@loochard`](https://github.com/loochard) (source repo:
  [`loochard/a7c-mishare`](https://github.com/loochard/a7c-mishare)). Built for loading with
  [sony-a7c-open-plugin](https://github.com/waisiwei17/sony-a7c-open-plugin).
- **License of `MiShare.mod` and this folder's module code is `GPL-2.0-only`** (see [`LICENSE`](LICENSE)
  and [`NOTICE`](NOTICE) in this folder), **not** PolyForm Noncommercial 1.0.0: the Lyra public-mode
  state machine derives from GPL-2.0-only `zheznanohana/nekodrop`. Bundled subcomponents keep their
  original licenses (`pack_smod.py` MIT from `ivica00/bionz-x-research`; `zvc_sd.h` / UI offsets MIT from
  A7C LookPicker v5.2; `ikcp.*` MIT from skywind3000). FW 2.00 playback/`Fsys_Open` offsets informed by
  `chanhf/sony-a7c-playback-focus-2.03`.
- No Sony or Xiaomi proprietary binaries are included. Sony, α7C and ILCE-7C are trademarks of Sony
  Corporation; Xiaomi and Mi Share are trademarks of Xiaomi. Independent community project.

---

## ⬇️ 我已阅读上述全部注意事项 · 直接下载 / I Have Read All Notices Above · Direct Download

> [!WARNING]
> 下载即表示你已知晓：**仅限 ILCE-7C FW 2.00**，先备份并用备用 SD 卡测试；默认 **`OFF`** 需手动开启；NFC 直连热点前相机必须开启 **「使用智能手机控制」+「始终连接」**，手机需亮屏解锁并点一次系统连接确认；**不要与旧版独立 `A7C NFC WiFi Direct.mod` 同时放入卡内**；本模块子目录为 **GPL-2.0-only** 授权。  
> By downloading, you confirm this is for **ILCE-7C FW 2.00 only**, you backed up your SD card, the mod defaults to **OFF**, camera **Control with Smartphone** and **Always Connected** must be enabled for NFC hotspot joining, and this module is licensed **GPL-2.0-only** (see `LICENSE`/`NOTICE` in this folder).

| 文件 / File | 直接下载链接 / Direct Download | 字节数 / Size | SHA-256（初始 OFF 状态） |
| --- | --- | ---: | --- |
| `MiShare.mod` | [**下载 `MiShare.mod` / Download `MiShare.mod`**](https://github.com/waisiwei17/sony-a7c-open-plugin/raw/main/experimental/mishare_fw200/MiShare.mod) | `37,700 B` | `6c7f6f7301db9fd61943f9e34ca5c9d4f4460225eefea4643fb569657b7d1464` |

*(放入 `SD:/mods/MiShare.mod` 后拔电池静置 ≥ 30 秒冷启；首次加载默认 `OFF`，请到 `MENU → Mods → A7C MiShare` 手动开启。)*
