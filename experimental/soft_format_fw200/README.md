# SoftFormat (`experimental/soft_format_fw200`)

**软格式化** —— 适用于 **Sony α7C 一代（`ILCE-7C`）固件 `Ver. 2.00`** 的独立可选插件（`SMOD v2 + AUTO_ON + SUBMENU`，零 Hook、零 libc、零绝对重定位）。

## 解决什么问题

使用相机原厂「格式化」会连同 SD 卡根目录的 `mods/`、`ZVC/` 等插件与滤镜目录一并清除。`SoftFormat.mod` 挂在 `MENU` 第 7 页 `Mods` 中，可在不破坏分区表与插件目录的前提下快速清空拍摄媒体。

## 核心功能与安全边界

- **入口**：`MENU` → 第 7 页 `Mods` → **`软格式化`** → **`执行`：`待机` → `开始清理`**
- **一键清理目录**：调用 `/usr/lib/libInfraFsys.so`（动态解析 `/proc/self/maps` + 前 8 字节指令签名校验）的原生 `Fsys_RmdirRecursive`，删除：
  - `DCIM`、`PRIVATE`、`MP_ROOT`、`AVF_INFO`、`CROP`
- **永久白名单保护（大小写不敏感，绝不删除）**：
  - `mods`、`ZVC`、`SOUNDS`、`A7C_OFF`、`A7C_OFF.TXT`、`.`、`..`
- **可视化完成反馈**：
  - 清理完成后自动发送 `KEY_MENU` 收起菜单回到取景界面；
  - 菜单退出完成后（延迟 6 帧）在取景画面顶部居中弹出 **3.5 秒橙框双行中文提示**：
    - `软格式化完成  已删 X 项`
    - `拍摄一张图片后即可完成清理`
- **不修改** `/setting/Backup.bin`、FAT32/exFAT 分区表或任何机身持久化文件。

## 构建产物

| 文件 | 大小 | SHA-256 |
| --- | ---: | --- |
| `SoftFormat.mod` | `4,252 B` | `5582d4bb5380fb5b747eacc2d5a6de9d56844b720d8afda629b55290dc0b08ac` |

## 安装与使用

1. 将 `SoftFormat.mod` 复制到 SD 卡 `SD:/mods/SoftFormat.mod`；
2. 插回相机并**拔电池静置 30 秒以上冷启动**；
3. 进入 `MENU` → `Mods` → `软格式化` → 将 `执行` 从 `待机` 切到 `开始清理`；
4. 菜单自动关闭并弹出提示条，**随手拍 1 张照片**即可让相机彻底刷新目录与剩余可拍张数缓存。

> **注意**：本插件依赖原厂 `libInfraFsys.so` 与 `libObj.so` 偏移，**仅适用于 `ILCE-7C` 固件 `Ver. 2.00`**；如 SD 卡出现文件系统异常需重建 FAT32/exFAT，仍请使用相机原厂格式化（提前备份 `mods/` 与 `ZVC/`）。

---

## English Summary

**SoftFormat.mod** is a standalone optional mod (`SMOD v2`, zero hooks, zero libc, `4,252 B`) for **Sony α7C (`ILCE-7C`) FW 2.00** that clears shooting media (`DCIM`, `PRIVATE`, `MP_ROOT`, `AVF_INFO`, `CROP`) via Sony's verified `libInfraFsys.so` `Fsys_RmdirRecursive` API while strictly protecting plugin directories (`mods`, `ZVC`, `SOUNDS`, `A7C_OFF`, `A7C_OFF.TXT`, case-insensitive).

After cleaning, it automatically closes the menu (`KEY_MENU`) and shows a centered 3.5-second `ux::wgtsys` toast banner reminding the user to take 1 photo to refresh the camera's directory cache. Verified on real `ILCE-7C` FW 2.00 hardware.

## License

Contributed under the repository's license terms (**PolyForm Noncommercial License 1.0.0**).
