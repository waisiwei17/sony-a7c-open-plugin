/* Gallery Touch for ILCE-7C 2.00. No direct storage or framebuffer writes.
 * Sony handles the playback model, image decoding, rendering and file operations. */
#include <stdint.h>
#include "firmware.h"

extern const uint32_t gt_obj __attribute__((visibility("hidden")));
extern const uint32_t gt_view __attribute__((visibility("hidden")));
extern uint32_t gt_original(uint32_t system, uint32_t message);

enum {
    MOVE = 0, PRESS = 1, RELEASE = 2, CLICK = 3, HOLD_BEGIN = 4, HOLD_REPEAT = 5,
    KEY_ENTER = 0x15010042, KEY_UP = 0x15010052, KEY_DOWN = 0x15010062,
    KEY_RIGHT = 0x15010072, KEY_LEFT = 0x15010082, KEY_MENU = 0x150100f2,
    KEY_PLAY = 0x150100d2, ZOOM_NEXT = 0x1507003a, ZOOM_PREV = 0x1507003b,
    ZOOM_IN = 0x1507004a, ZOOM_OUT = 0x1507004b,
    PHOTO = GT_PHOTO_ID, INDEX = 0x5e, FOLDER = 0x5c, EMPTY = 0x7c, ZOOM = GT_ZOOM_ID,
    MOVIE = 0x79, VOLUME = GT_VOLUME_ID, MOVIE_COVER = 0x100, MOVIE_PANEL = 0x101,
    RATING = GT_RATING_ID, RATING_EDIT = 0x102, ROTATE = GT_ROTATE_ID,
    PROTECT = GT_PROTECT_ID, PROTECT_GRID = GT_PROTECT_GRID_ID,
    MIN_TRAVEL = 64, INDEX_TRAVEL = 96, MAX_DRIFT = 80, MAX_BACKTRACK = 32,
    MAX_MS = 1200, MAX_STEP = 160, TAP_SLOP = 14, TAP_MS = 500, HOLD_MS = 650,
    MAX_AGE = 250
};
#define INDEX_WIDGET 0x976a8423u
#define SIDEBAR 0x9f3d4473u
#define GUIDE 0xa019d7b7u
#define FOLDER_LIST 0xa9bcd616u
#define MODE_DATE 0xd5ac63ccu
#define MODE_STILLS 0x3304ef31u
#define MODE_HD 0x905d7a96u
#define MODE_4K 0xedb605fbu

struct grid {
    uint32_t widget, side, first, selected;
};

struct folder {
    uint32_t id, pos, count, current;
};

enum { SAMPLES = 16 };
struct sample {
    uint32_t xy, kind, ms;
};

/* Only the UI loop consumes the calibrated stream. The low half of a
 * report ID is a slot, not a persistent finger ID. */
enum {
    FIRST = 1, SECOND = 2, BOTH = 3, UNMASKED = 4, LANE_ONE = 8,
    RAW_DOWN = 1,
    OPENING = 0x103, KEY_MAGNIFY = 0x150103b2,
    SETTLE_MS = 25, PINCH_STEP = 55, PINCH_MS = 90, PINCH_LIMIT = 12,
    DRAG_MS = 8500, ROW_STEP = 55, ROW_MS = 95,
    PHOTO_STEP = 90, PHOTO_MS = 110, RAIL_STEP = 55, TRACK_DRIFT = 30
};

#define RAW_MOVE 0x80000001u

struct contacts {
    uint32_t slots, masked, blocked, last_ms, pos[2], dirty, stamp;
    uint32_t view, type, span, started, stepped, steps, photo, center, widest, pending, decided;
    uint32_t mode, extreme, follow, previous;
    int32_t direction;
};

struct drag {
    int32_t mark;
    uint32_t stepped, steps, moves, moved, key, total, rail_view;
    uint32_t coast_view, remaining, coast_ms, last_slot, retry, retry_ms;
};

struct gesture {
    uint32_t enabled, view, start_ms;
    uint8_t pinch_speed;
    int32_t x, y, peak_x, peak_y, last_x, last_y;
    union {
        struct grid grid;
        struct folder folder;
    };
    uint32_t produced, consumed, overflow;
    struct sample samples[SAMPLES];
    uint32_t context, click_view, click_key, released_ms;
    struct contacts pair;
    struct drag drag;
    uint32_t wb_at_press;
};
_Static_assert(__builtin_offsetof(struct gesture, pinch_speed) == 12 &&
               sizeof(struct gesture) == 432, "SMNU configuration offset and BSS size");
extern volatile struct gesture __smod_bss __attribute__((visibility("hidden")));

static inline uint32_t word(uint32_t addr) {
    return *(volatile const uint32_t *)addr;
}

static inline uint8_t byte(uint32_t addr) {
    return *(volatile const uint8_t *)addr;
}

static inline int pointer(uint32_t addr) {
    return addr >= 0x10000u && addr < 0xc0000000u && !(addr & 3u);
}

/* The 2.00 status word includes getWBExistenceStatus (bit 10) even
 * on a single photo. Keep this independent of the foreground screen,
 * but cancel a contact if the bit changes. Only the widget thread owns
 * the snapshot. Both raw and mouse paths must use the same mask. */
#define GT_WB_BIT 0x400u

static inline void begin_status(void) {
    __smod_bss.wb_at_press = word(gt_view + GT_PB_FLAGS) & GT_WB_BIT;
}

static inline uint32_t foreground_flags(uint32_t status) {
    return status & ~(0x20000u | GT_WB_BIT);
}

/* Check the foreground flags and both layers of the playback view stack.
 * The single view stays live under MENU and is suspended under the index and zoom. */
static uint32_t playback(void) {
    uint32_t status = word(gt_view + GT_PB_FLAGS);
    if ((status & GT_WB_BIT) != __smod_bss.wb_at_press)
        return 0;
    uint32_t flags = foreground_flags(status);
    uint32_t movie = byte(gt_view + GT_MOVIE_FLAG);
    if ((flags != 0x10010u && flags != 0x10030u && flags != 0x10090u) ||
        movie > 1 || byte(gt_view + GT_SPECIAL_FLAG)) {
        return 0;
    }

    uint32_t manager = word(gt_obj + GT_VIEW_MANAGER);
    if (!pointer(manager))
        return 0;
    uint32_t count = word(manager), entry = word(manager + 0x20);
    if (count > 128 || !pointer(entry)) {
        return 0;
    }
    /* The confirmation dialog (28) can leave the flags and photo view unchanged.
     * Only accept co-resident views observed during normal playback.
     * Scan the entire table, including overlays loaded after the photo. */
    uint32_t photo = 0, child = 0, type = 0, volume = 0;
    for (; count; --count, entry += 16) {
        uint32_t v = word(entry + 4);
        if (!v)
            continue;
        uint32_t id = word(entry + 8);
        if (id == 0x33 || (id >= GT_BASE_FIRST_ID && id <= GT_BASE_LAST_ID) ||
            id == GT_BASE_EXTRA_ID)
            continue;
        if (!pointer(v))
            return 0;
        if (id == PHOTO && !photo)
            photo = v;
        else if (id == VOLUME && !volume)
            volume = v;
        else if (!child && (id == INDEX || id == FOLDER || id == EMPTY ||
                            id == ZOOM || id == MOVIE || id == RATING ||
                            id == ROTATE || id == PROTECT || id == PROTECT_GRID)) {
            child = v;
            type = id;
        } else {
            return 0;
        }
    }
    if (!photo || word(photo) != gt_view + GT_PHOTO_VT ||
        word(photo + 0x18) != PHOTO || word(photo + 0x24) != manager ||
        movie != (type == MOVIE) || (volume && !movie)) {
        return 0;
    }
    if (!child) {
        uint32_t state = word(photo + 4), trigger = word(photo + 0x20);
        return flags == 0x10010u &&
               ((state == 5 && trigger == gt_view + GT_PHOTO_ACTIVE) ||
                (state == 3 && trigger == gt_view + GT_PHOTO_POSTER)) ?
                photo : 0;
    }

    if (word(child + 0x18) != type || word(child + 0x24) != manager)
        return 0;
    /* Rating leaves the single photo active. Changing its value uses a
     * different trigger even though both states share the same object. */
    if (type == RATING) {
        uint32_t u = word(child) - GT_RATING_VT;
        uint32_t state = word(child + 4), trigger = word(child + 0x20);
        return flags == 0x10010u && word(photo + 4) == 5 &&
               word(photo + 0x20) == gt_view + GT_PHOTO_ACTIVE &&
               pointer(u) && !(u & 4095u) &&
               ((state == 1 && trigger == u + GT_RATING_HANDLER) ||
                (state == 2 && trigger == u + GT_RATING_EDIT)) &&
               word(child + 0x28) == u + GT_RATING_SECONDARY &&
               word(word(child) + 0x78) == u + GT_VIEW5_METHOD &&
               word(child + 0x158) && word(child + 0x158) <= word(child + 0x15c) &&
               word(child + 0x158) == word(photo + 0x198) ? child : 0;
    }
    /* NoImage has the photo flags, a different parent state and a normal
     * mouse route. It can select a view mode but has no folder list. */
    if (type == EMPTY) {
        uint32_t u = word(child) - GT_EMPTY_VT;
        return flags == 0x10010u && word(photo + 4) == 7 &&
               word(photo + 0x20) == gt_view + GT_PHOTO_EMPTY && word(child + 4) == 1 &&
               pointer(u) && !(u & 4095u) && word(child + 0x20) == u + GT_EMPTY_HANDLER &&
               word(child + 0x28) == u + GT_EMPTY_SECONDARY &&
               word(word(child) + 0x78) == u + GT_VIEW3_METHOD ? child : 0;
    }
    if (word(photo + 4) != 4 || word(photo + 0x20) != gt_view + GT_PHOTO_CHILD)
        return 0;
    if (type == ROTATE) {
        uint32_t u = word(child) - GT_ROTATE_VT;
        return flags == 0x10010u && word(child + 4) == 3 &&
               pointer(u) && !(u & 4095u) && word(child + 0x20) == u + GT_ROTATE_HANDLER &&
               word(child + 0x28) == u + GT_ROTATE_SECONDARY &&
               word(word(child) + 0x78) == u + GT_VIEW3_METHOD ? child : 0;
    }
    if (type == PROTECT || type == PROTECT_GRID) {
        int grid = type == PROTECT_GRID;
        uint32_t u = word(child) - (grid ? GT_PROTECT_GRID_VT : GT_PROTECT_VT);
        return flags == 0x10010u && word(child + 4) == (grid ? 3u : 2u) &&
               pointer(u) && !(u & 4095u) &&
               word(child + 0x20) == u + (grid ? GT_MARK_GRID : GT_MARK_PHOTO) &&
               word(child + 0x28) == u + (grid ? GT_GRID_SECONDARY : GT_MARK_SECONDARY) &&
               word(word(child) + 0x78) == u + GT_VIEW5_METHOD &&
               (grid ? !word(child + 0x154) : word(child + 0x168) != 0) ? child : 0;
    }
    if (type == MOVIE) {
        uint32_t u = word(child) - GT_MOVIE_VT;
        uint32_t state = word(child + 4), trigger = word(child + 0x20);
        if (flags != 0x10010u || !pointer(u) || (u & 4095u) ||
            !((state == 3 && trigger == u + GT_MOVIE_TRANSPORT) ||
              (state == 5 && trigger == u + GT_MOVIE_CONTROLS)) ||
            word(child + 0x28) != u + GT_MOVIE_SECONDARY || word(word(child) + 0x78) != u + GT_VIEW3_METHOD)
            return 0;
        if (!volume)
            return child;
        return state == 5 && word(volume) == u + GT_VOLUME_VT &&
               word(volume + 4) == 1 && word(volume + 0x18) == VOLUME &&
               word(volume + 0x20) == u + GT_VOLUME_HANDLER && word(volume + 0x24) == manager &&
               word(volume + 0x28) == u + GT_VOLUME_SECONDARY &&
               word(word(volume) + 0x78) == u + GT_VIEW3_METHOD ? volume : 0;
    }
    if (type == ZOOM)
        return flags == 0x10010u && word(child + 4) == 3 &&
               word(child) == gt_view + GT_ZOOM_VT &&
               word(child + 0x20) == gt_view + GT_ZOOM_HANDLER &&
               word(child + 0x28) == gt_view + GT_ZOOM_SECONDARY ? child : 0;
    /* viewUnified3 is loaded on demand. Check its two vtables, getter,
     * active trigger and the foreground flags for each view independently. */
    int index = type == INDEX;
    if (flags != (index ? 0x10030u : 0x10090u) ||
        word(child + 4) != (index ? 2u : 3u) || (index && word(child + 0x154)))
        return 0;
    uint32_t module = word(child) - (index ? GT_INDEX_VT : GT_FOLDER_VT);
    return pointer(module) && !(module & 4095u) &&
           word(child + 0x20) == module + (index ? GT_INDEX_HANDLER : GT_FOLDER_HANDLER) &&
           word(child + 0x28) == module + (index ? GT_INDEX_SECONDARY : GT_FOLDER_SECONDARY) &&
           word(word(child) + 0x78) == module + GT_VIEW3_METHOD ? child : 0;
}

static uint32_t context(uint32_t view) {
    uint32_t type = word(view + 0x18);
    if (type == PHOTO && word(view + 4) == 3)
        return MOVIE_COVER;
    if (type == MOVIE && word(view + 4) == 5)
        return MOVIE_PANEL;
    if (type == RATING && word(view + 4) == 2)
        return RATING_EDIT;
    return type;
}

/* Same asynchronous key path as Menu Touch Full. The native playback view
 * decides ordering, wraparound and whether it can currently accept a key. */
static int post_key(uint32_t key) {
    uint32_t manager = word(gt_obj + GT_EVENT_MANAGER);
    if (!pointer(manager))
        return 0;
    void *(*allocate)(uint32_t) = (void *)(gt_obj + GT_ALLOC_ARM);
    void (*construct)(void *, uint32_t, uint8_t, uint8_t) = (void *)(gt_obj + GT_EVENT_NEW);
    void (*push)(uint32_t, void *, uint32_t) = (void *)(gt_obj + GT_EVENT_PUSH);
    void *event = allocate(16);
    if (event) {
        construct(event, key, 4, 1);
        push(manager, event, 1);
        return 1;
    }
    return 0;
}

static inline int magnitude(int value) {
    return value < 0 ? -value : value;
}

static inline int reversed(int peak, int delta) {
    return (peak > 0 && delta < peak - MAX_BACKTRACK) ||
           (peak < 0 && delta > peak + MAX_BACKTRACK);
}

static void highlight(uint32_t view, uint32_t *id, uint32_t *pos) {
    void (*focus)(uint32_t, uint32_t *, uint32_t *) = (void *)(gt_view + GT_GET_FOCUS);
    *id = 0;
    *pos = UINT32_MAX;
    focus(view, id, pos);
}

/* The page/folder sidebar is a separate, single-position widget. */
static int grid_state(uint32_t view, struct grid *out) {
    uint32_t (*lookup)(uint32_t, uint32_t) = (void *)(gt_obj + GT_LOOKUP);
    uint32_t (*cast)(uint32_t) = (void *)(gt_view + GT_INDEX_CAST);
    uint32_t (*rows)(uint32_t) = (void *)(gt_view + GT_INDEX_ROWS);
    uint32_t (*cols)(uint32_t) = (void *)(gt_view + GT_INDEX_COLS);
    uint32_t id, selected;
    highlight(view, &id, &selected);
    if (id == SIDEBAR && !selected)
        selected = UINT32_MAX;
    else if (id != INDEX_WIDGET || selected >= 25)
        return 0;
    uint32_t w = lookup(view, INDEX_WIDGET);
    if (!pointer(w) || cast(w) != w)
        return 0;
    if (byte(w + 0x573e))
        return 2;
    uint32_t side = cols(w);
    if ((side != 3 && side != 5) || rows(w) != side ||
        (id == INDEX_WIDGET && selected >= side * side))
        return 0;
    out->widget = w;
    out->side = side;
    out->first = word(w + 0x4ac);
    out->selected = selected;
    return 1;
}

static int read_grid(uint32_t view, struct grid *out) {
    return grid_state(view, out) == 1;
}

/* Inset each native highlight by four pixels. Neighboring frames overlap,
 * so their shared edges and all non-image areas are deliberately inert. */
static int cell_axis(int pixel, int origin, int pitch, int size, int count) {
    int p = pixel - origin;
    for (int i = 0; i < count; ++i, p -= pitch)
        if (p >= 4 && p < size - 4)
            return i;
    return -1;
}

static int cell(int side, int x, int y) {
    int col = side == 3 ? cell_axis(x, 58, 186, 188, 3) : cell_axis(x, 60, 111, 114, 5);
    int row = side == 3 ? cell_axis(y, 44, 126, 128, 3) : cell_axis(y, 46, 75, 78, 5);
    return col < 0 || row < 0 ? -1 : row * side + col;
}

static uint32_t sidebar_key(int x, int y) {
    if (x < 6 || x >= 59)
        return 0;
    if (y >= 49 && y < 107)
        return KEY_UP;
    if (y >= 362 && y < 419)
        return KEY_DOWN;
    return y >= 173 && y < 296 ? KEY_ENTER : 0;
}

static void select_widget(uint32_t view, uint32_t id, uint32_t position) {
    void (*select)(uint32_t, uint32_t, uint32_t) = (void *)(gt_view + GT_SET_FOCUS);
    select(view, id, position);
}

static int confirmed(uint32_t view, const struct grid *grid, uint32_t target) {
    struct grid updated;
    return playback() == view && read_grid(view, &updated) &&
           updated.widget == grid->widget && updated.side == grid->side &&
           updated.first == grid->first && updated.selected == target;
}

static void sidebar(uint32_t view, const struct grid *grid, uint32_t key) {
    if (grid->selected != UINT32_MAX) {
        select_widget(view, SIDEBAR, 0);
        if (!confirmed(view, grid, UINT32_MAX))
            return;
    }
    post_key(key);
}

static int grid_tap(uint32_t view, const struct grid *grid, uint32_t slot, int open) {
    uint32_t (*to_focus)(uint32_t, uint32_t) = (void *)(gt_view + GT_SLOT_TO_FOCUS);
    uint32_t (*to_slot)(uint32_t, uint32_t) = (void *)(gt_view + GT_FOCUS_TO_SLOT);
    /* Empty cells and separators have no matching highlight position. */
    uint32_t target = to_focus(grid->widget, slot);
    if (target >= grid->side * grid->side || to_slot(grid->widget, target) != slot)
        return 0;
    if (target == grid->selected) {
        post_key(KEY_ENTER);
        return 1;
    }
    /* Like native horizontal navigation, retire the page guide when
     * leaving the sidebar. Otherwise it overlaps the filename. */
    uint32_t guide = 0;
    int protect = word(view + 0x18) == PROTECT_GRID;
    if (!protect && word(view + 0x1d8) >= grid->side)
        return 0;
    if (!protect && grid->selected == UINT32_MAX) {
        uint32_t (*lookup)(uint32_t, uint32_t) = (void *)(gt_obj + GT_LOOKUP);
        uint32_t (*cast)(uint32_t) = (void *)(gt_view + GT_FOOTER_CAST);
        guide = lookup(view, GUIDE);
        if (!pointer(guide) || cast(guide) != guide)
            return 0;
    }
    select_widget(view, INDEX_WIDGET, target);
    /* Native navigation publishes the selected content to the model after
     * moving the frame. A frame change alone leaves the photo count stale. */
    if (confirmed(view, grid, target)) {
        if (guide) {
            void (*display)(uint32_t, int) = (void *)(gt_obj + GT_SET_DISP);
            display(guide, 0);
        }
        uint32_t module = word(view) - (protect ? GT_PROTECT_GRID_VT : GT_INDEX_VT);
        void (*refresh)(uint32_t) = (void *)(module + (protect ? GT_PROTECT_REFRESH : GT_INDEX_REFRESH));
        refresh(view);
        if (!confirmed(view, grid, target))
            return 0;
        if (protect) {
            void (*update_mark)(uint32_t) = (void *)(module + GT_PROTECT_UPDATE);
            update_mark(view);
        } else {
            /* ViewIndexPb caches the visible row separately from the
             * highlight. Mirror its slot-to-row conversion in the native row update
             * only after Sony has accepted the same tile. */
            if (to_slot(grid->widget, target) != slot || word(view + 0x1d8) >= grid->side)
                return 0;
            uint32_t row = grid->side == 3 ? slot / 3u : slot / 5u;
            *(volatile uint32_t *)(view + 0x1d8) = row;
        }

        if (open && confirmed(view, grid, target))
            post_key(KEY_ENTER);
        return 1;
    }
    return 0;
}

/* Leave the center and ordinary pans to the native magnifier. The
 * inward margins also work when the panel rejects the outermost strip. */
static uint32_t zoom_key(int x, int y) {
    if (y >= 18 && y <= 92) {
        if (x < 142)
            return ZOOM_PREV;
        if (x >= 490)
            return ZOOM_NEXT;
    }
    if (y >= 421) {
        if (x >= 550)
            return KEY_ENTER;
        if (x >= 437 && x < 545)
            return ZOOM_IN;
        if (x >= 274 && x < 423)
            return ZOOM_OUT;
    }
    if (x >= 278 && x < 362) {
        if (y >= 22 && y <= 86)
            return KEY_UP;
        if (y >= 362 && y < 420)
            return KEY_DOWN;
    }
    if (y >= 164 && y < 265) {
        if (x < 85)
            return KEY_LEFT;
        if (x >= 555)
            return KEY_RIGHT;
    }
    return 0;
}

static int mode_row(uint32_t id) {
    if (id == MODE_DATE) return 0;
    if (id == MODE_STILLS) return 1;
    if (id == MODE_HD) return 2;
    if (id == MODE_4K) return 3;
    return -1;
}

static int read_folder(uint32_t view, struct folder *f) {
    highlight(view, &f->id, &f->pos);
    if (word(view + 0x18) == EMPTY) {
        f->count = f->current = 0;
        return !f->pos && mode_row(f->id) >= 0 && word(view + 0x158) == f->id;
    }
    f->count = word(view + 0x174);
    f->current = word(view + 0x178);
    if (f->pos || byte(view + 0x185))
        return 0;
    if (f->id == FOLDER_LIST)
        return word(view + 0x164) == FOLDER_LIST &&
               f->current && f->current <= f->count;
    return mode_row(f->id) >= 0;
}

/* Navigate the four observed rows using Sony's own up/down handlers.
 * Stop as soon as an unavailable row or a different layout is observed.
 * Changing the focus is separate from applying a view mode. */
static void mode_tap(uint32_t view, int row, int target) {
    if (row == target) {
        post_key(KEY_ENTER);
        return;
    }
    int empty = word(view + 0x18) == EMPTY;
    uint32_t module = word(view) - (empty ? GT_EMPTY_VT : GT_FOLDER_VT);
    int delta = row < target ? 1 : -1;
    uint32_t offset = empty ? (delta > 0 ? GT_EMPTY_DOWN : GT_EMPTY_UP) :
                              (delta > 0 ? GT_FOLDER_DOWN : GT_FOLDER_UP);
    void (*move)(uint32_t) = (void *)(module + offset);
    while (row != target) {
        struct folder updated;
        move(view);
        row += delta;
        if (playback() != view || !read_folder(view, &updated) || mode_row(updated.id) != row)
            return;
    }
}

static int folder_zone(int x, int y) {
    if (x >= 532 && y >= 422)
        return 8;
    if (x < 86)
        return cell_axis(y, 75, 84, 72, 4);
    if (x < 101 || y < 47 || y >= 420)
        return -1;
    return y < 181 ? 4 : y < 304 ? 5 : 6;
}

static void folder_tap(uint32_t view, const struct folder *f, int zone) {
    if (zone < 0)
        return;
    int row = mode_row(f->id);
    if (zone == 8) {
        post_key(KEY_ENTER);
    } else if (zone < 4) {
        if (row < 0)
            post_key(KEY_LEFT);
        else
            mode_tap(view, row, zone);
    } else if (row < 0) {
        if (zone == 5)
            post_key(KEY_ENTER);
        else if (f->count > 1)
            post_key(zone == 4 ? KEY_UP : KEY_DOWN);
    } else if (row == 1 && f->count && word(view + 0x164) == FOLDER_LIST) {
        post_key(KEY_RIGHT);
    }
}

/* The firmware tracks both widget focus and a saved transport ID. Native
 * left/right handlers maintain both and skip unavailable commands. */
static int transport_slot(uint32_t view) {
    static const uint32_t buttons[] = {
        0x4adccb7f, 0xbee025a2, 0x86c2889c, 0xa2bba05d,
        0xc777d1e7, 0x9643447a, 0x2b1452f1, 0x07ef5d45
    };
    uint32_t id, pos;
    highlight(view, &id, &pos);
    if (pos || word(view + 0x1b4) != id)
        return -1;
    for (int i = 0; i < 8; ++i)
        if (buttons[i] == id)
            return i;
    return -1;
}

static void transport_tap(uint32_t view, int target) {
    int current = transport_slot(view);
    if (current < 0 || target < 0)
        return;
    uint32_t u = word(view) - GT_MOVIE_VT;
    int dir = target > current ? 1 : -1;
    void (*move)(uint32_t) = (void *)(u + (dir > 0 ? GT_TRANSPORT_RIGHT : GT_TRANSPORT_LEFT));
    /* Only advance toward the tapped control, never wrap or overshoot.
     * Frame capture can be highlighted but needs the physical button. */
    while (target != current) {
        move(view);
        if (playback() != view || context(view) != MOVIE_PANEL)
            return;
        int next = transport_slot(view);
        if (next < 0 || (next - current) * dir <= 0 || (target - next) * dir < 0)
            return;
        current = next;
    }
    if (current != 5)
        post_key(KEY_ENTER);
}

static uint32_t movie_key(uint32_t type, int x, int y) {
    if (type == VOLUME) {
        if (y >= 333 && y <= 413) {
            if (x >= 92 && x < 206) return KEY_LEFT;
            if (x >= 435 && x < 546) return KEY_RIGHT;
        }
        if (y >= 422 && x >= 407)
            return x >= 508 ? KEY_MENU : KEY_ENTER;
        return 0;
    }
    if (type == MOVIE_COVER) {
        if ((x >= 249 && x < 391 && y >= 151 && y < 298) ||
            (x >= 535 && y >= 422))
            return KEY_ENTER;
        return 0;
    }
    if (y >= 422) {
        if (x >= 550) return KEY_MENU;
        if (x >= 350) return KEY_DOWN;
        if (x >= 258) return KEY_ENTER;
        if (x >= 90) return x < 174 ? KEY_LEFT : KEY_RIGHT;
    }
    if (x >= 181 && x < 459 && y >= 100 && y < 324)
        return KEY_ENTER;
    return 0;
}

static uint32_t edge_key(int x, int y) {
    if (y >= 116 && y < 343) {
        if (x < 128) return KEY_LEFT;
        if (x >= 512) return KEY_RIGHT;
    }
    return 0;
}

/* The footer changes meaning between the browse and edit states. Require
 * an intentional hold on the labeled action before a metadata change.
 * Protect only marks a candidate or opens the native confirmation. */
static uint32_t edit_key(uint32_t type, int x, int y, int hold) {
    if (type == RATING_EDIT) {
        /* The native editor writes XMP on each step. MENU does not undo it. */
        if (!hold)
            return 0;
        if (y >= 422) {
            if (x >= 541) return KEY_ENTER;
            if (x >= 305 && x < 340) return KEY_LEFT;
            if (x >= 340 && x < 376) return KEY_RIGHT;
            return 0;
        }
        return edge_key(x, y);
    }
    if (hold) {
        if (type == ROTATE && ((y >= 422 && x >= 431 && x < 548) ||
                               (y >= 295 && y < 384 && x >= 264 && x < 376)))
            return KEY_ENTER;
        return 0;
    }
    if (type == PROTECT && x >= 18 && x < 72 && y >= 240 && y < 290)
        return KEY_ENTER;
    if (y >= 422) {
        if (x >= (type == PROTECT ? 532 : 552)) return KEY_MENU;
        if (type == PROTECT && x >= 425 && x < 525) return KEY_ENTER;
        if (type == RATING && x >= 300 && x < 545) return KEY_ENTER;
    }
    return edge_key(x, y);
}

static uint32_t image_number(uint32_t view, uint32_t type) {
    if (type == PHOTO || type == MOVIE_COVER)
        return word(view + 0x198);
    if (type == RATING || type == RATING_EDIT)
        return word(view + 0x158);
    if (type == PROTECT)
        return word(view + 0x168);
    return 0;
}

static int touch_enabled(void) {
    uint32_t (*get)(void) = (void *)(gt_view + GT_TOUCH_SETTING);
    return get() == 1;
}

static int rail(int x, int y) {
    return x >= 538 && x <= 600 && y >= 98 && y <= 400;
}

static int strip(int y) {
    return y >= 324 && y <= 390;
}

static void reset_contact(void) {
    volatile struct gesture *g = &__smod_bss;
    g->view = g->click_view = 0;
    g->drag.retry = g->drag.rail_view = g->drag.coast_view = 0;
    g->pair.pending = g->pair.slots = g->pair.blocked = g->pair.view = g->pair.dirty = 0;
}

/* A drag issues one key per new movement. Wait for the exact successor
 * before posting another. The selection is relative to the first line,
 * so scrolling may advance the line without moving the highlight. */
static int step_row(uint32_t view, uint32_t key, int coast) {
    volatile struct gesture *g = &__smod_bss;
    struct grid current;
    int state = grid_state(view, &current);
    /* When loading a line, the widget can temporarily lose focus or
     * return no matching tile. Retry only after an accepted row step. */
    if (state == 2 || (!state && g->drag.steps))
        return 0;
    if (!state || current.widget != g->grid.widget || current.side != g->grid.side ||
        current.selected == UINT32_MAX)
        return -1;
    int same = current.selected == g->grid.selected && current.first == g->grid.first;
    if (!g->drag.steps && !same)
        return -1;
    if (g->drag.steps && same)
        return 0;
    uint32_t (*slot)(uint32_t, uint32_t) = (void *)(gt_view + GT_FOCUS_TO_SLOT);
    uint32_t (*focus)(uint32_t, uint32_t) = (void *)(gt_view + GT_SLOT_TO_FOCUS);
    uint32_t side = current.side, widget = current.widget;
    uint32_t pos = slot(widget, current.selected);
    if (pos >= side * side || focus(widget, pos) != current.selected)
        return g->drag.steps ? 0 : -1;
    if (g->drag.steps) {
        int down = g->drag.key == KEY_DOWN;
        uint32_t prior = g->drag.last_slot;
        if (current.first == g->grid.first) {
            if (down ? pos != prior + side : pos + side != prior)
                return -1;
        } else if (pos != prior ||
                   (down ? current.first != g->grid.first + 1 : current.first + 1 != g->grid.first))
            return -1;
    }
    /* Momentum is limited to visible, selectable destinations. A physical
     * drag can still use Sony's native navigation across page boundaries. */
    if (coast) {
        uint32_t next = key == KEY_DOWN ? pos + side : pos - side;
        if (next >= side * side)
            return -1;
        uint32_t target = focus(widget, next);
        if (target >= side * side || slot(widget, target) != next)
            return -1;
    }
    if (playback() != view || !post_key(key))
        return -1;
    g->grid = current;
    g->drag.last_slot = pos;
    g->drag.key = key;
    return 1;
}

/* Retain only the latest movement for a short time. Never enqueue a
 * second key blindly and never use this retry after release. */
static void retry_row(uint32_t now) {
    volatile struct gesture *g = &__smod_bss;
    volatile struct drag *d = &g->drag;
    if (!g->view || g->context != INDEX || g->pair.slots != FIRST ||
        !g->pair.masked || g->pair.blocked || now - d->moved > MAX_AGE ||
        now - g->start_ms > DRAG_MS) {
        d->retry = 0;
        return;
    }
    if (now - d->retry_ms < 35 || now - d->stepped < ROW_MS)
        return;
    d->retry_ms = now;
    int dy = g->last_y - g->y;
    if (!touch_enabled() || playback() != g->view || context(g->view) != INDEX) {
        d->retry = g->view = 0;
        return;
    }
    int state = step_row(g->view, d->retry, 0);
    if (!state)
        return;
    d->retry = 0;
    if (state < 0) {
        g->view = 0;
        return;
    }
    ++d->steps;
    d->mark = dy;
    d->stepped = now;
}

static void coast(uint32_t now) {
    volatile struct gesture *g = &__smod_bss;
    volatile struct drag *d = &g->drag;
    uint32_t view = d->coast_view;
    uint32_t interval = d->remaining == 2 ? 115 : 175;
    if (now - d->coast_ms < interval)
        return;
    if (now - d->coast_ms > 500 || g->pair.slots || g->view ||
        !touch_enabled() || playback() != view || context(view) != INDEX) {
        d->coast_view = 0;
        return;
    }
    int step = step_row(view, d->key, 1);
    if (step < 0 || (step && !--d->remaining))
        d->coast_view = 0;
    if (step > 0)
        d->coast_ms = now;
}

static void finish_drag(uint32_t view, int dy, uint32_t now) {
    volatile struct gesture *g = &__smod_bss;
    volatile struct drag *d = &g->drag;
    if (g->context == INDEX && d->moves >= 3 && now - g->start_ms <= 360 &&
        now - d->moved <= 85 && magnitude(dy) >= 150 &&
        magnitude(g->peak_x) < TRACK_DRIFT && !reversed(g->peak_y, dy) &&
        (dy < 0 ? KEY_DOWN : KEY_UP) == d->key) {
        d->remaining = magnitude(dy) >= 240 ? 2 : 1;
        d->coast_ms = now;
        d->coast_view = view;
    }
}

/* On a freshly restored still the counter may be unpublished. Permit a
 * single manual step in that state. Never repeat without a live counter. */
static int photo_ready(uint32_t view) {
    volatile struct gesture *g = &__smod_bss;
    volatile struct drag *d = &g->drag;
    uint32_t old = g->grid.selected, number = image_number(view, PHOTO);
    uint32_t total = word(view + 0x19c);
    if (old == UINT32_MAX && d->total == UINT32_MAX) {
        if (d->steps && number && number <= total && total != UINT32_MAX) {
            d->total = total;
            g->grid.selected = number;
            d->key = 0;
            return 1;
        }
        return number == old && total == d->total;
    }
    if (total != d->total)
        return 0;
    if (number == old)
        return 1;
    if (!d->key || !number || number > total ||
        number != (d->key == KEY_RIGHT ? old + 1 : old - 1))
        return 0;
    g->grid.selected = number;
    d->key = 0;
    return 1;
}

static int track_move(uint32_t view, int dx, int dy, uint32_t now) {
    volatile struct gesture *g = &__smod_bss;
    volatile struct drag *d = &g->drag;
    int horizontal = g->context == PHOTO;
    int delta = (horizontal ? dx : dy) - d->mark;
    int drift = magnitude(horizontal ? g->peak_y : g->peak_x);
    d->retry = 0;
    if (drift >= TRACK_DRIFT)
        return !d->steps;
    if (horizontal) {
        if (magnitude(delta) < PHOTO_STEP || now - d->stepped < PHOTO_MS ||
            d->steps >= 4 || d->key)
            return 1;
        uint32_t number = g->grid.selected;
        int cold = number == UINT32_MAX && d->total == UINT32_MAX && !d->steps;
        if (!cold && (!number || number > d->total || d->total == UINT32_MAX ||
                      (delta > 0 ? number == 1 : number == d->total)))
            return 0;
        d->key = delta < 0 ? KEY_RIGHT : KEY_LEFT;
        if (!post_key(d->key))
            return 0;
    } else if (g->context == INDEX) {
        /* A short swipe from the middle keeps its release-only behavior.
         * Sustained motion from any row enters the same live scroll path. */
        if (g->grid.selected == UINT32_MAX || cell(g->grid.side, g->x, g->y) < 0 ||
            (!d->steps && g->y > 160 && g->y < 310 && d->moves < 4) ||
            magnitude(delta) < ROW_STEP || d->steps >= 6)
            return 1;
        uint32_t key = delta < 0 ? KEY_DOWN : KEY_UP;
        int step = now - d->stepped >= ROW_MS ? step_row(view, key, 0) : 0;
        if (step <= 0) {
            if (!step && d->steps) {
                d->retry = key;
                d->retry_ms = now;
            }
            return step == 0;
        }
    } else {
        if (d->rail_view != view || magnitude(delta) < RAIL_STEP || now - d->stepped < PINCH_MS || d->steps >= 8)
            return 1;
        if (!post_key(delta < 0 ? ZOOM_IN : ZOOM_OUT))
            return 0;
    }
    d->mark = horizontal ? dx : dy;
    d->stepped = now;
    ++d->steps;
    return 1;
}

static void observe(uint32_t kind, int x, int y, uint32_t now, int masked) {
    volatile struct gesture *g = &__smod_bss;
    volatile struct drag *d = &g->drag;
    if (kind == PRESS) {
        begin_status();
        g->click_view = 0;
        d->retry = d->rail_view = d->coast_view = 0;
    }
    uint32_t previous = g->view;
    if (!previous && kind != PRESS)
        return;

    /* Cancel first. Only a valid initial press or a continuing move re-arms. */
    g->view = 0;
    if (x >= 640 || y >= 480)
        return;
    uint32_t view = playback();
    if (!view)
        return;
    uint32_t type = context(view);
    int is_grid = type == INDEX || type == PROTECT_GRID;
    if ((is_grid || type == FOLDER) != masked) {
        return;
    }

    if (kind == PRESS) {
        if (!previous) {
            g->grid.widget = 0;
            g->context = type;
            g->grid.selected = image_number(view, type);
            if (is_grid) {
                struct grid grid;
                if (!read_grid(view, &grid) ||
                    (cell(grid.side, x, y) < 0 && !sidebar_key(x, y) &&
                     !(type == PROTECT_GRID && x >= 425 && y >= 422)))
                    return;
                g->grid = grid;
            } else if (type == FOLDER || type == EMPTY) {
                struct folder f;
                if (!read_folder(view, &f))
                    return;
                g->folder = f;
            } else if (type == MOVIE_PANEL) {
                g->grid.selected = word(view + 0x1b4);
            } else if (type == ZOOM && !zoom_key(x, y) && !rail(x, y)) {
                return;
            }
            g->last_x = g->x = x;
            g->last_y = g->y = y;
            d->steps = d->moves = d->key = 0;
            d->mark = 0;
            d->stepped = now - PHOTO_MS;
            d->total = type == PHOTO ? word(view + 0x19c) : 0;

            g->start_ms = now;
            g->peak_x = g->peak_y = 0;
            g->view = view;
        }
        return;
    }

    int dx = x - g->x, dy = y - g->y;
    int track = (type == PHOTO && strip(g->y)) || type == INDEX ||
                (type == ZOOM && rail(g->x, g->y));
    if (view != previous || type != g->context || !!g->grid.widget != (masked || type == EMPTY) ||
        now - g->start_ms > (track ? DRAG_MS : MAX_MS) ||
        magnitude(x - g->last_x) > MAX_STEP || magnitude(y - g->last_y) > MAX_STEP ||
        (!d->steps && (reversed(g->peak_x, dx) || reversed(g->peak_y, dy))))
        return;
    if (type == PHOTO && track) {
        if (!photo_ready(view))
            return;
    } else if (!masked && type != EMPTY && type != MOVIE_PANEL &&
               image_number(view, type) != g->grid.selected)
        return;
    int moved = x != g->last_x || y != g->last_y;
    g->last_x = x;
    g->last_y = y;
    if (magnitude(dx) > magnitude(g->peak_x))
        g->peak_x = dx;
    if (magnitude(dy) > magnitude(g->peak_y))
        g->peak_y = dy;
    if (kind == MOVE) {
        if (track && moved) {
            ++d->moves;
            d->moved = now;
            if (!track_move(view, dx, dy, now))
                return;
        }
        g->view = view;
        return;
    }
    d->retry = 0;
    if (d->steps) {
        finish_drag(view, dy, now);
        return;
    }
    if (now - g->start_ms > MAX_MS)
        return;

    /* At most one key on release. A long press never repeats. */
    int still = magnitude(g->peak_x) <= TAP_SLOP && magnitude(g->peak_y) <= TAP_SLOP;
    int tap = still && now - g->start_ms <= TAP_MS;
    int hold = still && now - g->start_ms >= HOLD_MS;
    int vertical = magnitude(dy) >= INDEX_TRAVEL && magnitude(g->peak_x) <= MAX_DRIFT &&
                   magnitude(dy) >= 2 * magnitude(dx);
    int horizontal = magnitude(dx) >= (masked ? INDEX_TRAVEL : MIN_TRAVEL) &&
                     magnitude(g->peak_y) <= MAX_DRIFT && magnitude(dx) >= 2 * magnitude(dy);
    if (type == RATING || type == RATING_EDIT || type == ROTATE || type == PROTECT) {
        if (horizontal && type != RATING_EDIT)
            post_key(dx < 0 ? KEY_RIGHT : KEY_LEFT);
        else if (vertical && dy > 0 && type == PROTECT)
            post_key(KEY_DOWN);
        else if (tap || hold) {
            uint32_t key = edit_key(type, x, y, hold);
            if (key && key == edit_key(type, g->x, g->y, hold))
                post_key(key);
        }
    } else if (type == MOVIE_PANEL) {
        if (g->grid.selected != word(view + 0x1b4))
            return;
        if (tap && y >= 422 && g->y >= 422) {
            int slot = cell_axis(x, 9, 78, 77, 8);
            if (slot == cell_axis(g->x, 9, 78, 77, 8))
                transport_tap(view, slot);
        } else if (vertical && dy < 0) {
            post_key(KEY_DOWN);
        }
    } else if (type == MOVIE || type == VOLUME) {
        uint32_t key = movie_key(type, x, y);
        if (tap && key && key == movie_key(type, g->x, g->y))
            post_key(key);
        else if (type == MOVIE && vertical)
            post_key(dy > 0 ? KEY_DOWN : KEY_UP);
    } else if (type == ZOOM) {
        uint32_t key = zoom_key(x, y);
        if (tap && key && key == zoom_key(g->x, g->y))
            post_key(key);
    } else if (type == FOLDER || type == EMPTY) {
        struct folder f;
        if (!read_folder(view, &f) || f.id != g->folder.id || f.pos != g->folder.pos ||
            f.count != g->folder.count || f.current != g->folder.current)
            return;
        if (vertical)
            post_key(dy < 0 ? KEY_DOWN : KEY_UP);
        else if (horizontal && type == FOLDER)
            post_key(dx < 0 ? KEY_LEFT : KEY_RIGHT);
        else if (tap && folder_zone(x, y) == folder_zone(g->x, g->y))
            folder_tap(view, &f, folder_zone(x, y));
    } else if (is_grid) {
        struct grid grid;
        if (!read_grid(view, &grid) || grid.widget != g->grid.widget ||
            grid.side != g->grid.side || grid.first != g->grid.first ||
            grid.selected != g->grid.selected)
            return;
        uint32_t key = sidebar_key(g->x, g->y);
        if (type == PROTECT_GRID && g->y >= 422) {
            key = edit_key(PROTECT, x, y, 0);
            if (tap && key && key == edit_key(PROTECT, g->x, g->y, 0) &&
                (key == KEY_MENU || grid.selected != UINT32_MAX))
                post_key(key);
        } else if (key) {
            if (tap && key == sidebar_key(x, y) && (type != PROTECT_GRID || key != KEY_ENTER))
                sidebar(view, &grid, key);
        } else if (horizontal) {
            sidebar(view, &grid, dx < 0 ? KEY_DOWN : KEY_UP);
        } else if (vertical) {
            if (grid.selected == UINT32_MAX &&
                !grid_tap(view, &grid, cell(grid.side, g->x, g->y), 0))
                return;
            post_key(dy < 0 ? KEY_DOWN : KEY_UP);
        } else if (tap || hold) {
            int slot = cell(grid.side, g->x, g->y);
            if (slot >= 0 && cell(grid.side, x, y) == slot)
                grid_tap(view, &grid, slot, hold);
        }
    } else if (vertical) {
        post_key(dy > 0 ? KEY_DOWN : KEY_UP);
    } else if (horizontal) {
        post_key(dx < 0 ? KEY_RIGHT : KEY_LEFT);
    } else if (hold) {
        post_key(x < 140 && g->x < 140 && y < 115 && g->y < 115 ? KEY_PLAY : KEY_MENU);
    } else if (tap) {
        uint32_t key = edge_key(x, y);
        if (key && key == edge_key(g->x, g->y)) {
            /* Only stills defer to a possible native double-tap zoom. */
            if (type == MOVIE_COVER) {
                post_key(key);
            } else {
                g->click_view = view;
                g->click_key = key;
                g->released_ms = now;
            }
        } else if (type == MOVIE_COVER && movie_key(type, x, y) &&
                   movie_key(type, g->x, g->y)) {
            post_key(KEY_ENTER);
        }
    }
}

static uint32_t milliseconds(void) {
    uint64_t stamp;
    void (*now)(uint64_t *) = (void *)(gt_obj + GT_CLOCK);
    now(&stamp);
    return (uint32_t)stamp;
}

/* PAS_TouchPosition accepts a pointer to a pair of binary32 coordinates.
 * Pack the integer pixels exactly without using floating-point registers. */
static uint32_t pixel(uint32_t value) {
    if (!value)
        return 0;
    unsigned exponent = 31 - __builtin_clz(value);
    return ((exponent + 127) << 23) | ((value << (23 - exponent)) & 0x7fffffu);
}

static int magnify(uint32_t system, uint32_t center) {
    uint32_t button = word(system + 0x4b8);
    if (word(system + 0x4b0) == 1 && button == word(system + 0x4b4) &&
        button >= 0x101e0 && pointer(button)) {
        uint32_t widget = button - 0x1e0;
        if (word(widget) == gt_view + GT_TOUCH_POS_VT && word(widget + 0x5c0) == 0x38) {
            uint32_t point[2] = {pixel(center >> 16), pixel(center & 65535)};
            void (*activate)(uint32_t, uint32_t, const uint32_t *, int) =
                (void *)(gt_view + GT_TOUCH_POSITION);
            /* The last argument asks Sony to remember the touch position
             * exactly as it does for a native playback double tap. */
            activate(widget, 0x38, point, 1);
            return 1;
        }
    }
    /* The physical worker can get ahead of the primary mouse press. */
    return post_key(KEY_MAGNIFY);
}

/* Calibrated samples pack X in the high half. Coordinates have already
 * been checked against the LCD, so squared lengths fit in 32 bits. */
static uint32_t distance(uint32_t a, uint32_t b) {
    int x = (int)(a >> 16) - (int)(b >> 16);
    int y = (int)(a & 65535) - (int)(b & 65535);
    unsigned sq = x * x + y * y, lo = 0, hi = 800;
    while (lo + 1 < hi) {
        unsigned m = (lo + hi) >> 1;
        if (m * m <= sq)
            lo = m;
        else
            hi = m;
    }
    return lo;
}

#include "pinch.h"

static void begin_pair(void) {
    volatile struct gesture *g = &__smod_bss;
    volatile struct contacts *p = &g->pair;
    uint32_t v = playback();
    uint32_t span = distance(p->pos[0], p->pos[1]);
    if (!v || p->view != v || p->type != context(v) || span < 48 ||
        (p->type == PHOTO && (!p->photo || p->photo != image_number(v, PHOTO))) ||
        (g->view && g->drag.steps)) {
        p->view = 0;
        return;
    }
    if (p->type == INDEX) {
        /* The midpoint may be a valid cell even when one finger lands
         * on a gutter. Neither finger can start on a sidebar control. */
        for (int i = 0; i < 2; ++i) {
            int x = p->pos[i] >> 16, y = p->pos[i] & 65535;
            if (x < 62 || x >= 616 || y < 48 || y >= 420) {
                p->view = 0;
                return;
            }
        }
        if (!g->view) {
            struct grid grid;
            if (!read_grid(v, &grid)) {
                p->view = 0;
                return;
            }
            g->grid = grid;
        }
    }
    /* Clear the cross-half carry from an odd X sum. */
    p->center = ((p->pos[0] + p->pos[1]) >> 1) & 0x7fff7fffu;
    p->widest = p->span = span;
    uint32_t speed = g->pinch_speed;
    p->mode = p->type != INDEX && speed <= FAST ? speed : 0;
    pinch_start(p, span);
    p->started = p->last_ms;
    p->stepped = p->last_ms - PINCH_MS;
    p->steps = 0;
}

/* An unpaired move may be half of a simultaneous report. Accumulate both
 * lanes with the same stamp or allow a short settling time when only one
 * finger moves. Never measure pending motion after a lift. */
static void resolve_pair(uint32_t now) {
    volatile struct gesture *g = &__smod_bss;
    volatile struct contacts *p = &g->pair;
    uint32_t limit = PINCH_LIMIT;
    uint32_t prior = 0;
    if (p->mode && p->type == ZOOM) {
        limit = CONTROL_LIMIT;
        if (p->dirty && p->dirty != BOTH && now - p->last_ms < SETTLE_MS) {
            if (!p->previous)
                return;
            prior = p->previous;
        } else {
            p->dirty = 0;
        }
        p->previous = 0;
        p->follow = 0;
    } else {
        if (p->dirty != BOTH && now - p->last_ms < SETTLE_MS)
            return;
        if (now - p->stepped < PINCH_MS)
            return;
        p->dirty = 0;
    }
    uint32_t system = word(gt_obj + GT_WIDGET_SYSTEM);
    uint32_t v = playback();
    if (!pointer(system) || word(system + 0x4b0) > 1 || word(system + 0x4c4) ||
        word(system + 0x4d8) || word(system + 0x4ec) ||
        !v || !touch_enabled() || now - p->last_ms > MAX_AGE || now - p->started > 12000 ||
        p->slots != BOTH || !p->view || p->steps >= limit) {
        p->pending = p->view = 0;
        return;
    }
    uint32_t type = context(v);
    uint32_t span = distance(p->pos[0], p->pos[1]);
    if (p->type == OPENING && type == ZOOM) {
        p->view = v;
        p->type = ZOOM;
        p->span = span;
        pinch_start(p, span);
        p->stepped = now;
        return;
    }
    if (p->view != v || (p->type == OPENING ? type != PHOTO : type != p->type) ||
        (type == PHOTO && image_number(v, type) != p->photo)) {
        p->pending = p->view = 0;
        return;
    }
    int change = (int)span - (int)p->span;
    p->decided = now;
    if (type == INDEX) {
        p->pending = change >= 70 ? v : 0;
        return;
    }
    if (type == PHOTO) {
        if (p->type == OPENING)
            return;
        p->pending = change <= -85 ? v : 0;
        if (change >= PINCH_STEP) {
            p->type = OPENING;
            p->stepped = now;
            if (!magnify(system, p->center))
                p->view = 0;
        }
        return;
    }
    if (prior)
        span = prior - 1;
    /* Closing a wide pair almost completely is an explicit exit, even
     * if Sony still has many intermediate magnification levels. */
    if (span > p->widest)
        p->widest = span;
    if (type == ZOOM && span <= 44 && p->widest >= 200) {
        p->view = 0;
        post_key(KEY_ENTER);
        return;
    }
    if (type == ZOOM && p->mode) {
        pinch_move(p, span, now);
        return;
    }
    if (type != ZOOM || magnitude(change) < PINCH_STEP)
        return;
    p->span = span;
    p->stepped = now;
    ++p->steps;
    if (!post_key(change > 0 ? ZOOM_IN : ZOOM_OUT))
        p->view = 0;
}

/* The index masks the mouse channel. Opening it with a button held
 * would swallow Sony's release and leave repeating hold messages. Wait
 * for both calibrated contacts and all native buttons to be up. */
static void finish_pair(uint32_t system, uint32_t now) {
    volatile struct gesture *g = &__smod_bss;
    volatile struct contacts *p = &g->pair;
    uint32_t view = p->pending;
    if (now - p->last_ms > MAX_AGE || now - p->started > 12000 ||
        now - p->decided > 1500 || !touch_enabled() || playback() != view || context(view) != p->type) {
        p->pending = 0;
        return;
    }
    if (word(system + 0x4b0) || word(system + 0x4c4) ||
        word(system + 0x4d8) || word(system + 0x4ec))
        return;
    p->pending = 0;
    if (p->type == PHOTO && image_number(view, PHOTO) == p->photo) {
        post_key(KEY_DOWN);
    } else if (p->type == INDEX) {
        struct grid before = g->grid;
        int slot = cell(before.side, p->center >> 16, p->center & 65535);
        if (slot >= 0 && confirmed(view, &before, before.selected))
            grid_tap(view, &before, slot, 1);
    }
}

static void block_single(void) {
    volatile struct gesture *g = &__smod_bss;
    g->pair.blocked = 1;
    g->view = g->click_view = 0;
    g->drag.retry = g->drag.rail_view = g->drag.coast_view = 0;
}

static void consume(struct sample s) {
    volatile struct gesture *g = &__smod_bss;
    volatile struct contacts *p = &g->pair;
    uint32_t slot = !!(s.kind & LANE_ONE), bit = 1u << slot;
    uint32_t masked = !(s.kind & UNMASKED), phase = s.kind & RAW_MOVE;
    uint32_t stamp = (s.kind >> 8) & 65535;
    int x = s.xy >> 16, y = s.xy & 65535;
    g->drag.coast_view = 0;
    if (phase == RAW_DOWN && !slot && s.ms - p->last_ms > 12000 && p->slots)
        reset_contact();
    /* A quiet widget loop may not have seen the last catch-up deadline.
     * A later report must not revive work from before that pause. */
    if (phase == RAW_MOVE && p->slots == BOTH && p->view && p->mode &&
        p->type == ZOOM && (p->follow || p->dirty) && s.ms - p->last_ms > FOLLOW_MS) {
        p->span = distance(p->pos[0], p->pos[1]);
        p->dirty = 0;
        pinch_start(p, p->span);
    }
    p->last_ms = s.ms;
    if (x >= 640 || y >= 480) {
        reset_contact();
        return;
    }
    if (phase == RAW_DOWN) {
        p->dirty = 0;
        if (!p->slots && !slot) {
            p->slots = FIRST;
            p->pos[0] = s.xy;
            p->masked = masked;
            p->blocked = p->pending = 0;
            if (masked)
                observe(PRESS, x, y, s.ms, 1);
            else if (!g->view)
                begin_status();
            uint32_t v = playback();
            p->type = v ? context(v) : 0;
            p->photo = p->type == PHOTO ? image_number(v, PHOTO) : 0;
            p->view = (masked ? p->type == INDEX :
                       (p->type == PHOTO || p->type == ZOOM)) ? v : 0;
            return;
        }
        /* On a primary lift Sony can emit up(0), down(0), up(1). The
         * replacement press is not the beginning of another gesture. */
        int eligible = p->slots == FIRST && slot && !p->blocked && p->masked == masked;
        if (slot || p->slots != SECOND || s.xy != p->pos[1])
            p->pending = 0;
        p->pos[slot] = s.xy;
        p->slots |= bit;
        if (eligible)
            begin_pair();
        else
            p->view = 0;
        block_single();
        return;
    }
    if (!(p->slots & bit))
        return;
    if (p->masked != masked) {
        block_single();
        p->pending = p->view = 0;
    }
    if (!phase) {
        if (p->dirty && p->view && (p->type == PHOTO || p->type == INDEX))
            resolve_pair(s.ms);
        p->dirty = p->view = 0;
        p->slots &= ~bit;
        if (masked && !p->blocked && !slot)
            observe(RELEASE, x, y, s.ms, 1);
        return;
    }
    if (p->slots == BOTH && p->view) {
        if (distance(s.xy, p->pos[slot]) > MAX_STEP) {
            p->pending = p->dirty = p->view = 0;
            return;
        }
        if (p->stamp != stamp) {
            /* The next report on the same lane completes the previous
             * single-finger sample even if the settle time never elapses. */
            if (p->mode && p->type == ZOOM)
                p->previous = p->dirty == bit ? distance(p->pos[0], p->pos[1]) + 1 : 0;
            p->dirty = 0;
        }
        if (p->pending && distance(p->pos[slot], s.xy) > TAP_SLOP)
            p->pending = 0;
        p->stamp = stamp;
        p->dirty |= bit;
    } else if (masked && !p->blocked && !slot) {
        observe(MOVE, x, y, s.ms, 1);
    }
    p->pos[slot] = s.xy;
}

static int primary(uint32_t system, uint32_t message, uint32_t buttons) {
    return !byte(message + 20) && system == word(gt_obj + GT_WIDGET_SYSTEM) &&
           word(system + 0x4b0) == buttons && !word(system + 0x4c4) &&
           !word(system + 0x4d8) && !word(system + 0x4ec);
}

/* Only a held primary MOVE reaches here. The native mover copies its
 * coordinates into the pointer table and computes a pan from them.
 * Keep that pointer at its previous position during a zoom gesture.
 * All presses, releases, pointer-outs and ordinary pans pass unchanged. */
static int anchor_move(uint32_t system, uint32_t message, int blocked) {
    volatile struct gesture *g = &__smod_bss;
    int x = word(message + 20) >> 16, y = word(message + 24) & 65535;
    if (x >= 640 || y >= 480 || !primary(system, message, 1))
        return 0;
    uint32_t old = word(system + 0x4a8);
    if ((old & 65535) >= 640 || (old >> 16) >= 480)
        return 0;
    if (!blocked && !g->drag.rail_view &&
        (!g->view || g->context != ZOOM || !rail(g->x, g->y) ||
         magnitude(g->peak_x) >= TRACK_DRIFT || magnitude(x - g->x) >= TRACK_DRIFT ||
         magnitude(y - g->y) < 2 * magnitude(x - g->x)))
        return 0;
    uint32_t view = playback();
    if (!view || context(view) != ZOOM || !touch_enabled())
        return 0;
    if (!blocked) {
        if (g->view != view)
            return 0;
        if (magnitude(y - g->y) > TAP_SLOP)
            g->drag.rail_view = view;
    }
    return 1;
}

uint32_t gt_dispatch(uint32_t system, uint32_t message) {
    volatile struct gesture *g = &__smod_bss;
    if (!__atomic_load_n(&g->enabled, __ATOMIC_ACQUIRE))
        return gt_original(system, message);
    uint32_t kind = word(message + 16);
    int blocked = g->pair.blocked &&
                  (g->pair.slots || milliseconds() - g->pair.last_ms < MAX_AGE);
    uint32_t pass = message, copy[7];
    if (kind == MOVE && (blocked || (g->view && g->context == ZOOM)) &&
        anchor_move(system, message, blocked)) {
        uint32_t anchor = word(system + 0x4a8);
        /* The direct MOVE handler reads through byte 27.
         * Its stack-local arguments are consumed before it returns. */
        for (int i = 0; i < 7; ++i)
            copy[i] = word(message + 4 * i);
        copy[5] = (copy[5] & 65535) | (anchor << 16);
        copy[6] = (copy[6] & 0xffff0000u) | (anchor >> 16);
        pass = (uint32_t)copy;
    }
    uint32_t result = gt_original(system, pass);
    if (!__atomic_load_n(&g->enabled, __ATOMIC_ACQUIRE))
        return result;
    if (blocked) {
        g->view = g->click_view = 0;
        return result;
    }
    if (kind == PRESS)
        g->drag.coast_view = 0;
    /* Sony emits a single click about 300 ms after release and omits it
     * on double taps. Use the saved position only for this click. */
    if (g->click_view) {
        uint32_t pending = g->click_view;
        if (kind != MOVE || byte(message + 20))
            g->click_view = 0;
        if (kind == CLICK && !g->view && !word(message + 8) && primary(system, message, 0)) {
            uint32_t elapsed = milliseconds() - g->released_ms;
            if (elapsed >= 180 && elapsed <= 600 && playback() == pending &&
                context(pending) == g->context && touch_enabled() &&
                image_number(pending, g->context) == g->grid.selected)
                post_key(g->click_key);
        }
    }
    if (!g->view && kind != PRESS)
        return result;
    uint32_t now = milliseconds();
    /* Zero-stamped hold notifications carry no movement. They can occur
     * between two intentional steps of a slow drag. */
    if ((kind == HOLD_BEGIN || kind == HOLD_REPEAT) && !word(message + 8) &&
        primary(system, message, 1)) {
        if ((g->drag.steps || g->drag.rail_view ||
             (g->context == PHOTO && strip(g->y) && magnitude(g->peak_x) > TAP_SLOP)) &&
            now - g->start_ms <= DRAG_MS &&
            playback() == g->view && context(g->view) == g->context && touch_enabled())
            return result;
        if (now - g->start_ms >= HOLD_MS &&
            magnitude(g->peak_x) <= TAP_SLOP && magnitude(g->peak_y) <= TAP_SLOP)
            kind = MOVE;
    }
    if (kind > RELEASE || (kind != MOVE && byte(message + 21)) ||
        !primary(system, message, kind == RELEASE ? 0u : 1u) || !touch_enabled()) {
        g->view = g->drag.rail_view = 0;
        return result;
    }
    uint32_t xy = word(system + 0x4a8);
    if (pass != message)
        xy = (word(message + 20) >> 16) | (word(message + 24) << 16);
    else if (kind == RELEASE && g->drag.rail_view)
        xy = (uint32_t)g->last_x | ((uint32_t)g->last_y << 16);
    observe(kind, xy & 65535, xy >> 16, now, 0);
    if (!g->view)
        g->drag.rail_view = 0;
    return result;
}

/* One physical worker publishes contact samples. Only the UI consumer
 * may inspect the view stack or act on a gesture. */
void gt_capture(const uint32_t *record) {
    volatile struct gesture *g = &__smod_bss;
    if (!__atomic_load_n(&g->enabled, __ATOMIC_ACQUIRE))
        return;

    if (record[4] != 0x1a1 || (record[5] != 2 && record[5] != 0))
        return;
    uint32_t flags = foreground_flags(word(gt_view + GT_PB_FLAGS));
    if (flags != 0x10010u && !(record[5] == 2 && (flags == 0x10030u || flags == 0x10090u)))
        return;
    uint32_t n = __atomic_load_n(&g->produced, __ATOMIC_RELAXED);
    uint32_t pending = n - __atomic_load_n(&g->consumed, __ATOMIC_ACQUIRE);
    if (pending >= SAMPLES) {
        __atomic_store_n(&g->overflow, 1, __ATOMIC_RELEASE);
        return;
    }
    volatile struct sample *s = &g->samples[n % SAMPLES];
    s->xy = record[1];
    uint32_t slot = record[3] & 65535, phase = record[2];
    if (slot > 1 || (phase && phase != RAW_DOWN && phase != RAW_MOVE))
        s->kind = UINT32_MAX;
    else
        s->kind = phase | (record[5] ? 0u : UNMASKED) | (slot ? LANE_ONE : 0u) |
                  ((record[3] >> 16) << 8);
    s->ms = milliseconds();
    __atomic_store_n(&g->produced, n + 1, __ATOMIC_RELEASE);
    /* A stationary primary may produce no mouse event for a moving
     * secondary. Wake Sony's existing UI pipe even for that case. */
    if (pending && phase == RAW_MOVE)
        return;
    uint32_t manager = word(gt_obj + GT_EVENT_MANAGER);
    if (pointer(manager) && word(manager + 4) == gt_obj + GT_WAKE) {
        void (*wake)(void) = (void *)(gt_obj + GT_WAKE);
        wake();
    }
}

/* Consume on the widget thread. Return the actual queue depth read by the
 * original 12-byte getter. Never put index taps into the mouse queue. */
uint32_t gt_tick(uint32_t system) {
    volatile struct gesture *g = &__smod_bss;
    uint32_t caller = (uint32_t)__builtin_return_address(0) & ~1u;
    if (caller == gt_obj + GT_WIDGET_RETURN &&
        __atomic_load_n(&g->enabled, __ATOMIC_ACQUIRE) && system == word(gt_obj + GT_WIDGET_SYSTEM)) {
        uint32_t n = __atomic_load_n(&g->consumed, __ATOMIC_RELAXED);
        uint32_t end = __atomic_load_n(&g->produced, __ATOMIC_ACQUIRE);
        if (n != end) {
            uint32_t now = milliseconds();
            if (__atomic_load_n(&g->overflow, __ATOMIC_ACQUIRE) || end - n > SAMPLES) {
                reset_contact();
                __atomic_store_n(&g->overflow, 0, __ATOMIC_RELEASE);
                n = end;
            }
            for (; n != end; ++n) {
                struct sample s = g->samples[n % SAMPLES];
                if (s.kind == UINT32_MAX || now - s.ms > MAX_AGE || !touch_enabled()) {
                    reset_contact();
                    continue;
                }
                consume(s);
            }
            __atomic_store_n(&g->consumed, n, __ATOMIC_RELEASE);
        }
        if ((motion_pending(&g->pair) || g->drag.coast_view || g->drag.retry ||
             (g->pair.pending && !g->pair.slots)) &&
            __atomic_load_n(&g->produced, __ATOMIC_ACQUIRE) == end) {
            uint32_t now = milliseconds();
            if (motion_pending(&g->pair))
                resolve_pair(now);
            if (g->pair.pending && !g->pair.slots)
                finish_pair(system, now);
            if (g->drag.retry)
                retry_row(now);
            if (g->drag.coast_view)
                coast(now);
        }
    }
    return word(gt_obj + GT_QUEUE_DEPTH);
}

void gt_life(int on) {
    volatile struct gesture *g = &__smod_bss;
    __atomic_store_n(&g->enabled, 0, __ATOMIC_RELEASE);
    reset_contact();
    uint32_t end = __atomic_load_n(&g->produced, __ATOMIC_ACQUIRE);
    __atomic_store_n(&g->consumed, end, __ATOMIC_RELEASE);
    __atomic_store_n(&g->overflow, 0, __ATOMIC_RELEASE);
    /* This SD core predates TGT1. In addition to its three byte guards,
     * require both mapped ELF32 entry points and section table offsets.
     * No library base, fixed process address or version string is assumed. */
    if (on && (word(gt_obj + 24) != 0x10f510 || word(gt_obj + 32) != 0x14487d8 ||
               word(gt_view + 24) != 0x1897f0 || word(gt_view + 32) != 0xcf81b8))
        return;

    __atomic_store_n(&g->enabled, on != 0, __ATOMIC_RELEASE);
}
