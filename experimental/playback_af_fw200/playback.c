#include "platform.h"

/* As in Gallery Touch #20, Fn can leave a shutter setting at 0xd2e9e8
 * set during normal playback. Use the playback state and view stack. */
static uint32_t photo_flags(void) {
    uint32_t flags = WORD(pa_view + PA_PB_FLAGS);
    /* MR 1/2/3 and nonzero exposure compensation persist into playback.
     * At most one MR slot can be active. Keep the full snapshot for rechecks. */
    uint32_t mr = flags & PA_MR_LOAD_BITS;
    const uint32_t context = 0x20000u | 0x400u | PA_MOVIE_MODE_BIT |
                             PA_EV_DIAL_BIT | PA_MR_LOAD_BITS;
    if ((mr & (mr - 1u)) || (flags & ~context) != 0x10010u ||
        BYTE(pa_view + PA_MOVIE_FLAG))
        return 0;
    return flags;
}

/* On the Movie dial, the recording view stays below the photo. Only its
 * suspended playback state is compatible with a still-photo overlay. */
static int suspended_recorder(PaBus *bus, uint32_t ptr, uint32_t manager) {
    uint32_t rec[11];
    return pa_copy(bus, rec, ptr, sizeof(rec)) &&
           rec[0] == pa_view + PA_MOVIE_REC_VT && rec[1] == 3 &&
           rec[6] == PA_MOVIE_REC_ID && rec[8] == pa_view + PA_MOVIE_REC_PB &&
           rec[9] == manager && rec[10] == pa_view + PA_MOVIE_REC_SECONDARY;
}

int pa_photo(PaBus *bus, unsigned *turn) {
    uint32_t flags = photo_flags();
    if (!flags)
        return 0;
    uint32_t manager = WORD(pa_obj + PA_VIEW_MANAGER);
    uint32_t header[9], rows[128][4], obj[10];
    if ((manager & 3) || !pa_copy(bus, header, manager, sizeof(header)))
        return 0;
    unsigned count = header[0], table = header[8], photo = 0, recorder = 0;
    if (!count || count > 128 || (table & 3) ||
        !pa_copy(bus, rows, table, count * sizeof(rows[0])))
        return 0;
    for (unsigned i = 0; i < count; ++i) {
        unsigned ptr = rows[i][1], id = rows[i][2];
        if (!ptr || id == 0x33 || id == PA_BASE_EXTRA_ID ||
            (id >= PA_BASE_FIRST_ID && id <= PA_BASE_LAST_ID))
            continue;
        if (ptr & 3)
            return 0;
        if (id == PA_PHOTO_ID && !photo)
            photo = ptr;
        else if (id == PA_MOVIE_REC_ID && !recorder)
            recorder = ptr;
        else
            return 0;
    }
    if (!photo || !!recorder != !!(flags & PA_MOVIE_MODE_BIT) ||
        (recorder && !suspended_recorder(bus, recorder, manager)) ||
        !pa_copy(bus, obj, photo, sizeof(obj)) ||
        obj[0] != pa_view + PA_PHOTO_VT || obj[6] != PA_PHOTO_ID ||
        obj[9] != manager || manager != WORD(pa_obj + PA_VIEW_MANAGER) || flags != photo_flags())
        return 0;
    if (!((obj[1] == 5 && obj[8] == pa_view + PA_PHOTO_ACTIVE) ||
          (obj[1] == 3 && obj[8] == pa_view + PA_PHOTO_POSTER)))
        return 0;
    /* Follow Sony's playback decision, including the cases in which it
     * suppresses rotation. Never request events or change sensor state. */
    return !turn || (pa_copy(bus, turn, photo + PA_PHOTO_TURN, sizeof(*turn)) && *turn < 4);
}

/* ACT_FolderView supplies the DCF folder and filename. The visible
 * playback position and the last file prefetched are not file IDs. */
static unsigned field(unsigned request, unsigned key, char *out, unsigned cap) {
    uint32_t list[5];
    unsigned n = 0;
    SONY(pa_view, 0x1869c4, void, void *, unsigned)(list, 0);
    if (SONY(pa_view, 0x185984, int, unsigned, unsigned, void *, void *)(
            233, request, list, NULL)) {
        void *value = SONY(pa_view, 0x230f75, void *, void *, unsigned)(list, key);
        if (value) {
            const char *str = SONY(pa_view, 0x230f6d, const char *, void *)(value);
            if (str) {
                unsigned len = st_len(str, cap);
                if (len && len < cap) {
                    st_copy(out, str, len + 1);
                    n = len;
                }
            }
        }
    }
    SONY(pa_view, 0x186224, void, void *)(list);
    return n;
}

static unsigned drive(void) {
    return SONY(pa_fs, 0x18d51, unsigned, const char *)("/dev/mmca");
}

int pa_selected(PaBus *bus, char *path, unsigned *turn) {
    if (!pa_photo(bus, turn))
        return 0;
    unsigned letter = drive();
    if (letter < 'A' || letter > 'Z')
        return 0;
    st_copy(path, "A:\\DCIM\\", 9);
    path[0] = (char)letter;
    if (field(0xd03, 0x11fffe27, path + 8, 9) != 8 ||
        field(0xd02, 0x11fffe26, path + 17, PA_PATH - 17) < 5)
        return 0;
    path[16] = '\\';
    return st_photo_path(path);
}

/* The only Sony file calls are get-drive, open with mode 1 (read),
 * read at most 128 KiB from the beginning and close, even on short I/O. */
int pa_read(Playback *s, const char *path, StPhoto *meta) {
    uint32_t handle = 0;
    unsigned type = st_photo_path(path);
    if (!type || (unsigned char)*path != drive() ||
        SONY(pa_fs, 0x1e411, int, const char *, uint32_t *, int)(path, &handle, 1))
        return 0;
    uint8_t *head = (uint8_t *)(((uintptr_t)s->head + 63u) & ~63u);
    int n = SONY(pa_fs, 0x18f1d, int, unsigned, void *, int)(handle, head, ST_HEAD);
    int rc = SONY(pa_fs, 0x18e55, int, unsigned)(handle);
    if (rc || n <= 0 || n > ST_HEAD)
        return 0;
    return pa_focus(head, n, type, meta) ? 1 : -1;
}
