/* File and arithmetic helpers from @reproducepark's Shooting Tools core/common.c. */
#include "photo.h"

void st_zero(void *dst, uint32_t size) {
    uint8_t *p = dst;
    while (size--)
        *p++ = 0;
}

void st_copy(void *dst, const void *src, uint32_t size) {
    uint8_t *out = dst;
    const uint8_t *in = src;
    while (size--)
        *out++ = *in++;
}

/* Cortex-A5 Thumb builds have no hardware divide instruction. */
unsigned st_quot(unsigned a, unsigned b) {
    if (!b || a < b)
        return 0;
    unsigned shift = __builtin_clz(b) - __builtin_clz(a);
    unsigned divisor = b << shift, result = 0;
    do {
        result <<= 1;
        if (a >= divisor) {
            a -= divisor;
            ++result;
        }
        divisor >>= 1;
    } while (shift--);
    return result;
}

unsigned st_len(const char *s, unsigned cap) {
    unsigned n = 0;
    while (n < cap && s[n])
        ++n;
    return n;
}

static int up(char c) {
    if (c == '\\')
        return '/';
    return c >= 'a' && c <= 'z' ? c - 32 : c;
}

static int prefix(const char *p, const char *word) {
    while (*word)
        if (up(*p++) != *word++)
            return 0;
    return 1;
}

/* Only DCF camera media, never a similarly named sidecar, thumbnail or
 * traversal path. The firmware adapter separately checks the card drive. */
int st_photo_path(const char *p) {
    if (!p || !*p)
        return 0;
    if (p[1] == ':') {
        if (up(*p) < 'A' || up(*p) > 'Z')
            return 0;
        p += 2;
    }
    if (up(*p) == '/')
        p++;
    if (!prefix(p, "DCIM/"))
        return 0;
    p += 5;
    for (unsigned i = 0; i < 8; ++i) {
        int c = up(*p++);
        if (c >= '0' && c <= '9')
            continue;
        if (i < 3 || (c != '_' && !(c >= 'A' && c <= 'Z')))
            return 0;
    }
    if (up(*p++) != '/')
        return 0;
    unsigned len = 0;
    while (*p && *p != '.') {
        int c = up(*p++);
        if (++len > 32 || !(c == '_' || c == '-' || (c >= '0' && c <= '9') ||
                             (c >= 'A' && c <= 'Z')))
            return 0;
    }
    if (!len || *p != '.')
        return 0;
    if (prefix(p, ".JPG") && !p[4])
        return 1;
    if (prefix(p, ".ARW") && !p[4])
        return 2;
    return 0;
}
