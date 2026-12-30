"""Inspect SMOD from disk and run its actual Thumb routines in Unicorn."""
import hashlib
import json
from pathlib import Path
import struct
import unittest

from unicorn import Uc, UC_ARCH_ARM, UC_MODE_THUMB, arm_const as arm

from exif_fixture import exif, jpeg_prefix

# The checked-in symbol offsets let Unicorn run the shipped module without
# the SDK or private libraries. build.sh --test compares both files to a rebuild.
HERE = Path(__file__).resolve().parent
MOD = (HERE.parent / "PlaybackAF.mod").read_bytes()
META = json.loads((HERE / "manifest.json").read_text())
if hashlib.sha256(MOD).hexdigest() != META["sha256"]:
    raise ValueError("PlaybackAF.mod does not match the test symbol table")
SYMS = META["symbols"]
CODE = MOD[68:68 + META["code_bytes"]]
BASE, SRC, OUT, END = 0x400000, 0x460000, 0x490000, 0x4ff000


def fnv(data):
    h = 2166136261
    for byte in data:
        h = (h ^ byte) * 16777619 & 0xffffffff
    return h


def jpeg(**options):
    return jpeg_prefix(exif(6000, 4000, **options))


def raw(point, *, order="<", size=(6000, 4000), **options):
    """Bare IFD at the MakerNote start, as in the two native ARW variants."""
    data = bytearray(exif(*size, point=point, order=order, **options)[6:])
    note = data.index(b"SONY DSC ")
    start = note + 12
    n = struct.unpack_from(order + "H", data, start)[0]
    data[note:note + 2 + 12*n] = data[start:start + 2 + 12*n]
    return bytes(data)


class Package(unittest.TestCase):
    def test_only_off_by_default_playback_module(self):
        self.assertEqual(len(MOD), META["file_bytes"])
        title = struct.unpack_from("<4sII32s6I", MOD)
        self.assertEqual(title, (b"SMOD", 2, 36, b"Playback AF".ljust(32, b"\0"),
                                 len(CODE), fnv(CODE), 160 * 1024, 1, 1, 0))
        self.assertEqual(SYMS["__smod_bss"], len(CODE))
        self.assertEqual(SYMS["pa_life"], 1)
        self.assertEqual({n for n in SYMS if n.startswith("st_")},
                         {"st_quot", "st_len", "st_frame", "st_zero", "st_copy", "st_photo_path"})
        for token in [b"shoot-", b"/tmp_bt", b"/dev/tty", b".CSV", b"Backup.bin",
                      b"GalleryTouch", b"/dev/mem", b"/proc/self/mem", b".log"]:
            self.assertNotIn(token, CODE)

    def test_only_three_library_relocations(self):
        table = MOD[68 + len(CODE):]
        self.assertEqual(struct.unpack_from("<4sHH", table), (b"RLC1", 3, 3))
        refs = {}
        for index in range(3):
            item = struct.unpack_from("<I", table, 104 + 4 * index)[0]
            slot, offset = item >> 24, item & 0xffffff
            self.assertLess(slot, 3)
            lo, hi, lib = struct.unpack_from("<II24s", table, 8 + 32 * slot)
            self.assertEqual(hi - lo, 4096)
            self.assertEqual(struct.unpack_from("<I", CODE, offset)[0], lo)
            refs[lib.rstrip(b"\0").decode()] = offset
        self.assertEqual(refs, {"libObj.so": SYMS["pa_obj"], "libInfraFsys.so": SYMS["pa_fs"],
                                "viewUnified2.so": SYMS["pa_view"]})
        self.assertEqual(fnv(table[:116]), struct.unpack_from("<I", table, 116)[0])
        menu = table[120:]
        self.assertEqual(struct.unpack_from("<4sBBHI", menu), (b"SMNU", 2, 0, 0, 0))
        self.assertEqual(len(menu), 12 + 136*2 + 4)
        self.assertEqual(fnv(menu[:-4]), struct.unpack_from("<I", menu, len(menu)-4)[0])
        for i, row in enumerate([(b"Frame color", b"Green", b"Yellow"),
                                 (b"Rotation", b"Follow Camera", b"Unrotated", b"Use EXIF")]):
            fmt = "<BB2x24s" + "18s" * (len(row) - 1)
            n, default, *fields = struct.unpack_from(fmt, menu, 12 + i*136)
            self.assertEqual((n, default), (len(row) - 1, 0))
            self.assertEqual(tuple(v.rstrip(b"\0") for v in fields), row)


class Arm(unittest.TestCase):
    def setUp(self):
        self.cpu = Uc(UC_ARCH_ARM, UC_MODE_THUMB)
        self.cpu.mem_map(BASE, 0x100000)
        self.cpu.mem_write(BASE, CODE)

    def call(self, name, *args):
        uc = self.cpu
        uc.reg_write(arm.UC_ARM_REG_SP, END - 4096)
        uc.reg_write(arm.UC_ARM_REG_LR, END | 1)
        for reg, value in zip([arm.UC_ARM_REG_R0, arm.UC_ARM_REG_R1,
                               arm.UC_ARM_REG_R2, arm.UC_ARM_REG_R3], args):
            uc.reg_write(reg, value)
        for i, value in enumerate(args[4:]):
            uc.mem_write(END - 4096 + 4*i, struct.pack("<I", value))
        uc.emu_start(BASE + SYMS[name], END, count=400000)
        self.assertEqual(uc.reg_read(arm.UC_ARM_REG_PC), END)
        return uc.reg_read(arm.UC_ARM_REG_R0)

    def read(self, data, kind=1):
        self.cpu.mem_write(SRC, data)
        ok = self.call("pa_focus", SRC, len(data), kind, OUT)
        values = struct.unpack("<9I", self.cpu.mem_read(OUT, 36))
        if not ok:
            self.assertFalse(any(values))
            return None
        return values


class Decoder(Arm):
    def test_real_layout_points_and_native_bounds(self):
        for order in ("<", ">"):
            for w, x, y in [(5328, 3205, 2016), (6000, 3000, 2050)]:
                data = raw((x, y), order=order, size=(w, 4000))
                self.assertEqual(self.read(data, 2), (w, 4000, 1, w, 4000, x, y, 0, 0))
                self.assertIsNone(self.read(jpeg_prefix(b"Exif\0\0" + data)))
            self.assertEqual(self.read(jpeg(point=(3206, 2000), order=order))[5:7], (3206, 2000))
            self.assertEqual(self.read(jpeg(point=(127, 63), reference=(300, 200),
                                            zone=(25, 14), order=order))[3:], (300, 200, 127, 63, 25, 14))

    def test_orientation_and_panel_clip(self):
        for orient, (cx, cy) in enumerate([(160, 120), (480, 120), (480, 360), (160, 360),
                                             (249, 120), (391, 120), (391, 360), (249, 360)], 1):
            self.assertTrue(self.read(jpeg(point=(1500, 1000), orient=orient)))
            self.assertEqual(self.call("st_frame", OUT, 2, 0, 0, 1, OUT + 256), 1)
            x, y, w, h = struct.unpack("<4i", self.cpu.mem_read(OUT + 256, 16))
            self.assertAlmostEqual(x + w / 2, cx, delta=1)
            self.assertAlmostEqual(y + h / 2, cy, delta=1)
            self.assertEqual(self.call("st_frame", OUT, 2, 1, 0, 1, OUT + 256), 1)
            x, y, w, h = struct.unpack("<4i", self.cpu.mem_read(OUT + 256, 16))
            self.assertEqual((x + w / 2, y + h / 2), (160, 120))

    def test_unsupported_models_bad_points_and_empty_notes(self):
        for data in (jpeg(), jpeg(point=(0, 0)), jpeg(point=(6000, 9)), jpeg(point=(1, 4000)),
                     jpeg(point=(7, 8), orient=9), jpeg(point=(1, 3), model="ILCE-7CM2"),
                     jpeg(point=(2, 4), model="ZV-E10"),
                     jpeg(point=(1, 2)).replace(b"SONY DSC ", b"OTHER DSC "),
                     jpeg(point=(3, 2)).replace(b"SONY\0", b"FAKE\0"),
                     jpeg(point=(7, 1)).replace(b"Exif", b"exif"),
                     b"\xff\xd8\xff\xe1\x00\x00\xff\xd9", b"\xff"*130, bytes(131073)):
            self.assertIsNone(self.read(data))
        self.assertIsNone(self.read(jpeg(point=(12, 1)), 2))
        self.assertIsNone(self.read(raw((12, 1)), 1))
        self.assertIsNone(self.read(raw((12, 1)), 0))

    def test_boundaries_offsets_and_app1(self):
        for order in ("<", ">"):
            data = jpeg(point=(140, 100), order=order)
            for cut in (0, 1, 2, 8, 12, 20, len(data) - 3):
                self.assertIsNone(self.read(data[:cut]))
            for field, kind in [(0x2027, 3), (0x8769, 4), (0x927c, 7), (0x110, 2)]:
                pos = data.index(struct.pack(order + "HH", field, kind))
                for sub in (4, 8):
                    self.assertIsNone(self.read(data[:pos+sub] + b"\xff"*4 + data[pos+sub+4:]))
            self.assertTrue(self.read(data[:2] + b"\xff\xff\xe0\x00\x04XY" + data[2:]))
            self.assertIsNone(self.read(data[:2] + b"\xff\xda\x00\x02" + data[2:]))
            self.assertIsNone(self.read(data[:2] + b"\xff\xd9" + data[2:]))
            self.assertIsNone(self.read(data[:-20] + bytes(8)))
            self.assertIsNone(self.read(raw((1, 2), order=order)[:36], 2))

    def test_directory_and_card_paths(self):
        for path, kind in [(r"A:\DCIM\100MSDCF\DSC01234.JPG", 1),
                           (r"A:\DCIM\101MSDCF\_DSC2255.ARW", 2),
                           (r"B:\DCIM\103MSDCF\TRIP0001.jpg", 1),
                           (r"A:\DCIM\100MSDCF\DSC0001.JPG.bak", 0),
                           (r"A:\DCIM\100MSDCF\..\DSC0011.JPG", 0),
                           (r"A:\PRIVATE\M4ROOT\CLIP\C0001.MP4", 0)]:
            self.cpu.mem_write(SRC, path.encode() + b"\0")
            self.assertEqual(self.call("st_photo_path", SRC), kind)
