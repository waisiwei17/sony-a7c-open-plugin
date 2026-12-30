#include "platform.h"

static int same(const char *a, const char *b) {
    while (*a && *a == *b) {
        ++a;
        ++b;
    }
    return *a == *b;
}

static unsigned settings(Playback *s) {
    return GET(&s->color) | ((unsigned)GET(&s->orientation) << 8);
}

enum { FOLLOW_CAMERA, UNROTATED, USE_EXIF };

/* Sony's display turn is relative to the upright picture. Apply it after
 * EXIF, preserving mirrored orientations and the original focus zone. */
static unsigned orientation(unsigned exif, unsigned turn) {
    static const uint8_t clockwise[] = {0, 6, 7, 8, 5, 2, 3, 4, 1};
    if (!exif || exif > 8 || turn > 3)
        return 0;
    while (turn--)
        exif = clockwise[exif];
    return exif;
}

/* A failed restore must not free the old coordinates for a new photo. */
static int hide(Playback *s) {
    if (!s->shown)
        return 1;
    PaPair pair;
    if (!pa_discover(&s->bus, &pair))
        return 0;
    unsigned ok = 1;
    for (unsigned i = 0; i < PA_N; ++i)
        ok &= pa_draw(&s->bus, &s->shape, &s->layers[i], pair.base[i], 0);
    if (ok) {
        st_zero(s->layers, sizeof(s->layers));
        s->shown = 0;
    }
    return ok;
}

void pa_clear(Playback *s) {
    if (hide(s))
        s->shape.count = 0;
    s->photo.af = 0;
    s->pending = 0;
    s->current[0] = 0;
}

void pa_tick(Playback *s) {
    char path[PA_PATH];
    unsigned choice = settings(s), mode = choice >> 8;
    unsigned turn = 0, latest = 0;
    if ((choice & 255u) > 1 || mode > USE_EXIF ||
        !pa_selected(&s->bus, path, mode == FOLLOW_CAMERA ? &turn : NULL)) {
        pa_clear(s);
        return;
    }
    if (choice != s->choice || !same(path, s->current)) {
        pa_clear(s);
        if (s->shown)
            return;
        st_copy(s->current, path, st_len(path, PA_PATH - 1) + 1);
        s->choice = choice;
        s->pending = 3;
        return; /* require the same selection on consecutive polls */
    }
    if (s->pending) {
        int result = pa_read(s, path, &s->photo);
        if (!result && --s->pending)
            return;
        s->pending = 0;
        if (result != 1)
            s->photo.af = 0;
    }
    if (!s->photo.af)
        return;
    if (!s->shape.count || turn != s->turn) {
        /* The saved pixels belong to the old shape until BOTH surfaces
         * have been restored. No card I/O is needed for a turn. */
        if (!hide(s))
            return;
        s->shape.count = 0;
        unsigned orient = mode == UNROTATED ? 1 : orientation(s->photo.orientation, turn);
        StRect rect;
        if (!orient || !st_frame(&s->photo, ST_PHOTO, orient, 0, 1, &rect) ||
            !pa_shape(&s->shape, &rect, choice & 1 ? PA_YELLOW : PA_GREEN))
            return;
        s->turn = turn;
    }
    PaPair pair;
    if (!pa_discover(&s->bus, &pair))
        return;
    /* File I/O and map enumeration may have outlived the original photo. */
    if (!GET(&s->running) || settings(s) != choice || !pa_selected(&s->bus, path, NULL) ||
        !same(path, s->current) || !pa_photo(&s->bus, mode == FOLLOW_CAMERA ? &latest : NULL)) {
        pa_clear(s);
        return;
    }
    if (latest != turn) {
        hide(s);
        return;
    }
    s->shown = 1;
    for (unsigned i = 0; i < PA_N; ++i)
        if (!pa_draw(&s->bus, &s->shape, &s->layers[i], pair.base[i], 1)) {
            pa_clear(s);
            return;
        }
}
