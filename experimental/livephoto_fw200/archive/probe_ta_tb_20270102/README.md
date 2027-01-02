# 归档：红键「先拍照再录像」路线探针（T-A / T-B / C 路线）— 2027-01-02

## 归档原因
用户决定放弃「按下红键先拍一张照片再录视频（C 路线 / T-A）」的探索，
恢复此前已验证可用的正式版 `LivePhoto.mod`（sha256 `6f7b1ba7…fac3`）。

## 关键结论（为什么放弃）
1. A7C 无 Dual Rec：录像中注入 S2 拍不出静照（LPRxProbe 实测，6s 无新 DSC）。
2. 远程键码：`0x1a00000c`(MOV_REC) 只能停录，`0x1a000014`(PC_MOV_REC) 才能起录。
3. 注入起录首帧延迟 b ≈ 1.2–1.7s（暖/冷），文件 4MiB 可见 ≈ 首帧 + 1.88s。
4. S2 拍 20MP 后写卡约 2.2s：
   - gap < 1.4s 起录键被忽略（LPTaProbe R0/R1）；
   - gap ≥ 1.4s 起录被接受但吞掉尚未落盘的照片（LPTaProbe R2，DSC 丢失）。
5. 因此「红键先拍照再录」无法达成无损衔接：Δ ≈ 3.5–4.5s（需等照片写完再起录），
   或照片丢失。已定稿的正式方案（红键切 LivePhoto → 录制 → THMBNL 封面合成）零间隙，
   不再改动。

## 目录内容
- `src/`     探针源码 `lp_probe*.c`、`lp_probe_tail*.inc`（基于 lp_mod.c 的派生版本）
- `scripts/` 探针构建脚本 `build_probe*.sh`
- `build/`   探针产物 `LP*Probe.elf/.mod`、`lp_probe*.o`
- `logs/`    探针日志 `LPPROBE.log.*`（e3e4 / rectry / tryhit / pc_noop / pc_ok / rxprobe / ta）
- `logs/LPPROBE.log.tb_*.log` 若存在：LPTbProbe 最后一轮日志（未及跑完即归档）

## 在仓库中的位置
- 正式版源码：[`../../livephoto.c`](../../livephoto.c)（原 `src/lp_mod.c`）
- 正式版二进制：[loochard/sony-a7c-livephoto](https://github.com/loochard/sony-a7c-livephoto)（15,468B，sha `6f7b1ba7…fac3`；本仓库实验目录不重复存放二进制）
- 本归档仅收录探针源码 / 构建脚本 / 日志；探针 `.elf` / `.o` / 探针 `.mod` 成品与
  `backup/C0120_probe.mp4`（25MB 录影实测样本）属本地中间产物，未入库。
