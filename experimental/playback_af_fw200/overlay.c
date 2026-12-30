#include "overlay.h"

/* Only existing, shared, read/write panel mappings. Exact length, path
 * and offset distinguish the 2.00 overlay from video and HDMI surfaces. */
static int word(const char **pos, const char *end, const char *text) {
    while (*text) {
        if (*pos == end || *(*pos)++ != *text++)
            return 0;
    }
    return 1;
}

static int hex8(const char **p, const char *end, uint32_t *out) {
    if (end - *p < 8)
        return 0;
    uint32_t n = 0;
    for (int i = 0; i < 8; ++i) {
        unsigned c = *(*p)++;
        if (c >= '0' && c <= '9')
            c -= '0';
        else if (c >= 'a' && c <= 'f')
            c = c - 'a' + 10;
        else return 0;
        n = n * 16 + c;
    }
    *out = n;
    return 1;
}

void pa_surface(PaPair *pair, const char *p, unsigned size) {
    const char *end = p + size;
    uint32_t lo, hi, off;
    if (!hex8(&p, end, &lo) || !word(&p, end, "-") || !hex8(&p, end, &hi) ||
        !word(&p, end, " rw-s ") || !hex8(&p, end, &off) ||
        (off != 0x22ab2000u && off != 0x22b48000u) ||
        !word(&p, end, " "))
        return;
    for (unsigned field = 0; field < 2; ++field) {
        const char *start = p;
        while (p < end && *p != ' ')
            p++;
        if (start == p || p == end)
            return;
        while (p < end && *p == ' ')
            p++;
    }
    if (!word(&p, end, "/dev/stream") || p != end)
        return;
    unsigned index = off == 0x22ab2000u ? 0 : 1;
    if (lo < 0x10000u || (lo & 4095u) || hi > 0xc0000000u ||
        lo >= hi || hi - lo != PA_SURFACE || pair->base[index]) {
        pair->invalid = 1;
        return;
    }
    pair->base[index] = lo;
}

int pa_valid(const PaPair *pair) {
    uint32_t a = pair->base[0], b = pair->base[1];
    return !pair->invalid && a && b && (a + PA_SURFACE <= b || b + PA_SURFACE <= a);
}

/* Four corners with a narrow dark inner edge. Do not cover the subject.
 * Even a very large Sony focus zone uses at most 252 pixels per surface. */
int pa_shape(PaShape *shape, const StRect *r, unsigned color) {
    shape->count = 0;
    if (r->x < 0 || r->y < 0 || r->w < 8 || r->h < 8 ||
        r->w > ST_WIDTH || r->h > ST_HEIGHT ||
        r->x > ST_WIDTH - r->w || r->y > ST_HEIGHT - r->h ||
        (color != PA_GREEN && color != PA_YELLOW))
        return 0;
    int w = r->w < 24 ? r->w / 2 : 12, h = r->h < 24 ? r->h / 2 : 12;
    for (int v = 0; v < 2 * h; ++v) {
        int y = r->y + (v < h ? v : r->h - 2 * h + v);
        int dy = v < h ? v : 2 * h - 1 - v;
        for (int u = 0; u < 2 * w; ++u) {
            int x = r->x + (u < w ? u : r->w - 2 * w + u);
            int dx = u < w ? u : 2 * w - 1 - u;
            int edge = dx < dy ? dx : dy;
            if (edge < 3) {
                unsigned i = shape->count++;
                shape->offset[i] = 2u * (y * ST_WIDTH + x);
                shape->ink[i] = edge < 2 ? color : PA_SHADE;
            }
        }
    }
    return 1;
}

unsigned pa_spans(PaSpan *spans, uint32_t addr, const PaShape *shape, const uint8_t *mask) {
    unsigned n = 0;
    for (unsigned i = 0; i < shape->count; ++i) {
        if (mask && !mask[i])
            continue;
        uint32_t next = addr + shape->offset[i];
        if (n && spans[n-1].addr + spans[n-1].bytes == next) {
            spans[n-1].bytes += 2;
        } else {
            spans[n].addr = next;
            spans[n++].bytes = 2;
        }
    }
    return n;
}

/* Only transparent pixels may be claimed. A Sony redraw cancels ownership
 * immediately. Removing a marker therefore never replays a saved menu. */
unsigned pa_changes(const PaShape *shape, PaLayer *layer, int show, const uint16_t *sample,
                    uint8_t *changes, uint16_t *values) {
    unsigned n = 0;
    for (unsigned i = 0; i < shape->count; ++i) {
        uint16_t cur = sample[i], ink = shape->ink[i];
        changes[i] = 0;
        if (cur != ink)
            layer->owns[i] = 0;
        if (show && !(cur & 15u)) {
            layer->original[i] = cur;
            layer->owns[i] = 1;
            changes[i] = 1;
            values[n++] = ink;
        } else if (!show && layer->owns[i]) {
            changes[i] = 1;
            values[n++] = layer->original[i];
            layer->owns[i] = 0;
        }
    }
    return n;
}
