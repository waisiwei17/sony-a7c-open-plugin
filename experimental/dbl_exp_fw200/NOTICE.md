# DblExp module — notices and third-party licenses

This folder is a source contribution from **zxc8023xiao-cell** (`a7c-look-focus-dualexp` v0.11.14). The original DblExp code and the prebuilt `DblExp.mod` are contributed under the MIT License (see `LICENSE`). The repository as a whole is distributed under PolyForm Noncommercial 1.0.0; attribution and the original MIT grant are preserved here.

## Own code

- `dbl_mod.c` — DblExp v0.11.14 (in-camera double exposure, WriteStill hook, 5 blend modes, synced ghost OSD, 2× upsampled main).
- `mod_rt.h`, `stub.c`, `mod_v2_bss.ld`, `build_dblexp.py` — A7C MLV2 runtime/build glue from the same v0.11.14 source tree.
- `Copyright (c) 2026 A7C LOOK contributors` — MIT (full text in `LICENSE`).

## Third-party / upstream

1. **`fp_jpeg.h`** — freestanding zero-libc Baseline JPEG decoder/encoder for ARMv7 Cortex-A5 SMOD v2 mods. Upstream: [`AlphaPrism-dev/prism-mods`](https://github.com/AlphaPrism-dev/prism-mods), file `mods/film_sims/film_post_mod/fp_jpeg.h` (repository snapshot referenced by the author: `14965ae2`), MIT License.
   ```
   MIT License

   Copyright (c) 2026 ivica00

   Permission is hereby granted, free of charge, to any person obtaining a copy
   of this software and associated documentation files (the "Software"), to deal
   in the Software without restriction, including without limitation the rights
   to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
   copies of the Software, and to permit persons to whom the Software is
   furnished to do so, subject to the following conditions:

   The above copyright notice and this permission notice shall be included in all
   copies or substantial portions of the Software.

   THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
   IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
   FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
   AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
   LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
   OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
   SOFTWARE.
   ```
2. **`pack_smod.py`** — SMOD v1/v2 packer. Its own header states:
   > Self-contained MIT SMOD v1/v2 packer for Sony ILCE-7C (alpha7C) Mod Loader v2.
   > Derived from ivica00/bionz-x-research (MIT, commit 5fcef14f0c441312f91a66c4a91d5572081e1b00):
   > tools/research/pack_mod.py + tools/research/pack_mod_v2.py
3. References / design inspiration (not bundled code): `nolan2628/ZVE10-Plugin`, `PCIEARIA/A6400-Extra-Menu` (in-camera double exposure idea), and the A6400/α7C mod community's research on `MprIf::WriteStill` / `VdfIf::update_osd`.

No Sony firmware binaries are included. DblExp is not an official Sony feature. Only ILCE-7C / FW 2.00. Use at your own risk.
