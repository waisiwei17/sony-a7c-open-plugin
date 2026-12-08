# Sony α7C (ILCE-7C) Open Plugin Project — `v0.3.2` SD-Boot & Color Edition

<p align="center"><strong>简体中文</strong> | <a href="README_EN.md">English</a></p>

> **官方发布地址**：**[https://github.com/waisiwei17/sony-a7c-open-plugin](https://github.com/waisiwei17/sony-a7c-open-plugin)**
> **许可证**：**PolyForm Noncommercial License 1.0.0**（**严格禁止任何商业用途；引用或二次分发须保留本仓库署名，详见 [`LICENSE`](LICENSE) 与 [`NOTICE`](NOTICE)**）
> **支持机身与固件**：**仅限 Sony α7C 一代（`ILCE-7C`）+ 原厂固件 `Ver. 2.00`**（`/version.txt == 39119_05.2021111501`）

---

## 📦 关于本版本发布形式

`v0.3.0` 引入了全新的 **SD 卡脱机自动加载底座（Stage 2.3）** 与 **α7C 专属机内色彩优化**。由于这两部分底层工程代码目前仍在持续测试、打磨与排查真机边界问题中，本阶段先行面向所有摄影师免费发布**经离线仿真与多轮真机实测验收的预编译升级包**，并保持**全部一键安装/升级/卸载脚本、USB 通信层（MIT）、SD 卡工具及 `.cube` 滤镜打包工具完全明文开源**（可逐行审计，确认绝不触碰 `/usr` 或任何原厂固件分区）。相关底层源码将在后续稳定版本中逐步整理开放。

*(注：早期纯 RAM 零写入版本 `v0.2.2-beta` 仍完整保留于历史 Tag 与 [`release/beta-stage1-ram/`](release/beta-stage1-ram/) 中，喜欢“拔电池即零痕迹”的用户可继续选用。)*

---

## ✨ `v0.3.0` 三大核心升级

### 1. 告别每次连电脑：SD 卡脱机自动加载
- **一次配置，插卡即用**：在机身安装轻量化引导壳（`62.6 KiB`，零 `/usr` 与系统分区写入），此后插着带 `/mods/` 的 SD 卡开机，静待约 **10～20 秒**即可自动出现第 7 页 **`Mods`**；
- **SD 卡热扩展新插件与新滤镜**：后续新增 `.mod` 插件或 `.bin` 滤镜包，只需将 SD 卡插回读卡器拷贝进 `/mods/` 或 `/ZVC/` 目录即可生效，日常无需再连电脑；
- **安全切换原厂状态**：需要从插件卡切换回普通白卡恢复原厂 6 页签（或从普通卡换回插件卡）时，**拔插一次电池冷启动**即可 100% 干净切换；
- **临时跳过与彻底卸载**：在 SD 卡根目录新建 0 字节空文件 `A7C_OFF`（或关闭蓝牙）可临时跳过插件以纯原厂开机；随时连一次电脑运行 `--mode uninstall` 可彻底清除机身引导壳。

### 2. α7C 专属机内色彩优化（内置 18 档全面重调 + 实拍对比）
针对原版上游默认滤镜在 α7C 一代实拍偏灰、欠饱和及肤色/青红偏移的问题，我们针对 α7C 硬件管线对内置 18 档滤镜进行了全新专属调校（技术思路与自助调色指南详见 👉 **[`docs/COLOR_OPTIMIZATION.md`](docs/COLOR_OPTIMIZATION.md)**）。

以下对比图均为同一台 **Sony α7C（FW `2.00`）真机直出实拍**（左为无调色原片参考，**上排蓝色角标为旧版输出，下排橙色角标为本版 α7C 专属优化输出**）：

- **01–08 索尼创意外观（`ST / PT / NT / FL / FL2 / FL3 / IN / SH`）**：改善旧版偏粉/偏品红与反差发闷，还原通透肤色与 `FL2 / FL3` 青绿暗调质感。
  ![01-08 索尼创意外观对比](docs/assets/color_compare_01_08_sony.jpg)

- **09–16 富士胶片模拟（`ClassicChrome / ClassicNeg / NostalgicNeg / Astia / Velvia / ProNegHi / ProNegStd / Provia`）**：彻底解决旧版约 `0.67×` 欠饱和与色相漂移，显著恢复 `ClassicNeg` 冷暖分离与 `NostalgicNeg` 琥珀影调。
  ![09-16 富士胶片模拟对比](docs/assets/color_compare_09_16_fuji.jpg)

- **17–18 理光胶片风格（`GR_Positive / GR_Negative`）**：摆脱旧版平淡发灰感，还原 `GR_Positive` 高反差浓郁正片感与 `GR_Negative` 柔和低饱青灰胶片色调。
  ![17-18 理光胶片对比](docs/assets/color_compare_17_18_ricoh.jpg)

### 3. 随包附带「11 档精选扩展滤镜包」及双版本 `FL2 / FL3` 说明
升级包 `release/v0.3-sd-boot/sd_card_files/ZVC/a7c_extra_11.bin` 已内置 11 款精选扩展预设，拷入 SD 卡 `/ZVC/` 后在 `Look Picker` 的 **`[导入]`** 页即可一键切入：
- **室内暖光专用：`FL2_Warm`、`FL3_Warm`**
  > **为什么会有两套 `FL2 / FL3`？**
  > 原厂创意外观在不同色温光源下会有明显响应差异。内置槽位的 **`FL2` / `FL3`** 针对**日光及标准中性白平衡**优化；而夜间、室内暖黄灯光（色温约 **`< 4700K`**）下若继续使用日光版可能略显偏青或不够温润，因此扩展包里单独准备了针对暖光优化的 **`FL2_Warm` / `FL3_Warm`**。**建议根据实拍环境的白平衡倾向自由选用，同时配合相机自带白平衡与偏移微调（正常前置生效）以获得最佳肤色与氛围。**
- **索尼风格补全**：`VV`、`VV2`、`BW`、`SE`
- **理光风格补全**：`GR_HardMono`（纯黑白零偏色高反差硬单色）、`GR_Monotone`、`GR_SoftMono`、`GR_Vivid`、`GR_Standard`

*(同步保留 `MenuTouchFull` v3.2 全菜单 + 1,500+ 弹窗 + `Fn` 12 宫格触控，以及 `LookPicker` 全中文玻璃侧栏、6 轴纯内存硬件实时微调与 `.cube` 自助打包工具。)*

---

## 🚀 快速开始（支持 AI 一键部署 & 手动安装 & 四类用户升级）

### 方式一：让 AI Agent 照着手册帮你零失误部署 / 升级（推荐最省心）
下载 [**Releases**](https://github.com/waisiwei17/sony-a7c-open-plugin/releases) 中的 **`a7c-open-plugin-v0.3.2-sd-boot.zip`**（或直接拉取本仓库 `release/v0.3-sd-boot/`），对你的 AI 助手发送：
> **「请阅读 `DEPLOY_FOR_AGENT.md`，先确认我的相机属于四类用户中的哪一类，严格照步骤用 `deploy_a7c_sd_boot.py` 帮我安全写卡、校验并安装/升级 Sony α7C (FW 2.00) SD 卡自启版。」**

👉 新版 AI 部署手册：**[`DEPLOY_FOR_AGENT.md`](DEPLOY_FOR_AGENT.md)**
👉 四类用户升级路径 & 常见问答：**[`docs/UPGRADE_AND_FAQ.md`](docs/UPGRADE_AND_FAQ.md)**

### 四类用户升级速查表

| 你的当前状态 | 操作要点 |
| --- | --- |
| **1. 全新用户（从未装过）** | 准备 α7C 一代 FW `2.00` + 蓝牙开/飞行模式关 → 用 `prepare-sd` 或读卡器复制 `sd_card_files/`（`mods/` + `ZVC/`）到 SD 卡 → 走两阶段 Zadig 驱动运行一次 `install` → 拔电池 30 秒冷启 |
| **2. 本项目旧版纯 RAM 用户（`v0.1.x` / `v0.2.x`）** | 无需卸驱动！拔电池清旧内存 → 用 `prepare-sd` 写入 `mods/` 与扩展包（原 `/ZVC/` 滤镜自动保留）→ 连线跑一次 `install` 升级为脱机自启 |
| **3. 本项目早期内测用户** | 直接再运行一次 `install` 自动覆盖机身引导壳，再用 `prepare-sd` 更新 SD 卡 `mods/LookPicker.mod` 与 `ZVC/a7c_extra_11.bin` |
| **4. 装过其它第三方持久自启版的用户** | ⚠️ **务必先按原项目方法彻底卸载干净并拔电池重启确认回原厂**！新版部署器检测到未知预加载项会自动**安全拦截拒绝安装（退出码 `3`）**，防止钩子冲突 |

### 方式二：自己手动安装（Windows 双击菜单 / macOS / Linux）
不想借助 AI Agent、希望自己一步步手动安装的摄影师，请直接阅读手把手分步教程：

👉 **完整手动安装指南（含两阶段 Zadig 图解步骤、macOS/Linux 命令与常见报错速查）**：**[`docs/MANUAL_INSTALL.md`](docs/MANUAL_INSTALL.md)**

- 下载并解压 `a7c-open-plugin-v0.3.2-sd-boot.zip` 后，Windows 用户直接双击 **`install_windows.bat`**，按 `[1] 离线自检 → [2] 写 SD 卡 → [3] 连线体检/绑驱动 → [4] 安装` 即可完成；macOS / Linux 命令行步骤亦已附在 [`docs/MANUAL_INSTALL.md`](docs/MANUAL_INSTALL.md) 第三节。
- *(注：`v0.3.2` 已修复旧版 `v0.3.0` 误导入 `axmlparserpy`/`typeconstants` 冗余依赖的问题，Python `3.10`–`3.15` 仅需 `requirements.txt` 中的 3 个最小依赖即可运行。)*

### 方式三：自制 SD 卡 `.cube` LUT 滤镜包
👉 打包与实机导入指南：**[`docs/LUT_IMPORT_GUIDE.md`](docs/LUT_IMPORT_GUIDE.md)**（内置零依赖工具 [`release/v0.3-sd-boot/a7c_pack_lut_bundle.py`](release/v0.3-sd-boot/a7c_pack_lut_bundle.py)）
👉 色彩调校思路与拍摄设置建议：**[`docs/COLOR_OPTIMIZATION.md`](docs/COLOR_OPTIMIZATION.md)**

---

## 📁 仓库目录概览

```text
.
├── README.md                              # 项目主页（本文件）
├── DEPLOY_FOR_AGENT.md                    # ⭐ AI Agent 零失误安装/升级/卸载手册
├── LICENSE                                # PolyForm Noncommercial License 1.0.0
├── NOTICE                                 # 非商业用途与强制署名声明
├── THIRD_PARTY_NOTICES.md                 # 上游开源项目致谢与原始许可声明
├── docs/
│   ├── COLOR_OPTIMIZATION.md              # 色彩优化说明、对比图与自助适配思路
│   ├── LUT_IMPORT_GUIDE.md                # .cube 转 .bin 打包与 SD 卡导入指南
│   ├── MANUAL_INSTALL.md                  # ⭐ 手动安装全流程指南（Windows 双击 / Zadig / macOS / Linux）
│   ├── UPGRADE_AND_FAQ.md                 # 四类用户升级路径、日常切卡口诀与 FAQ
│   └── assets/                            # 3 张实拍新老对比图（已剥离全部 EXIF/ICC）
└── release/
    ├── v0.3-sd-boot/                      # ⭐ 主力推荐：SD 卡脱机自启 + 专属校色发行包
    │   ├── deploy_a7c_sd_boot.py          # 明文一键检查 / 写卡 / 安装 / 状态 / 卸载脚本
    │   ├── install_windows.bat            # Windows 双击菜单入口
    │   ├── MANUAL_INSTALL.md              # 打包随附手动安装教程副本
    │   ├── a7c_pack_lut_bundle.py         # .cube 转 ZVLOOK01 .bin 打包工具
    │   ├── MANIFEST.sha256                # 9 份预编译产物的精确 SHA-256 锁定清单
    │   ├── vendor_usb/                    # 明文 MIT USB 通信层
    │   ├── payloads/boot_shell/           # 机身引导壳 6 件套（64,088 B）
    │   └── sd_card_files/                 # SD 卡直拷文件夹（mods/ + ZVC/a7c_extra_11.bin）
    └── beta-stage1-ram/                   # 备选：纯 RAM 零写入尝鲜包（v0.2.2-beta）
```

---

## 🙏 致谢与合规声明

本项目得以持续推进，离不开 Sony BIONZ X 开源社区各位先驱的研究成果与公开项目，谨向 [`THIRD_PARTY_NOTICES.md`](THIRD_PARTY_NOTICES.md) 中列出的全部上游开源仓库（`ivica00/bionz-x-research`、`harrisonzhenghanyu-web/a7c-look-picker`、`dino2048/ZV-E10-Custom-LUT`、`dino2048/zv-e10-toolkit`、`ma1co/Sony-PMCA-RE`、`nolan2628/ZVE10-Plugin`、`PCIEARIA/A6400-Extra-Menu`、`751K/sony-look-bridge`、`abpy/FujifilmCameraProfiles` 等）致以诚挚谢意。

- **严格非商业用途**：依据 [`LICENSE`](LICENSE) 与 [`NOTICE`](NOTICE)，本项目代码、文档与预编译分发包永久免费用于个人摄影师研究与非商业交流，**严禁任何收费代装、淘宝/闲鱼/付费群倒卖、软硬件捆绑或去署名再分发**。
- **风险提示**：Sony / α7C / ILCE-7C 为 Sony Corporation 注册商标，本项目与索尼公司无关。请务必严格核对固件版本 `Ver. 2.00` 并遵循安全指引。

---

## 💬 反馈问题、Bug 与讨论组

欢迎在使用或升级过程中提交故障现象、机身行为或色彩建议（提交 Bug 时建议附上机身固件版本、部署阶段与相机日志或现象描述）：

- **GitHub Issues（推荐）**：[提交问题或功能建议](https://github.com/waisiwei17/sony-a7c-open-plugin/issues)
- **作者微信号**：`wxid_otx86wdj4kxe22`（添加请备注 `a7c`）
- **微信讨论组（`a7c-open-plugin`）**：

<p align="left">
  <img src="docs/assets/wechat_group_qr.jpg" width="240" alt="微信讨论组 a7c-open-plugin" />
</p>

> 提示：微信群二维码通常 7 天更新一次；若扫码提示过期，请先添加微信号 `wxid_otx86wdj4kxe22`（备注 `a7c`）或在 GitHub Issues 留言获取最新入群方式。
