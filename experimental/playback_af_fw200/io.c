#include "platform.h"

/* Linux ARM EABI. No mapping requests, device opens or physical writes.
 * Use a private nonblocking pipe to copy small spans of UI-owned memory.
 * If a view or surface disappears the kernel can return EFAULT instead of
 * the worker dereferencing a stale pointer. Never retry a partial transfer
 * with unconsumed bytes left in the pipe. */
enum { READ = 3, WRITE = 4, OPEN = 5, CLOSE = 6, READV = 145, WRITEV = 146,
       SCHED_SETAFFINITY = 241, PIPE2 = 359, NONBLOCK = 04000, CLOEXEC = 02000000 };
static int call(int nr, int a, uintptr_t b, int c) {
    register int r0 __asm__("r0") = a;
    register uintptr_t r1 __asm__("r1") = b;
    register int r2 __asm__("r2") = c;
    register int r7 __asm__("r7") = nr;
    __asm__ volatile("svc 0" : "+r"(r0) : "r"(r1), "r"(r2), "r"(r7) : "cc", "memory");
    return r0;
}

int pa_pin_cpu0(void) {
    unsigned long mask = 1;
    return call(SCHED_SETAFFINITY, 0, sizeof(mask), (int)&mask) == 0;
}

int pa_begin(PaBus *bus) {
    if (!bus->live)
        bus->live = call(PIPE2, (int)bus->io, NONBLOCK | CLOEXEC, 0) == 0;
    return bus->live;
}

void pa_end(PaBus *bus) {
    if (bus->live) {
        call(CLOSE, bus->io[0], 0, 0);
        call(CLOSE, bus->io[1], 0, 0);
        bus->live = 0;
    }
}

static int transfer(PaBus *bus, unsigned n, int size, int write) {
    if (size <= 0 || (unsigned)size > sizeof(bus->pixels) ||
        !n || n > PA_LIMIT || !pa_begin(bus))
        return 0;
    int w = bus->io[1], r = bus->io[0];
    if (write) {
        if (call(WRITE, w, (uintptr_t)bus->patch, size) == size &&
            call(READV, r, (uintptr_t)bus->spans, n) == size)
            return 1;
    } else if (call(WRITEV, w, (uintptr_t)bus->spans, n) == size &&
               call(READ, r, (uintptr_t)bus->pixels, size) == size) {
        return 1;
    }
    pa_end(bus);
    return 0;
}

int pa_copy(PaBus *bus, void *dest, unsigned addr, unsigned bytes) {
    if (addr < 0x10000u || bytes > 4096 || !bytes || addr > 0xc0000000u - bytes ||
        !pa_begin(bus))
        return 0;
    if (call(WRITE, bus->io[1], addr, bytes) == (int)bytes &&
        call(READ, bus->io[0], (uintptr_t)dest, bytes) == (int)bytes)
        return 1;
    pa_end(bus);
    return 0;
}

int pa_discover(PaBus *bus, PaPair *pair) {
    st_zero(pair, sizeof(*pair));
    int fd = call(OPEN, (int)"/proc/self/maps", CLOEXEC, 0);
    if (fd < 0)
        return 0;
    unsigned used = 0, total = 0;
    int n;
    while ((n = call(READ, fd, (uintptr_t)bus->chunk, sizeof(bus->chunk))) > 0) {
        total += n;
        if (total > 512u * 1024u)
            break;
        for (int i = 0; i < n; ++i) {
            char c = bus->chunk[i];
            if (c == '\n') {
                if (used < sizeof(bus->line))
                    pa_surface(pair, bus->line, used);
                used = 0;
            } else if (used < sizeof(bus->line)) {
                bus->line[used++] = c;
            }
        }
    }
    call(CLOSE, fd, 0, 0);
    return !n && !used && pa_valid(pair);
}

/* DISP can shrink the photo into the histogram panel without changing
 * its view ID or playback flags. Check the four graph borders separately
 * on each buffer. Only the alpha plane is used, never image colours. */
static int full_photo(PaBus *bus, uint32_t surface) {
    unsigned count = 0;
    for (unsigned k = 0; k < 4; ++k) {
        for (unsigned side = 0; side < 2; ++side) {
            unsigned y = 74 + k * 88 + side * 71;
            for (unsigned x = 514; x <= 612; x += 49) {
                bus->spans[count].addr = surface + 2 * (y * ST_WIDTH + x);
                bus->spans[count++].bytes = 2;
            }
        }
    }
    if (!transfer(bus, count, count * 2, 0))
        return -1;
    unsigned opaque = 0;
    for (unsigned i = 0; i < count; ++i)
        opaque += !!(bus->pixels[i] & 15u);
    return opaque < count / 2;
}

int pa_draw(PaBus *bus, const PaShape *shape, PaLayer *layer, uint32_t surface, int show) {
    /* Ownership follows the fixed panel slot, even if the compositor
     * remaps that same slot at another VA. No address survives a tick. */
    if (!show) {
        unsigned i = 0;
        while (i < shape->count && !layer->owns[i])
            ++i;
        if (i == shape->count)
            return 1;
    }
    if (show) {
        show = full_photo(bus, surface);
        if (show < 0)
            return 0;
    }
    unsigned n = pa_spans(bus->spans, surface, shape, NULL);
    if (!transfer(bus, n, 2 * shape->count, 0))
        return 0;
    PaLayer staged;
    st_copy(&staged, layer, sizeof(staged));
    unsigned bytes = 2 * pa_changes(shape, &staged, show, bus->pixels, bus->changes, bus->patch);
    if (bytes) {
        n = pa_spans(bus->spans, surface, shape, bus->changes);
        if (!transfer(bus, n, bytes, 1)) {
            /* A short readv may already have copied a prefix. Retain every
             * candidate pixel until its current value has been rechecked. */
            if (show)
                st_copy(layer, &staged, sizeof(staged));
            return 0;
        }
    }
    st_copy(layer, &staged, sizeof(staged));
    return 1;
}
