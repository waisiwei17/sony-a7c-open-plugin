"""Exercise the packed Thumb payload and RLC1 hooks at relocated addresses.

The input records, view stack, widget callbacks and event queue are fixtures.
A local firmware build additionally uses the original dispatcher tail.
The packed mod alone is sufficient to check the continuation ABI.
"""
from __future__ import annotations

import hashlib
import itertools
import os
from pathlib import Path
import re
import struct
from types import SimpleNamespace
import unittest

from unicorn import Uc, UC_ARCH_ARM, UC_HOOK_CODE, UC_MODE_THUMB
from unicorn import arm_const as arm


# A bare mod has no loader writing the SMNU byte here. Zero exercises
# Classic. The pinch tests select each menu value explicitly.
MOD = Path(__file__).with_name("GalleryTouch.mod")
R = SimpleNamespace(**{
    key: int(value, 16)
    for key, value in re.findall(
        r"^#define GT_(\w+) +(0x[\da-f]+)$",
        Path(__file__).with_name("firmware.h").read_text(), re.MULTILINE)
})
GUARD_SHA = "59af10a88c661ab82331d55625b7ad5f3e95005ac10c9c931820fc4f3a01a77e"
OFFSET, DEPTH, INPUT = 0x61CDB4, 0x61CB1C, 0x8BB3B4
GUARDS = (
    (OFFSET, 16, GUARD_SHA),
    (DEPTH, 12, "2c58d489b0e280160285c3fc1fae932980cbb9f380c1135a43f69b9ad0db39e1"),
    (INPUT, 16, "02497baaf489f3754476d26e6aa6939b5ae9acfb162fedc7aadf572494f83b8a"),
)
ENTER, UP, DOWN = 0x15010042, 0x15010052, 0x15010062
RIGHT, LEFT = 0x15010072, 0x15010082
MENU = 0x150100F2
PLAY = 0x150100D2
ZOOM_IN, ZOOM_OUT = 0x1507004A, 0x1507004B
SIDEBAR = 0x9F3D4473
GUIDE, GUIDE_ID = 0x41B000, 0xA019D7B7
MODES = (0xD5AC63CC, 0x3304EF31, 0x905D7A96, 0xEDB605FB)
FOLDER_LIST = 0xA9BCD616
TRANSPORT = (0x4ADCCB7F, 0xBEE025A2, 0x86C2889C, 0xA2BBA05D,
             0xC777D1E7, 0x9643447A, 0x2B1452F1, 0x07EF5D45)
VOLUME = 0x41C000
MOVE, PRESS, RELEASE, HOLD_BEGIN, HOLD_REPEAT = 0, 1, 2, 4, 5
SYSTEM, MSG, MANAGER, TABLE, PHOTO, QUEUE, EVENT, VTABLE = range(0x410000, 0x418000, 0x1000)
HANDLER, STOP, STACK = 0x418000, 0x419000, 0x420000
INDEX, WIDGET, INDEX_ID = 0x41A000, 0x421000, 0x976A8423
RECORD = STACK - 128 + 16 + 56
RESULT = 0xA17C0042


def checksum(data):
    value = 0x811C9DC5
    for byte in data:
        value = ((value ^ byte) * 0x01000193) & 0xFFFFFFFF
    return value


def stock_tail():
    folder = os.getenv("ALPHAPRISM_MOD_LIBS")
    if not folder:
        return None
    data = (Path(folder) / "libObj.so").read_bytes()
    if hashlib.sha256(data).hexdigest() != "ac07a5dfb140381bf95813a76794d83437726231a740928e590be8d4ea5dfdbd":
        raise ValueError("wrong libObj.so for stock dispatcher")
    # The executable PT_LOAD starts at file offset and VA zero on this build.
    return data[OFFSET + 16:OFFSET + 46]


class Payload:
    def __init__(self, case, *, bases=(0x28000000, 0x05E3B000, 0x140CF000), virtual=False):
        self.case = case
        base, obj, view = bases
        self.obj, self.view = obj, view
        self.uc = uc = Uc(UC_ARCH_ARM, UC_MODE_THUMB)
        data = case.payload
        size, _, self.bss_size, on, off, hook_count = struct.unpack_from("<6I", data, 44)
        self.bss, self.on, self.off = base + size, base + on, base + off
        self.entry = obj + OFFSET
        self.resume, self.handlers = self.entry + 16, obj + R.MOUSE_HANDLERS
        self.alloc, self.ctor, self.push = obj + R.ALLOC_ARM, obj + (R.EVENT_NEW & ~1), obj + (R.EVENT_PUSH & ~1)
        self.status = view + R.PB_FLAGS
        self.tick, self.input = obj + DEPTH, obj + INPUT
        self.ui_return = obj + R.WIDGET_RETURN
        self.clock = 1000
        self.native = {
            obj + (R.CLOCK & ~1): "clock", obj + (R.LOOKUP & ~1): "lookup", obj + (R.WAKE & ~1): "wake",
            view + (R.INDEX_CAST & ~1): "cast", view + (R.INDEX_ROWS & ~1): "rows", view + (R.INDEX_COLS & ~1): "cols",
            view + (R.GET_FOCUS & ~1): "focus", view + (R.SET_FOCUS & ~1): "select",
            view + (R.SLOT_TO_FOCUS & ~1): "to_focus", view + (R.FOCUS_TO_SLOT & ~1): "to_slot",
            view + (R.TOUCH_SETTING & ~1): "touch",
            view + (R.FOOTER_CAST & ~1): "guide", obj + (R.SET_DISP & ~1): "hide",
        }
        self.ui, self.selections, self.records = [], [], []
        self.sidebar_visits = 0
        self.guide, self.hidden = GUIDE, 0
        self.refreshes, self.wakes = [], 0
        self.accept_selection = True
        self.touch = 1
        self.forwarded, self.calls, self.keys = [], [], []
        self.native_moves, self.centers = [], []
        self.alloc_ok = True
        self.after_native = None
        self.virtual = virtual
        uc.mem_map(SYSTEM, STACK - SYSTEM)
        uc.mem_map(WIDGET, 0x6000)
        addresses = {obj, view, base, base + size + self.bss_size - 1, self.entry, self.input, self.tick,
                     self.handlers, self.handlers + 47, self.alloc, self.ctor, self.push, obj + R.WIDGET_SYSTEM,
                     obj + R.VIEW_MANAGER, self.status, self.ui_return, *self.native}
        addresses.update(range(base, base + size + self.bss_size, 4096))
        for page in {address & ~4095 for address in addresses}:
            uc.mem_map(page, 4096)
        libraries = {b"libObj.so": obj, b"viewUnified2.so": view}
        code_at = 68 + hook_count * 40
        uc.mem_write(base, data[code_at:code_at + size])
        case.assertEqual(hook_count, 3)
        hook_at = 68
        self.put(obj + 24, 0x10F510, 52, 0x14487D8)
        self.put(view + 24, 0x1897F0, 52, 0xCF81B8)
        at = code_at + size
        case.assertEqual(struct.unpack_from("<4sHH", data, at), (b"RLC1", 2, 5))
        modules = []
        for i in range(2):
            lo, hi, name = struct.unpack_from("<II24s", data, at + 8 + 32 * i)
            modules.append((lo, hi, libraries[name.rstrip(b"\0")]))
        at += 8 + 64
        resolved = []
        for encoded in struct.unpack_from("<5I", data, at):
            lo, hi, live = modules[encoded >> 24]
            dst = base + (encoded & 0xFFFFFF)
            value = self.get(dst)
            case.assertTrue(lo <= value < hi)
            self.put(dst, live + value - lo)
            resolved.append(self.get(dst))
        case.assertCountEqual(resolved, [obj, view, obj + 0x13ADFD8, obj + 0x61CDC5, obj + 0x8BB3C5])
        at += 24
        case.assertEqual(struct.unpack_from("<4sBBHI", data, at), (b"SMNU", 1, 12, 0, 0))
        count, default, label = struct.unpack_from("<BB2x24s", data, at + 12)
        case.assertEqual((count, default, label.rstrip(b"\0")), (4, 2, b"Pinch speed"))
        values = struct.unpack_from("<" + "18s" * 6, data, at + 40)
        case.assertEqual([x.rstrip(b"\0") for x in values],
                         [b"Classic", b"Fine", b"Smooth", b"Fast", b"", b""])
        at += 152
        case.assertEqual(at, len(data))
        for expected, size_bytes, digest in GUARDS:
            address, length, fixup, guard, template = struct.unpack_from("<IBB2x16s16s", data, hook_at)
            lo, hi, live = next(row for row in modules if row[0] <= address < row[1])
            case.assertEqual((live, lo), (obj, 0x20000000))
            offset = address - lo
            hook_at += 40
            case.assertEqual((offset, length), (expected, size_bytes))
            case.assertEqual(hashlib.sha256(guard[:length]).hexdigest(), digest)
            uc.mem_write(obj + offset, template[:length])
            addr = obj + offset + fixup
            self.put(addr, base + self.get(addr))
        if case.tail:
            uc.mem_write(self.resume, case.tail)

        self.put(SYSTEM, VTABLE)
        self.put(VTABLE + 8, HANDLER | 1)
        for kind in range(6):
            self.put(self.handlers + kind * 8, 8 if virtual else HANDLER | 1, int(virtual))
        self.put(obj + R.WIDGET_SYSTEM, SYSTEM)
        self.put(obj + R.EVENT_MANAGER, QUEUE)
        self.put(QUEUE + 4, obj + R.WAKE)
        self.put(obj + R.VIEW_MANAGER, MANAGER)
        self.put(MANAGER, 3)
        self.put(MANAGER + 32, TABLE)
        self.put(TABLE + 4, PHOTO + 0x400, R.BASE_FIRST_ID)
        self.put(TABLE + 20, PHOTO, R.PHOTO_ID)
        self.put(PHOTO, view + R.PHOTO_VT, 5)
        self.put(PHOTO + 0x18, R.PHOTO_ID, 1, view + R.PHOTO_ACTIVE, MANAGER)
        self.put(self.status, 0x30010)
        for address in (self.resume, HANDLER, self.alloc, self.ctor, self.push,
                        self.input + 16, *self.native):
            uc.hook_add(UC_HOOK_CODE, self.boundary, begin=address, end=address)

    def get(self, address):
        return struct.unpack("<I", self.uc.mem_read(address, 4))[0]

    def put(self, address, *words):
        self.uc.mem_write(address, struct.pack(f"<{len(words)}I", *words))

    def index(self, side=3, selected=0, slots=None, module=0x29A93000):
        self.module = module
        self.uc.mem_map(module + 0xDB000, 8192)
        self.put(module + R.INDEX_VT + 0x78, module + R.VIEW3_METHOD)
        refresh = module + (R.INDEX_REFRESH & ~1)
        self.native[refresh] = "refresh"
        self.uc.mem_map(refresh & ~4095, 4096)
        self.uc.hook_add(UC_HOOK_CODE, self.boundary, begin=refresh, end=refresh)
        self.side = self.rows = side
        self.selected = selected
        self.slots = list(range(side * side)) if slots is None else list(slots)
        self.focus_id, self.widget, self.cast = INDEX_ID, WIDGET, WIDGET
        self.put(self.status, 0x30030)
        self.put(PHOTO + 4, 4)
        self.put(PHOTO + 0x20, self.view + R.PHOTO_CHILD)
        self.put(TABLE + 36, INDEX, 0x5E)
        self.put(INDEX, module + R.INDEX_VT, 2)
        self.put(INDEX + 0x18, 0x5E, 1, module + R.INDEX_HANDLER, MANAGER, module + R.INDEX_SECONDARY)
        self.put(WIDGET + 0x4AC, 23)

    def zoom(self):
        self.put(PHOTO + 4, 4)
        self.put(PHOTO + 0x20, self.view + R.PHOTO_CHILD)
        self.put(TABLE + 36, INDEX, R.ZOOM_ID)
        self.put(INDEX, self.view + R.ZOOM_VT, 3)
        self.put(INDEX + 0x18, R.ZOOM_ID, 1, self.view + R.ZOOM_HANDLER, MANAGER, self.view + R.ZOOM_SECONDARY)

    def methods(self, bindings):
        for off, action in bindings:
            at = self.module + off
            self.native[at] = action
            if not any(start <= at <= end for start, end, _ in self.uc.mem_regions()):
                self.uc.mem_map(at & ~4095, 4096)
            self.uc.hook_add(UC_HOOK_CODE, self.boundary, begin=at, end=at)

    def cover(self):
        self.put(PHOTO + 4, 3)
        self.put(PHOTO + 0x20, self.view + R.PHOTO_POSTER)

    def movie(self, panel=False, volume=False, module=0x2993D000):
        self.module = module
        self.uc.mem_map(module + 0xDD000, 0x3000)
        self.put(PHOTO + 4, 4)
        self.put(PHOTO + 0x20, self.view + R.PHOTO_CHILD)
        self.put(self.view + R.MOVIE_FLAG, 1)
        self.put(TABLE + 36, INDEX, 0x79)
        self.put(INDEX, module + R.MOVIE_VT, 5 if panel else 3)
        trigger = module + (R.MOVIE_CONTROLS if panel else R.MOVIE_TRANSPORT)
        self.put(INDEX + 0x18, 0x79, 1, trigger, MANAGER, module + R.MOVIE_SECONDARY)
        self.put(module + R.MOVIE_VT + 0x78, module + R.VIEW3_METHOD)
        self.focus_id, self.selected, self.moves = TRANSPORT[6 if volume else 2], 0, []
        self.put(INDEX + 0x1B4, self.focus_id)
        self.methods([((R.TRANSPORT_RIGHT & ~1), "transport_right"), ((R.TRANSPORT_LEFT & ~1), "transport_left")])
        if volume:
            self.put(MANAGER, 4)
            self.put(TABLE + 52, VOLUME, R.VOLUME_ID)
            self.put(VOLUME, module + R.VOLUME_VT, 1)
            self.put(VOLUME + 0x18, R.VOLUME_ID, 0, module + R.VOLUME_HANDLER, MANAGER, module + R.VOLUME_SECONDARY)
            self.put(module + R.VOLUME_VT + 0x78, module + R.VIEW3_METHOD)

    def editor(self, kind):
        if kind == "protect_grid":
            self.index(selected=3)
        self.module = m = 0x29B60000
        self.uc.mem_map(m + 0xB6000, 0x3000)
        self.uc.mem_map(m + 0xDC000, 0x1000)
        self.put(self.status, 0x30010)
        if kind.startswith("rating"):
            self.put(PHOTO + 0x198, 28)
            self.put(INDEX + 0x158, 28, 32)
        else:
            self.put(PHOTO + 4, 4)
            self.put(PHOTO + 0x20, self.view + R.PHOTO_CHILD)
        vid, vt, state, trigger = {
            "rating": (R.RATING_ID, R.RATING_VT, 1, R.RATING_HANDLER),
            "rating_edit": (R.RATING_ID, R.RATING_VT, 2, R.RATING_EDIT),
            "rotate": (R.ROTATE_ID, R.ROTATE_VT, 3, R.ROTATE_HANDLER),
            "protect": (R.PROTECT_ID, R.PROTECT_VT, 2, R.MARK_PHOTO),
            "protect_grid": (R.PROTECT_GRID_ID, R.PROTECT_GRID_VT, 3, R.MARK_GRID),
        }[kind]
        self.put(TABLE + 36, INDEX, vid)
        self.put(INDEX, m + vt, state)
        self.put(INDEX + 0x18, vid, 1, m + trigger, MANAGER, m + vt + 0x190)
        self.put(m + vt + 0x78, m + (R.VIEW3_METHOD if kind == "rotate" else R.VIEW5_METHOD))
        if kind == "protect":
            self.put(INDEX + 0x168, 28)
        if kind == "protect_grid":
            self.methods([((R.PROTECT_REFRESH & ~1), "protect_refresh"), ((R.PROTECT_UPDATE & ~1), "protect_mark")])

    def empty(self, row=0):
        self.module = m = 0x297F9000
        self.uc.mem_map(m + 0xDD000, 8192)
        self.put(PHOTO + 4, 7)
        self.put(PHOTO + 0x20, self.view + R.PHOTO_EMPTY)
        self.put(TABLE + 36, INDEX, 0x7C)
        self.put(INDEX, m + R.EMPTY_VT, 1)
        self.put(INDEX + 0x18, 0x7C, 0, m + R.EMPTY_HANDLER, MANAGER, m + R.EMPTY_SECONDARY)
        self.put(m + R.EMPTY_VT + 0x78, m + R.VIEW3_METHOD)
        self.focus_id, self.selected, self.moves = MODES[row], 0, []
        self.put(INDEX + 0x158, self.focus_id)
        self.methods([((R.EMPTY_DOWN & ~1), "mode_down"), ((R.EMPTY_UP & ~1), "mode_up")])

    def folder(self, focus, count=1, current=1):
        self.index()
        self.put(self.status, 0x30090)
        self.put(TABLE + 40, 0x5C)
        self.put(INDEX, self.module + R.FOLDER_VT, 3)
        self.put(INDEX + 0x18, 0x5C, 1, self.module + R.FOLDER_HANDLER, MANAGER, self.module + R.FOLDER_SECONDARY)
        self.put(self.module + R.FOLDER_VT + 0x78, self.module + R.VIEW3_METHOD)
        self.put(INDEX + 0x164, FOLDER_LIST)
        self.put(INDEX + 0x174, count, current)
        self.focus_id, self.moves = focus, []
        self.methods([((R.FOLDER_DOWN & ~1), "mode_down"), ((R.FOLDER_UP & ~1), "mode_up")])

    def position_widget(self):
        self.module = self.view
        self.methods([((R.TOUCH_POSITION & ~1), "position")])
        self.put(SYSTEM + 0x4B4, WIDGET + 0x1E0, WIDGET + 0x1E0)
        self.put(WIDGET, self.view + R.TOUCH_POS_VT)
        self.put(WIDGET + 0x5C0, 0x38)

    def native_call(self, operation, a, b, c):
        if operation == "wake":
            self.wakes += 1
            return 0
        if operation == "clock":
            self.put(a, self.clock & 0xFFFFFFFF, self.clock >> 32)
            return a
        self.ui.append(operation)
        if operation == "position":
            self.case.assertEqual((a, b, self.uc.reg_read(arm.UC_ARM_REG_R3)), (WIDGET, 0x38, 1))
            self.centers.append(struct.unpack("<ff", self.uc.mem_read(c, 8)))
            return 0
        if operation == "touch":
            return self.touch
        if operation == "protect_mark":
            self.case.assertEqual(a, INDEX)
            self.case.assertEqual(self.refreshes[-1], self.selected)
            return 0
        if operation in ("refresh", "protect_refresh"):
            self.case.assertEqual(operation == "protect_refresh", self.get(INDEX + 0x18) == R.PROTECT_GRID_ID)
            self.case.assertEqual(a, INDEX)
            self.case.assertEqual(self.selected, self.selections[-1])
            self.refreshes.append(self.selected)
            return 0
        if operation == "focus":
            self.case.assertEqual(a, INDEX)
            self.put(b, self.focus_id)
            self.put(c, self.selected)
            return 0
        if operation in ("mode_up", "mode_down"):
            self.case.assertEqual(a, INDEX)
            row = MODES.index(self.focus_id)
            self.moves.append(operation)
            if self.accept_selection:
                self.focus_id = MODES[row + (1 if operation == "mode_down" else -1)]
                if self.get(INDEX + 0x18) == 0x7C:
                    self.put(INDEX + 0x158, self.focus_id)
            return 0
        if operation in ("transport_right", "transport_left"):
            self.case.assertEqual(a, INDEX)
            self.moves.append(operation)
            if self.accept_selection:
                slot = TRANSPORT.index(self.focus_id)
                self.focus_id = TRANSPORT[slot + (1 if operation == "transport_right" else -1)]
                self.put(INDEX + 0x1B4, self.focus_id)
            return 0
        if operation == "lookup" and b == GUIDE_ID:
            self.case.assertEqual(a, INDEX)
            return self.guide
        if operation == "guide":
            self.case.assertEqual(a, GUIDE)
            return GUIDE
        if operation == "hide":
            self.case.assertEqual((a, b), (GUIDE, 0))
            self.hidden += 1
            return 0
        if operation == "select" and b == SIDEBAR:
            self.case.assertEqual((a, c), (INDEX, 0))
            self.sidebar_visits += 1
            if self.accept_selection:
                self.focus_id, self.selected = SIDEBAR, 0
            return 0
        if operation in ("lookup", "select"):
            self.case.assertEqual((a, b), (INDEX, INDEX_ID))
            if operation == "lookup":
                return self.widget
            self.case.assertLess(c, len(self.slots))
            self.selections.append(c)
            if self.accept_selection:
                self.focus_id, self.selected = INDEX_ID, c
            return 0
        self.case.assertEqual(a, WIDGET)
        if operation == "to_focus":
            self.case.assertLess(b, self.side * self.side)
            return self.slots.index(b) if b in self.slots else 0xFFFFFFFF
        if operation == "to_slot":
            return self.slots[b]
        return {"cast": self.cast, "rows": self.rows, "cols": self.side}[operation]

    def boundary(self, uc, address, size, _):
        regs = (arm.UC_ARM_REG_R0, arm.UC_ARM_REG_R1, arm.UC_ARM_REG_R2, arm.UC_ARM_REG_R3)
        a, b, c, d = map(uc.reg_read, regs)
        sp = uc.reg_read(arm.UC_ARM_REG_SP)
        self.case.assertEqual(sp % 8, 0)
        if address == self.resume:
            self.case.assertEqual((a, c, d), (SYSTEM, int(self.virtual), self.handlers))
            self.dispatched = b
            if b != MSG:
                # Only a held MOVE in magnified playback may use a local
                # message. Its original header and unused bytes must match.
                self.case.assertEqual(self.get(MSG + 16), MOVE)
                self.case.assertEqual(self.get(SYSTEM + 0x4B0), 1)
                self.case.assertEqual(self.get(INDEX + 0x18), R.ZOOM_ID)
                self.case.assertTrue(sp <= b <= STACK - 28 and b % 4 == 0)
                self.case.assertEqual(uc.mem_read(b, 22), uc.mem_read(MSG, 22))
                self.case.assertEqual(uc.mem_read(b + 26, 2), uc.mem_read(MSG + 26, 2))
                self.case.assertEqual(self.get(b + 22), self.get(SYSTEM + 0x4A8))
            self.case.assertEqual(uc.reg_read(arm.UC_ARM_REG_R4), self.get(MSG + 16))
            self.case.assertEqual(uc.reg_read(arm.UC_ARM_REG_R7), sp)
            if self.case.tail:
                return  # Continue through Sony's own direct / virtual call.
            saved = (arm.UC_ARM_REG_R4, arm.UC_ARM_REG_R5, arm.UC_ARM_REG_R7, arm.UC_ARM_REG_LR)
            for i, reg in enumerate(saved):
                uc.reg_write(reg, self.get(sp + 4 * i))
            uc.reg_write(arm.UC_ARM_REG_SP, sp + 16)
            address = HANDLER
        if address == self.input + 16:
            self.case.assertEqual((a, b, c, d), (0x11110000, 0x7A804C, RECORD, 24))
            self.case.assertEqual((self.get(sp), self.get(sp + 4)), (0xCC55, 0x7788))
            self.case.assertEqual(uc.reg_read(arm.UC_ARM_REG_LR), STOP | 1)
            self.records.append(bytes(uc.mem_read(c, 24)))
            uc.reg_write(arm.UC_ARM_REG_PC, STOP | 1)
            return
        if address in self.native:
            result = self.native_call(self.native[address], a, b, c)
        elif address == HANDLER:
            self.case.assertEqual((a, b), (SYSTEM, self.dispatched))
            self.forwarded.append(self.get(b + 16))
            if self.get(b + 16) == MOVE:
                # Match the coordinate copy in the stock MOVE handler.
                xy = self.get(b + 22)
                self.native_moves.append((xy & 65535, xy >> 16, b != MSG))
                self.put(SYSTEM + 0x4A8, xy)
            if self.after_native:
                self.after_native()
            result = RESULT
        elif address == self.alloc:
            self.case.assertEqual(a, 16)
            self.calls.append("allocate")
            result = EVENT if self.alloc_ok else 0
        elif address == self.ctor:
            self.case.assertEqual((a, c, d), (EVENT, 4, 1))
            self.calls.append("construct")
            self.put(EVENT, b)
            result = EVENT
        else:
            self.case.assertEqual((address, a, b, c), (self.push, QUEUE, EVENT, 1))
            self.calls.append("push")
            self.keys.append(self.get(EVENT))
            result = 0
        uc.reg_write(arm.UC_ARM_REG_R0, result)
        uc.reg_write(arm.UC_ARM_REG_PC, uc.reg_read(arm.UC_ARM_REG_LR))

    def call(self, address, a, b=0, *, ret=STOP):
        uc = self.uc
        uc.reg_write(arm.UC_ARM_REG_R0, a)
        uc.reg_write(arm.UC_ARM_REG_R1, b)
        uc.reg_write(arm.UC_ARM_REG_LR, ret | 1)
        sp = STACK - 128 if address == self.input else STACK
        uc.reg_write(arm.UC_ARM_REG_SP, sp)
        saved = range(arm.UC_ARM_REG_R4, arm.UC_ARM_REG_R11 + 1)
        expected = {reg: 0xA0000000 + reg for reg in saved}
        if address == self.input:
            expected[arm.UC_ARM_REG_R5] = 0x11110000
            expected[arm.UC_ARM_REG_R7] = sp + 16
            self.put(sp + 16 + 12, 0x7788)
            uc.reg_write(arm.UC_ARM_REG_R3, 0xCC55)
        for reg, value in expected.items():
            uc.reg_write(reg, value)
        uc.emu_start(address | 1, ret, count=20000)
        self.case.assertEqual(uc.reg_read(arm.UC_ARM_REG_PC), ret)
        self.case.assertEqual(uc.reg_read(arm.UC_ARM_REG_SP), sp)
        for reg, value in expected.items():
            self.case.assertEqual(uc.reg_read(reg), value)
        return uc.reg_read(arm.UC_ARM_REG_R0)

    def raw(self, kind, x, y, *, mask=2, code=0x06000001, key=0x1A1, flush=True):
        self.put(RECORD, code, ((x & 65535) << 16) | (y & 65535), kind, 0x2A40000, key, mask)
        record = bytes(self.uc.mem_read(RECORD, 24))
        before = len(self.ui), len(self.records)
        self.call(self.input, 0xABCD)
        self.case.assertEqual((len(self.ui), len(self.records)), (before[0], before[1] + 1))
        self.case.assertEqual(self.records[-1], record)
        if flush:
            self.drain()

    def drain(self, depth=7):
        self.put(self.obj + R.QUEUE_DEPTH, depth)
        self.case.assertEqual(self.call(self.tick, SYSTEM, ret=self.ui_return), depth)
        self.case.assertEqual(self.get(self.obj + R.QUEUE_DEPTH), depth)

    def tap(self, x, y, duration=90, **kwargs):
        self.raw(1, x, y, **kwargs)
        self.clock += duration
        self.raw(0, x, y, **kwargs)

    def drag(self, dx, dy, duration=280):
        for part in range(5):
            kind = 1 if not part else 0 if part == 4 else 0x80000001
            self.raw(kind, 320 + dx * part // 4, 240 + dy * part // 4)
            self.clock += duration // 4

    def send(self, kind, x=320, y=240, ms=100, *, mouse=0, button=0, buttons=None):
        # MOVE updates the position in the handler. The other cases
        # supply the pointer state seen at the return boundary.
        self.clock = ms
        stamp = 0 if kind in (3, 4, 5) else ms
        self.put(MSG + 8, stamp & 0xFFFFFFFF, stamp >> 32, kind, mouse | button << 8)
        xy = (x & 0xFFFF) | (y & 0xFFFF) << 16
        if kind == MOVE:
            self.put(MSG + 22, xy)
            self.uc.mem_write(MSG + 26, b"AB")
        else:
            self.put(SYSTEM + 0x4A8, xy)
        saved = bytes(self.uc.mem_read(MSG, 28))
        self.put(SYSTEM + 0x4B0, int(kind not in (RELEASE, 3)) if buttons is None else buttons)
        start = len(self.forwarded)
        self.case.assertEqual(self.call(self.entry, SYSTEM, MSG), RESULT)
        self.case.assertEqual(self.forwarded[start:], [kind])
        self.case.assertEqual(self.uc.mem_read(MSG, 28), saved)

    def swipe(self, dx=-170, dy=0, duration=260, start=100):
        self.send(PRESS, ms=start)
        self.send(MOVE, 320 + dx // 2, 240 + dy // 2, ms=start + duration // 3)
        self.send(MOVE, 320 + dx, 240 + dy, ms=start + 2 * duration // 3)
        self.send(RELEASE, 320 + dx, 240 + dy, ms=start + duration)

    def press_release(self, x, y, ms=90):
        self.send(PRESS, x, y, 100)
        self.send(RELEASE, x, y, 100 + ms)


class GalleryTouch(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.payload = MOD.read_bytes()
        cls.tail = stock_tail()

    def active(self, **kwargs):
        m = Payload(self, **kwargs)
        m.call(m.on, 1)
        return m

    def test_profile_and_default_off(self):
        data = self.payload
        self.assertEqual(struct.unpack_from("<4sII", data), (b"SMOD", 2, 0x24))
        self.assertEqual(data[12:44].rstrip(b"\0"), b"Gallery Touch")
        size, digest, bss, on, off, count = struct.unpack_from("<6I", data, 44)
        self.assertEqual((bss, count, on & 1, off), (432, 3, 1, on))
        self.assertLess(on, size)
        self.assertLessEqual(size + bss, 5 * 4096)
        start = 68 + count * 40
        at = start + size
        self.assertEqual(checksum(data[start:at]), digest)
        self.assertEqual(checksum(data[at:at + 92]), struct.unpack_from("<I", data, at + 92)[0])
        self.assertEqual(checksum(data[-152:-4]), struct.unpack_from("<I", data, -4)[0])
        self.assertEqual((R.PHOTO_ID, R.ZOOM_ID, R.BASE_FIRST_ID, R.BASE_EXTRA_ID),
                         (0xB8, 0xDB, 0x9B, 0xBE))
        m = Payload(self)
        m.swipe()
        self.assertEqual(m.calls, [])

    def test_reject_foreign_playback_stack(self):
        m = self.active()
        foreign = 0xB9
        m.put(TABLE + 24, foreign)
        m.put(PHOTO + 0x18, foreign)
        m.swipe()
        self.assertEqual(m.calls, [])

    def test_layout_guard(self):
        for library in ("obj", "view"):
            for field in (24, 32):
                m = self.active()
                at = getattr(m, library) + field
                value = m.get(at)
                m.put(at, value ^ 4)
                m.call(m.on, 1)
                m.swipe()
                self.assertEqual(m.calls, [])
                m.put(at, value)
                m.call(m.on, 1)
                m.swipe()
                self.assertEqual(m.keys, [RIGHT])

    def test_both_directions_and_relocation(self):
        for bases in ((0x28377000, 0x05E3B000, 0x140CF000), (0x37290000, 0x7000000, 0x13154000)):
            for virtual in (True, False):
                with self.subTest(bases=bases, virtual=virtual):
                    m = self.active(bases=bases, virtual=virtual)
                    m.swipe(-196, 19)
                    m.put(m.status, 0x10010)
                    m.swipe(157, -5)
                    self.assertEqual(m.keys, [RIGHT, LEFT])
                    self.assertEqual(m.calls, ["allocate", "construct", "push"] * 2)

    def test_once_on_release_and_only_after_native_handler(self):
        m = self.active()
        m.send(RELEASE, 120)
        m.send(PRESS, 480)
        for x in range(470, 125, -15):
            m.send(MOVE, x)
        self.assertEqual(m.calls, [])
        m.after_native = lambda: self.assertEqual(m.calls, [])
        m.send(RELEASE, 125)
        m.after_native = None
        m.send(RELEASE, 125)
        self.assertEqual(m.keys, [RIGHT])

    def test_thresholds_and_clock_wrap(self):
        m = self.active()
        for dx, dy, duration in [(0, 0, 50), (63, 0, 120), (64, 33, 150),
                                 (-200, 81, 200), (17, -95, 200), (240, 20, 1201)]:
            m.swipe(dx, dy, duration)
        self.assertEqual(m.calls, [])
        m.swipe(64, 32, 1200)
        m.swipe(-170, -80, start=0xFFFFFFF0)
        self.assertEqual(m.keys, [LEFT, RIGHT])

    def test_swipe_boundaries_and_view_changes_at_release(self):
        horizontal = (-301, -161, -65, -64, -63, -2, 0, 2, 63, 64, 65, 161, 301)
        vertical = (-81, -80, -33, -32, 0, 32, 33, 80, 81)
        for virtual in (False, True):
            m = self.active(virtual=virtual)
            for dx, dy, ms in itertools.product(horizontal, vertical, (23, 1199, 1200, 1201)):
                with self.subTest(dx=dx, dy=dy, ms=ms, virtual=virtual):
                    before = len(m.keys)
                    m.swipe(dx, dy, ms, start=0xFFFFFFF0)
                    valid = abs(dx) >= max(64, 2 * abs(dy)) and abs(dy) <= 80 and ms <= 1200
                    expected = [RIGHT if dx < 0 else LEFT] if valid else []
                    if max(abs(dx), abs(dy)) <= 14 and 650 <= ms <= 1200:
                        expected = [MENU]
                    self.assertEqual(m.keys[before:], expected)
            # A new overlay can appear after the last move. Flip each status
            # bit other than PB itself and the observed 0x20000 variant.
            before = len(m.calls)
            for bit in sorted(set(range(32)) - {4, 17}):
                for dx in (-245, -64, 64, 105, 245):
                    m.send(PRESS)
                    m.send(MOVE, 320 + dx)
                    m.put(m.status, 0x30010 ^ (1 << bit))
                    m.send(RELEASE, 320 + dx)
                    m.put(m.status, 0x30010)
                    self.assertEqual(len(m.calls), before, (bit, dx))

    def test_fw200_wb_flag_stable_single_playback(self):
        # Exercise both observed playback masks with WB status present.
        # The mouse and calibrated input routes share the same filter.
        for status, virtual in itertools.product((0x10410, 0x30410), (False, True)):
            with self.subTest(status=hex(status), virtual=virtual):
                m = self.active(virtual=virtual)
                m.put(m.status, status)
                m.raw(1, 320, 240, mask=0)
                m.swipe(-170, 0)
                m.raw(0, 150, 240, mask=0)
                m.swipe(140, 0)
                m.swipe(0, 165)
                m.press_release(580, 218)
                m.send(3, ms=495)
                self.assertEqual(m.keys, [RIGHT, LEFT, DOWN, RIGHT])

    def test_fw200_wb_index_folder_and_zoom(self):
        for high in (0, 0x20000):
            for side, x, y in [(3, 338, 108), (5, 228, 85)]:
                m = self.active()
                m.index(side)
                m.put(m.status, high | 0x10430)
                m.tap(x, y)
                self.assertEqual(m.selections, [1])
                self.assertEqual(m.keys, [])
            m = self.active()
            m.folder(MODES[0])
            m.put(m.status, high | 0x10490)
            m.tap(52, 365)
            self.assertEqual(m.moves, ["mode_down"] * 3)
            m = self.active()
            m.zoom()
            m.put(m.status, high | 0x10410)
            m.press_release(576, 214)
            self.assertEqual(m.keys, [RIGHT])

    def test_wb_variants_do_not_authorize_overlays_or_other_flags(self):
        m = self.active()
        for bit in sorted(set(range(32)) - {4, 10, 16, 17}):
            with self.subTest(extra_flag=hex(1 << bit)):
                m.put(m.status, 0x30410 | (1 << bit))
                m.swipe()
                self.assertEqual(m.calls, [])
        m.put(m.status, 0x30410)
        for at, value in [(TABLE + 8, 0x28), (PHOTO + 4, 7),
                          (m.view + R.SPECIAL_FLAG, 1), (m.view + R.MOVIE_FLAG, 1)]:
            with self.subTest(at=hex(at)):
                saved = m.get(at)
                m.put(at, value)
                m.swipe()
                m.put(at, saved)
                self.assertEqual(m.calls, [])
        m.index()
        m.put(m.status, 0x30432)
        m.tap(338, 108)
        self.assertEqual((m.keys, m.selections), ([], []))

    def test_wb_change_cancels_drag_deferred_click_and_grid_release(self):
        for before, after in ((0x10410, 0x10010), (0x30010, 0x30410)):
            m = self.active()
            m.put(m.status, before)
            m.send(PRESS)
            m.send(MOVE, 214, 240)
            m.put(m.status, after)
            m.send(RELEASE, 214, 240)
            m.put(m.status, before)
            m.press_release(580, 215)
            m.put(m.status, after)
            m.send(3, ms=490)
            m.index()
            m.put(m.status, before | 0x20)
            m.raw(1, 338, 108)
            m.put(m.status, after | 0x20)
            m.raw(0, 338, 108)
            self.assertEqual((m.calls, m.keys, m.selections), ([], [], []))

    def test_cancel_on_excursion_or_intervening_input(self):
        m = self.active()
        for kind, x, y, extra in [
                (MOVE, 95, 65, {}), (MOVE, 605, 240, {}), (MOVE, 100, 240, {}),
                (MOVE, -1, 240, {}), (MOVE, 640, 10, {}), (MOVE, 210, 480, {}),
                (MOVE, 32767, 32767, {}), (MOVE, 321, 250, {"mouse": 1}),
                (MOVE, 310, 225, {"buttons": 0}), (PRESS, 350, 240, {}),
                (PRESS, 390, 240, {"button": 1}), (3, 400, 240, {}), (4, 215, 240, {})]:
            with self.subTest(kind=kind, x=x, y=y, extra=extra):
                m.send(PRESS)
                m.send(kind, x, y, **extra)
                m.send(RELEASE, 200)
                self.assertEqual(m.calls, [])

    def test_reject_mismatched_buttons_and_secondary_pointers(self):
        m = self.active()
        for offset in (0x4C4, 0x4D8, 0x4EC):
            m.put(SYSTEM + offset, 1)
            m.swipe()
            m.put(SYSTEM + offset, 0)
        for kwargs in ({"mouse": 1}, {"button": 5}, {"buttons": 3}):
            m.send(PRESS, **kwargs)
            m.send(RELEASE, 155)
            m.send(PRESS)
            m.send(RELEASE, 155, **kwargs)
        self.assertEqual(m.calls, [])

    def test_disabled_during_contact_and_fresh_start(self):
        m = self.active()
        m.send(PRESS)
        m.call(m.off, 0)
        m.swipe()
        m.call(m.on, 1)
        m.send(RELEASE, 125)
        self.assertEqual(m.calls, [])
        m.swipe()
        self.assertEqual(m.keys, [RIGHT])

    def test_context_allowlist(self):
        m = self.active()
        for address, value in [
                (m.status, 0x20000), (m.status, 0x30012), (m.status, 0x30030),
                (m.status, 0x34010), (m.status, 0x8000000 | 0x10010),
                (m.view + R.MOVIE_FLAG, 1), (m.view + R.SPECIAL_FLAG, 1),
                (m.obj + R.WIDGET_SYSTEM, 0), (m.obj + R.VIEW_MANAGER, 0),
                (MANAGER, 0), (MANAGER, 129), (MANAGER + 32, 0),
                (TABLE + 20, 1), (TABLE + 24, R.ZOOM_ID), (PHOTO, 0),
                (PHOTO + 4, 4), (PHOTO + 0x18, 0), (PHOTO + 0x20, m.view + R.PHOTO_CHILD),
                (PHOTO + 0x24, 0), (m.obj + R.EVENT_MANAGER, 0)]:
            with self.subTest(address=hex(address), value=hex(value)):
                saved = m.get(address)
                m.put(address, value)
                m.swipe()
                m.put(address, saved)
                self.assertEqual(m.calls, [])

    def test_extra_overlay_before_or_after_photo(self):
        m = self.active()
        for entry in (TABLE, TABLE + 32):
            for view in (0x28, 0x5E, R.ZOOM_ID, R.PHOTO_ID, 0x11, 0xFFFF):
                m.put(entry + 4, PHOTO, view)
                m.swipe()
                self.assertEqual(m.calls, [])
            m.put(entry + 4, 0, 0)

    def test_revalidate_before_dispatching_a_key(self):
        m = self.active()
        m.send(PRESS)
        m.put(m.status, 0x30012)
        m.send(MOVE, 180)
        m.put(m.status, 0x30010)
        m.send(RELEASE, 110)
        m.send(PRESS)
        m.uc.mem_write(PHOTO + 0x100, bytes(m.uc.mem_read(PHOTO, 40)))
        m.put(TABLE + 20, PHOTO + 0x100)
        m.send(RELEASE, 105)
        m.send(PRESS)
        m.after_native = lambda: m.put(TABLE + 36, PHOTO + 0x300, 0x28)
        m.send(RELEASE, 175)
        self.assertEqual(m.calls, [])

    def test_allocation_failure_ends_gesture(self):
        m = self.active()
        m.alloc_ok = False
        m.swipe()
        m.alloc_ok = True
        m.send(RELEASE, 120)
        self.assertEqual(m.calls, ["allocate"])
        m.swipe()
        self.assertEqual(m.keys, [RIGHT])

    def test_index_entry_and_vertical_swipes(self):
        m = self.active()
        for dx, dy in [(0, 95), (0, -95), (49, 96), (81, 200)]:
            m.swipe(dx, dy)
        self.assertEqual(m.keys, [])
        m.swipe(48, 96)
        m.swipe(17, -180)
        m.swipe(-48, -96)
        self.assertEqual(m.keys, [DOWN, UP, UP])
        for side in (3, 5):
            m = self.active()
            m.index(side, selected=4)
            for dx, dy in [(0, 95), (-12, -95), (95, 26), (175, 88), (81, 200), (52, -98)]:
                m.drag(dx, dy)
            m.drag(6, -201, duration=1204)
            self.assertEqual((m.keys, m.selections), ([], []))
            m.drag(-4, 126)
            m.drag(0, -96)
            m.raw(0, 320, 144)
            self.assertEqual(m.keys, [UP, DOWN])
            self.assertEqual(m.selections, [])

    def test_photo_holds_require_stillness_and_release(self):
        m = self.active()
        for ms in [60, 500, 649, 1201]:
            m.press_release(350, 200, ms)
        m.swipe(15, 0, 780)
        m.send(PRESS, 320, 220, 200)
        m.send(MOVE, 330, 218, 880)
        self.assertEqual(m.keys, [])
        m.send(RELEASE, 330, 218, 890)
        m.send(RELEASE, 330, 218, 900)
        m.press_release(90, 62, 750)
        self.assertEqual(m.keys, [MENU, PLAY])

    def test_native_hold_notifications_do_not_repeat_or_resurrect_input(self):
        m = self.active()
        m.send(PRESS, ms=900)
        m.send(4, ms=1700)
        m.send(5, ms=1700)
        m.send(5, ms=1900)
        self.assertEqual(m.keys, [])
        m.send(RELEASE, ms=1950)
        self.assertEqual(m.keys, [MENU])
        m.send(PRESS, ms=2050)
        m.send(4, ms=2900, mouse=1)
        m.send(RELEASE, ms=3000)
        m.send(PRESS, ms=3100)
        m.send(4, ms=4000)
        m.send(RELEASE, ms=4301)
        self.assertEqual(m.keys, [MENU])

    def test_page_arrows_folder_and_side_to_tile(self):
        for side in (3, 5):
            m = self.active()
            m.index(side)
            m.drag(-201, 26)
            m.drag(98, 48)
            m.tap(51, 77)
            m.tap(49, 387)
            m.tap(48, 236)
            self.assertEqual((m.keys, m.sidebar_visits), ([DOWN, UP, UP, DOWN, ENTER], 1))
            m.tap(340, 225)
            self.assertEqual((m.focus_id, m.hidden), (INDEX_ID, 1))
            self.assertEqual(m.refreshes, [4 if side == 3 else 12])
            m.tap(340, 225)
            self.assertEqual(m.keys[-1], ENTER)
            m.drag(97, 0)
            m.drag(0, -100)
            self.assertEqual((m.hidden, m.keys[-2:]), (2, [UP, DOWN]))

    def test_failed_navigation_never_blindly_posts_enter(self):
        m = self.active()
        m.index()
        m.accept_selection = False
        m.tap(340, 225, 750)
        m.tap(45, 214)
        m.drag(175, 21)
        self.assertEqual((m.keys, m.refreshes), ([], []))
        m.accept_selection = True
        m.focus_id = SIDEBAR
        m.guide = 0
        m.tap(340, 225, 750)
        self.assertEqual((m.keys, m.hidden), ([], 0))
        m.guide = GUIDE
        m.tap(340, 225, 750)
        self.assertEqual((m.keys, m.refreshes, m.hidden), ([ENTER], [4], 1))

    def test_zoom_only_controls_and_no_photo_commands(self):
        m = self.active()
        m.zoom()
        for x, y, key in [(58, 211, LEFT), (576, 214, RIGHT), (320, 56, UP),
                          (320, 395, DOWN), (330, 432, ZOOM_OUT),
                          (478, 437, ZOOM_IN), (579, 438, ENTER)]:
            self.assertEqual(len(m.keys), 0)
            m.press_release(x, y)
            self.assertEqual(m.keys.pop(), key)
        for x, y in [(130, 211), (320, 240), (430, 433), (547, 435), (320, 420)]:
            m.press_release(x, y)
        m.press_release(322, 435, 670)
        m.send(PRESS, 58, 210)
        m.send(MOVE, 100, 221)
        m.send(RELEASE, 66, 210)
        m.swipe()
        m.swipe(0, 163)
        self.assertEqual(m.keys, [])

    def test_confirm_folder_and_navigate_modes(self):
        m = self.active()
        m.folder(MODES[0])
        m.tap(52, 365)
        self.assertEqual((m.moves, m.focus_id, m.keys), (["mode_down"] * 3, MODES[3], []))
        m.tap(48, 194)
        self.assertEqual((m.moves[-2:], m.focus_id), (["mode_up"] * 2, MODES[1]))
        m.tap(47, 200)
        m.tap(200, 210)
        m.tap(570, 434)
        self.assertEqual(m.keys, [ENTER, RIGHT, ENTER])
        m.accept_selection = False
        m.tap(48, 365)
        self.assertEqual((len(m.moves), m.focus_id), (6, MODES[1]))

    def test_navigate_folder_list_and_back(self):
        m = self.active()
        m.folder(FOLDER_LIST, 5, 2)
        m.tap(164, 235)
        m.tap(180, 93)
        m.tap(258, 370)
        m.tap(54, 214)
        m.drag(-98, 13)
        m.drag(100, 2)
        m.drag(3, -140)
        m.drag(2, 148)
        self.assertEqual(m.keys, [ENTER, UP, DOWN, LEFT, LEFT, RIGHT, DOWN, UP])

    def test_folder_and_zoom_reject_stale_or_unknown_context(self):
        for zoom in (False, True):
            m = self.active()
            if zoom:
                m.zoom()
            else:
                m.folder(FOLDER_LIST)
            for addr, val in [(INDEX, 0), (INDEX + 4, 2), (INDEX + 0x18, 0),
                              (INDEX + 0x20, 1), (INDEX + 0x24, 0), (INDEX + 0x28, 0),
                              (TABLE + 8, 0x28), (m.status, 0x30030), (PHOTO + 4, 5)]:
                saved = m.get(addr)
                m.put(addr, val)
                m.press_release(580, 431)
                m.tap(580, 431)
                m.put(addr, saved)
            if not zoom:
                m.raw(1, 150, 212)
                m.focus_id = MODES[1]
                m.raw(0, 150, 212)
                m.focus_id = 0x12345
                m.tap(579, 431)
                m.focus_id = FOLDER_LIST
                m.put(INDEX + 0x178, 0)
                m.tap(170, 206)
            self.assertEqual(m.keys, [])

    def test_still_edges_wait_for_native_single_click(self):
        m = self.active()
        for x, key in [(73, LEFT), (557, RIGHT)]:
            m.press_release(x, 205)
            m.send(MOVE, 32767, 32767, 191, buttons=0)
            self.assertEqual(m.keys, [])
            m.send(3, ms=493)
            m.send(3, ms=520)
            self.assertEqual(m.keys, [key])
            m.keys.clear()
        for elapsed in (179, 601):
            m.press_release(60, 216)
            m.send(3, ms=190 + elapsed)
        m.press_release(120, 140)
        m.send(PRESS, 122, 144, 230)
        m.zoom()
        m.send(RELEASE, 122, 144, 290)
        m.send(3, ms=600)
        self.assertEqual(m.keys, [])

    def test_pending_click_is_cancelled_by_context_and_lifecycle(self):
        for what in ("mode", "disable", "dialog", "second", "mouse", "pressed", "photo"):
            with self.subTest(what):
                m = self.active()
                m.press_release(89, 184)
                if what == "mode":
                    m.cover()
                elif what == "disable":
                    m.call(m.off, 0)
                    m.call(m.on, 1)
                elif what == "dialog":
                    m.put(TABLE + 36, INDEX, 0x28)
                elif what == "second":
                    m.put(SYSTEM + 0x4D8, 1)
                elif what == "photo":
                    m.put(PHOTO + 0x198, 30)
                m.send(3, ms=493, mouse=int(what == "mouse"), buttons=int(what == "pressed"))
                m.send(3, ms=501)
                self.assertEqual(m.keys, [])

    def test_empty_view_only_offers_mode_rows_and_enter(self):
        m = self.active()
        m.empty()
        m.press_release(55, 193)
        self.assertEqual((m.focus_id, m.moves, m.keys), (MODES[1], ["mode_down"], []))
        m.press_release(55, 193)
        m.press_release(180, 240)
        m.press_release(91, 180)
        m.swipe()
        m.swipe(0, -137)
        self.assertEqual(m.keys, [ENTER, DOWN])
        m.put(INDEX + 0x158, MODES[3])
        m.press_release(55, 194)
        self.assertEqual(m.keys, [ENTER, DOWN])

    def test_movie_cover_keeps_swipes_and_has_two_play_targets(self):
        m = self.active()
        m.cover()
        m.press_release(318, 239)
        m.press_release(576, 437)
        m.press_release(571, 240)
        m.press_release(90, 241)
        m.send(3, ms=470)
        m.swipe()
        m.swipe(0, 180)
        self.assertEqual(m.keys, [ENTER, ENTER, RIGHT, LEFT, RIGHT, DOWN])
        m.send(PRESS, 320, 230)
        m.put(PHOTO + 4, 5)
        m.put(PHOTO + 0x20, m.view + R.PHOTO_ACTIVE)
        m.send(RELEASE, 320, 230, 200)
        self.assertEqual(m.keys[-1], DOWN)

    def test_movie_direct_controls_avoid_photo_navigation(self):
        m = self.active()
        m.movie()
        m.swipe()
        m.press_release(70, 200)
        m.press_release(320, 240, 770)
        self.assertEqual(m.keys, [])
        for x, y in [(303, 229), (136, 433), (225, 438), (313, 430), (438, 435), (574, 434)]:
            m.press_release(x, y)
        m.swipe(0, 115)
        m.swipe(0, -114)
        self.assertEqual(m.keys, [ENTER, LEFT, RIGHT, ENTER, DOWN, MENU, DOWN, UP])

    def test_movie_transport_walks_to_requested_slot_and_stops_at_capture(self):
        for base in (0x2973A000, 0x2993D000):
            m = self.active()
            m.movie(panel=True, module=base)
            for slot in [2, 0, 6, 3, 1, 5, 4, 7]:
                before = len(m.keys)
                m.press_release(47 + 78 * slot, 436)
                self.assertEqual(m.focus_id, TRANSPORT[slot])
                self.assertEqual(m.keys[before:], [] if slot == 5 else [ENTER])
            m.swipe(0, -151)
            self.assertEqual(m.keys[-1], DOWN)
            m.accept_selection = False
            m.keys.clear()
            m.press_release(180, 438)
            m.press_release(242, 434)
            m.press_release(202, 226)
            m.press_release(199, 442, 850)
            m.put(INDEX + 0x1B4, 0x11111111)
            m.press_release(590, 428)
            self.assertEqual(m.keys, [])

    def test_volume_only_on_exact_panel_stack(self):
        m = self.active()
        m.movie(panel=True, volume=True)
        for x, y in [(140, 375), (492, 371), (453, 435), (550, 437)]:
            m.press_release(x, y)
        self.assertEqual(m.keys, [LEFT, RIGHT, ENTER, MENU])
        m.keys.clear()
        m.swipe()
        m.press_release(335, 380)
        for field in [VOLUME, VOLUME + 4, VOLUME + 0x18, VOLUME + 0x20,
                      VOLUME + 0x24, VOLUME + 0x28, m.module + R.VOLUME_VT + 0x78]:
            saved = m.get(field)
            m.put(field, 0)
            m.press_release(145, 368)
            m.put(field, saved)
        self.assertEqual(m.keys, [])
        m = self.active()
        m.movie(panel=False, volume=True)
        m.press_release(143, 379)
        self.assertEqual(m.keys, [])

    def test_movie_flags_trigger_and_focus_must_stay_valid(self):
        m = self.active()
        m.movie(panel=True)
        for addr, val in [(m.view + R.MOVIE_FLAG, 0), (m.view + R.MOVIE_FLAG, 2),
                          (m.view + R.SPECIAL_FLAG, 1), (m.status, 0x30012),
                          (INDEX, 0), (INDEX + 0x20, 0), (INDEX + 0x28, 0),
                          (m.module + R.MOVIE_VT + 0x78, 0), (INDEX + 4, 3),
                          (TABLE + 8, 0x28), (TABLE + 8, 0x7C), (PHOTO + 4, 5)]:
            saved = m.get(addr)
            m.put(addr, val)
            m.press_release(204, 438)
            m.put(addr, saved)
        m.send(PRESS, 207, 437)
        m.focus_id = TRANSPORT[4]
        m.put(INDEX + 0x1B4, m.focus_id)
        m.send(RELEASE, 208, 436, 181)
        self.assertEqual((m.moves, m.keys), ([], []))

    def test_rating_browse_and_explicit_exit(self):
        m = self.active()
        m.editor("rating")
        m.press_release(77, 233)
        m.swipe()
        m.press_release(402, 435)
        m.press_release(591, 435)
        self.assertEqual(m.keys, [LEFT, RIGHT, ENTER, MENU])

    def test_rating_edit_swipes_and_taps_cannot_change_metadata_or_exit(self):
        m = self.active()
        m.editor("rating_edit")
        for dx, dy in ((-170, 0), (170, 0), (0, 154), (0, -154)):
            m.swipe(dx, dy)
        for x, y in ((70, 235), (563, 231), (317, 435), (357, 435), (583, 431)):
            for ms in (91, 500, 649, 1201):
                m.press_release(x, y, ms)
        self.assertEqual(m.keys, [])

    def test_rating_changes_only_once_on_release_of_a_deliberate_hold(self):
        m = self.active()
        m.editor("rating_edit")
        m.send(PRESS, 566, 230, 100)
        m.send(HOLD_BEGIN, 566, 230, 780)
        m.send(HOLD_REPEAT, 566, 230, 996)
        self.assertEqual(m.keys, [])
        m.send(RELEASE, 566, 230, 1020)
        m.press_release(67, 230, 650)
        m.press_release(357, 435, 920)
        m.press_release(317, 435, 1200)
        m.press_release(583, 431, 840)
        self.assertEqual(m.keys, [RIGHT, LEFT, RIGHT, LEFT, ENTER])

    def test_editor_stale_view_or_image_drops_contact(self):
        for kind in ("rating", "rating_edit", "rotate", "protect", "protect_grid"):
            m = self.active()
            m.editor(kind)
            for address in (INDEX, INDEX + 4, INDEX + 0x20, INDEX + 0x28,
                            m.get(INDEX) + 0x78, PHOTO + 0x20, m.status):
                saved = m.get(address)
                m.put(address, saved ^ 4)
                m.swipe()
                m.tap(340, 231, 890)
                m.put(address, saved)
            self.assertEqual(m.keys, [], kind)
        for kind, address in (("rating", INDEX + 0x158), ("rating_edit", PHOTO + 0x198),
                              ("protect", INDEX + 0x168), (None, PHOTO + 0x198)):
            m = self.active()
            if kind:
                m.editor(kind)
            m.send(PRESS)
            m.put(address, 29)
            m.send(RELEASE, 205, 244, 200)
            self.assertEqual(m.keys, [], kind)
        m = self.active()
        m.editor("rating")
        m.send(PRESS, 565, 435)
        m.put(INDEX + 4, 2)
        m.put(INDEX + 0x20, m.module + R.RATING_EDIT)
        m.send(RELEASE, 565, 435, 920)
        self.assertEqual(m.keys, [])

    def test_rotate_requires_hold_on_control_and_never_repeats(self):
        m = self.active()
        m.editor("rotate")
        m.swipe()
        m.press_release(320, 336)
        m.press_release(481, 435)
        m.press_release(320, 232, 805)
        m.press_release(320, 336, 801)
        m.press_release(481, 435, 870)
        m.press_release(572, 434)
        self.assertEqual(m.keys, [RIGHT, ENTER, ENTER, MENU])

    def test_protect_marks_only_in_selection_and_stops_at_confirmation(self):
        m = self.active()
        m.editor("protect")
        m.press_release(48, 251)
        m.press_release(480, 434)
        m.swipe(0, 115)
        m.press_release(573, 434)
        self.assertEqual(m.keys, [ENTER, ENTER, DOWN, MENU])
        m = self.active()
        m.editor("protect_grid")
        m.press_release(332, 225)
        m.tap(48, 222)  # No folder command in Protect.
        m.tap(332, 225)
        self.assertEqual((m.refreshes, m.keys), ([4], []))
        self.assertIn("protect_mark", m.ui)
        m.tap(332, 225)
        m.tap(152, 112, 824)
        m.tap(472, 435)
        m.tap(577, 435)
        self.assertEqual(m.keys, [ENTER, ENTER, ENTER, MENU])
        self.assertEqual(m.refreshes, [4, 0])
        m.put(INDEX + 4, 4)
        m.put(INDEX + 0x20, m.module + 0x5284D)
        m.tap(151, 95)
        m.press_release(310, 290)
        m.swipe()
        self.assertEqual(m.keys, [ENTER, ENTER, ENTER, MENU])

    def test_protect_grid_selection_and_blank_cells_in_both_layouts(self):
        for side, origin, pitch in [(3, (151, 107), (186, 126)), (5, (117, 85), (111, 75))]:
            m = self.active()
            m.editor("protect_grid")
            m.side = m.rows = side
            m.slots = list(range(side * side - 1))
            for slot in range(side * side):
                x = origin[0] + pitch[0] * (slot % side)
                y = origin[1] + pitch[1] * (slot // side)
                m.tap(x, y)
            self.assertEqual(m.refreshes, m.slots)
            self.assertEqual(m.ui.count("protect_mark"), len(m.slots))
            self.assertEqual(m.keys, [])
            m.accept_selection = False
            m.tap(*origin, duration=800)
            self.assertEqual(m.keys, [])
            self.assertEqual(m.refreshes, m.slots)

    def test_every_cell_and_open_selected_only(self):
        for side, origin, pitch, module in [(3, (152, 108), (186, 126), 0x29A93000),
                                            (5, (117, 85), (111, 75), 0x2973A000)]:
            m = self.active()
            m.index(side, selected=side * side - 1, module=module)
            m.put(m.status, 0x10030 if side == 5 else 0x30030)
            for slot in range(side * side):
                with self.subTest(side=side, slot=slot):
                    x = origin[0] + pitch[0] * (slot % side)
                    y = origin[1] + pitch[1] * (slot // side)
                    m.tap(x, y)
                    self.assertEqual(m.selected, slot)
                    self.assertEqual(m.keys, [ENTER] * slot)
                    m.tap(x, y)
                    self.assertEqual(m.keys, [ENTER] * (slot + 1))
                    self.assertEqual(m.selections, list(range(slot + 1)))
                    self.assertEqual(m.refreshes, m.selections)
            self.assertEqual(m.wakes, side * side * 4)

    def test_slot_mapping_blank_cells_and_selection_failure(self):
        m = self.active()
        m.index(3, slots=[0, 1, 2, 4, 5])
        m.tap(145, 234)  # Separator before slot 4.
        m.tap(528, 355)  # Empty last row.
        self.assertEqual((m.selections, m.keys), ([], []))
        m.tap(525, 240)
        self.assertEqual(m.selections, [4])
        self.assertEqual(m.refreshes, [4])
        m.accept_selection = False
        m.tap(150, 105)
        self.assertEqual(m.selections, [4, 0])
        self.assertEqual(m.refreshes, [4])
        self.assertEqual(m.keys, [])

    def test_outside_grid_gutters_and_tap_limits(self):
        for side, x, y in ((3, 245, 171), (5, 172, 122)):
            m = self.active()
            m.index(side)
            for px, py in [(25, 130), (400, 8), (360, 450), (630, 260), (62, 45),
                           (-2, 215), (640, 110), (520, 480), (x, 94), (347, y)]:
                m.tap(px, py)
            m.tap(330, 230, 501)
            m.raw(1, x - 7, 94)
            m.raw(0, x + 7, 94)
            m.raw(1, 330, 230)
            m.raw(0x80000001, 345, 230)
            m.raw(0, 330, 230)
            m.raw(1, 330, 230)
            m.raw(0x80000001, 330, 415)
            m.raw(0, 330, 415)
            self.assertEqual((m.selections, m.keys), ([], []))
            m.clock = 0xFFFFFFF8
            m.raw(1, 330, 230)
            m.clock += 500
            m.raw(0, 344, 244)
            self.assertEqual(m.selections, [4 if side == 3 else 12])

    def test_index_identity_and_active_view(self):
        m = self.active()
        m.index()
        for address, value in [
                (m.status, 0x30032), (m.status, 0x30010), (m.view + R.SPECIAL_FLAG, 1),
                (m.view + R.MOVIE_FLAG, 1), (TABLE + 8, 0x28), (TABLE + 40, R.ZOOM_ID),
                (PHOTO + 4, 5), (PHOTO + 0x20, m.view + R.PHOTO_ACTIVE),
                (INDEX, 0), (INDEX + 4, 3), (INDEX + 0x18, R.PHOTO_ID), (INDEX + 0x20, 0),
                (INDEX + 0x24, 0), (INDEX + 0x28, 0), (INDEX + 0x154, 1),
                (m.module + R.INDEX_VT + 0x78, 0), (WIDGET + 0x573C, 1 << 16)]:
            with self.subTest(address=hex(address), value=hex(value)):
                saved = m.get(address)
                m.put(address, value)
                m.tap(345, 98)
                m.tap(155, 112)
                m.put(address, saved)
                self.assertEqual((m.selections, m.keys), ([], []))
        for name, value in [("focus_id", 1234), ("widget", 0), ("cast", 0),
                            ("side", 4), ("rows", 5), ("selected", 9), ("selected", 0xFFFFFFFF)]:
            saved = getattr(m, name)
            setattr(m, name, value)
            m.tap(345, 98)
            m.drag(4, 140)
            setattr(m, name, saved)
            self.assertEqual((m.selections, m.keys), ([], []), name)

    def test_only_masked_calibrated_index_records_wake_the_ui(self):
        m = Payload(self)
        m.index()
        m.tap(133, 230)
        m.call(m.on, 1)
        for fields in ({"key": 0}, {"code": 0x06000002}, {"mask": 0}, {"mask": 1},
                       {"mask": 3}, {"code": 0x1AC}):
            m.tap(133, 230, **fields)
        m.put(m.status, 0x30010)
        m.tap(133, 230)
        m.put(m.status, 0x30030)
        # Protect's index uses mask 2 with the photo flags. The worker
        # wakes the UI, which rejects this mismatched ordinary index.
        self.assertEqual((m.wakes, m.ui, m.keys), (2, ["touch", "touch"], []))
        m.ui.clear()
        self.assertEqual(len(m.records), 16)
        # A changed wake function must never be called through the pointer.
        m.put(QUEUE + 4, 0x12345678)
        m.tap(133, 230, flush=False)
        self.assertEqual((m.wakes, m.ui), (2, []))
        m.drain(0)
        self.assertEqual(m.refreshes, [3])

    def test_same_ui_consumer_and_original_depth_only(self):
        m = self.active()
        m.index()
        m.tap(350, 230, flush=False)
        m.put(m.obj + R.QUEUE_DEPTH, 35)
        self.assertEqual(m.call(m.tick, SYSTEM), 35)
        self.assertEqual(m.call(m.tick, SYSTEM + 4, ret=m.ui_return), 35)
        self.assertEqual(m.ui, [])
        m.drain(0)
        m.drain(12)
        self.assertEqual(m.selections, [4])
        self.assertEqual(m.refreshes, [4])
        self.assertEqual(m.keys, [])

    def test_disabled_setting_and_lifecycle_discard_pending_input(self):
        m = self.active()
        m.index()
        for value in (0, 2, 0xFFFFFFFF):
            m.touch = value
            m.tap(145, 108)
            m.tap(527, 240)
            m.touch = 1
            m.raw(1, 145, 108)
            m.touch = value
            m.raw(0, 145, 108)
        m.touch = 1
        m.raw(1, 529, 240)
        m.call(m.off, 0)
        m.call(m.on, 1)
        m.raw(0, 529, 240)
        m.tap(526, 240, flush=False)
        m.call(m.off, 0)
        m.call(m.on, 1)
        m.drain()
        self.assertEqual((m.keys, m.selections), ([], []))
        m.tap(526, 240)
        self.assertEqual(m.refreshes, [5])

    def test_slow_consumer_overflow_rearms_on_next_fresh_press(self):
        m = self.active()
        m.index()
        m.raw(1, 342, 236, flush=False)
        m.clock += 251
        m.raw(0, 342, 236)
        m.raw(1, 342, 236)
        m.raw(0, 342, 236, flush=False)
        m.clock += 251
        m.drain()
        m.raw(1, 342, 236, flush=False)
        m.raw(0, 342, 236, flush=False)
        for _ in range(16):
            m.raw(0x80000001, 342, 236, flush=False)
        m.drain()
        m.raw(0, 342, 236)
        self.assertEqual((m.keys, m.selections), ([], []))
        m.tap(342, 236, flush=False)
        m.drain()
        self.assertEqual(m.refreshes, [4])

    def test_cancel_if_grid_changed_during_contact(self):
        m = self.active()
        m.index()
        for addr, value in [(WIDGET + 0x4AC, 24), (TABLE + 8, 0x28), (INDEX + 4, 1),
                            (WIDGET + 0x573C, 1 << 16), (INDEX + 0x154, 1)]:
            saved = m.get(addr)
            m.raw(1, 329, 235)
            m.put(addr, value)
            m.raw(0, 329, 235)
            m.put(addr, saved)
        m.raw(1, 329, 235)
        m.selected = 4
        m.raw(0, 329, 235)
        m.raw(1, 329, 235)
        m.side = m.rows = 5
        m.raw(0, 329, 235)
        m.raw(1, 329, 235)
        m.raw(0x1234, 329, 235)
        m.raw(0, 329, 235)
        m.raw(1, 329, 235)
        m.raw(0x80000001, 329, 365)
        m.raw(0, 329, 332)
        m.raw(1, 329, 235)
        m.raw(1, 329, 235)
        m.raw(0, 329, 235)
        self.assertEqual((m.keys, m.selections), ([], []))

    def test_reject_switched_contacts_and_reversals(self):
        m = self.active()
        for x, y in [(481, 240), (320, 401)]:
            m.send(PRESS)
            m.send(RELEASE, x, y)
        for x, y, end_x, end_y in [(475, 240, 420, 240), (320, 392, 320, 350)]:
            m.send(PRESS)
            m.send(MOVE, x, y)
            m.send(RELEASE, end_x, end_y)
        self.assertEqual(m.keys, [])
