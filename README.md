<div align="center">

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/assets/hero_banner_dark.svg">
  <source media="(prefers-color-scheme: light)" srcset="docs/assets/hero_banner_light.svg">
  <img src="docs/assets/hero_banner_dark.svg" width="100%" alt="Sony α7C Open Plugin Suite">
</picture>

<p>
  <strong>简体中文</strong> | <a href="README_EN.md">English</a>
  &nbsp;·&nbsp;
  <a href="#features">核心功能</a> &nbsp;|&nbsp;
  <a href="#color-showcase">色彩对比</a> &nbsp;|&nbsp;
  <a href="#quick-start">快速开始</a> &nbsp;|&nbsp;
  <a href="#optional-mods">可选插件</a> &nbsp;|&nbsp;
  <a href="#community-fw203">社区生态</a> &nbsp;|&nbsp;
  <a href="#community-group">交流群</a>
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
  专为 <strong>Sony α7C 一代（<code>ILCE-7C</code>，<code>Ver. 2.00</code>）</strong>打造的开源 SD 卡脱机扩展套件——<br>
  <strong>零系统分区写入 · 一次配置插卡即用 · 中英文 1:1 对等 · 随时一键回退原厂</strong>
</p>

</div>

> [!CAUTION]
> **唯一锁定机身与固件**：仅限 **Sony α7C 一代（`ILCE-7C`）+ 原厂固件 `Ver. 2.00`**（`/version.txt == 39119_05.2021111501`）。
> - **零系统分区修改**：不写 `/usr`、休眠分区或原厂固件；SD 卡根目录建空文件 `A7C_OFF` 可临时跳过回原厂，随时可运行 `--mode uninstall` 彻底卸载。
> - **非商业授权**：依据 **PolyForm Noncommercial 1.0.0**（[`LICENSE`](LICENSE) / [`NOTICE`](NOTICE)）发布，**严禁商用、倒卖或去署名再分发**。

> [!NOTE]
> **机身固件为 `Ver. 2.03`？** 本仓库发行包**仅适用于 `Ver. 2.00`**；`Ver. 2.03` 用户请前往下方 [社区固件移植入口](#community-fw203)（第三方独立维护，**严禁跨版本混用文件**）。

---

<a id="features"></a>

## ✨ 30 秒看懂核心能力

| ⚡ SD 卡脱机自启 | 🛡️ 安全零侵入 | 🌍 中英 1:1 对等 | 👆 旗舰触控交互 |
| --- | --- | --- | --- |
| 机身引导壳仅 `72.4 KiB`，一次安装后插卡开机 10–20 秒自动加载第 7 页 **`Mods`** | 零 `/usr` 写操作，热切换 `/mods/` 插件与 `/ZVC/` 滤镜；拔电池冷启干净切换 | 全部 10 个核心稳定插件与可选 `OpenGate32` 同步提供中/英文体验 | **翻转屏自动左置**、连续跟手拖拽、防误触 `drag-cancel`、**顶/背双波轮**与**回放真双指缩放** |

### 10 个默认核心稳定插件（`v1.2.0`，共 `198.8 KiB` ZH / `198.1 KiB` EN）

| 插件文件 | 版本 · 菜单名 | 一句话核心功能 | 体积 |
| --- | --- | --- | --- |
| **`MenuTouchFull.mod`** | `v3.5.4` · `Menu Touch Full` | **原生全菜单触控**：主菜单模型同步、1,500+ 拖动弹窗、`Fn` 12 格、左侧列表与二次确认弹窗 | `11.3 KiB` |
| **`LookPicker.mod`** | `v2.4.0` · `Look Picker` | **机内创意外观与胶片模拟**：新 18 档标定、6 轴微调、无限次 `/ZVC/` 热导入、`LOOK_LOG.TSV`、双波轮 | `63.9 KiB` |
| **`AspectCrop.mod`** | **`v1.3`** · `Aspect Crop` | **构图遮罩与无损裁切**（MIT）：暗玻璃单页、3 行滚轮、三态主控、双波轮、断裁续裁与提速裁切至 `SD:/CROP/` | `29.3 KiB` |
| **`FocusBracket.mod`** | `v2.5` · `对焦包围` | **机内对焦包围**（MIT）：`A→B` / `当前→远` 闭环 + 开环 `步进`、左下角大触控坞 + Touch AF 透传 | `34.9 KiB` |
| **`ScreenCal.mod`** | `v2.3.1` · `屏幕校色` | **硬件背屏校色**：sRGB D65 预设 + `[RGB]` 8 轴拖拽、双波轮、关闭补刷（不影响直出 JPG/RAW） | `17.5 KiB` |
| **`ShutterSound.mod`** | `v2.3` · `快门音效` | **自定义电子快门音**：3 档内置音色 + 不变调音量 + `/SOUNDS/*.bin` 热换 + 离线音效工坊 | `14.6 KiB` |
| **[`GalleryTouch.mod`](experimental/gallery_touch_fw200/README.md)** | **🆕 `v1.1.1`** · `Gallery Touch` | **回放全触控 + 按比例双指缩放**（PR #25 + MR 1/2/3 & 非零 EV 修复）：双击可关、9/25 索引翻页、默认**关闭** | `19.5 KiB` |
| **`HistLevel.mod`** | **🆕 `v1.0`** · `直方图+水平仪` | **水平仪与直方图同显**（MIT）：拍照 `DISP=水平仪` 下右下角悬浮实时 64 柱亮度直方图 | `4.3 KiB` |
| **`RecTally.mod`** | **🆕 `v1.0`** · `录制红框` | **FX3 风格录制红框**（MIT）：视频/S&Q/Direct REC 外沿红框强调，LCD/EVF 自适应，`AUTO_ON` | `2.4 KiB` |
| **`RearLcd60fps.mod`** | `v2.2` · `背屏 60fps` | **待机背屏真 60fps**（MIT）：解锁 `59.94` (NTSC) / `50.00` (PAL) 流畅取景，即时生效、零 `Backup.bin` 写入 | `944 B` |

<details>
<summary><strong>📖 点击展开：各核心插件详细特性、实拍技巧与 <code>v1.2.0</code> 新增升级</strong></summary>

#### 1. `RecTally.mod` v1.0（🆕 `v1.2.0` 新增，Clean-Room MIT）
- 对标 Sony FX3 / A7IV「录制强调显示」，在视频档 / S&Q / 拍照档直按红点录视频时自动在画面最外沿绘制醒目红框，中间 100% 透明完整保留原厂参数显示。
- LCD/EVF 自动适配，进入 `Menu` / `Fn` / 回放 / 警告弹窗自动避让；开机 **`AUTO_ON`** 无感常驻，零参数写入、零 Hook。

#### 2. `HistLevel.mod` v1.0（🆕 `v1.2.0` 新增，Clean-Room MIT）
- 在 `Mods` 中切至 **`水平仪联动`** 后，拍照 `DISP = 水平仪` 时保留居中原生电子水平仪，并在右下角同步悬浮渲染原生 64 柱实时亮度直方图（~12.5 Hz，自适应防高光尖峰压扁）。
- 完整支持 LCD / EVF 双视口与原生 Touch AF 透传；切入视频模式、其他 `DISP` 模式、菜单、回放或 5 大悬浮插件激活时自动隐藏。

#### 3. `GalleryTouch.mod` v1.1.1（🆕 `v1.2.0` 转正并升级，by `@reproducepark`，PR #20 / #25 + MR 1/2/3 & 非零 EV 修复）
- 单张回放时，滑动可切换照片或显示信息（DISP）。双指缩放可按指间距离的变化比例调整倍率，也可从最低倍率或相机设定的倍率开始。关闭双击后仍可单指拖动放大的照片。
- 在 9 张或 25 张影像索引中，可点按或长按缩略图。上滑翻到下一页，下滑翻到上一页。选择 `Index swipe → Rows` 可逐行移动，也可拖动左侧栏连续翻页。
- **默认关闭（OFF）**：请到 **`MENU → Mods → Gallery Touch → Mod Status → ON`** 开启。详细手势表与评级/旋转/保护提示见 [`experimental/gallery_touch_fw200/README.md`](experimental/gallery_touch_fw200/README.md)。*(注：在回放上叠开 `ScreenCal` 拖动滑条时可能轻微带动照片；从子菜单 `< Back` 返回时列表若暂显 3 行，按任意键即可恢复。)*

#### 4. `AspectCrop.mod` v1.3（`v1.2.0` 全面重构与提速，Clean-Room MIT）
- **极简通透单页暗玻璃 UI + 3 行循环画幅滚轮**：重构为中性暗灰半透明浮层，移除冗余按钮；顶部三段开关 **`[ 关闭 ] [ 仅遮罩 ] [ 遮罩+裁 ]`** 统一主控，展开期间背部转轮切画幅、顶部拨轮调遮幅/焦点项、EVF 方向键覆盖全部 5 个焦点区（零光圈泄露），支持翻转屏自动左置。
- **自动裁切可靠性与速度全面升级（100% 兼容 `CardPick`）**：退出回放后自动续裁中断任务、6 张连拍升序队列不漏图、损坏文件自动跳过；热循环与大块 I/O 优化（ARMv7 指令数 `-42%`、24MP 读卡轮次 `-73%`、写卡 `-50%`、空闲自动降频扫卡 `-60%`）。
- **使用提示**：仅用构图遮罩无需建目录；**如需开启「`遮罩+裁`」，请在 SD 卡根目录手动新建全大写文件夹 `SD:/CROP/`**，裁切输出维持 `SD:/CROP/<原文件名>`（不改 `DCIM/` 原图、`.ARW` 或相册数据库）。

#### 5. `FocusBracket.mod` v2.5（Clean-Room MIT）
- **双模式机内对焦包围**：闭环模式（`A→B 设点` / `当前→远`）实时读取镜头 `FocusDist` 在屈光度空间等距推进（约 `2~3 秒/张`）；开环 `步进` 模式内置微距/静物/风光预设与试步微调，兼容副厂头/转接环。
- 左下角大触控坞 + 左上方主取景区 100% Touch AF 透传，运行中点屏或按 `MENU` 随时安全中止。建议光圈 `F5.6 ~ F8`，拍完导入 PS / LR / Helicon Focus 合成。

#### 6. `LookPicker.mod` v2.4.0（含 `v1.2.0` 可选底座 EVF 修复）
- 内置针对 α7C 专属重调的 18 档直出预设 + 6 轴纯内存硬件实时微调，搭配 `zvc_fl4.ko` 支持**无限次 `/ZVC/*.bin` 滤镜热导入**与 Auto HDR/DRO 零栈路径；若 SD 卡已存在 `/ZVC/`，收起面板且状态变化自动记录至 `SD:/ZVC/LOOK_LOG.TSV`。
- **可选底座修复（`zvc_fl4.ko` `17,240 B`）**：新版改为实时取景 3D-LUT 按需写入，根治高对比/高强度滤镜下 EVF 中部跳动横线；老用户**按需**连一次 USB 刷新底座即可生效（不强制）。

#### 7. `ScreenCal.mod` v2.3.1、`ShutterSound.mod` v2.3、`MenuTouchFull.mod` v3.5.4 & `RearLcd60fps.mod` v2.2
- **`ScreenCal.mod`**：sRGB D65 默认 `01 sRGB 标准`、`[微调]`/`[RGB]` 8 轴拖拽、顶/背双波轮、纯硬件显示管线零 `Backup.bin` 写入、默认仅背屏生效。
- **`ShutterSound.mod`**：内置 3 音色 + `SD:/SOUNDS/*.bin` 热换 + 4 档不变调音量 + 静默横向拖拽；附赠零上传浏览器离线音效工坊 `a7c_sound_studio.html` / `a7c_sound_studio_en.html`。
- **`MenuTouchFull.mod`**：原生全菜单触控实时模型同步、1,500+ 二级居中弹窗拖动、`Fn` 12 格全区、左侧竖列及二次确认弹窗。
- **`RearLcd60fps.mod`**：解锁待机背屏真 `59.94` (NTSC) / `50.00` (PAL) fps，开关回取景即时生效。

</details>

---

<a id="color-showcase"></a>

## 🎨 18+11 全套滤镜真机实拍效果图（按品牌分组）

以下 4 组效果图均为同一台 **Sony α7C 一代（FW `2.00`）锁定曝光原机直出**（`1/200s · F1.8 · ISO 400`，已剥离全部 EXIF/ICC/XMP 元数据；**最左侧为未调色原图 `Stock` 基准，橙色角标为默认内置 18 档，蓝色角标为随包扩展 11 档 `a7c_extra_11.bin`**；点击图片可查看 `2400px` 高清大图，调校思路见 [`docs/COLOR_OPTIMIZATION.md`](docs/COLOR_OPTIMIZATION.md)）：

**索尼创意外观 · 内置 01–08（`ST / PT / NT / FL / FL2 / FL3 / IN / SH`）**
![索尼创意外观内置 01-08 效果图](docs/assets/look_board_sony_builtin.jpg)

**索尼扩展滤镜 · E01–E06（`FL2_Warm / FL3_Warm / VV / VV2 / BW / SE`）**
![索尼扩展滤镜 E01-E06 效果图](docs/assets/look_board_sony_extra.jpg)

**富士胶片模拟 · 内置 09–16（`ClassicChrome / ClassicNeg / NostalgicNeg / Astia / Velvia / ProNegHi / ProNegStd / Provia`）**
![富士胶片模拟内置 09-16 效果图](docs/assets/look_board_fuji_builtin.jpg)

**理光 GR 风格 · 内置 17–18 + 扩展 E07–E11（`GR_Positive / GR_Negative / GR_Vivid / GR_Standard / GR_HardMono / GR_Monotone / GR_SoftMono`）**
![理光 GR 风格内置与扩展效果图](docs/assets/look_board_ricoh_gr.jpg)

<details>
<summary><strong>🎁 随包附带 11 档扩展滤镜包（<code>a7c_extra_11.bin</code>）与双版本 <code>FL2 / FL3</code> 说明</strong></summary>

拷入 `SD:/ZVC/` 后在 `Look Picker → [导入]` 即可一键切入：
- **室内暖光专用**：`FL2_Warm`、`FL3_Warm` — 内置 `FL2 / FL3` 针对日光及标准中性白平衡优化；在夜间或室内暖黄灯（约 `< 4700K`）环境下可选用 `FL2_Warm / FL3_Warm`（相机自身白平衡与偏移微调正常前置生效）。
- **索尼风格补全**：`VV`、`VV2`、`BW`、`SE`
- **理光风格补全**：`GR_HardMono`（纯黑白零偏色高反差硬单色）、`GR_Monotone`、`GR_SoftMono`、`GR_Vivid`、`GR_Standard`

</details>

---

<a id="quick-start"></a>

## 🚀 下载与快速开始

### 第一步：按你的情况直接下载（`v1.2.0`）

| 适用人群 | 推荐下载（直链） | 说明 |
| --- | --- | --- |
| **已是 `v1.0` / `v1.1.0` 老用户**<br>*(仅更新 `.mod` 免连 USB)* | 🇨🇳 [`update-only-zh.zip`](https://github.com/waisiwei17/sony-a7c-open-plugin/releases/download/v1.2.0/a7c-open-plugin-v1.2.0-update-only-zh.zip)<br>🌍 [`update-only-en.zip`](https://github.com/waisiwei17/sony-a7c-open-plugin/releases/download/v1.2.0/a7c-open-plugin-v1.2.0-update-only-en.zip) | 解压直得 `mods/`（仅含本次新增/升级的 4 个 `.mod`），覆盖 `SD:/mods/` 后**拔电池静置 30 秒冷启**即可 |
| **全新用户 / `v0.3–v0.5` 升级**<br>**或按需获取 EVF 横线修复** | 🇨🇳 [`sd-boot.zip`](https://github.com/waisiwei17/sony-a7c-open-plugin/releases/download/v1.2.0/a7c-open-plugin-v1.2.0-sd-boot.zip)<br>🌍 [`sd-boot-en.zip`](https://github.com/waisiwei17/sony-a7c-open-plugin/releases/download/v1.2.0/a7c-open-plugin-v1.2.0-sd-boot-en.zip) | 完整安装套装：新版 6 件套底座（`74,148 B`，含根治 EVF 跳动横线的 `zvc_fl4.ko`）+ 10 核心 `.mod` + `a7c_extra_11.bin` + 离线音效工坊 HTML |
| **切换语言 / 全量 10 核心覆写** | 🇨🇳 [`all-mods-zh.zip`](https://github.com/waisiwei17/sony-a7c-open-plugin/releases/download/v1.2.0/a7c-open-plugin-v1.2.0-all-mods-zh.zip)<br>🌍 [`all-mods-en.zip`](https://github.com/waisiwei17/sony-a7c-open-plugin/releases/download/v1.2.0/a7c-open-plugin-v1.2.0-all-mods-en.zip) | 解压直得 `mods/`，含全部 10 个最新核心 `.mod`（实验插件请见下方 [可选与实验插件](#optional-mods)，先读注意事项页再于页底下载） |

> [!TIP]
> **老用户底座按需更新**：`v1.2.0` 的底座仅升级了 `zvc_fl4.ko`（修复高对比/高强度滤镜下 EVF 中部跳动横线）。如果你平时不介意或未使用 EVF 观看高强度滤镜，**无需连 USB**，直接用 `update-only-*.zip` 即可获得全部 4 个新增/升级 `.mod`；需要修复 EVF 横线时再下载 `sd-boot*.zip` 连一次 USB 原地刷新底座即可。

### 第二步：选择你的安装方式

#### 方式一：AI Agent 零失误部署（推荐最省心）
解压 **`sd-boot.zip`**（或 `sd-boot-en.zip`）后，直接对你的 AI 助手发送：

> **「请阅读 `DEPLOY_FOR_AGENT.md`，先确认我的相机属于哪一类用户，严格照步骤用 `deploy_a7c_sd_boot.py` 帮我安全写卡、校验并安装/升级 Sony α7C (FW 2.00) v1.2.0。」**

- 中文手册：**[`DEPLOY_FOR_AGENT.md`](DEPLOY_FOR_AGENT.md)** ｜ English Guide：**[`DEPLOY_FOR_AGENT_EN.md`](DEPLOY_FOR_AGENT_EN.md)** ｜ 常见问答：**[`docs/UPGRADE_AND_FAQ.md`](docs/UPGRADE_AND_FAQ.md)**

#### 方式二：自己手动安装（Windows 双击菜单 / macOS / Linux）
- 解压 `sd-boot.zip` 后，Windows 用户双击 **`install_windows.bat`**，按 **`[1] 离线自检 → [2] 写 SD 卡 → [3] 连线体检/绑驱动 → [4] 安装`** 完成，最后拔线并**拔电池静置 30 秒以上冷启动**。
- 完整图解教程（含两阶段 Zadig 驱动绑定、macOS/Linux 命令与排错）：**[`docs/MANUAL_INSTALL.md`](docs/MANUAL_INSTALL.md)**

#### 方式三：自制滤镜包与快门音效
- `.cube` 转 `SD:/ZVC/*.bin`：[`docs/LUT_IMPORT_GUIDE.md`](docs/LUT_IMPORT_GUIDE.md)（零依赖工具 `a7c_pack_lut_bundle.py`）
- 色彩调校与拍摄建议：[`docs/COLOR_OPTIMIZATION.md`](docs/COLOR_OPTIMIZATION.md)
- 自定义快门音：本地双击打开包内 `a7c_sound_studio.html`（英文版 `a7c_sound_studio_en.html`），零上传转换。

<details>
<summary><strong>🔄 点击展开：五类用户完整升级矩阵、切换原厂与历史纯 RAM 版</strong></summary>

| 你的当前状态 | 操作要点 |
| --- | --- |
| **`0. 已装 v1.0 / v1.1.0 SD 自启版`** | **仅更新插件免连 USB**：下载 `update-only-zh.zip` 或 `update-only-en.zip`（或全量 `all-mods-*.zip`），覆盖 `SD:/mods/` 并拔电池 30 秒冷启。**若需 EVF 横线修复（按需）**：改用 `sd-boot*.zip` 执行 `--mode prepare-sd` + `--mode install --confirm-install` 原地刷新底座。 |
| **`0b. 已装 v0.3.x / v0.4.0 / v0.5.x`** | **无需卸载、无需重装 Zadig！** 下载 `sd-boot.zip`（或 `sd-boot-en.zip`），先跑 `--mode prepare-sd`（保留原有 `/ZVC/` 与 `/SOUNDS/`），再连线跑一次 `--mode install --confirm-install`，最后拔电池 30 秒冷启。 |
| **`1. 全新用户（从未装过）`** | 确认 α7C 一代 FW `2.00` + 蓝牙开 / 飞行模式关 + USB 大容量存储 → `prepare-sd` → 两阶段 Zadig `libusb-win32` → `install --confirm-install` → 拔电池 30 秒冷启。 |
| **`2. 旧版纯 RAM 用户（v0.1.x / v0.2.x）`** | 无需卸驱动！拔电池清旧内存 → `prepare-sd`（保留原 `/ZVC/`）→ 连线跑一次 `install --confirm-install` 升级为脱机自启。 |
| **`3. 装过其它第三方持久自启版`** | ⚠️ **务必先按原项目方法彻底卸载并拔电池确认回原厂！** 本部署器检测到未知预加载项会自动安全拦截（退出码 `3`）。 |

- **切换原厂白卡 / 插件卡**：换卡时**拔插一次电池冷启动**即可 100% 干净切换；临时跳过可在 SD 卡根目录建 0 字节空文件 `A7C_OFF`（或关蓝牙）。
- **历史纯 RAM 零写入尝鲜版**：`v0.2.2-beta` 仍完整保留于 [`release/beta-stage1-ram/`](release/beta-stage1-ram/) 及历史 Tag 中。

</details>

---

<a id="optional-mods"></a>

## 🧩 可选与实验插件（默认不预装 · 请先阅读注意事项页再下载）

> [!NOTE]
> 以下插件存在特定拍摄模式约束、写卡或持久化设置风险，因此**不打包进默认 ZIP，也不在主页直接放下载直链**。请点击右侧说明页完整阅读全部注意事项后，再使用**说明页最底部**的直链下载。

| 插件 | 来源 / 授权 | 核心功能 | 说明与下载入口 |
| --- | --- | --- | --- |
| **`OpenGate32.mod`** | `jerry / @jbera123` (MIT) | 4K 24p NTSC 4000 行全高 3:2 开放式取景 + SAR 27:32 + `tkhd` 3840×2560 | [**先读注意事项 → 页底下载**](experimental/open_gate_fw200/README.md) |
| **`SoftSkinMenu.mod`** | `@reproducepark` (PR #5) | 解锁相机设置 1 第 `14/14` 页「柔肤效果」隐藏菜单（仅影响静态 JPG，移除前须先设回「关」） | [**先读注意事项 → 页底下载**](experimental/soft_skin_menu_fw200/README.md) |
| **`NativeT.mod`** | `@reproducepark` (PR #12) | 同 USB 会话遥控相机并读取 SD 卡文件（需配套 `CrSdkControlMode_RemoteTransfer` 应用） | [**先读注意事项 → 页底下载**](experimental/remote_transfer_fw200/README.md) |
| **`MiShare.mod`** | `@loochard` (**GPL-2.0-only**) | 小米互传原图直传（同 Wi-Fi mDNS + NFC 碰一碰直连相机热点跳过索尼 App，无需小米账号） | [**先读注意事项 → 页底下载**](experimental/mishare_fw200/README.md) |

---

<a id="community-fw203"></a>

## 🌐 社区生态与固件移植

> 以下项目由社区开发者独立维护，遵循 **PolyForm Noncommercial 1.0.0**（非商用并保留本仓库署名），使用与 Bug 反馈请直接前往对应仓库 Issues。

- **🔧 固件移植：[Sony α7C FW `2.03` 社区适配版](https://github.com/yyffqq261020-yu/sony-a7c-fw203-adapter)**（`@yyffqq261020-yu`）
  仅限 **α7C 一代 + 原厂固件 `Ver. 2.03`**。**`Ver. 2.00` 与 `Ver. 2.03` 文件完全不通用，严禁混装！** 本主线暂未对 `Ver. 2.03` 做真机逐项验收，安装前请阅读对方仓库验证记录与 `KNOWN_ISSUES.md` 并核对 SHA-256。
- **📱 配套工具：[CardPick（导片）](https://github.com/niubima948-ctrl/CardPick)**（`@niubima948-ctrl`）
  面向 Sony α7C 等摄影师的原生 Android 读卡选片与 SD 插件管理工具：高速选片导入、`AspectCrop` 裁切预览、`LOOK_LOG.TSV` 联动、一键 SHA-256 插件更新与备份回滚、在线滤镜包管理。

---

<details>
<summary><strong>📁 点击展开：仓库目录概览</strong></summary>

```text
.
├── README.md                    # 项目主页（中文默认）
├── README_EN.md                 # English Homepage (1:1 parity)
├── DEPLOY_FOR_AGENT.md          # AI Agent 安装/升级/卸载手册（中文）
├── DEPLOY_FOR_AGENT_EN.md       # AI Agent Deploy Guide (English)
├── LICENSE / NOTICE             # PolyForm NC 1.0.0 与强制署名声明
├── THIRD_PARTY_NOTICES.md       # 上游开源致谢与原始许可声明
├── docs/
│   ├── COLOR_OPTIMIZATION.md    # 色彩优化说明与自助调色思路
│   ├── LUT_IMPORT_GUIDE.md      # .cube 转 .bin 打包与导入指南
│   ├── MANUAL_INSTALL.md        # 手动安装图解（Win / macOS / Linux）
│   ├── UPGRADE_AND_FAQ.md       # 升级矩阵与常见问答
│   └── assets/                  # Hero SVG 与 4 张零 EXIF 实拍效果图
├── experimental/
│   ├── gallery_touch_fw200/     # GalleryTouch.mod（v1.1.1，PR #20 / #25 + MR 1/2/3 & 非零 EV，v1.2.0 默认预装）
│   ├── mishare_fw200/           # MiShare.mod（小米互传原图直传 + NFC 直连相机热点，GPL-2.0-only）
│   ├── open_gate_fw200/         # OpenGate32.mod（注意事项页 + 页底下载）
│   ├── remote_transfer_fw200/   # NativeT.mod（注意事项页 + 页底下载）
│   └── soft_skin_menu_fw200/    # SoftSkinMenu.mod（注意事项页 + 页底下载）
└── release/
    ├── v0.3-sd-boot/            # 主力：v1.2.0 底座 + 10 核心（中/英）
    │   ├── deploy_a7c_sd_boot.py / install_windows.bat
    │   ├── a7c_pack_lut_bundle.py
    │   ├── a7c_sound_studio.html / a7c_sound_studio_en.html
    │   ├── MANIFEST.sha256      # 27 份预编译产物 SHA-256 清单
    │   ├── payloads/boot_shell/ # 机身引导壳 6 件套（74,148 B）
    │   ├── sd_card_files/       # 10 中文核心 .mod + a7c_extra_11.bin
    │   └── sd_card_files_en/    # 10 英文核心 .mod
    └── beta-stage1-ram/         # 备选：纯 RAM 零写入包（v0.2.2-beta）
```

</details>

---

## 🙏 致谢与合规声明

衷心感谢每一位推动项目演进的社区开发者与上游开源先驱：
- **[@reproducepark](https://github.com/reproducepark)** — `GalleryTouch.mod`（v1.1.1，PR #20 / #25 + MR 1/2/3 & 非零 EV）、`SoftSkinMenu.mod`（PR #5）、英文 UI 润色与离线英文音效工坊（PR #13）、`NativeT.mod`（PR #12）
- **`@yj455211`** & **[`zxc8023xiao-cell/a7c-look-focus-dualexp`](https://github.com/zxc8023xiao-cell/a7c-look-focus-dualexp)** — `FocusBracket.mod` 协议验证与 `FocusDist` 屈光度闭环对焦包围思路
- **`jerry`（[@jbera123](https://github.com/jbera123)）** — 核心 `zvc_fl4.ko`（根治 Issue #2 8 次切包上限 + Auto HDR 零栈加固）与 `OpenGate32.mod`
- **[@niubima948-ctrl](https://github.com/niubima948-ctrl)** — Android 配套工具 **[CardPick（导片）](https://github.com/niubima948-ctrl/CardPick)**
- **[@yyffqq261020-yu](https://github.com/yyffqq261020-yu)** — 独立维护 **[FW `2.03` 社区适配版](https://github.com/yyffqq261020-yu/sony-a7c-fw203-adapter)**

同时致谢 [`THIRD_PARTY_NOTICES.md`](THIRD_PARTY_NOTICES.md) 列出的全部上游基石仓库（`ivica00/bionz-x-research`、`harrisonzhenghanyu-web/a7c-look-picker`、`dino2048/ZV-E10-Custom-LUT`、`dino2048/zv-e10-toolkit`、`ma1co/Sony-PMCA-RE`、`nolan2628/ZVE10-Plugin`、`PCIEARIA/A6400-Extra-Menu`、`AlphaPrism-dev/prism-mods`、`751K/sony-look-bridge`、`abpy/FujifilmCameraProfiles` 等）。

> **合规提示**：依据 [`LICENSE`](LICENSE)（PolyForm Noncommercial 1.0.0）与 [`NOTICE`](NOTICE)，本项目永久免费用于个人研究与非商业交流，**严禁收费代装、淘宝/闲鱼/付费群倒卖、软硬件捆绑或去署名再分发**。`RecTally.mod`、`HistLevel.mod`、`AspectCrop.mod`、`FocusBracket.mod`、`OpenGate32.mod`、`RearLcd60fps.mod` 与 `zvc_fl4.ko` 为 **MIT License**。`experimental/mishare_fw200/`（`MiShare.mod`）为 **GPL-2.0-only**，遵循该子目录内的 `LICENSE` 与 `NOTICE`。Sony / α7C / ILCE-7C 为 Sony Corporation 注册商标，本项目与索尼公司无关。

---

<a id="community-group"></a>

## 💬 反馈问题与交流群

- **GitHub Issues（推荐）**：[提交问题、日志或功能建议](https://github.com/waisiwei17/sony-a7c-open-plugin/issues)（反馈 Bug 请附上固件版本、部署阶段与相机现象）
- **微信讨论组（1 群已满，请扫码加入 2 群）**：

<p align="center"><strong><code>a7c-open-plugin (2)</code></strong><br><img src="docs/assets/wechat_group_2_qr.jpg" width="220" alt="微信讨论组 a7c-open-plugin (2)"></p>

<p align="center"><sub>微信群二维码有效期至 <strong>01/01</strong>；如已过期或群满，请在 GitHub Issues 留言获取最新入群二维码。</sub></p>
