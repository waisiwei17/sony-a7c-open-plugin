# LivePhoto for α7C FW 2.00

**LivePhoto.mod**（独立仓库：[loochard/sony-a7c-livephoto](https://github.com/loochard/sony-a7c-livephoto)）
让 α7C 一键拍「动态照片」：按一下**录制键（红圈）**，
相机自动录下 2–5 秒（默认 2 秒，可在 `Mods → LivePhoto → 时长` 修改）→ 自动停录 →
把这段 MP4 与静态封面（相机自带 `THMBNL` 缩略图）+ XMP 元数据**纯字节**封装成一个
`LV0000x.JPG`。安卓相册（已在 Xiaomi 15 Ultra 上验证）直接识别为动态照片并可播放。

> **仅限 Sony α7C（ILCE-7C）原厂固件 `2.00` + 本项目的 SD boot loader。**
> 其他固件或机型（α7C II / α7CR 等）未测试，请勿安装。
>
> **实验模块（Experimental）：** 不随 `v1.2.0` 的 `sd-boot` / `all-mods` / `update-only`
> 压缩包分发。本仓库仅保留源码与探针归档供审阅，**二进制下载与完整说明见独立仓库
> [loochard/sony-a7c-livephoto](https://github.com/loochard/sony-a7c-livephoto)**——请先读完下面的注意事项再下载。
>
> **中文速览**：按红圈键 → 自动录 2 秒（或子菜单里的 3/4/5 秒）→ 停录 → 屏幕显示
> 「实况照片处理中」进度条 → 在 `SD:/LIVPHOTO/` 生成 `LV00001.JPG`（之后 `LV00002` … 自动顺延）。
> 产物目录实际叫 **`LIVPHOTO`**（`LIVEPHOTO` 9 个字符会被相机 FAT 拒绝，模块自动回退）。

## 安装与使用

1. 确认相机已装好本项目的 SD boot loader（见 [主 README](../../README.md)）。
2. **关机**，取出 SD 卡，用读卡器把 `LivePhoto.mod`（从 [独立仓库](https://github.com/loochard/sony-a7c-livephoto) 下载）复制到
   `SD:/mods/LivePhoto.mod`（卡上只保留一份，其他 mod 和引导文件不动）。
3. 安全弹出，插卡，开机。进入 `MENU → Mods → LivePhoto`：
   - `Mod Status → ON` 启用；
   - `时长` 可循环 `2 秒 → 3 秒 → 4 秒 → 5 秒`（默认 2 秒；重启相机后回到 2 秒，
     该子菜单值不持久化）。
4. 回到拍摄界面，按**录制键（红圈）**：相机开始录视频，到设定时长后自动停录。
5. 录制结束后屏幕出现进度浮层「实况照片处理中 正在写入 xx%」（约 2.6 秒后消失）。
6. 结果在 `SD:/LIVPHOTO/`：
   - 首次 `LV00001.JPG`，之后 `LV00002.JPG`、`LV00003.JPG`…（序号自动顺延）。
   - 把文件拷进手机相册（如 `DCIM/Camera`）即可作为动态照片播放。

> 原录制片段仍保留在 `DCIM/1xxxxxxx/Cxxxx.MP4`，不会被删除或修改。

## 注意事项与已知限制

- **目录名是 `LIVPHOTO`（8 字符）**，不是 `LIVEPHOTO`。相机 FAT 层拒绝 9 字符目录名
  （`Fsys_Mkdir` 返回 `0x80000041`），模块启动时按
  `/LIVEPHOTO → /LIVPHOTO → /LIVEPHO → /DCIM` 依次尝试并记入 `LP.log`，实际落在 `/LIVPHOTO`。
  已有该目录时 `Fsys_Mkdir` 返回 `0x80000022`，属正常。
- **录制中按红键 = 停录**（录制键本身是启停复用的），不会生成照片。
- **没有 Dual Rec**：α7C 录像中按快门拍不出静照。封面取自相机自带的 `THMBNL`
  缩略图（与视频同一段画面），不是单独拍摄的另一张照片。
- **不转码**：封装只是字节追加（JPEG + XMP + THMBNL + 原始 MP4，MP4 含 `moov` 与音频/rtmd 轨道原样），
  画质不受影响。竖拍/不同比例下部分手机相册会「居中裁切铺满」显示，建议横构图拍摄。
- **耐心等浮层消失**（或确认 `LIVPHOTO/LVxxxxx.JPG` 已出现）再关机或拔卡。
- 异常时可查看 `SD:/mods/LP.log` 日志（`lp_done` / `lp_err` / `lp_autostop` 等行）。
- 一定时间内的并发拍摄：同一时间只处理最近一段新片段，请等浮层结束后再拍下一段。

## 产物结构（LV0000x.JPG）

| 段 | 内容 |
| --- | --- |
| `FFD8` | JPEG 起始 |
| APP1 `XMP`（含 `GCamera:/MicroVideo*` 标记） | `MicroVideo=1`、`MicroVideoOffset`=尾部 MP4 字节数 |
| APP1 / APP2 等 | 相机 `THMBNL/CxxxxT01.JPG` 去掉 2 字节长度头作为封面缩略图 |
| 尾部 | `Cxxxx.MP4` 原始字节（`ftyp … moov … meta`，与卡上原 MP4 逐字节相同，含 `moov` 与音频） |

`len(文件) - MicroVideoOffset` 即 MP4 起点（紧接 JPEG 段之后的 `ftyp`）。

## 实现要点

- 单个 SMOD v2 模块：入口 `lp_on` / `lp_off`，`lp_cfg(reason=2)` 处理子菜单变更；`--bss 8192`；
  `--submenu-item "时长:0:2秒|3秒|4秒|5秒"`（flags `0x24` = RELOC | SUBMENU）。
- 后台 worker 线程轮询 CLIP 目录的新片段；到达设定时长（`stop_ms`）后通过
  `libObj` 的 `osal_snd_msg` 向 QID `0x7A0020` 注入 16 字节按键消息
  `{key=0x1A00000C (KEY_REMOTE_MOV_REC), 0, status, 0}`（press 1 → 90ms → release 0）自动停录。
- 停录判定：文件大小稳定且文件尾 32KB 内出现 `moov` 标识（录制中无 `moov`，停录后才追加）。
- 完成后纯字节拼装 JPEG/XMP/THMBNL/MP4 写出 `LIVPHOTO/LVxxxxx.JPG`；序号扫描现有 `LV*` 取最大值 +1。
- 原生 HUD 进度浮层复用 `wgtsys` 层/标签与 ticker 的 `on_animate` 插槽（每 80ms 轮询 worker 进度）。
- **无 NEON、无变量除法**（cortex-a5 没有硬件 NEON / `udiv`）：构建时 `check_neon.py` 只扫描
  `STT_FUNC` 符号范围，命中即失败。模块 ELF 在 vaddr 0 链接、无动态重定位，
  因此**禁止任何静态指针表**，字符串一律字面量直传。

## 构建

目录自包含：`livephoto.c`、`mod_v2.ld`、`reference_layout_fw200.txt`、`pack_smod.py`、`check_neon.py`。

```bash
python3 -m pip install ziglang capstone
./build.sh            # 生成 LivePhoto.mod
```

真机验证过的二进制 `LivePhoto.mod`（**15,468 字节**，SHA-256
`6f7b1ba7a72b563a76e05e39951ed8a8d5fb7e8c48a56fd0ae119091cdb2fac3`）保存在独立仓库
[loochard/sony-a7c-livephoto](https://github.com/loochard/sony-a7c-livephoto)，本目录不重复提交二进制。
用当前工具链（zig 0.17.1）重新构建可能得到不同的字节布局/长度（功能等价），
请以独立仓库中的验证版本为准。

## 验证记录（真机 α7C FW 2.00）

- 自动停录版（v6）：录 `C0113.MP4`，按红键后 **2074 ms** 自动停录（注入 `0x1A00000C` 成功），
  产物 `LV00001.JPG` 29,606,160 B = JPEG 段 239,753 B + MP4 29,366,407 B；
  独立校验尾部 MP4 与 `C0113.MP4` 逐字节一致，XMP `MicroVideoOffset` 正确；
  传入 Xiaomi 15 Ultra 相册识别为动态照片，播放正常。
- 目录回退修复后：`/LIVPHOTO/LV00001.JPG`（38,028,961 B）与 `LV00002.JPG`（33,792,979 B），
  序号顺延正常；两段尾部 MP4 分别与 `C0118.MP4` / `C0119.MP4` 逐字节一致。
- 时长子菜单（2–5 秒）随 v1.0 定稿（flags `0x24`，SMNU 单子菜单项，default 2 秒）。
- 未验证：除 α7C FW 2.00 以外机型/固件；α7C FW 2.03 地址不同，不适用。

## 「先拍照再录像」路线（已归档，未采用）

`archive/probe_ta_tb_20270102/` 保存了 8 轮探针源码、构建脚本与日志，记录
「按红键先拍一张照片再录视频」方案的探索与放弃原因：

- α7C 无 Dual Rec，录像中注入快门（S1/S2）拍不出静照；
- 注入 `0x1A000014`（KEY_REMOTE_PC_MOV_REC）才能起录（`0x1A00000C` 只能停录），
  起录到首帧延迟约 1.2–1.7 s；
- 拍 20MP 照片写卡约 2.2 s：不到 1.4 s 注入起录键会被忽略；1.4 s 后起录被接受
  但会吞掉尚未落盘的照片。两条路都不通，Δ 无法压到可接受范围。
- 结论：保留现有「红键直录 → 自动停录 → THMBNL 封面合成」方案（零间隙）。

详见 [`archive/probe_ta_tb_20270102/README.md`](archive/probe_ta_tb_20270102/README.md)。

## 下载

[**`LivePhoto.mod`**](https://github.com/loochard/sony-a7c-livephoto) — 15,468 字节 —
SHA-256 `6f7b1ba7a72b563a76e05e39951ed8a8d5fb7e8c48a56fd0ae119091cdb2fac3`

下载入口位于独立仓库 [loochard/sony-a7c-livephoto](https://github.com/loochard/sony-a7c-livephoto)
（二进制、源码、探针归档均在该仓库完整维护）。

安装前请确认：固件 `2.00`、已装 SD boot、卡上只放一份 `LivePhoto.mod`。
