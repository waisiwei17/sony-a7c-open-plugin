/* Read only the TIFF fields needed for a playback marker. The camera's
 * JPEG and ARW both store file-relative MakerNote offsets within the TIFF.
 * ARW can start directly with an IFD, without the JPEG's 12-byte signature.
 * Sony tag reference: Phil Harvey's ExifTool, Sony.pm (0x2027 and 0x2037).
 * Playback feature reference: nolan2628/ZVE10-Plugin at 7214ac9c (GPLv3).
 * See README.md for the source links and scope of each reference. */
#include "overlay.h"

typedef struct {
    const uint8_t *data;
    unsigned end, le;
} Tiff;

static unsigned short_at(const uint8_t *p, unsigned le) {
    return le ? p[0] | p[1] << 8 : p[0] << 8 | p[1];
}

static unsigned long_at(const uint8_t *p, unsigned le) {
    unsigned a = short_at(p, le), b = short_at(p + 2, le);
    return le ? a | (b << 16) : (a << 16) | b;
}

static int equals(const uint8_t *p, const char *text, unsigned bytes) {
    while (bytes--)
        if (*p++ != (uint8_t)*text++)
            return 0;
    return 1;
}

static int fits(const Tiff *t, unsigned off, unsigned bytes) {
    return off <= t->end && bytes <= t->end - off;
}

static unsigned count(const Tiff *t, unsigned dir) {
    if (!fits(t, dir, 2))
        return 0;
    unsigned n = short_at(t->data + dir, t->le);
    return n <= 512 && fits(t, dir + 2, 12 * n) ? n : 0;
}

static const uint8_t *tag(const Tiff *t, unsigned dir, unsigned key) {
    unsigned n = count(t, dir);
    const uint8_t *found = NULL;
    if (!n)
        return NULL;
    const uint8_t *p = t->data + dir + 2;
    for (; n; p += 12, --n) {
        if (short_at(p, t->le) == key) {
            if (found)
                return NULL;
            found = p;
        }
    }
    return found;
}

static unsigned number(const Tiff *t, unsigned dir, unsigned key) {
    const uint8_t *p = tag(t, dir, key);
    if (!p || long_at(p + 4, t->le) != 1)
        return 0;
    unsigned kind = short_at(p + 2, t->le);
    return kind == 4 ? long_at(p + 8, t->le) : kind == 3 ? short_at(p + 8, t->le) : 0;
}

static int text_tag(const Tiff *t, unsigned dir, unsigned key, const char *text, unsigned size) {
    const uint8_t *p = tag(t, dir, key);
    if (!p || short_at(p + 2, t->le) != 2 || long_at(p + 4, t->le) != size)
        return 0;
    unsigned off = long_at(p + 8, t->le);
    return fits(t, off, size) && equals(t->data + off, text, size);
}

static const uint8_t *array(const Tiff *t, unsigned dir, unsigned key, unsigned n,
                            unsigned first) {
    const uint8_t *p = tag(t, dir, key);
    if (!p || short_at(p + 2, t->le) != 3 || long_at(p + 4, t->le) != n)
        return NULL;
    unsigned off = long_at(p + 8, t->le);
    return off >= first && fits(t, off, 2 * n) ? t->data + off : NULL;
}

static int focus(Tiff t, unsigned raw, StPhoto *m) {
    if (t.end < 8)
        return 0;
    t.le = equals(t.data, "II", 2);
    if ((!t.le && !equals(t.data, "MM", 2)) || short_at(t.data + 2, t.le) != 42)
        return 0;
    unsigned root = long_at(t.data + 4, t.le);
    if (root < 8 || !text_tag(&t, root, 0x10f, "SONY", 5) ||
        !text_tag(&t, root, 0x110, "ILCE-7C", 8))
        return 0;
    unsigned exif = number(&t, root, 0x8769);
    if (exif < 8)
        return 0;
    unsigned orient = number(&t, root, 0x112);
    unsigned w = number(&t, exif, 0xa002), h = number(&t, exif, 0xa003);
    if (!w || !h || w > 65535 || h > 65535 || orient > 8)
        return 0;
    const uint8_t *maker = tag(&t, exif, 0x927c);
    if (!maker || short_at(maker + 2, t.le) != 7)
        return 0;
    unsigned size = long_at(maker + 4, t.le), start = long_at(maker + 8, t.le);
    if (size < 14 || !fits(&t, start, size))
        return 0;
    t.end = start + size;
    unsigned dir = start;
    if (equals(t.data + start, "SONY DSC \0\0\0", 12) ||
        equals(t.data + start, "SONY CAM \0\0\0", 12))
        dir += 12;
    else if (!raw)
        return 0;
    unsigned entries = count(&t, dir);
    if (!entries)
        return 0;
    unsigned first = dir + 2 + entries * 12;
    const uint8_t *point = array(&t, dir, 0x2027, 4, first);
    if (!point)
        return 0;
    unsigned rw = short_at(point, t.le), rh = short_at(point + 2, t.le);
    unsigned x = short_at(point + 4, t.le), y = short_at(point + 6, t.le);
    if (!rw && !rh) {
        rw = w;
        rh = h;
    }
    if ((!x && !y) || x >= rw || y >= rh)
        return 0;
    m->width = w;
    m->height = h;
    m->orientation = orient ? orient : 1;
    m->x = x;
    m->y = y;
    m->ref_w = rw;
    m->ref_h = rh;
    m->af = 1;
    const uint8_t *zone = array(&t, dir, 0x2037, 3, first);
    if (zone && short_at(zone + 4, t.le) == 0x101) {
        unsigned a = short_at(zone, t.le), b = short_at(zone + 2, t.le);
        if (a && b && a <= rw && b <= rh) {
            m->box_w = a;
            m->box_h = b;
        }
    }
    return 1;
}

int pa_focus(const uint8_t *p, unsigned size, unsigned type, StPhoto *out) {
    if (!out)
        return 0;
    st_zero(out, sizeof(*out));
    if (!p || size < 8 || size > ST_HEAD)
        return 0;
    if (type == 2)
        return focus((Tiff){p, size, 0}, 1, out);
    if (type != 1 || p[0] != 0xff || p[1] != 0xd8)
        return 0;
    unsigned i = 2;
    while (i < size && p[i] == 0xff) {
        while (i < size && p[i] == 0xff)
            i++;
        if (i == size)
            break;
        unsigned id = p[i++];
        if (!id || id == 0xd9 || id == 0xda || size - i < 2)
            break;
        if (id == 1 || (id >= 0xd0 && id <= 0xd7))
            continue;
        unsigned n = short_at(p + i, 0);
        if (n < 2 || n > size - i)
            break;
        if (id == 0xe1 && n >= 16 && equals(p + i + 2, "Exif\0\0", 6))
            return focus((Tiff){p + i + 8, n - 8, 0}, 0, out);
        i += n;
    }
    return 0;
}
