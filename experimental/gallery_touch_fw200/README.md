# Gallery Touch for α7C FW 2.00

[GalleryTouch.mod](GalleryTouch.mod) adds touch navigation to playback on the
**original Sony α7C (ILCE-7C), firmware 2.00**. It uses the camera's playback
screens and zoom levels. It starts **OFF** and works with Menu Touch Full.

This is an optional community experiment. Use the matching firmware only.
The α7C II, α7CR and other firmware revisions have different internals.

## Install and remove

1. Confirm **Setup → Version** and an existing [SD boot installation](../../README_EN.md).
   Back up the card. Turn off any older Gallery Touch build and disconnect USB.
2. Shut down, wait for the access lamp to go out and remove the battery for
   at least 30 seconds. Use a card reader to copy only
   [`GalleryTouch.mod`](GalleryTouch.mod) to `SD:/mods/GalleryTouch.mod`.
   Keep one copy. Other mods and boot files can stay in place.
3. Safely eject and insert the card, replace the battery and start the camera.
   Turn on Sony's **Touch Operation**. Open the last star tab and choose
   **Mods → Gallery Touch → Mod Status → ON**. Use the wheel and center button.
4. Press **Play** and open a still photo. Start with two or more photos in
   the current view. Swipe horizontally across the middle of the screen.
5. To disable, set **Mod Status** to **OFF**. To remove, follow the same
   shutdown procedure and remove just this file. The loader's `A7C_OFF`
   option is covered in the [main guide](../../README_EN.md).

## Playback controls

| View | Gesture | Action |
| --- | --- | --- |
| Single photo | Swipe left or right, or tap a side edge halfway up | Next or previous image |
| Single photo | Swipe up or down | Cycle DISP or open the index |
| Single photo | Double-tap or spread two fingers | Magnify at the tap or near the initial midpoint |
| Single photo | Bring two fingers together and lift both | Open the index |
| Single photo | Drag horizontally across the lower image above the footer | Browse several photos |
| 9- or 25-image index | Tap a thumbnail, then tap the selected tile again | Select, then open |
| Index | Swipe vertically or horizontally | Move through rows or pages |
| Index | Spread two fingers around a tile and lift both | Open the tile under the initial midpoint |
| Enlarged photo | Spread or pinch | Zoom in or out, including with one finger stationary |
| Enlarged photo | Drag the center or use the right edge vertically | Pan or adjust zoom |
| Enlarged photo | Close a wide pinch almost completely | Exit zoom |
| Movie | Tap Play or use the on-screen controls | Play, pause, move through the clip or adjust volume |

### Pinch speed

In **Gallery Touch → Pinch speed**, press the center button to cycle the
four choices. The setting applies to the next pinch on an enlarged photo.
Try **Smooth** first. Choose **Fine** for smaller changes or **Fast** for
more travel. **Classic** gives the smallest response.

| Setting | Change in finger separation per step | Minimum time between steps |
| --- | ---: | ---: |
| Classic | 55 px | 90 ms |
| Fine | 32 px | 55 ms |
| Smooth (default) | 20 px | 30 ms |
| Fast | 14 px | 22 ms |

Distances use the 640 × 480 touch coordinates. Zoom is stepped. The camera
controls magnification and redraw timing. Lifting either finger cancels
unsent zoom steps. Ordinary one-finger panning remains available.

### Image metadata

> [!CAUTION]
> The native Rating, Rotate and Protect tools can change files. Test on
> copies. A rating change can take effect immediately, before Enter.

Open each tool from the camera's Playback menu. A hold lasts 0.65–1.2 s
and acts once on release. Hold an edge in the rating editor to change
the rating by one step. To undo it, restore the previous value. Hold the
Rotate icon for one rotation. In Protect, tap Mark or the checkbox to
toggle the current selection. Use the camera buttons at confirmation
dialogs. Gallery Touch never confirms deletion or bulk operations.

## Verification

- **Real camera** — Tested on an original ILCE-7C running FW 2.00 with the
  v1.0 English SD loader. Confirmed photo navigation, DISP switching,
  thumbnail selection and two-finger zoom. The mod title and the first
  speed label were renamed after that test. The 13,104-byte executable
  payload, three guards and five relocation entries are identical.
- **Offline** — Checked the renamed file in an emulated FW 2.00 session
  with Menu Touch Full enabled. Compared playback frames against button
  and single-step controls. The paired touch input is a test fixture.
  Exact zoom counts, every speed and all metadata tools have not been
  independently verified on a physical camera.
- **Distribution file** — 13,540 bytes. SHA-256 before installation is
  `e7db3c97676daeb8e1bde50301741110a88818917d3119d4dc7259ffe0d8d519`.

## Build and test offline

From this directory, run the packed Thumb tests with Python 3.12 and
Unicorn 2.1.4. The tests supply controlled input and native call boundaries.
They do not access USB, a camera or an SD card.

```sh
python3 -m unittest discover -q
```

For a reproducible build use GNU `arm-linux-gnueabi-gcc` 13.3.0,
binutils 2.42 and the [Prism loader SDK](https://github.com/AlphaPrism-dev/prism-loader/tree/9db8837e238831e6dcabfca34293832d643fb744).
The script uses its SMOD v2 packer and linker script. Set `PRISM_ROOT`
to that checkout. `CROSS_COMPILE` and `PYTHON` override the tool prefix
and interpreter.

```sh
export PRISM_ROOT=/path/to/prism-loader
bash build.sh --test
```

With no arguments the script compares the rebuild to the supplied file.
`--test` also runs the tests. Pass a different output path to write a
separate build. The packer reads just three original instruction patterns
from the supplied mod and checks each against a pinned SHA-256. To rebuild
without it, set `ALPHAPRISM_MOD_LIBS` to a local directory containing the
original FW 2.00 `libObj.so`. That path verifies the complete library digest
and also lets tests execute the original dispatcher tail.

Community contribution by `@reproducepark` to
[sony-a7c-open-plugin](https://github.com/waisiwei17/sony-a7c-open-plugin).
See the project's [LICENSE](../../LICENSE) and [NOTICE](../../NOTICE).
