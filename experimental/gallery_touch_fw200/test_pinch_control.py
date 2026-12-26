"""Exercise the packed SMNU variant through the real Thumb handlers."""
import unittest

import test_gestures as gestures
from test_gallery_touch import (
    DOWN, ENTER, INDEX, MOD, SYSTEM, TABLE, ZOOM_IN, ZOOM_OUT, stock_tail,
)


class PinchControl(unittest.TestCase):
    emit = gestures.Gestures.emit
    start = gestures.Gestures.start
    pair = gestures.Gestures.pair
    lift = gestures.Gestures.lift

    @classmethod
    def setUpClass(cls):
        cls.payload = MOD.read_bytes()
        cls.tail = stock_tail()

    def boot(self, speed=2, zoom=True, **kwargs):
        m = gestures.Gestures.boot(self, zoom=zoom, **kwargs)
        m.uc.mem_write(m.bss + 12, bytes([speed]))
        return m

    def test_same_travel_each_setting(self):
        for mode, count in enumerate((3, 5, 9, 12)):
            with self.subTest(mode=mode):
                m = self.boot(mode)
                self.start(m, 140, 500)
                for x in range(5, 91, 5):
                    self.pair(m, 140 + x, 500 - x, advance=100)
                self.assertEqual(m.keys, [ZOOM_OUT] * count)
                for x in range(85, -1, -5):
                    self.pair(m, 140 + x, 500 - x, advance=100)
                self.assertEqual(m.keys, [ZOOM_OUT] * count + [ZOOM_IN] * count)

    @staticmethod
    def wait(m, delay):
        m.clock = (m.clock + delay) & 0xFFFFFFFF
        m.drain()

    def test_intervals_and_fractional_motion(self):
        for speed, step, interval in ((1, 32, 55), (2, 20, 30), (3, 14, 22)):
            with self.subTest(speed=speed):
                m = self.boot(speed)
                self.start(m, 170, 470)
                self.pair(m, 170, 470 - step + 1)
                self.assertFalse(m.keys)
                self.pair(m, 170, 470 - 2 * step + 1)
                self.assertEqual(m.keys, [ZOOM_OUT])
                self.pair(m, 170, 470 - 2 * step, advance=interval - 2)
                self.assertEqual(m.keys, [ZOOM_OUT])
                self.wait(m, 1)
                self.wait(m, 0)
                self.wait(m, 200)
                self.assertEqual(m.keys, [ZOOM_OUT] * 2)

    def test_one_per_tick_even_on_a_large_move(self):
        m = self.boot()
        self.start(m)
        self.pair(m, 200, 439)
        for i in range(1, 6):
            self.wait(m, 0)
            self.wait(m, 29)
            self.assertEqual(m.keys, [ZOOM_OUT] * i)
            self.wait(m, 1)
        self.assertEqual(m.keys, [ZOOM_OUT] * 5)

    def test_quiet_ui_deadline_does_not_revive_old_motion(self):
        for idle_tick in (False, True):
            m = self.boot()
            self.start(m)
            self.pair(m, 200, 439)
            if idle_tick:
                self.wait(m, 161)
            self.pair(m, 201, 438, advance=175)
            self.wait(m, 55)
            self.assertEqual(m.keys, [ZOOM_OUT])
            self.pair(m, 210, 429)
            self.assertEqual(m.keys, [ZOOM_OUT] * 2)

    def test_reverse_discards_backlog(self):
        for reverse in (False, True):
            m = self.boot()
            self.start(m, 180, 460)
            sign = -1 if reverse else 1
            for delta in (50, 46, 40):
                self.pair(m, 180 + sign * delta, 460 - sign * delta, advance=8)
            self.wait(m, 30)
            first, last = (ZOOM_IN, ZOOM_OUT) if reverse else (ZOOM_OUT, ZOOM_IN)
            self.assertEqual(m.keys, [first, last])
            self.wait(m, 80)
            self.assertEqual(m.keys, [first, last])

    def test_continuous_single_lane_and_last_settled_sample(self):
        for lane in range(2):
            m = self.boot()
            self.start(m, 180, 460)
            for i in range(1, 13):
                self.emit(m, lane, gestures.SLIDE, (180 + 5 * i, 460 - 5 * i)[lane],
                          advance=12, stamp=i)
                if i == 4:
                    self.assertFalse(m.keys)
                if i == 5:
                    self.assertEqual(m.keys, [ZOOM_OUT])
            self.wait(m, 24)
            self.assertEqual(m.keys, [ZOOM_OUT] * 2)
            self.wait(m, 1)
            self.assertEqual(m.keys, [ZOOM_OUT] * 3)

    def test_vertical_diagonal_and_parallel(self):
        for dx, dy in ((0, 10), (6, 8)):
            m = self.boot()
            self.emit(m, 0, 1, 320 - 8 * dx, 240 - 8 * dy)
            self.emit(m, 1, 1, 320 + 8 * dx, 240 + 8 * dy)
            for i in range(9, 14):
                self.emit(m, 1, gestures.SLIDE, 320 + i * dx, 240 + i * dy, stamp=i)
                self.emit(m, 0, gestures.SLIDE, 320 - i * dx, 240 - i * dy, advance=1, stamp=i)
            self.assertEqual(m.keys, [ZOOM_IN] * 5)
        m = self.boot(3)
        self.start(m, 160, 480)
        for i, t in enumerate((-55, 47, -50, 52, -33, 40)):
            self.pair(m, 160 + t, 480 + t, advance=11, reverse=bool(i & 1))
        self.wait(m, 40)
        self.assertFalse(m.keys)

    def test_stationary_jitter_and_report_wrap(self):
        m = self.boot(3)
        m.clock = 0xFFFFFF60
        self.start(m, 150, 490)
        for i in (1, -1, 2, -2, 3, 0, 1):
            self.pair(m, 150 + i, 490 - i, advance=11)
        self.assertFalse(m.keys)
        self.pair(m, 157, 483, advance=42)
        self.assertEqual(m.keys, [ZOOM_OUT])

    def test_cancel_on_lift_handoff_or_new_press(self):
        for first in (True, False):
            m = self.boot()
            self.start(m)
            self.pair(m, 190, 449)
            self.lift(m, 190, 449, primary_first=first)
            self.wait(m, 35)
            self.start(m)
            self.wait(m, 45)
            self.assertEqual(m.keys, [ZOOM_OUT])

    def test_invalid_config_and_change_during_pinch(self):
        for speed in (0, 4, 255):
            m = self.boot(speed)
            self.start(m)
            m.uc.mem_write(m.bss + 12, b"\x03")
            self.pair(m, 170, 469)
            self.assertFalse(m.keys)
            self.pair(m, 180, 459)
            self.lift(m, 180, 459)
            self.start(m)
            self.pair(m, 157, 482)
            self.assertEqual(m.keys, [ZOOM_OUT] * 2)

    def test_stable_wb_and_foreground_change(self):
        for flags in (0x10410, 0x30410):
            m = self.boot()
            m.put(m.status, flags)
            self.start(m)
            self.pair(m, 180, 459)
            self.wait(m, 30)
            m.put(m.status, flags ^ 0x400)
            self.wait(m, 30)
            m.put(m.status, flags)
            self.pair(m, 200, 439)
            self.assertEqual(m.keys, [ZOOM_OUT] * 2)

    def test_guards_still_apply_to_deferred_steps(self):
        for reason in ("disabled", "overlay", "other", "invalid", "bounds",
                       "limit", "jump", "mask", "lifecycle", "full", "stale",
                       "view", "allocation", "release", "queued_release"):
            with self.subTest(reason=reason):
                m = self.boot()
                self.start(m)
                self.pair(m, 190, 449)
                if reason == "disabled":
                    m.touch = 0
                elif reason == "overlay":
                    m.put(TABLE + 8, 0x28)
                elif reason == "other":
                    m.put(SYSTEM + 0x4C4, 1)
                elif reason == "invalid":
                    self.emit(m, 2, gestures.SLIDE, 451)
                elif reason == "bounds":
                    self.emit(m, 1, gestures.SLIDE, 640)
                elif reason == "limit":
                    m.clock += 12001
                elif reason == "jump":
                    self.emit(m, 1, gestures.SLIDE, 241)
                elif reason == "mask":
                    self.emit(m, 1, gestures.SLIDE, 428, mask=2)
                elif reason == "lifecycle":
                    m.call(m.off, 0)
                    m.call(m.on, 1)
                    self.assertEqual(m.get(m.bss + 12), 2)
                elif reason == "full":
                    for i in range(17):
                        self.emit(m, 1, gestures.SLIDE, 449 - i, drain=False, advance=2)
                elif reason == "stale":
                    self.emit(m, 1, gestures.SLIDE, 445, drain=False)
                    m.clock += 251
                elif reason == "view":
                    m.put(INDEX + 4, 4)
                elif reason == "allocation":
                    m.alloc_ok = False
                elif reason == "release":
                    self.emit(m, 0, 0, 190)
                else:
                    self.emit(m, 0, gestures.SLIDE, 200, stamp=1, drain=False)
                    self.emit(m, 1, gestures.SLIDE, 439, stamp=1, drain=False)
                    self.emit(m, 1, 0, 439, drain=False, advance=1)
                self.wait(m, 32)
                m.alloc_ok = True
                m.touch = 1
                self.wait(m, 42)
                self.assertEqual(m.keys, [ZOOM_OUT])

    def test_cap_and_rearm(self):
        m = self.boot(3)
        self.start(m)
        for i in range(40):
            dx = 7 * (1 - (i & 1))
            self.pair(m, 150 + dx, 489 - dx, advance=50)
        self.assertEqual(m.keys, [ZOOM_OUT, ZOOM_IN] * 16)
        self.lift(m, 150, 489)
        self.start(m)
        self.pair(m, 157, 482)
        self.assertEqual(m.keys, [ZOOM_OUT, ZOOM_IN] * 16 + [ZOOM_OUT])

    def test_exit_remains_explicit_and_single_shot(self):
        m = self.boot(3)
        self.start(m, 150, 490)
        self.pair(m, 223, 417)
        self.pair(m, 299, 341, advance=5)
        self.wait(m, 45)
        self.pair(m, 180, 460)
        self.assertEqual(m.keys, [ZOOM_OUT, ENTER])

    def test_normal_photo_grid_and_first_zoom_thresholds(self):
        for speed in (1, 2, 3):
            m = self.boot(speed, zoom=False)
            self.start(m, 260, 380)
            self.pair(m, 233, 407)
            self.assertFalse(m.keys)
            self.pair(m, 232, 408)
            self.assertEqual(m.keys, [gestures.MAGNIFY])
            m.zoom()
            self.pair(m, 220, 420)
            self.pair(m, 204, 436)
            self.assertEqual(m.keys, [gestures.MAGNIFY, ZOOM_IN])
            m = self.boot(speed, zoom=False)
            self.start(m)
            self.pair(m, 192, 447)
            self.assertFalse(m.keys)
            self.pair(m, 193, 446)
            self.lift(m, 193, 446)
            self.assertEqual(m.keys, [DOWN])
            for side, center in ((3, 4), (5, 12)):
                m = self.boot(speed, zoom=False)
                m.index(side)
                self.start(m, 260, 420, mask=2)
                self.pair(m, 225, 455, mask=2)
                self.assertFalse(m.keys)
                self.lift(m, 225, 455, mask=2)
                self.assertEqual((m.keys, m.selections), ([ENTER], [center]))


if __name__ == "__main__":
    unittest.main()
