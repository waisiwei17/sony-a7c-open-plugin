"""Fault injection at the normal file service, UI model and Linux I/O boundaries.

Runs the packaged code in a private Unicorn address space. The virtual display
has just two writable layers. No file, device or guest I/O passes through.
"""
from pathlib import Path
import os
import struct
import unittest

from unicorn import UC_HOOK_CODE, UC_HOOK_INTR, arm_const as arm
from test_module import Arm, BASE, SYMS, jpeg, raw

OBJ, VIEW, FS = 0x2000000, 0x4000000, 0x5000000
BSS = BASE + SYMS["__smod_bss"]
MANAGER, LIST, PHOTO, NAME = [0x4a0000 + 4096*i for i in range(4)]
SCREEN = [0x800000, 0x900000]
RELOCATED = [0xa00000, 0xb00000]
SIZE = 640 * 480 * 2
NORMAL = (b"00800000-00896000 rw-s 22ab2000 fc:07 289       /dev/stream\n"
          b"00900000-00996000 rw-s 22b48000 fc:07 289       /dev/stream\n")
SONY = {
    OBJ+0x10be54: "create", OBJ+0x109508: "join", OBJ+0x10f350: "delay",
    VIEW+0x1869c4: "init", VIEW+0x185984: "query", VIEW+0x230f74: "param",
    VIEW+0x230f6c: "string", VIEW+0x186224: "release", FS+0x18d50: "drive",
    FS+0x1e410: "open", FS+0x18f1c: "read", FS+0x18e54: "close",
}


def words(*args):
    return struct.pack("<" + str(len(args)) + "I", *args)


def pixel(x, y):
    return 2 * (640*y + x)


class Runtime(Arm):
    def setUp(self):
        super().setUp()
        c = self.cpu
        for name, base, size in [("pa_obj", OBJ, 0x1500000), ("pa_view", VIEW, 0xd40000),
                                 ("pa_fs", FS, 0x70000)]:
            c.mem_map(base, size)
            c.mem_write(BASE + SYMS[name], words(base))
        for base in SCREEN + RELOCATED:
            c.mem_map(base, SIZE)
        c.mem_write(OBJ + 0x1488fdc, words(MANAGER))
        c.mem_write(MANAGER, words(1, *[0]*7, LIST))
        c.mem_write(LIST, words(0, PHOTO, 0xb8, 0))
        c.mem_write(PHOTO, words(VIEW + 0xb14698, 5, 0, 0, 0, 0, 0xb8, 0,
                                 VIEW + 0x300809, MANAGER))
        c.mem_write(VIEW + 0xd2ea28, words(0x30010))
        c.hook_add(UC_HOOK_INTR, self.syscall)
        for address in SONY:
            c.hook_add(UC_HOOK_CODE, self.api, begin=address, end=address)
        self.maps = NORMAL
        self.drive = 65
        self.filename = b"DSC00032.JPG"
        self.content = jpeg(point=(1500, 1000))
        self.events, self.paths = [], []
        self.fault = self.during = None
        self.fds = set()
        self.pipe = b""
        self.writes = 0
        self.quota = 300
        self.replacements = 0

    def args(self):
        return tuple(self.cpu.reg_read(r) for r in (arm.UC_ARM_REG_R0, arm.UC_ARM_REG_R1,
                                                     arm.UC_ARM_REG_R2, arm.UC_ARM_REG_R3))

    def string(self, addr):
        return bytes(self.cpu.mem_read(addr, 64)).split(b"\0")[0]

    def api(self, uc, address, size, _):
        name = SONY[address]
        self.events.append(name)
        a, b, c, d = self.args()
        result = 0
        if name == "query":
            self.assertEqual((a, d), (233, 0))
            self.assertIn(b, (0xd03, 0xd02))
            self.request = b
            result = int(self.fault != "query")
        elif name == "param":
            self.assertEqual(b, 0x11fffe27 if self.request == 0xd03 else 0x11fffe26)
            result = NAME
        elif name == "string":
            data = b"100MSDCF" if self.request == 0xd03 else self.filename
            uc.mem_write(NAME, data + b"\0")
            result = NAME if self.fault != "string" else 0
        elif name == "drive":
            self.assertEqual(self.string(a), b"/dev/mmca")
            result = self.drive
        elif name == "open":
            self.assertEqual(c, 1)
            self.paths.append(self.string(a))
            uc.mem_write(b, words(11))
            result = int(self.fault == "open")
        elif name == "read":
            self.assertEqual((a, b % 64, c), (11, 0, 131072))
            self.assertTrue(BSS <= b <= BSS + 160*1024 - c)
            uc.mem_write(b, self.content)
            result = -1 if self.fault == "read" else len(self.content)
            if self.during:
                self.during()
        elif name == "close":
            self.assertEqual(a, 11)
            result = int(self.fault == "close")
        elif name == "create":
            self.assertEqual((b, c, d), (0, BASE + SYMS["pa_worker"], BSS))
            uc.mem_write(a, words(77))
            result = int(self.fault == "create")
        elif name == "delay":
            uc.mem_write(BSS + 4, words(0))  # request OFF after the first poll
        elif name == "join":
            self.assertEqual((a, b), (77, 0))
        uc.reg_write(arm.UC_ARM_REG_R0, result & 0xffffffff)
        uc.reg_write(arm.UC_ARM_REG_PC, uc.reg_read(arm.UC_ARM_REG_LR))

    def syscall(self, uc, exc, _):
        n = uc.reg_read(arm.UC_ARM_REG_R7)
        a, b, c, _ = self.args()
        result = 0
        if n == 241:  # sched_setaffinity for the calling thread only
            self.assertEqual((a, b), (0, 4))
            self.assertEqual(uc.mem_read(c, b), words(1))
            self.events.append("affinity")
            if self.fault == "affinity":
                result = -22
        elif n == 359:
            self.assertTrue(self.fds.isdisjoint((7, 8)))
            self.assertEqual(b, 0x80800)
            if self.fault == "pipe":
                result = -24
            else:
                self.fds.update((7, 8))
                uc.mem_write(a, words(7, 8))
                self.pipe = b""
                self.replacements += 1
        elif n == 5:
            self.assertEqual((self.string(a), b, c), (b"/proc/self/maps", 0x80000, 0))
            self.assertNotIn(9, self.fds)
            self.unread = self.maps
            self.fds.add(9)
            result = 9
        elif n == 6:
            self.fds.remove(a)
        elif n == 3 and a == 9:
            self.assertIn(a, self.fds)
            result = min(c, self.quota, len(self.unread))
            uc.mem_write(b, self.unread[:result])
            self.unread = self.unread[result:]
        elif n == 4:
            self.assertEqual((a, len(self.pipe)), (8, 0))
            self.assertIn(a, self.fds)
            self.assertLessEqual(c, 4096)
            if self.fault == "lost-view" and b == PHOTO:
                result = -14
            else:
                self.pipe = bytes(uc.mem_read(b, c))
                result = c
        elif n == 3:
            self.assertEqual((a, c), (7, len(self.pipe)))
            self.assertIn(a, self.fds)
            uc.mem_write(b, self.pipe)
            result = c
            self.pipe = b""
        elif n in (145, 146):
            self.assertIn(a, self.fds)
            self.assertEqual(a, 8 if n == 146 else 7)
            self.assertLessEqual(c, 288)
            spans = list(struct.iter_unpack("<II", uc.mem_read(b, 8*c)))
            for loc, length in spans:
                self.assertTrue(any(base <= loc < loc+length <= base+SIZE for base in SCREEN + RELOCATED))
            if n == 146:
                self.assertFalse(self.pipe)
                if self.fault == "lost-screen":
                    result = -14
                else:
                    self.pipe = b"".join(uc.mem_read(loc, size) for loc, size in spans)
                    result = len(self.pipe)
            else:
                self.writes += 1
                for loc, length in spans:
                    uc.mem_write(loc, self.pipe[:length])
                    self.pipe = self.pipe[length:]
                    result += length
                    if self.fault == "short":
                        self.fault = None
                        break
        else:
            self.fail(f"Unexpected guest syscall {n}")
        uc.reg_write(arm.UC_ARM_REG_R0, result & 0xffffffff)

    def ticks(self, n=2):
        self.cpu.mem_write(BSS+4, words(1))   # run the poll function as an isolated unit
        for _ in range(n):
            self.call("pa_tick", BSS)
        self.assertEqual(self.events.count("init"), self.events.count("release"))

    def points(self, *expected):
        for base in SCREEN:
            frame = self.cpu.mem_read(base, SIZE)
            for x, y, value in expected:
                self.assertEqual(struct.unpack_from("<H", frame, pixel(x, y))[0], value)
            if not expected:
                self.assertFalse(any(frame))

    def test_stable_selection_redraw_and_restore(self):
        self.ticks(1)
        self.assertFalse(self.paths)
        self.ticks(3)
        self.points((138,104,0x1f5f), (160,120,0))
        self.assertEqual(self.paths, [b"A:\\DCIM\\100MSDCF\\DSC00032.JPG"])
        self.assertEqual(self.writes, 2)
        self.cpu.mem_write(SCREEN[1], bytes(SIZE))
        self.ticks(1)
        self.assertEqual(self.writes, 3)
        self.filename = b"DSC00031.ARW"
        self.content = raw((4500,3000))
        self.ticks(1)
        self.points()
        self.ticks(1)
        self.points((458,344,0x1f5f), (138,104,0))
        self.cpu.mem_write(BSS, b"\x01")
        self.ticks()
        self.points((458,344,0xff2f))
        self.filename = b"DSC00030.JPG"
        self.content = jpeg()
        self.ticks(8)
        self.points()
        self.assertEqual(self.events.count("read"), 4)

    def test_opaque_pixels_belong_to_sony(self):
        for base in SCREEN:
            self.cpu.mem_write(base + pixel(138,104), b"\xff\xff\x00\x23\x5f\x1f")
        self.ticks()
        self.points((138,104,0xffff),(139,104,0x1f5f))
        for base in SCREEN:
            self.cpu.mem_write(base + pixel(141,104), b"\x0f\xf0")
        self.call("pa_clear", BSS)
        self.points((138,104,0xffff),(139,104,0x2300),(140,104,0x1f5f),(141,104,0xf00f))

    def test_menu_index_zoom_movie_dialog_unknown(self):
        self.cpu.mem_write(MANAGER, words(2))
        for view in [0x5e, 0xdb, 0x79, 0x78, 0x28, 0x8e, 0xa0, 0x8c, 0xff]:
            self.cpu.mem_write(LIST + 16, words(0, 0, 0, 0))
            self.ticks()
            self.points((138,104,0x1f5f))
            self.cpu.mem_write(LIST + 16, words(0, PHOTO+256, view, 0))
            self.ticks(1)
            self.points()
        self.cpu.mem_write(LIST + 16, bytes(16))
        self.cpu.mem_write(VIEW + 0xd2e9d0, b"\x01")
        self.ticks()
        self.points()

    def test_still_playback_after_fn_with_cached_shutter_setting(self):
        self.cpu.mem_write(VIEW + 0xd2ea28, words(0x8020000))  # shooting Fn
        self.cpu.mem_write(VIEW + 0xd2e9e8, words(1))
        self.ticks()
        self.assertFalse(self.paths)
        for flags in (0x30010, 0x10410):
            self.cpu.mem_write(VIEW + 0xd2ea28, words(flags))
            self.ticks()
            self.points((138, 104, 0x1f5f))
            self.cpu.mem_write(VIEW + 0xd2ea28, words(0x20000))  # live view
            self.ticks(1)
            self.points()

    def test_mr_and_nonzero_ev_keep_marker_in_still_playback(self):
        for mr in (0, 0x01000000, 0x02000000, 0x04000000):
            # Include the nonzero EV + WB + focus distance snapshot from #27.
            for flags in (0x10010, 0x18010, 0x38410):
                with self.subTest(mr=hex(mr), flags=hex(flags)):
                    self.cpu.mem_write(VIEW + 0xd2ea28, words(flags | mr))
                    self.ticks()
                    self.points((138, 104, 0x1f5f))
        self.assertEqual(self.events.count("read"), 1)
        self.movie_dial()
        self.cpu.mem_write(VIEW + 0xd2ea28, words(0x02000000 | 0x8000 | 0x30c10))
        self.ticks()
        self.points((138, 104, 0x1f5f))

    def test_multiple_mr_bits_and_unknown_flags_still_hide_marker(self):
        self.ticks()
        self.points((138, 104, 0x1f5f))
        for extra in (0x03000000, 0x05000000, 0x06000000, 0x07000000, 0x08000000, 0x20):
            with self.subTest(extra=hex(extra)):
                self.cpu.mem_write(VIEW + 0xd2ea28, words(0x18010 | extra))
                self.ticks()
                self.points()
        self.assertEqual(self.events.count("read"), 1)

    def movie_dial(self):
        # Suspended recording view below a still, as observed in Gallery Touch #20.
        rec = PHOTO + 0x800
        self.cpu.mem_write(VIEW + 0xd2ea28, words(0x10810))
        self.cpu.mem_write(MANAGER, words(2))
        self.cpu.mem_write(LIST + 16, words(0, rec, 0x78, 0))
        self.cpu.mem_write(rec, words(VIEW + 0xb0a548, 3, 0, 0, 0, 0, 0x78, 1,
                                      VIEW + 0x19dfe5, MANAGER, VIEW + 0xb0a6fc))
        return rec

    def test_movie_dial_navigation_and_return_to_stills(self):
        self.movie_dial()
        self.cpu.mem_write(VIEW + 0xd2e9e8, words(1))
        self.ticks()
        self.points((138, 104, 0x1f5f))
        self.cpu.mem_write(VIEW + 0xd2ea28, words(0x30c10))
        self.filename = b"DSC00031.ARW"
        self.content = raw((4500, 3000))
        self.ticks()
        self.points((458, 344, 0x1f5f), (138, 104, 0))
        self.cpu.mem_write(VIEW + 0xd2ea28, words(0x10800))  # Movie standby
        self.ticks(1)
        self.points()
        self.cpu.mem_write(MANAGER, words(1))
        self.cpu.mem_write(VIEW + 0xd2ea28, words(0x30010))
        self.ticks()
        self.points((458, 344, 0x1f5f))

    def test_movie_dial_rejects_live_recording_and_mismatched_views(self):
        rec = self.movie_dial()
        for address, bad in (
            (rec, 0), (rec + 4, 5), (rec + 24, 0xb8), (rec + 32, 0),
            (rec + 36, 0), (rec + 40, 0), (LIST + 20, rec + 1),
            (MANAGER, 1), (VIEW + 0xd2ea28, 0x10010), (VIEW + 0xd2ea28, 0x10830),
            (VIEW + 0xd2e9d0, 1),
        ):
            with self.subTest(address=hex(address), value=bad):
                saved = bytes(self.cpu.mem_read(address, 4))
                self.cpu.mem_write(address, words(bad))
                self.ticks()
                self.points()
                self.cpu.mem_write(address, saved)
        self.cpu.mem_write(MANAGER, words(3))
        for view in (0x78, 0xdb, 0x28):
            self.cpu.mem_write(LIST + 32, words(0, rec, view, 0))
            self.ticks()
            self.points()
        self.assertFalse(self.paths)

    def test_recording_resumes_during_photo_read(self):
        rec = self.movie_dial()
        self.during = lambda: self.cpu.mem_write(rec + 4, words(5))
        self.ticks()
        self.assertEqual(self.events.count("close"), 1)
        self.assertEqual(self.writes, 0)
        self.points()

    def test_changes_during_read_discard_the_result(self):
        self.during = lambda: setattr(self, "filename", b"DSC00031.JPG")
        self.ticks()
        self.points()
        self.assertEqual(self.events.count("close"), 1)
        self.during = lambda: self.cpu.mem_write(VIEW+0xd2ea28, words(0))
        self.ticks()
        self.points()
        self.assertEqual(self.events.count("close"), 2)

    def pose(self, turns):
        # Quarter-turns requested by the single-photo view, after Sony's
        # Display Rotation setting has been applied to the body orientation.
        self.cpu.mem_write(PHOTO + 0x16c, words(turns))

    def test_turn_same_photo_without_reading_again_or_leaving_a_trail(self):
        self.ticks()
        original = [bytes(self.cpu.mem_read(base, SIZE)) for base in SCREEN]
        for turns, corner in [(3, (233, 338)), (2, (458, 344)),
                              (1, (375, 98)), (0, (138, 104))]:
            self.pose(turns)
            self.ticks(1)
            self.points((*corner, 0x1f5f))
            for x, y in [(138, 104), (233, 338), (458, 344), (375, 98)]:
                if (x, y) != corner:
                    self.points((x, y, 0))
        self.assertEqual(original, [bytes(self.cpu.mem_read(base, SIZE)) for base in SCREEN])
        self.assertEqual(self.events.count("read"), 1)

    def test_portrait_turn_cancels_file_rotation_and_survives_navigation(self):
        self.filename = b"DSC00032.ARW"
        self.content = raw((1500, 1000), orient=6)
        self.ticks()
        self.points((375, 98, 0x1f5f))
        self.pose(3)
        self.ticks(1)
        self.points((138, 104, 0x1f5f), (375, 98, 0))
        self.filename = b"DSC00031.JPG"
        self.content = jpeg(point=(4500, 3000), orient=8)
        self.ticks()
        self.points((138, 104, 0x1f5f))
        self.pose(1)
        self.ticks(1)
        self.points((458, 344, 0x1f5f), (138, 104, 0))
        self.assertEqual(self.events.count("read"), 2)

    def test_turn_during_read_never_draws_old_orientation(self):
        self.during = lambda: self.pose(2)
        self.ticks()
        self.assertEqual(self.writes, 0)
        self.ticks(1)
        self.points((458, 344, 0x1f5f), (138, 104, 0))
        self.assertEqual(self.events.count("read"), 1)

    def test_every_exif_direction_and_display_turn_with_a_non_square_zone(self):
        # Reference point in percent of the upright photo. Rotate these
        # coordinates directly, independent of the module's EXIF mapping.
        upright = [(20, 25), (80, 25), (80, 75), (20, 75),
                   (25, 20), (75, 20), (75, 80), (25, 80)]
        for exif, (x, y) in enumerate(upright, 1):
            self.filename = f"DSC{exif:05}.JPG".encode()
            self.content = jpeg(point=(1200, 1000), orient=exif, zone=(600, 800))
            portrait = exif >= 5
            for turn in range(4):
                with self.subTest(exif=exif, turn=turn):
                    self.pose(turn)
                    self.ticks(1 if turn else 2)
                    width, height = (56, 48) if portrait else (64, 96)
                    cx = 178 + 284*x//100 if portrait else 640*x//100
                    left, top = cx - width//2, 480*y//100 - height//2
                    self.points((left, top, 0x1f5f),
                                (left+width-1, top+height-1, 0x1f5f),
                                (left-1, top, 0), (left, top-1, 0))
                    x, y = 100-y, x
                    portrait = not portrait
        self.assertEqual(self.events.count("read"), 8)

    def test_turn_preserves_firmware_redraw_and_does_not_revive_missing_af(self):
        self.ticks()
        for surface in SCREEN:
            self.cpu.mem_write(surface + pixel(138, 104), b"\xff\xff")
        self.pose(1)
        self.ticks(1)
        self.points((138, 104, 0xffff), (375, 98, 0x1f5f))
        self.filename = b"DSC00030.JPG"
        self.content = jpeg()
        self.ticks()
        self.pose(3)
        self.ticks()
        self.points((138, 104, 0xffff), (375, 98, 0), (233, 338, 0))
        self.assertEqual(self.events.count("read"), 2)

    def test_turn_with_lost_surface_or_invalid_view_state(self):
        self.ticks()
        self.maps = b""
        self.pose(1)
        self.ticks(1)
        self.maps = NORMAL
        self.pose(3)
        self.ticks(1)
        self.points((233, 338, 0x1f5f), (138, 104, 0), (375, 98, 0))
        self.pose(0xffffffff)
        self.ticks()
        self.points()
        self.pose(0)
        self.ticks()
        self.points((138, 104, 0x1f5f))

    def test_rotation_override_and_invalid_settings(self):
        self.content = jpeg(point=(1500, 1000), orient=6)
        self.ticks()
        self.points((375, 98, 0x1f5f), (138, 104, 0))
        self.cpu.mem_write(BSS, b"\x01\x01")
        self.ticks()
        self.points((375, 98, 0), (138, 104, 0xff2f))
        self.pose(2)
        self.ticks()
        self.points((138, 104, 0xff2f))
        self.cpu.mem_write(BSS, b"\x00\x02")
        self.ticks()
        self.points((375, 98, 0x1f5f), (138, 104, 0))
        for settings in (b"\x02\x00", b"\x00\x03"):
            self.cpu.mem_write(BSS, settings)
            self.ticks()
            self.points()
        self.assertEqual(self.events.count("read"), 3)

    def test_wait_for_old_marker_restore_before_reading_next_photo(self):
        self.ticks()
        self.maps = b""
        self.filename = b"DSC00031.JPG"
        self.content = jpeg(point=(4500, 3000))
        self.ticks(3)
        self.assertEqual(self.events.count("read"), 1)
        self.maps = NORMAL
        self.ticks(1)
        self.points()
        self.ticks(1)
        self.points((458, 344, 0x1f5f), (138, 104, 0))
        self.assertEqual(self.events.count("read"), 2)

    def test_transient_failure_has_a_three_read_limit(self):
        for mode in ["read", "close", "open"]:
            self.events = []
            self.fault = mode
            self.ticks(8)
            self.points()
            self.assertEqual(self.events.count("open"), 3)
            self.assertEqual(self.events.count("close"), 0 if mode == "open" else 3)
            self.call("pa_clear", BSS)
        self.fault = None
        self.ticks()
        self.points((138,104,0x1f5f))

    def test_unsafe_names_and_unavailable_card(self):
        for self.filename in (b"", b"..\\A.JPG", b"DSC0011.MP4", b"A" * 53 + b".ARW"):
            self.ticks()
        self.filename = b"DSC00030.JPG"
        self.drive = 0
        self.ticks()
        self.drive = 65
        for self.fault in ("query", "string", "lost-view", "pipe"):
            self.ticks()
        self.assertFalse(self.paths)
        self.points()

    def test_missing_partial_duplicate_and_remapped_surfaces(self):
        for self.maps in (b"", NORMAL[:-1], NORMAL + NORMAL, NORMAL.replace(b"rw-s", b"r--s"),
                          NORMAL.replace(b"stream", b"stream2"), NORMAL.replace(b"896", b"895"),
                          NORMAL.replace(b"22ab2000", b"22ab3000")):
            self.ticks()
            self.points()
        self.maps = NORMAL
        self.quota = 1
        self.ticks(1)
        self.points((138,104,0x1f5f))
        self.assertEqual(self.writes, 2)

    def test_histogram_is_checked_on_each_buffer(self):
        for k in range(4):
            for side in range(2):
                for x in (514,563,612):
                    self.cpu.mem_write(SCREEN[1]+pixel(x,74+88*k+71*side), b"\x6f\x66")
        self.ticks()
        self.assertEqual(self.cpu.mem_read(SCREEN[0]+pixel(138,104),2),b"\x5f\x1f")
        self.assertEqual(self.cpu.mem_read(SCREEN[1]+pixel(138,104),2),b"\x00\x00")
        self.cpu.mem_write(SCREEN[1],bytes(SIZE))
        self.ticks(1)
        self.points((138,104,0x1f5f))

    def test_restore_uses_only_the_new_mappings(self):
        self.ticks()
        self.maps = NORMAL.replace(b"008", b"00a").replace(b"009", b"00b")
        for old, new in zip(SCREEN, RELOCATED):
            self.cpu.mem_write(new, bytes(self.cpu.mem_read(old, SIZE)))
            self.cpu.mem_unmap(old, SIZE)
        self.call("pa_clear", BSS)
        for base in RELOCATED:
            self.assertFalse(any(self.cpu.mem_read(base, SIZE)))
        self.assertEqual(self.writes, 4)

    def test_short_io_and_screen_loss_do_not_poison_the_next_poll(self):
        self.fault = "lost-screen"
        self.ticks()
        self.points()
        self.fault = "short"
        self.ticks()
        self.points()
        self.fault = None
        self.ticks(3)
        self.points((138,104,0x1f5f))
        self.assertGreaterEqual(self.replacements, 3)

    def test_worker_pins_cpu0_before_polling_and_sleeping(self):
        self.cpu.mem_write(BSS + 4, words(1))
        self.call("pa_worker", BSS)
        self.assertEqual(self.events[0], "affinity")
        self.assertEqual(self.events.count("affinity"), 1)
        self.assertIn("query", self.events)
        self.assertEqual(self.events[-1], "delay")
        self.assertFalse(self.fds)

    def test_affinity_failure_skips_poll_and_sleep_but_allows_join(self):
        self.cpu.mem_write(BSS + 4, words(1, 77))  # running, worker handle
        self.assertTrue(self.call("pa_begin", BSS + 12))
        self.fault = "affinity"
        self.call("pa_worker", BSS)
        self.assertEqual(self.events, ["affinity"])
        self.assertFalse(self.fds)
        self.call("pa_life", 0)
        self.call("pa_life", 0)
        self.assertEqual(self.events, ["affinity", "join"])

    def test_incompatible_body_closes_pipe_without_starting(self):
        self.call("pa_life", 1)
        self.assertFalse(self.events)
        self.assertFalse(self.fds)
        self.call("pa_life", 0)
        self.assertFalse(self.events)

    @unittest.skipUnless(os.environ.get("ALPHAPRISM_MOD_LIBS"), "private 2.00 ABI fixtures")
    def test_lifecycle_and_wrong_api_fingerprint(self):
        for base, name in [(OBJ,"libObj.so"),(VIEW,"viewUnified2.so"),(FS,"libInfraFsys.so")]:
            with (Path(os.environ["ALPHAPRISM_MOD_LIBS"]) / name).open("rb") as source:
                self.cpu.mem_write(base, source.read(204))
                for address in SONY:
                    if 0 < address - base < 0x400000:
                        source.seek(address - base)
                        self.cpu.mem_write(address, source.read(16))
        self.fault = "create"
        self.call("pa_life", 1)
        self.assertEqual(self.events, ["create"])
        self.assertFalse(self.fds)
        self.fault = None
        self.call("pa_life", 1)
        self.call("pa_life", 1)
        self.assertEqual(self.events, ["create","create"])
        self.call("pa_end", BSS + 12)
        self.call("pa_life", 0)
        self.call("pa_life", 0)
        self.assertEqual(self.events, ["create","create","join"])
        self.cpu.mem_write(FS+0x1e410, bytes(16))
        self.call("pa_life", 1)
        self.assertFalse(self.fds)
        self.assertEqual(self.events[-1], "join")
