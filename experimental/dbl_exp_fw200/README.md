# DblExp — 机内双重曝光（Sony α7C / ILCE-7C FW 2.00）

**简体中文** | [English guide](#english-guide)

> **贡献者 / Author**：**`zxc8023xiao-cell`**（GitHub: [`zxc8023xiao-cell`](https://github.com/zxc8023xiao-cell)）
> **原始仓库**：[`zxc8023xiao-cell/a7c-look-focus-dualexp`](https://github.com/zxc8023xiao-cell/a7c-look-focus-dualexp)（v0.11.14）
> **许可证**：本模块的源码与预编译 `DblExp.mod` 以 **MIT License** 贡献（见本目录 [`LICENSE`](LICENSE) 与 [`NOTICE.md`](NOTICE.md)）。并入本仓库后随仓库以 PolyForm Noncommercial 1.0.0 分发，原始署名与 MIT 许可声明完整保留。
> **适配**：**仅 Sony α7C 一代（`ILCE-7C`）+ 原厂固件 `Ver. 2.00`**，MLV2（SMOD v2）加载环境。

---

## 这是什么

在相机**内部**做双重曝光：拍两张照片，**第一张照常保存为普通照片；第二张在写卡前就与第一张混合好，直接存成一张正常入库存卡的合成图**。不用手机 / 电脑 / 后期 App，`▶` 回放里直接可见。

源自 `a7c-look-focus-dualexp` v0.11.14 的 `DblExp.mod`（菜单名：`机内双曝`）。

### 技术思路（这个 PR 想分享的部分）

1. **原生写卡路径**：挂钩 `MprIf::WriteStill`（A7C FW 2.00: `libObj + 0x013d0e68`）的 GOT 入口。
   - 第 1 张：正常放行 + 留存这一张的 `screenNail` 作为取景残影；
   - 第 2 张：在**写卡前**把 `StillInfo` 的 `main JPEG` / `thumb` / `screenNail` 缓冲**原地替换**成混合结果，再交回**原厂 `WriteStill`** 写卡、登记影像数据库 —— 所以第 2 张就是一个完全正常的回放文件（不是旁路由文件）。
2. **取景残影**：v0.11.12 起挂 `VdfIf::update_osd`（A7C FW 2.00: `libObj + 0x0075a66e`，先做 10 字节原入口指纹校验），在 GPU 画完当前帧后 **alpha-only 同步补绘**第 1 张 40% 半透明残影：不闪、不盖原厂 HUD。可在子菜单关闭（退回旧路径/不绘残影）。
3. **5 种混合模式**（逐像素 RGB，8-bit）：`滤色` / `明亮` / `平均` / `加法` / `黑暗`。
   - 滤色 `255 − (255−A)(255−B)/255`
   - 明亮 `max(A,B)`；平均 `(A+B)/2`；加法 `min(255,A+B)`；黑暗 `min(A,B)`
4. **v0.11.14 回放可放大**：旧版合成主图只有 1616×1080，回放不能放大。
   - v0.11.14 把混合后的画面以 **2× 双线性上采样**为 **3232×2160** main JPEG 重新编码（按 MCU 条带流式、不新开大块内存），失败自动回退 1616×1080。
   - `screenNail` 仍为 1616×1080，内嵌缩略图 160×120。
   - **诚实说明**：合成源是相机 `screenNail` 1616×1080 预览流；3232×2160 只是上采样让回放可放大，**细节不等同 24MP 原生，不是传感器像素位移/高像素合成**。

---

## 运行时依赖（回应 Issue #1 的提问）

- **不依赖 `/setting/zvc/` 目录或任何既有文件**。`DblExp.mod` 是自包含的 SMOD v2 模块（`zvc_life` / `zvc_cfg` 入口 + 自带 submenu 配置），只需要一个能加载 SMOD v2 `.mod` 的 MLV2 底座。
- **不依赖 `zvc_fl4.ko`、ZVC 内核模块、`/ZVC/` 文件、`/tmp_bt` 状态文件或特定菜单/滤镜包**；不修改 `Backup.bin`，不写相机固件分区。
- 唯一与 `/setting/zvc/` 相关的是 **best-effort 日志**：通用 `mr_log()` 会尝试打开并向 `/setting/zvc/zvc-mod.log` 追加诊断行；目录不存在时 open 失败会直接忽略，不影响功能（原上游环境有该目录）。`/tmp_bt/zvc-key.log` 的键码日志定义在 `mod_rt.h` 中但本模块未使用。
- 运行时只用 A7C FW 2.00 已有符号/地址：`MprIf::WriteStill` GOT、`VdfIf::update_osd`、`EventManager::push`、`Fsys_*` API、`/proc/self/maps` 与既有 libObj/libdl 符号。**其它机型/固件完全不能照搬**（地址和结构体偏移都会变）。

---

## 安装 / 启用 / 停用

适用前提：**α7C 一代 + 原厂 FW 2.00 + 本项目的 MLV2 SD boot 底座**（纯 SMOD v2 `.mod` 加载环境；无需重刷）。

1. 相机**关机**。将本目录的 [`DblExp.mod`](DblExp.mod)（30,984 B，SHA-256 `d6a54bdf11ddf31ab073970569dd65ab44c61281fa72c4699557ca695b1f77b1`）复制到 **`SD:/mods/`**，与现有模块同目录。
2. 安全弹出 SD 卡插回相机，按本项目习惯做冷启（**拔电池 30 秒**再装回开机）。
3. 等加载完成 → `MENU` → 第 7 页 **Mods** → 找到 **`机内双曝`**（内部名 `DblExp`）；它带 3 个原生子菜单项：
   - **模式**：`滤色`（默认）｜`明亮`｜`平均`｜`加法`｜`黑暗`
   - **残影**：`40%`（默认）｜`关闭`
   - **拍完行为**：`连续两张组`（默认，拍完一组继续等下一组）｜`单次拍完停`
4. 启用/确认设置后回到实时取景拍摄：

```
第 1 张  →  照常保存为普通照片（同时留存 screenNail 做 40% 残影）
第 2 张  →  按下快门时在写卡前混合第 1 张 → 第 2 张文件直接是合成图
```

- 一组两张：连续模式下，第 3 张又开始新的一组（第 3 张正常保存，第 4 张合成）。想只拍一组可在“拍完行为”选 `单次拍完停`。
- 回放 `▶`：第 1 张普通照片、第 2 张合成图都在卡里；v0.11.14 的合成主图可放大查看。
- 停用/卸载：在 Mods 里关掉或从 `SD:/mods/` 删除 `DblExp.mod` 后冷启（拔电池 30 秒）即可；不留持久设置。

### 实测边界与安全提示

- **上游原发布状态**：v0.11.14 为原仓库正式发布；v0.11.12 的同步残影有实机验收记录。但原仓库 v0.11.14 **没有一份完整独立的最终验收报告**；本 PR 也没有条件在“本项目完整底座 + 其它全部模块”组合下做真机验证 —— **合并/分发前请维护者做多模块共存与真机验收**（Issue #1 里已初步判断 hook 不冲突；仍需事实确认）。
- 只建议 **JPEG** 拍摄；RAW / RAW+JPEG 未验证（DblExp 源码对 StillInfo 的 JPEG 缓冲工作）。
- 第一张照常保留；第二张文件才是合成图。请先备份存储卡。写卡中不要拔卡/断电/关机，等相机写完再操作。
- 合成源是 **1616×1080 的 `screenNail` 预览流**；主图 3232×2160 是 2× 上采样。细节不要期待等同 24MP 原图。
- 仍需 SD 卡剩余空间足够、正常曝光；这是写相机内存的 mod，非 Sony 官方功能，风险自担。

---

## 本目录文件

| 文件 | 说明 |
| --- | --- |
| `DblExp.mod` | v0.11.14 预编译成品（30,984 B，SHA-256 见上）；原样来自上游 release |
| `dbl_mod.c` | **全部 DblExp 逻辑**，约 2928 行单文件（WriteStill / OSD / 混合 / 上采样 / JPEG 流程） |
| `mod_rt.h` | A7C MLV2 mod runtime（符号/内存映射/日志等） |
| `fp_jpeg.h` | 零依赖纯 C JPEG 编解码（freestanding，来自 AlphaPrism-dev/prism-mods，MIT，见 `NOTICE.md`） |
| `build_dblexp.py` | 从本目录源码重建 `DblExp.mod` |
| `pack_smod.py` | SMOD v2 打包器（来自 ivica00/bionz-x-research，MIT，文件头保留声明） |
| `mod_v2_bss.ld` | 链接脚本（`.bss.zvccfg` 放最前） |
| `stub.c` | 链接用 `raise()` 空桩 |
| `LICENSE` / `NOTICE.md` | MIT 许可与第三方声明 |

### 重建

需要 Arm GNU Toolchain（`arm-none-linux-gnueabihf-gcc` / `-ld` / `-readelf`；本次用 14.3.Rel1 验证）。脚本自动在 PATH 中找工具；Windows 原路径也可设 `A7C_ARM_TC`。

```bash
python build_dblexp.py
# 或: A7C_ARM_TC=/path/to/arm-toolchain/bin python build_dblexp.py
```

成功后会就地重写 `DblExp.mod` 并打印 SHA-256。本次本目录源码重建结果 **逐字节等于** 上游 v0.11.14 成品：

```
d6a54bdf11ddf31ab073970569dd65ab44c61281fa72c4699557ca695b1f77b1  DblExp.mod   (30984 B, bss=17724)
```

> 重建只证明工具链/源码一致。新底座或新固件仍要重新验证全部 A7C 专属偏移（`dbl_mod.c` 顶部 `GOT_WRITESTILL 0x013d0e68`、`GOT_PUSH 0x013d04c0`、`OFF_VDF_UPDATE 0x0075a66e`、`OSD_A_ADDR 0x0e0a5000`、`OSD_B_ADDR 0x0e5fd000` 等）和 `StillInfo +0x98/+0xA8/+0xB8` 布局。

---

## 合并后由维护者跟进的项（本 PR 未做）

- [ ] 在本项目完整 v1.1.0 底座的真机上做完整的双曝拍照 → 回放 → 连续组验证（以及其它全部模块共存测试）。
- [ ] 中/英双语 UI 适配（本预编译为上游原文中文：菜单名 `机内双曝`，子项 `模式/残影/拍完行为`）；如要做英文版，修改 `dbl_mod.c` 内 submenu 字符串与 `build_dblexp.py` 的 `SUBMENU` 即可重建。
- [ ] 决定分发位置（如 `optional-mods.zip`）并同步根 README / README_EN / THIRD_PARTY_NOTICES / workflow 中固定校验和。
- [ ] 把该模块的 hook 地址与现有模块的 hook 表纳入你们的共存回归。

---

<a id="english-guide"></a>
## English guide

**DblExp — in-camera double exposure for Sony α7C (ILCE-7C), stock firmware 2.00, MLV2 SMOD v2.**

- **Author**: [`zxc8023xiao-cell`](https://github.com/zxc8023xiao-cell), original repo [`zxc8023xiao-cell/a7c-look-focus-dualexp`](https://github.com/zxc8023xiao-cell/a7c-look-focus-dualexp), v0.11.14. Contributed under **MIT** (see `LICENSE`); redistributed in this repository under its PolyForm Noncommercial 1.0.0 with attribution preserved.
- **Idea**: hook the native `MprIf::WriteStill` GOT entry. Shot 1 is kept as a normal photo. Before shot 2 is written, its `StillInfo` main/thumbnail/screenNail buffers are replaced in place with the blend of shot 1 + shot 2, then handed back to the stock `WriteStill` — so shot 2 is a normal playbackable composite. A 40% alpha-only ghost of shot 1 is overlaid synchronously from the `VdfIf::update_osd` hook (no flicker, original HUD preserved; can be disabled).
- **Modes**: Screen / Lighten / Average / Add / Darken. **After-shot behavior**: continuous two-shot groups / stop after one group. Menu name (Chinese build): `机内双曝`.
- **Output**: v0.11.14 main = 3232×2160 (2× bilinear upscale of the 1616×1080 screenNail stream, for playback zoom only); screenNail stays 1616×1080, thumbnail 160×120. Not 24 MP native detail. JPEG recommended; RAW untested.
- **Dependencies**: self-contained SMOD v2 mod with its own `zvc_life`/`zvc_cfg` and submenu config. **No `/setting/zvc/` files, no `zvc_fl4.ko`, no `/tmp_bt` state required**; `mr_log()` only best-effort appends to `/setting/zvc/zvc-mod.log` and ignores open failure. A7C FW 2.00 only — every hook address/struct offset is firmware-specific.
- **Install**: copy `DblExp.mod` to `SD:/mods/` with the camera off; cold boot (pull the battery ≥30 s) on this project's SD boot loader; open `MENU → Mods → 机内双曝`, set the submenu, then shoot two frames. The first frame is normal; the second file is the composite. Remove the mod and cold boot to unload.
- **Status**: source rebuild reproduces the v0.11.14 release file byte-for-byte (SHA-256 `d6a54bdf…77b1`). It has **not** been tested by this PR against the full v1.1.0 bundle / all other modules on hardware — maintainers please do coexistence + camera validation before shipping. No Backup.bin writes; JPEG buffers only; risk remains with any in-camera memory hook.
