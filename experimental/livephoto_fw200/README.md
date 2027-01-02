# LivePhoto for α7C FW 2.00

[LivePhoto.mod](LivePhoto.mod) 让索尼 **α7C（ILCE-7C，固件 2.00）** 一键拍「动态照片」：按一下**录制键（红圈）**，相机自动录下短片并自动停录，把这段 MP4 与**机内硬件编码器直出的高清封面** + XMP 元数据**纯字节**封装成 `LV0000x.JPG`，**全程机内完成，不需要电脑事后处理**。已在 Xiaomi 15 Ultra 相册验证静态封面分辨率与文件完整性（早期 720p 封面版已验证可识别并长按播放）。

> **仅限 Sony α7C（ILCE-7C）原厂固件 `2.00` + [sony-a7c-open-plugin](https://github.com/loochard/sony-a7c-open-plugin) 的 SD boot loader。**
> 其他固件或机型（α7C II / α7CR 等）未测试，请勿安装（hook 目标地址随固件变化）。
>
> **v1.1.0 更新（单模块一体版）**：
> - **高清封面可选**：`封面` 子菜单支持 `1080p`（1920×1080，默认）、`4K`（3840×2160）、`原厂720p`（1280×720）。封面仍由相机自带的硬件 JPEG 编码器原生编码生成，**不用 CPU 软件编码 JPEG**，不占录像编码管线。
> - **时长六档可选**：`时长` 子菜单支持 `2秒 | 3秒 | 5秒 | 6秒 | 8秒 | 10秒`，停录延迟已用真机 MP4 `mvhd` 精确时长做了最小二乘校准（见下文「时长校准说明」）。
> - **两个子菜单合并在同一个模块**：不再需要单独的 `ThmHD.mod` / `Thm4K.mod`。

## 安装与使用

1. 确认相机已装好 SD boot loader（见 [sony-a7c-open-plugin](https://github.com/loochard/sony-a7c-open-plugin)）。
2. **关机**，取出 SD 卡，用读卡器把 [`LivePhoto.mod`](LivePhoto.mod) 复制到 `SD:/mods/LivePhoto.mod`。
   - **冲突提醒**：如果卡上曾单独装过 `ThmHD.mod`、`Thm4K.mod` 或旧版 `LivePhoto.mod`，请移除或改名成非 `.mod` 后缀（例如 `.disabled`），只保留这一份。`ThmHD`/`Thm4K` 与本模块钩住同一个地址，同时加载会互相覆盖。
3. 安全弹出，插卡，**重新开机**（Mod Loader 只在开机加载 `.mod` 和子菜单表；只改菜单选项则即时生效，不用重启）。
4. 进入 `MENU → Mods → LivePhoto`：
   - `Mod Status → ON` 启用模块（**关掉主开关后，缩略图尺寸 Hook 会自动退回原厂 1280×720 逻辑**）；
   - `时长`：`2秒`（默认）/ `3秒` / `5秒` / `6秒` / `8秒` / `10秒`；
   - `封面`：`1080p`（默认）/ `4K` / `原厂720p`。
   - 注：子菜单选中项不跨断电持久化，每次重启相机回到各自默认项（`2秒` 与 `1080p`）。在开机状态下开关主开关不会丢失当前菜单选择。
5. 回到拍摄界面，按**录制键（红圈）**：相机开始录视频，到设定时长自动停录。
6. 录制结束后屏幕出现进度浮层「实况照片处理中 正在写入 xx%」。**等浮层消失后再拍下一段或关机拔卡。**
7. 结果在 `SD:/LIVPHOTO/`（`LIVEPHOTO` 9 字符会被相机 FAT 拒绝，模块自动回退到 8 字符短名 `LIVPHOTO`）：`LV00001.JPG`、`LV00002.JPG` … 序号自动顺延。拷入手机相册（如 `DCIM/Camera`，或用 QQ 以原文件发送——实测未压缩体积）即可查看。

> 原录制片段仍保留在 `PRIVATE/M4ROOT/CLIP/Cxxxx.MP4`，不会被删除或修改。日志写在 `SD:/mods/LP.LOG`（或 `LP.log`，`lp_done` / `lp_err` / `lp_autostop` 等行可用于排查）。

## 时长校准说明（为什么菜单「2秒」不等于停录延迟 2 秒）

模块后台 worker 每 **80 ms** 扫描一次 `CLIP` 目录（早期为 250 ms），记录新 MP4 文件首次可见的时刻 `cand_t0`，延迟 `stop_ms` 后通过 `osal_snd_msg` 向 QID `0x7A0020` 注入 `KEY_REMOTE_MOV_REC`（`0x1A00000C`，press → 90 ms → release）停录。

**实测发现**：在文件刚出现在 FAT 卡上（`cand_t0`）之前，相机内部已经录下了约 **2.2 秒**画面——视频在内存里缓冲到首块 4 MiB 才落盘。所以「从 `cand_t0` 算起的停录延迟」和「最终 MP4 `mvhd` 时长」存在线性偏移，不能直接按菜单秒数设延迟。

用卡上 **7 段真实录像**的自动停录时刻（`LP.LOG` 中 `lp_autostop` 相对 `cand_t0` 的毫秒数）与 `mvhd` 精确时长做最小二乘拟合：

```
成片真实时长(秒) ≈ 0.95253 × 从 cand_t0 到发出停录的耗时(秒) + 2.20838
```

（7 个样本残差均在 ±0.20 s 内，且大部分偏差来自索尼按 **0.48 s GOP 粒度**量化成片长度，例如 `4.320 = 9×0.48`、`7.200 = 15×0.48`、`10.080 = 21×0.48`。）

再加上实测「设定 `stop_ms` 到实际发出停录」的平均循环开销约 **+188 ms**，得到模块内的校准表（`lp_dur_ms`）：

| 菜单档位 | 内部 `stop_ms`（ms） | 预测成片时长 | 真机备注 |
| --- | --- | --- | --- |
| `2秒`（默认） | `0`（首次发现文件即停录） | ~2.2–2.4 s（物理下限） | 受 `cand_t0` 之前已录 ~2.2 s 的限制；若需精确 2.0 s 需改钩红键按下事件 |
| `3秒` | `640` | ~3.00 s | 按 GOP 网格落在相邻合法时长 |
| `5秒` | `2740` | ~5.00 s | 同上 |
| `6秒` | `3790` | ~6.00 s | 同上 |
| `8秒` | `5890` | ~8.00 s | 同上 |
| `10秒` | `7990` | ~10.00 s | 同校准模型前版（8080 ms）实测 `mvhd` 为 **10.080 s**（预测 10.084 s，误差仅 4 ms） |

## 高清封面的实现原理

`LivePhoto.mod` 的封面来源一直是相机已经写好的 `PRIVATE/M4ROOT/THMBNL/CxxxxT01.JPG`（读入后直接作为主封面嵌进 `LV`，并按新封面长度自动重算 XMP `MicroVideoOffset`）。因此只需让**相机自己的缩略图硬件编码器**把 `T01.JPG` 编成 1920×1080 或 3840×2160 即可，不碰录像流、不用软件 JPEG 编码器。

- **Hook 位置**：`libObj.so` 缩略图宽高预设函数，固件文件 VA `0x289DF2`（`reference_layout_fw200.txt` 参考基址 `0x05D00000` → 绝对地址 `0x05F89DF2`）。原 12 字节 `80b500af137f052b07d00f2b` 第 5 条含 PC 相对 `beq`，不能裸重放，因此采用**纯替代函数 `lp_thm_size_hook`**，完全不跳回原函数。
- **分档逻辑**（`mode = *(uint8_t*)(mode_info + 0x1c)`）：
  - `mode ∈ {5, 6, 7, 8, 0xf}`（高清缩略图分支）：读 `active`（主开关状态）和 `sub_cov`（封面菜单索引，`bss[42]`）：
    - 主开关 ON：`0` → `1920×1080`，`1` → `3840×2160`，其他（含 `2`）→ `1280×720`；
    - 主开关 OFF：恒写 `1280×720`（原厂行为）。
  - 其他 `mode`：恒写 `160×120`（与原厂完全一致）。
- **缓冲与内存布局**：`LP_THUMB_CAP` 从 `2 MiB` 提升到 **8 MiB**（实测 4K 封面 JPEG 约 1.36–1.41 MB），mmap/munmap 长度一致。SMNU 两项子菜单连续写入 `bss[41]`（`sub_dur`）和 `bss[42]`（`sub_cov`），源码用 `_Static_assert(offsetof(...) == 41/42)` 锁死偏移。`lp_on` 在清空状态结构体前先把这两个子菜单字节存进局部变量、清零后再写回，保证关再开主开关不丢菜单选择。
- **指令安全**：`lp_thm_size_hook` 为纯叶子函数，反汇编 **`bl/blx` 为 0**；全模块扫描 `$t` 代码段 **0 NEON/VFP、0 `udiv/sdiv`、0 `mrc/mcr`**，无外部未定义符号，`flags = 0x24`（`FLAG_RELOC | FLAG_SUBMENU`）。

## 产物结构与验证

### `LVxxxxx.JPG` 结构

| 段 | 内容 |
| --- | --- |
| `FFD8` + APP1 XMP | `GCamera:MicroVideo=1`、`MicroVideoVersion="1"`、`MicroVideoPresentationTimestampUs="0"`、`MicroVideoOffset`（遵循 Google MicroVideo 规范，表示**从文件末尾倒推的 MP4 字节数**，即 `文件总大小 − MP4 起点`） |
| 主封面 JPEG | 相机硬件编码的原生 `THMBNL/CxxxxT01.JPG`（1920×1080、3840×2160 或 1280×720） |
| 尾部内嵌 MP4 | `Cxxxx.MP4` 原始字节（`ftyp … moov` 与音频轨道原样拼在封面 JPEG `FFD9` 之后） |

### 真机实测记录（α7C FW 2.00 + Xiaomi 15 Ultra）

| 文件 | 测试版本 | 主封面实测尺寸 | 内嵌 MP4 `mvhd` 时长 | 手机「详情」/ 其他核验 |
| --- | --- | --- | --- | --- |
| `LV00006.JPG` | 1080p 封面 + 旧 2 秒档 | 1920×1080（577,125 B） | 4.320 s | 小米详情显示 **42.53 MB / 1920×1080 px / ILCE-7C**，体积未被压缩裁切；`MicroVideoOffset` 与实际 MP4 起点字节级一致 |
| `LV00008.JPG` | 4K 封面 + 旧 2 秒档 | 3840×2160（1,415,068 B） | 4.320 s | 小米详情显示 **39.17 MB / 3840×2160 px**，原文件名保留；`MicroVideoOffset` 字节级一致 |
| `LV00010.JPG` | v1.1 一体版（`10秒` 档 + `1080p` 封面） | 1920×1080 | **10.080 s** | 结构校验通过，`MicroVideoOffset` 与实际 MP4 长度完全一致 |

### 已知限制与未决项（如实说明）

- **长按播放**：早期 1280×720 封面版已在 Xiaomi 15 Ultra 相册确认识别为动态照片且长按播放正常；1080p / 4K 高清封面的 `LV` 文件已确认小米能正确读取封面分辨率与保留完整 MP4 体积，但**高清封面版的相册长按播放效果尚未拿到最终截图回执**，以真机实测为准。
- **「超清预览」按钮不出现属正常**：小米相册的「超清预览」是给 4800 万 / 1 亿像素级大图在放大 100% 时做局部重解码的功能。4K 封面为 830 万像素、JPEG 约 1.4 MB，解码压力小，不触发该按钮是正常的；直接双指放大看文字细节即可。
- **4K 封面与 4K 视频源的区别**：「4K 封面」是让硬件编码器输出 3840×2160 的缩略图。如果录像源本身是 1080p（例如非 U3 卡被相机原生拒绝录 4K 100M 视频），4K 封面是由 1080p 画面硬件放大编码的，细节解析力上限受源限制；插 U3/UHS-II 卡录 4K 视频源时可获得原生 4K 源画质。
- 非 U3 卡拍 4K 视频弹出 U3 提示是索尼原生限制，与模块无关。
- **竖拍裁切**：部分手机相册会对非常规比例或竖构图画面做居中裁切铺满显示，建议横构图拍摄。
- **录制中按红键** = 普通停录（模块检测不到自动停录流程的新 MP4 完成态时按原逻辑处理），不保证触发封装；建议让它自动停录。
- 一定时间内的并发拍摄：同一时间只处理最近一段新片段，请等浮层结束后再拍下一段。

## 构建与校验

目录自包含：`livephoto.c`、`mod_v2.ld`、`reference_layout_fw200.txt`、`pack_smod.py`、`check_neon.py`。

```bash
python3 -m pip install ziglang capstone
./build.sh            # 默认生成 ./LivePhoto.mod 并自动运行 tools/verify_livephoto.py
```

链接时出现 `warning: cannot find entry symbol _start` 属正常（模块入口由 `--on/--off/--hook` 指定）。`check_neon.py` 只扫描 ELF `STT_FUNC` 符号范围检查 NEON；更严格的完整 `$t` 段反汇编核验请自行用 Capstone 扫描（注意用精确助记符匹配 `in ('bl', 'blx')`，避免把 `blo` 条件跳转误算成 `bl`）。

校验工具（纯 Python 标准库，无需第三方包）：

```bash
# 校验模块结构、Hook 表、RLC1 与 SMNU 子菜单表校验和
python3 tools/verify_livephoto.py LivePhoto.mod

# 同时校验相机拍出的 LV 文件封面尺寸、MicroVideoOffset 与内嵌 MP4 mvhd 真实时长
python3 tools/verify_livephoto.py LivePhoto.mod --lv LV00010.JPG
```

提交的 [`LivePhoto.mod`](LivePhoto.mod)（**15,796 字节**，SHA-256 `8c20961c58a2c1bf16d3d35e27cfcbb2e9ed9e50a4cde64efc305ce608b67b4a`）已在仓库根目录经 `bash build.sh` 干净构建复现字节级一致，并写入 SD 卡核对哈希通过（2027-01-02）。

## 探索过程与归档资料

- [`docs/cover-quality-exploration.md`](docs/cover-quality-exploration.md)：完整的封面画质「机内直出」探索报告，包含为什么淘汰「先拍 20MP 静照再录像」（无 Dual Rec、衔接丢片/空白 3.5–4.5s）、HDFilter 纯软件 JPEG 软编码（`nice 19` 拖成 32–46 秒、看门狗黑屏风险）、`YcPinNotify` 逐帧 YUV 抓帧探针（证实只下发参数不搬像素）等路线，以及逆向定位 `0x289DF2` 时排除的假线索。
- [`archive/probe_ta_tb_20270102/README.md`](archive/probe_ta_tb_20270102/README.md)：早期 8 轮「先拍照再录像」探针源码与日志归档。
- 独立小模块 `ThmHD.mod` / `Thm4K.mod`（单封面钩，324 字节）是探索阶段产物，其能力已全部合并进本模块并通过 `封面` 子菜单选择，不再需要单独安装。

License: [PolyForm Noncommercial 1.0.0](../../LICENSE)（非商用 + 署名，见 [NOTICE](../../NOTICE)）。
