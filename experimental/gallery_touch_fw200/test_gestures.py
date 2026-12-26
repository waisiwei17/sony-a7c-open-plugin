"""Run multi-contact, scrub, rail and scroll cases on the packed Thumb mod.

The two lanes are calibrated input fixtures. They make no assumption about
the electrical behavior of a particular camera's touch panel.
"""
import unittest

from test_gallery_touch import (
    DOWN, ENTER, INDEX, LEFT, MOD, MOVE, PHOTO, PRESS, RECORD, RELEASE,
    RIGHT, SYSTEM, TABLE, UP, WIDGET, ZOOM_IN, ZOOM_OUT, Payload, stock_tail,
)

SLIDE = 0x80000001
MAGNIFY = 0x150103B2


class Gestures(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.payload = MOD.read_bytes()
        cls.tail = stock_tail()

    def boot(self, zoom=False, **kwargs):
        m = Payload(self, **kwargs)
        m.call(m.on, 1)
        m.put(PHOTO + 0x198, 28, 32)
        if zoom:
            m.zoom()
        return m

    def emit(self, m, lane, phase, x, y=235, *, advance=50, stamp=None, mask=0, drain=True):
        m.clock = (m.clock + advance) & 0xFFFFFFFF
        if stamp is None:
            stamp = m.clock & 65535
        xy = ((x & 65535) << 16) | (y & 65535)
        m.put(RECORD, 0x06000001, xy, phase, (stamp << 16) | lane, 0x1A1, mask)
        saved = bytes(m.uc.mem_read(RECORD, 24))
        before = len(m.ui), len(m.keys)
        m.call(m.input, 0xABCD)
        self.assertEqual((len(m.ui), len(m.keys)), before)
        self.assertEqual(m.records[-1], saved)
        if drain:
            m.drain()

    def start(self, m, x0=150, x1=489, y=235, mask=0):
        self.emit(m, 0, 1, x0, y, mask=mask)
        self.emit(m, 1, 1, x1, y, mask=mask)

    def pair(self, m, x0, x1, y=235, *, mask=0, advance=135, reverse=False):
        stamp = m.clock & 65535
        for i, lane in enumerate([1, 0] if reverse else [0, 1]):
            self.emit(m, lane, SLIDE, (x0, x1)[lane], y,
                      mask=mask, stamp=stamp, advance=advance if not i else 1)

    def lift(self, m, x0, x1, y=235, *, mask=0, primary_first=False):
        if primary_first:
            self.emit(m, 0, 0, x0, y, mask=mask, stamp=140)
            self.emit(m, 0, 1, x1, y, mask=mask, stamp=140, advance=0)
            self.emit(m, 1, 0, x1, y, mask=mask, stamp=140, advance=0)
            self.emit(m, 0, 0, x1, y, mask=mask)
        else:
            self.emit(m, 1, 0, x1, y, mask=mask)
            self.emit(m, 0, 0, x0, y, mask=mask)

    def test_two_moving_and_both_lift_orders(self):
        for reverse in (True, False):
            m = self.boot(True)
            self.start(m)
            for j in (1, 2, 3, 2, 1, 0):
                self.pair(m, 150 + 35 * j, 489 - 35 * j, reverse=reverse)
            self.lift(m, 150, 489, primary_first=reverse)
            m.drain()
            self.assertEqual(m.keys, [ZOOM_OUT] * 3 + [ZOOM_IN] * 3)

    def test_one_stationary_and_wraparound(self):
        for lane in (0, 1):
            m = self.boot(True)
            m.clock = 0xFFFFFF60
            self.start(m)
            self.emit(m, lane, SLIDE, 223 if lane == 0 else 418)
            m.clock += 24
            m.drain()
            self.assertFalse(m.keys)
            m.clock = (m.clock + 1) & 0xFFFFFFFF
            m.drain()
            m.drain()
            self.assertEqual(m.keys, [ZOOM_OUT])

    def test_vertical_and_diagonal_distance(self):
        m = self.boot(True)
        self.emit(m, 0, 1, 320, 120)
        self.emit(m, 1, 1, 320, 340)
        self.emit(m, 0, SLIDE, 320, 81, stamp=11)
        self.emit(m, 1, SLIDE, 320, 380, stamp=11, advance=1)
        self.assertEqual(m.keys, [ZOOM_IN])
        m = self.boot(True)
        self.emit(m, 0, 1, 220, 140)
        self.emit(m, 1, 1, 420, 340)
        self.emit(m, 0, SLIDE, 240, 160, stamp=15)
        self.emit(m, 1, SLIDE, 400, 320, stamp=15, advance=1)
        self.assertEqual(m.keys, [ZOOM_OUT])

    def test_parallel_translation_never_zooms(self):
        for zoom in (True, False):
            m = self.boot(zoom)
            self.start(m, 205, 415)
            for i, t in enumerate([-75, 0, 75, 0, -75, 0]):
                self.pair(m, 205 + t, 415 + t, reverse=bool(i & 1))
                m.clock += 100
                m.drain()
            self.lift(m, 205, 415)
            self.assertFalse(m.keys)

    def test_separate_sensor_frames_do_not_form_a_pair(self):
        m = self.boot(True)
        self.start(m, 205, 415)
        self.emit(m, 0, SLIDE, 144, stamp=65)
        self.emit(m, 1, SLIDE, 401, stamp=66, advance=1)
        self.emit(m, 1, SLIDE, 354, stamp=67, advance=2)
        m.clock += 30
        m.drain()
        self.assertFalse(m.keys)

    def test_same_batch_coalesces_before_posting(self):
        m = self.boot(True)
        self.start(m)
        self.emit(m, 0, SLIDE, 219, stamp=0, drain=False)
        self.emit(m, 1, SLIDE, 558, stamp=0, drain=False)
        self.emit(m, 1, SLIDE, 488, stamp=1, drain=False)
        self.emit(m, 0, SLIDE, 254, stamp=1, drain=False)
        m.drain(depth=0)
        self.assertEqual(m.keys, [ZOOM_OUT])

    def test_limit_clock_and_stationary_contact(self):
        m = self.boot(True)
        self.start(m)
        self.pair(m, 178, 462)
        self.pair(m, 206, 435, advance=48)
        self.assertEqual(m.keys, [ZOOM_OUT])
        m.clock += 42
        m.drain()
        m.clock += 500
        m.drain()
        self.assertEqual(m.keys, [ZOOM_OUT] * 2)
        for i in range(20):
            self.pair(m, 150, 489) if i % 2 == 0 else self.pair(m, 206, 435)
        self.assertEqual(len(m.keys), 12)

    def test_short_span_slop_and_close_exit(self):
        m = self.boot(True)
        self.start(m, 301, 340)
        self.pair(m, 250, 391)
        self.assertFalse(m.keys)
        m = self.boot(True)
        self.start(m, 150, 490)
        self.pair(m, 177, 463)
        self.assertFalse(m.keys)
        self.pair(m, 227, 413)
        self.pair(m, 299, 341)
        self.pair(m, 225, 415)
        self.lift(m, 225, 415)
        self.assertEqual(m.keys, [ZOOM_OUT, ENTER])

    def test_lift_cancels_pending_single_lane(self):
        m = self.boot(True)
        self.start(m)
        self.emit(m, 1, SLIDE, 398, stamp=11)
        self.emit(m, 1, 0, 398, stamp=11, advance=1)
        m.clock += 65
        m.drain()
        self.assertFalse(m.keys)

    def test_photo_entry_and_followup(self):
        m = self.boot()
        self.start(m, 252, 387)
        self.pair(m, 214, 425)
        self.pair(m, 192, 447)
        self.assertEqual(m.keys, [MAGNIFY])
        m.zoom()
        self.pair(m, 177, 462)
        self.pair(m, 139, 498)
        self.assertEqual(m.keys, [MAGNIFY, ZOOM_IN])

    def test_zoom_rejects_changed_input_or_focus(self):
        for stop in ("disabled", "dialog", "off", "old", "bogus", "jump", "lift",
                     "overflow", "stale", "bounds", "mask", "wrong_view", "phase"):
            with self.subTest(stop=stop):
                m = self.boot(True)
                self.start(m)
                if stop == "disabled":
                    m.touch = 0
                elif stop == "dialog":
                    m.put(TABLE + 8, 0x28)
                elif stop == "off":
                    m.call(m.off, 0)
                    m.call(m.on, 1)
                elif stop == "old":
                    m.clock += 12001
                elif stop == "bogus":
                    self.emit(m, 2, 1, 20)
                elif stop == "jump":
                    self.emit(m, 1, SLIDE, 245)
                elif stop == "lift":
                    self.emit(m, 1, 0, 489)
                elif stop == "overflow":
                    for i in range(18):
                        self.emit(m, 1, SLIDE, 489 - 5 * i, advance=5, drain=False)
                    m.drain()
                elif stop == "stale":
                    self.emit(m, 0, SLIDE, 211, drain=False)
                    m.clock += 251
                    m.drain()
                elif stop == "bounds":
                    self.emit(m, 1, SLIDE, 640)
                elif stop == "mask":
                    self.emit(m, 1, SLIDE, 452, mask=2)
                elif stop == "wrong_view":
                    m.put(INDEX + 4, 4)
                elif stop == "phase":
                    self.emit(m, 1, 0x10001, 410)
                self.pair(m, 200, 439)
                self.assertFalse(m.keys)

    def test_photo_to_grid_waits_for_real_mouse_release(self):
        for primary_first in (True, False):
            m = self.boot()
            self.emit(m, 0, 1, 130)
            m.send(PRESS, 130, 235, m.clock)
            self.emit(m, 1, 1, 510)
            self.pair(m, 180, 460)
            m.send(MOVE, 180, 235, m.clock)
            self.lift(m, 180, 460, primary_first=primary_first)
            self.assertFalse(m.keys)
            m.send(RELEASE, 180, 235, m.clock + 10)
            m.drain()
            m.drain()
            self.assertEqual(m.keys, [DOWN])

    def test_spread_opens_the_midpoint_in_either_grid(self):
        for side, target in ((3, 4), (5, 12)):
            for primary_first in (True, False):
                m = self.boot()
                m.index(side)
                self.start(m, 260, 420, mask=2)
                self.pair(m, 210, 470, mask=2)
                self.assertEqual((m.keys, m.selections), ([], []))
                self.lift(m, 210, 470, mask=2, primary_first=primary_first)
                self.assertEqual((m.keys, m.refreshes), ([ENTER], [target]))

    def test_pair_never_opens_an_invalid_or_replaced_tile(self):
        for reason in ("dialog", "layout", "scroll", "frame", "blank", "gutter", "return"):
            with self.subTest(reason=reason):
                m = self.boot()
                m.index(3)
                x = 245 if reason == "gutter" else 340
                self.start(m, x - 90, x + 90, mask=2)
                self.pair(m, x - 135, x + 135, mask=2)
                if reason == "dialog":
                    m.put(TABLE + 8, 0x28)
                elif reason == "layout":
                    m.rows = m.side = 5
                elif reason == "scroll":
                    m.put(WIDGET + 0x4AC, 24)
                elif reason == "frame":
                    m.selected += 1
                elif reason == "blank":
                    m.slots.remove(4)
                elif reason == "return":
                    self.pair(m, x - 90, x + 90, mask=2)
                self.lift(m, x - 135, x + 135, mask=2)
                self.assertEqual((m.keys, m.selections), ([], []))

    def test_photo_change_or_stuck_button_cancels_pending_index(self):
        for reason in ("timeout", "changed", "other", "touch", "off", "mismatch"):
            m = self.boot()
            self.start(m)
            self.pair(m, 212, 428)
            if reason == "timeout":
                m.put(SYSTEM + 0x4B0, 1)
            elif reason == "changed":
                m.put(PHOTO + 0x198, 29)
            elif reason == "other":
                m.put(SYSTEM + 0x4C4, 1)
            elif reason == "touch":
                m.touch = 0
            elif reason == "off":
                m.call(m.off, 0)
            elif reason == "mismatch":
                self.emit(m, 1, SLIDE, 101)
            self.lift(m, 212, 428)
            m.clock += 251
            m.put(SYSTEM + 0x4B0, 0)
            m.put(SYSTEM + 0x4C4, 0)
            m.drain()
            self.assertFalse(m.keys, reason)

    def test_no_pinch_on_other_playback_views(self):
        for setup in ("poster", "movie", "rotate", "protect", "protect_grid", "rating",
                      "rating_edit", "folder", "empty"):
            m = self.boot()
            if setup == "poster":
                m.cover()
            elif setup == "movie":
                m.movie()
            elif setup == "empty":
                m.empty()
            elif setup == "folder":
                m.folder(0xA9BCD616)
            else:
                m.editor(setup)
            kwargs = {"mask": 2} if setup in ("protect_grid", "folder") else {}
            self.start(m, 228, 426, **kwargs)
            self.pair(m, 188, 466, **kwargs)
            self.pair(m, 279, 376, **kwargs)
            self.lift(m, 279, 376, **kwargs)
            self.assertEqual((m.keys, m.selections), ([], []), setup)

    def test_real_moves_quarantined_until_primary_handoff_finishes(self):
        for virtual in (False, True):
            m = self.boot(True, virtual=virtual, bases=(0x36000000, 0x07000000, 0x13154000))
            self.emit(m, 0, 1, 130)
            m.send(PRESS, 130, 235, m.clock)
            self.emit(m, 1, 1, 510)
            self.pair(m, 165, 475)
            m.send(MOVE, 165, 235, m.clock)
            self.emit(m, 0, 0, 165)
            self.emit(m, 0, 1, 475, advance=0)
            self.emit(m, 1, 0, 475, advance=0)
            m.send(MOVE, 475, 235, m.clock)
            self.emit(m, 0, 0, 475)
            m.send(RELEASE, 475, 235, m.clock)
            m.send(MOVE, 32767, 32767, m.clock + 2, buttons=0)
            self.assertEqual(m.native_moves, [(130, 235, True)] * 2 + [(32767, 32767, False)])
            self.emit(m, 0, 1, 320)
            m.send(PRESS, 320, 235, m.clock)
            m.send(MOVE, 388, 245, m.clock + 50)
            self.assertEqual(m.native_moves[-1], (388, 245, False))
            self.assertEqual(m.keys, [ZOOM_OUT])

    def test_no_remap_on_alien_button_overlay_or_disabled_touch(self):
        for what in ("off", "dialog", "touch", "button", "other", "mouse"):
            m = self.boot(True)
            m.send(PRESS, 565, 130, 1000)
            if what == "off":
                m.call(m.off, 0)
            elif what == "dialog":
                m.put(TABLE + 8, 0x28)
            elif what == "touch":
                m.touch = 0
            elif what == "other":
                m.put(SYSTEM + 0x4C4, 1)
            m.send(MOVE, 565, 220, 1150, buttons=3 if what == "button" else 1,
                   mouse=1 if what == "mouse" else 0)
            self.assertEqual(m.native_moves, [(565, 220, False)])
            self.assertFalse(m.keys, what)

    def test_cancel_edge_click_on_second_contact_then_rearm(self):
        m = self.boot()
        m.send(PRESS, 555, 220, 1000)
        m.send(RELEASE, 555, 220, 1050)
        self.start(m, 520, 596, 220)
        self.lift(m, 520, 596, 220)
        m.send(3, 555, 220, 1390)
        self.assertEqual(m.keys, [])
        self.emit(m, 0, 1, 555, 220)
        m.send(PRESS, 555, 220, m.clock)
        self.emit(m, 0, 0, 555, 220)
        m.send(RELEASE, 555, 220, m.clock)
        m.send(3, 555, 220, m.clock + 310)
        self.assertEqual(m.keys, [RIGHT])

    def test_direct_spread_uses_native_position_at_the_starting_midpoint(self):
        for x0, x1, y in ((377, 518, 157), (139, 280, 310), (110, 299, 0),
                          (255, 495, 479), (67, 188, 93), (407, 601, 257)):
            with self.subTest(x0=x0, x1=x1, y=y):
                m = self.boot()
                m.position_widget()
                self.emit(m, 0, 1, x0, y)
                m.send(PRESS, x0, y, m.clock)
                self.emit(m, 1, 1, x1, y)
                self.pair(m, x0 - 57, x1 + 3, y)
                self.pair(m, x0 - 61, x1 + 12, y)
                self.assertEqual(m.centers, [((x0 + x1) // 2, y)])
                self.assertEqual(m.keys, [])

    def test_detached_coordinate_widget_uses_ordinary_magnifier(self):
        for field, value in ((WIDGET, 0), (WIDGET + 0x5C0, 0x39),
                             (SYSTEM + 0x4B8, 0), (SYSTEM + 0x4B4, 0)):
            m = self.boot()
            m.position_widget()
            m.put(field, value)
            self.emit(m, 0, 1, 140)
            m.send(PRESS, 140, 235, m.clock)
            self.emit(m, 1, 1, 304)
            self.pair(m, 98, 346)
            self.assertEqual(m.centers, [])
            self.assertEqual(m.keys, [MAGNIFY])

    def test_no_open_if_image_changed_between_contact_and_spread(self):
        m = self.boot()
        m.position_widget()
        self.start(m, 211, 368)
        m.put(PHOTO + 0x198, 27)
        self.pair(m, 172, 413)
        self.assertEqual((m.keys, m.centers), ([], []))

    def test_row_waits_only_while_the_same_finger_is_down(self):
        for action in ("loading", "no_focus", "release", "disabled", "late", "dialog",
                       "reversal", "column", "different_widget", "second_landing"):
            with self.subTest(action=action):
                m = self.boot()
                m.index(3, selected=0)
                m.raw(1, 329, 383)
                m.clock += 130
                m.raw(SLIDE, 329, 314)
                m.clock += 140
                if action == "no_focus":
                    m.selected = 0xFFFFFFFF
                else:
                    m.put(WIDGET + 0x573E, 1)
                m.raw(SLIDE, 329, 230)
                self.assertEqual(m.keys, [DOWN])
                m.selected = 3
                m.put(WIDGET + 0x573E, 0)
                if action == "release":
                    m.raw(0, 329, 230)
                elif action == "disabled":
                    m.touch = 0
                elif action == "late":
                    m.clock += 251
                elif action == "dialog":
                    m.put(TABLE + 8, 0x28)
                elif action == "reversal":
                    m.raw(SLIDE, 329, 310)
                elif action == "column":
                    m.selected = 4
                elif action == "different_widget":
                    m.widget = 0
                elif action == "second_landing":
                    self.emit(m, 1, 1, 494, 230, mask=2)
                m.clock += 45
                m.drain()
                m.clock += 140
                m.drain()
                expected = 2 if action in ("loading", "no_focus") else 1
                self.assertEqual(m.keys, [DOWN] * expected)

    def test_pair_suppresses_secondary_buttons_and_ignores_lingering_lift(self):
        for zoom in (False, True):
            for offset in (0x4B0, 0x4C4, 0x4D8, 0x4EC):
                m = self.boot(zoom)
                self.start(m, 206, 417)
                m.put(SYSTEM + offset, 2)
                self.pair(m, 156, 467)
                self.assertFalse(m.keys)
        m = self.boot()
        self.start(m)
        self.pair(m, 220, 420)
        m.clock += 1500
        self.lift(m, 220, 420)
        self.assertFalse(m.keys)

    def test_tap_updates_navigation_row_using_display_slot(self):
        for side, x, y, pitch in [(3, 339, 107, 126), (5, 227, 83, 75)]:
            m = self.boot()
            # Highlight numbers are deliberately different from display slots.
            positions = list(reversed(range(side * side)))
            m.index(side, selected=positions.index(1 + (side - 1) * side), slots=positions)
            m.put(INDEX + 0x1D8, side - 1)
            for row in range(side):
                m.tap(x, y + pitch * row)
                self.assertEqual(m.selected, positions.index(1 + row * side))
                self.assertEqual(m.get(INDEX + 0x1D8), row)
            self.assertEqual(m.keys, [])

    def test_navigation_row_requires_confirmed_normal_grid_selection(self):
        for reason in ("failed", "blank", "unknown_row", "protect"):
            with self.subTest(reason=reason):
                m = self.boot()
                if reason == "protect":
                    m.editor("protect_grid")
                else:
                    m.index(selected=6)
                prior = 0xFFFFFFFF if reason == "unknown_row" else 2
                m.put(INDEX + 0x1D8, prior)
                if reason == "failed":
                    m.accept_selection = False
                if reason == "blank":
                    m.slots[1] = 0xFFFFFFFF
                m.tap(339, 107)
                self.assertEqual(m.get(INDEX + 0x1D8), prior)
                self.assertEqual(m.refreshes, [1] if reason == "protect" else [])
                self.assertEqual(m.keys, [])

    def test_spread_synchronizes_the_row_before_opening(self):
        m = self.boot()
        m.index(5, selected=16)
        m.put(INDEX + 0x1D8, 3)
        self.start(m, 260, 420, y=158, mask=2)
        self.pair(m, 217, 463, y=158, mask=2)
        self.assertEqual(m.get(INDEX + 0x1D8), 3)
        self.lift(m, 217, 463, y=158, mask=2)
        self.assertEqual((m.refreshes, m.keys), ([7], [ENTER]))
        self.assertEqual(m.get(INDEX + 0x1D8), 1)

    def test_grid_spread_can_start_on_gutter_but_never_on_the_sidebar(self):
        m = self.boot()
        m.index()
        self.start(m, 245, 420, mask=2)
        self.pair(m, 190, 475, mask=2)
        self.lift(m, 190, 475, mask=2)
        self.assertEqual((m.refreshes, m.keys), ([4], [ENTER]))
        m = self.boot()
        m.index()
        self.start(m, 48, 260, mask=2)
        self.pair(m, 11, 310, mask=2)
        self.lift(m, 11, 310, mask=2)
        self.assertEqual((m.refreshes, m.keys), ([], []))

    def test_coalesced_release_cannot_fire_after_an_intervening_touch(self):
        m = self.boot()
        self.start(m)
        self.pair(m, 208, 425)
        m.put(SYSTEM + 0x4B0, 1)
        self.lift(m, 208, 425)
        self.emit(m, 0, 1, 375)
        m.put(SYSTEM + 0x4B0, 0)
        m.drain()
        self.assertFalse(m.keys)

    def test_pending_spread_cannot_survive_a_reversal(self):
        m = self.boot()
        m.index()
        self.start(m, 240, 440, mask=2)
        self.pair(m, 190, 490, mask=2)
        self.emit(m, 1, SLIDE, 407, mask=2, advance=10)
        self.lift(m, 190, 407, mask=2)
        self.assertEqual((m.selections, m.keys), ([], []))

    def test_repeated_scrub_stops_if_allocation_fails(self):
        m = self.boot()
        m.alloc_ok = False
        m.send(PRESS, 530, 350, 1000)
        m.send(MOVE, 415, 350, 1160)
        m.alloc_ok = True
        m.send(MOVE, 310, 350, 1340)
        m.send(RELEASE, 280, 350, 1520)
        self.assertEqual(m.calls, ["allocate"])
        self.assertFalse(m.keys)

    def test_scrub_survives_hold_and_release_does_not_repeat(self):
        m = self.boot()
        m.send(PRESS, 534, 350, 110)
        for j in range(4):
            t = 300 + 500 * j
            x = 434 - 100 * j
            m.send(MOVE, x, 350, t)
            self.assertEqual(m.keys, [RIGHT] * (j + 1))
            m.put(PHOTO + 0x198, 29 + j)
            m.send(4, x, 350, t + 230)
            m.send(5, x, 350, t + 330)
        m.send(RELEASE, 134, 350, 2500)
        self.assertEqual(m.keys, [RIGHT] * 4)

    def test_scrub_reversal_waits_for_exact_number(self):
        m = self.boot()
        m.send(PRESS, 410, 352, 100)
        m.send(MOVE, 300, 352, 250)
        m.send(MOVE, 180, 352, 400)
        self.assertEqual(m.keys, [RIGHT])
        m.put(PHOTO + 0x198, 29)
        m.send(MOVE, 175, 352, 560)
        m.put(PHOTO + 0x198, 30)
        m.send(MOVE, 285, 352, 700)
        m.send(RELEASE, 285, 352, 730)
        self.assertEqual(m.keys, [RIGHT, RIGHT, LEFT])

    def test_unpublished_number_allows_one_step_then_waits(self):
        m = self.boot()
        m.put(PHOTO + 0x198, 0xFFFFFFFF, 0xFFFFFFFF)
        m.send(PRESS, 534, 352, 100)
        m.send(MOVE, 421, 352, 300)
        self.assertEqual(m.keys, [RIGHT])
        m.send(4, 421, 352, 540)
        m.send(MOVE, 321, 352, 700)
        self.assertEqual(m.keys, [RIGHT])
        m.put(PHOTO + 0x198, 29, 32)
        m.send(MOVE, 221, 352, 1020)
        m.send(RELEASE, 221, 352, 1110)
        self.assertEqual(m.keys, [RIGHT, RIGHT])

    def test_no_scrub_on_number_mismatch_changed_total_or_at_end(self):
        for initial, after, total, expected in [
            (28, 31, 32, [RIGHT]), (28, 29, 33, [RIGHT]), (32, 32, 32, []),
            (0, 0, 32, []), (28, 28, 32, [RIGHT]),
        ]:
            m = self.boot()
            m.put(PHOTO + 0x198, initial)
            m.send(PRESS, 534, 352, 100)
            m.send(MOVE, 421, 352, 300)
            m.put(PHOTO + 0x198, after, total)
            m.send(MOVE, 321, 352, 730)
            m.send(RELEASE, 321, 352, 910)
            self.assertEqual(m.keys, expected)

    def test_normal_swipe_outside_bottom_strip(self):
        for y in (160, 280, 323, 391, 410):
            m = self.boot()
            m.send(PRESS, 530, y, 200)
            for x in (420, 310, 200):
                m.send(MOVE, x, y, m.clock + 130)
            self.assertFalse(m.keys)
            m.send(RELEASE, 200, y, m.clock + 100)
            self.assertEqual(m.keys, [RIGHT])

    def test_live_scroll_both_sizes_and_directions(self):
        for side in (3, 5):
            for direction in (-1, 1):
                with self.subTest(side=side, direction=direction):
                    m = self.boot()
                    row = 0 if direction > 0 else side - 1
                    y = 89 if direction > 0 else 383
                    key = UP if direction > 0 else DOWN
                    m.index(side, selected=row * side + 1)
                    m.raw(1, 329, y)
                    for j in range(4):
                        m.clock += 260
                        y += 70 * direction
                        m.raw(SLIDE, 329, y)
                        self.assertEqual(m.keys, [key] * (j + 1))
                        m.put(WIDGET + 0x4AC, 23 - (j + 1) * direction)
                    m.raw(0, 329, y)
                    m.clock += 350
                    m.drain()
                    self.assertEqual(m.keys, [key] * 4)

    def test_center_and_reverse_scroll(self):
        for side in (3, 5):
            m = self.boot()
            m.index(side, selected=1)
            m.raw(1, 335, 240)
            for y in (224, 208, 192, 176):
                m.clock += 45
                m.raw(SLIDE, 334, y)
            self.assertEqual(m.keys, [DOWN])
            m.selected += side
            m.clock += 120
            m.raw(SLIDE, 332, 114)
            m.selected += side
            m.clock += 250
            m.raw(SLIDE, 331, 184)
            m.raw(0, 331, 184)
            self.assertEqual(m.keys, [DOWN, DOWN, UP])

    def test_scroll_waits_for_confirmed_native_line(self):
        for reason in ("busy", "no_change", "different_column", "wrong_line", "moved_twice",
                       "changed_grid", "dialog", "off", "too_long"):
            m = self.boot()
            m.index(3, selected=0)
            m.raw(1, 329, 383)
            m.clock += 130
            m.raw(SLIDE, 329, 314)
            m.selected = 3
            if reason == "busy":
                m.put(WIDGET + 0x573E, 1)
            elif reason == "no_change":
                m.selected = 0
            elif reason == "different_column":
                m.selected = 4
            elif reason == "wrong_line":
                m.put(WIDGET + 0x4AC, 22)
            elif reason == "moved_twice":
                m.selected = 6
            elif reason == "changed_grid":
                m.rows = m.side = 5
            elif reason == "dialog":
                m.put(TABLE + 8, 0x28)
            elif reason == "off":
                m.touch = 0
            elif reason == "too_long":
                m.clock += 8500
            m.clock += 350
            m.raw(SLIDE, 329, 230)
            m.raw(0, 329, 230)
            self.assertEqual(m.keys, [DOWN], reason)

    def flick(self, m, *, start=1, wait=10):
        m.index(5, selected=start)
        m.raw(1, 329, 383)
        for y in (318, 252, 190, 120):
            m.clock += 32
            m.raw(SLIDE, 329, y)
        m.clock += wait
        m.raw(0, 329, 120)
        self.assertEqual(m.keys, [DOWN])

    def test_fast_flick_coasts_at_most_twice_then_stops(self):
        m = self.boot()
        self.flick(m)
        m.selected = 6
        m.clock += 114
        m.drain()
        self.assertEqual(m.keys, [DOWN])
        m.clock += 1
        m.drain()
        self.assertEqual(m.keys, [DOWN, DOWN])
        m.selected = 11
        m.clock += 175
        m.drain()
        m.selected = 16
        m.clock += 201
        m.drain()
        self.assertEqual(m.keys, [DOWN] * 3)

    def test_coast_stops_on_input_inactivity_or_unsafe_target(self):
        for reason in ("touch", "dialog", "new_contact", "bottom", "empty", "pause",
                       "old", "off", "change", "pending"):
            with self.subTest(reason=reason):
                m = self.boot()
                self.flick(m, start=16 if reason == "bottom" else 1,
                           wait=100 if reason == "pause" else 10)
                m.selected += 5
                if reason == "touch":
                    m.touch = 0
                elif reason == "dialog":
                    m.put(TABLE + 8, 0x28)
                elif reason == "new_contact":
                    m.raw(1, 329, 240)
                elif reason == "empty":
                    m.slots.remove(11)
                elif reason == "old":
                    m.clock += 501
                elif reason == "off":
                    m.call(m.off, 0)
                    m.call(m.on, 1)
                elif reason == "change":
                    m.selected += 1
                elif reason == "pending":
                    m.selected = 1
                m.clock += 180
                m.drain()
                self.assertEqual(m.keys, [DOWN])

    def test_rail_changes_zoom_only_and_reverses(self):
        m = self.boot(True)
        m.send(PRESS, 565, 130, 100)
        for y in (154, 200, 270, 340, 268, 202, 130):
            m.send(MOVE, 565, y, m.clock + 180)
        m.send(RELEASE, 565, 130, m.clock + 100)
        self.assertEqual(m.native_moves, [(565, 130, True)] * 7)
        self.assertEqual(m.keys, [ZOOM_OUT] * 3 + [ZOOM_IN] * 3)

    def test_ordinary_pan_and_horizontal_rail_departure_are_untouched(self):
        for x, trail in ((330, [(330, 200), (330, 271), (329, 341)]),
                         (565, [(517, 135), (436, 138), (361, 143)])):
            m = self.boot(True)
            m.send(PRESS, x, 130, 100)
            for u, v in trail:
                m.send(MOVE, u, v, m.clock + 175)
            m.send(RELEASE, u, v, m.clock + 100)
            self.assertEqual(m.native_moves, [(a, b, False) for a, b in trail])
            self.assertFalse(m.keys)


if __name__ == "__main__":
    unittest.main()
