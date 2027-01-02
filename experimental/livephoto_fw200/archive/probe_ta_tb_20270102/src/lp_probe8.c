/* LP (LivePhoto) SMOD v0.1 for Sony ILCE-7C FW 2.00 - experimental
 *
 * Turns a freshly recorded XAVC S clip into an Android-style Motion Photo on the SD card:
 *   cover  = the movie thumbnail Sony already wrote to PRIVATE/M4ROOT/THMBNL/CxxxxT01.JPG
 *            (same picture as video frame 0, 1280x720)
 *   payload= the original Cxxxx.MP4 appended unchanged after the JPEG EOI
 *   XMP    = Google Motion Photo v1 fields (MicroVideo, MicroVideoVersion=1,
 *            MicroVideoOffset=<mp4 bytes>, MicroVideoPresentationTimestampUs=0)
 * The result is written as /LIVEPHOTO/LV00001.JPG on the SD card (the folder is
 * created on demand with Fsys_Mkdir).
 *
 * Nothing is deleted or modified: original clip, XML, THMBNL and proxy stay untouched.
 *
 * Infrastructure (raw syscalls, libInfraFsys bridge, pthread worker, logging) is copied
 * from HDFilter v4.1 (same FW 2.00 target, proven on device). No libc, no libgcc helpers.
 */
#include <stddef.h>
#include <stdint.h>

#define LP_MAGIC          0x314C504Cu /* "LPL1" */
#define LP_BSS_BYTES      8192u
#define LP_FSYS_FNV204    0xade51b89u
#define LP_WORKER_STACK   (256u * 1024u)
#define LP_FIND_BYTES     2112u
#define LP_THUMB_CAP      (2u * 1024u * 1024u)
#define LP_CHUNK          65536u
#define LP_MAX_MP4        0xffffffffu /* Fsys path is 32-bit sizes */
#define LP_AUTO_STOP_BASE_MS 2000u    /* submenu 时长 index 0: clip auto-stop delay (index 1..3 -> 3/4/5 s) */
#define LP_OUT_DIR        "/LIVEPHOTO" /* fixed output folder at the SD card root, created on demand */

/* FW 2.00 libInfraFsys.so entry offsets (Thumb bit already set) */
#define LP_FSYS_OFF_DRIVE  0x00018d51u
#define LP_FSYS_OFF_CLOSE  0x00018e55u
#define LP_FSYS_OFF_READ   0x00018f1du
#define LP_FSYS_OFF_WRITE  0x00019139u
#define LP_FSYS_OFF_SEEK   0x00019721u
#define LP_FSYS_OFF_FLUSH  0x00019bcdu
#define LP_FSYS_OFF_FIRST  0x00019d1du
#define LP_FSYS_OFF_NEXT   0x00019f09u
#define LP_FSYS_OFF_REMOVE  0x0001a071u
#define LP_FSYS_OFF_RENAME  0x0001a559u
#define LP_FSYS_OFF_MKDIR   0x0001a775u
#define LP_FSYS_OFF_STAT   0x0001ae99u
#define LP_FSYS_OFF_OPEN   0x0001e411u

struct lp_state {
    uint32_t magic;
    uint32_t active;
    volatile int32_t wake;
    volatile int32_t worker_alive;
    uint32_t worker_tid;
    volatile int32_t worker_exited;
    uint32_t log_lock;
    uint32_t fsys_base;
    uint32_t fsys_ready;
    uint32_t pthread_base;
    char sd_letter; uint8_t sub_dur; char pad0[2]; /* sub_dur: SMNU 时长 index, offset 41 = --submenu-bss-off */
    char sd_root[32];
    uint32_t clips_done;
    uint32_t clips_fail;
    uint32_t last_code;
    uint32_t polls;
    char cand[12];
    uint32_t cand_sz_lo;
    uint32_t cand_sz_hi;
    uint32_t cand_stable;
    uint32_t cand_t0;      /* ms when this candidate was first seen (auto-stop timer) */
    uint32_t cand_chg_t;   /* ms when the candidate size last changed */
    uint32_t cand_stop;    /* 0 none, 1 stop key sent ok, 2 send failed, 3 already finalized, 4 retried */
    uint32_t cand_stop_t;  /* ms when the stop key was sent */
    uint32_t cand_tmo;     /* stop timeout already logged */
    char seen[12][12];
    uint32_t seen_n;
    uint32_t out_seq;
    uint32_t floor_stamp;
    uint32_t floor_valid;
    char dest_dir[16];
    char floor_name[12];
    /* on-screen progress overlay: native widgets owned by the UI thread, worker -> UI mailbox */
    uint32_t ui_sys;
    uint32_t ui_layer;
    uint32_t ui_layer_id;
    uint32_t ui_tick_layer;
    uint32_t ui_tick_layer_id;
    uint32_t ui_ticker_p;
    uint32_t ui_orig_vptr;
    uint32_t ui_ready;
    uint32_t ui_visible;
    uint32_t ui_seq_seen;
    uint32_t ui_shown_pct;
    uint32_t ui_deadline;
    uint32_t ui_last_poll;
    uint32_t ui_tick_logged; /* debug: first tick entry recorded */
    uint32_t ui_ticks;       /* debug: tick invocation counter */
    volatile uint32_t ui_state; /* 0 idle, 1 busy, 2 done, 3 failed */
    volatile uint32_t ui_pct;
    volatile uint32_t ui_seq;
    uint32_t ui_vtable[42];
    uint8_t  ui_panel[0x200];
    uint8_t  ui_accent[0x200];
    uint8_t  ui_lbl_title[0x400];
    uint8_t  ui_lbl_body[0x400];
    uint8_t  ui_ticker[0x200];
    char     ui_title[24];
    char     ui_body[48];
    char     ui_name[36];
    volatile uint32_t stop_ms;   /* live auto-stop delay from the submenu selection */
    uint32_t dur_logged;         /* last stop_ms written to LP.log (lp_dur) */
    uint32_t prb_dsc_stamp;
    uint32_t prb_dsc_have;
    char prb_dsc[16];
};
_Static_assert(sizeof(struct lp_state) <= LP_BSS_BYTES, "lp_state fits --bss");
_Static_assert(offsetof(struct lp_state, sub_dur) == 41u, "sub_dur offset must match --submenu-bss-off 41");

extern uint8_t __smod_bss[] __attribute__((visibility("hidden")));
#define LP_BSS ((struct lp_state *)__smod_bss)

/* Submenu 时长 index 0..3 -> 2000/3000/4000/5000 ms of recording before the auto-stop key. */
static uint32_t lp_dur_ms(uint32_t idx) {
    if (idx > 3u) idx = 0u;
    return LP_AUTO_STOP_BASE_MS + idx * 1000u;
}

typedef struct { char b[320]; int n; } lp_lbuf_t;

static void hl_ch(lp_lbuf_t *l, char c) { if (l->n < (int)sizeof(l->b) - 1) l->b[l->n++] = c; }
static void hl_str(lp_lbuf_t *l, const char *s) { while (*s) hl_ch(l, *s++); }
static void hl_hex(lp_lbuf_t *l, uint32_t v, int digits) {
    for (int sh = (digits - 1) * 4; sh >= 0; sh -= 4) {
        uint32_t nib = (v >> sh) & 0xfu;
        hl_ch(l, (char)(nib < 10u ? ('0' + nib) : ('a' + nib - 10u)));
    }
}
static void lp_udec(lp_lbuf_t *l, uint32_t v) {
    char tmp[12];
    int n = 0;
    if (v == 0u) { hl_ch(l, '0'); return; }
    while (v > 0u) {
        uint32_t q = 0u, r = v;
        while (r >= 10u) { r -= 10u; q++; }
        tmp[n++] = (char)('0' + r);
        v = q;
    }
    while (n > 0) hl_ch(l, tmp[--n]);
}

/* ------------------------------------------------------------------ raw syscalls */
static long sc1(long n, long a) {
    register long r0 __asm__("r0") = a;
    register long r7 __asm__("r7") = n;
    __asm__ volatile("svc #0" : "+r"(r0) : "r"(r7) : "memory");
    return r0;
}
static long sc2(long n, long a, long b) {
    register long r0 __asm__("r0") = a, r1 __asm__("r1") = b;
    register long r7 __asm__("r7") = n;
    __asm__ volatile("svc #0" : "+r"(r0) : "r"(r1), "r"(r7) : "memory");
    return r0;
}
static long sc3(long n, long a, long b, long c) {
    register long r0 __asm__("r0") = a, r1 __asm__("r1") = b, r2 __asm__("r2") = c;
    register long r7 __asm__("r7") = n;
    __asm__ volatile("svc #0" : "+r"(r0) : "r"(r1), "r"(r2), "r"(r7) : "memory");
    return r0;
}
static long sc6(long n, long a, long b, long c, long d, long e, long f) {
    register long r0 __asm__("r0") = a, r1 __asm__("r1") = b, r2 __asm__("r2") = c,
                  r3 __asm__("r3") = d, r4 __asm__("r4") = e, r5 __asm__("r5") = f;
    register long r7 __asm__("r7") = n;
    __asm__ volatile("svc #0" : "+r"(r0) : "r"(r1), "r"(r2), "r"(r3), "r"(r4), "r"(r5), "r"(r7)
                     : "memory");
    return r0;
}
static void *lp_mmap_anon(size_t len) {
    long r = sc6(192, 0, (long)len, 3, 0x22, -1, 0);
    if (r < 0 && r > -4096) return NULL;
    return (void *)(uintptr_t)r;
}
static void lp_munmap_anon(void *ptr, size_t len) {
    if (ptr && len > 0u) sc3(91, (long)(uintptr_t)ptr, (long)len, 0);
}
static void lp_zero_bytes(void *p, uint32_t n) {
    uint8_t *b = (uint8_t *)p;
    while (n--) *b++ = 0;
}
static uint32_t lp_rd32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static uint32_t lp_fnv32_mem(const uint8_t *p, int n) {
    uint32_t h = 2166136261u;
    for (int i = 0; i < n; ++i) h = (h ^ p[i]) * 16777619u;
    return h;
}
static uintptr_t lp_parse_hex_tok(const char *s, int *pos_inout) {
    uintptr_t v = 0u;
    int i = *pos_inout;
    int any = 0;
    while (s[i] == ' ') i++;
    for (;;) {
        char c = s[i];
        uint32_t d;
        if (c >= '0' && c <= '9') d = (uint32_t)(c - '0');
        else if (c >= 'a' && c <= 'f') d = (uint32_t)(c - 'a' + 10);
        else if (c >= 'A' && c <= 'F') d = (uint32_t)(c - 'A' + 10);
        else break;
        v = (v << 4) | d;
        any = 1;
        i++;
    }
    *pos_inout = i;
    return any ? v : 0u;
}
static int lp_range_mapped(uintptr_t addr, size_t len) {
    if (len == 0u || addr < 0x00100000u) return 0;
    uintptr_t end = addr + (uintptr_t)(len - 1u);
    if (end < addr) return 0;
    uintptr_t p = addr & ~(uintptr_t)4095u;
    uintptr_t last = end & ~(uintptr_t)4095u;
    uint8_t vec[256];
    for (;;) {
        size_t rem_pages = ((last - p) >> 12) + 1u;
        size_t chunk = rem_pages > sizeof(vec) ? sizeof(vec) : rem_pages;
        long r = sc3(219, (long)p, (long)(chunk << 12), (long)(uintptr_t)vec);
        if (r != 0) return 0;
        if (rem_pages == chunk) break;
        p += chunk << 12;
    }
    return 1;
}
static uintptr_t lp_find_lib_base(const char *suffix) {
    long fd = sc3(5, (long)"/proc/self/maps", 0, 0);
    if (fd < 0) return 0u;
    char rbuf[512];
    char line[256];
    int lp = 0;
    uintptr_t found = 0u;
    int slen = 0;
    while (suffix[slen]) slen++;
    for (;;) {
        long n = sc3(3, fd, (long)rbuf, (long)sizeof(rbuf));
        if (n == -4) continue;
        if (n <= 0) break;
        for (long i = 0; i < n && !found; ++i) {
            char ch = rbuf[i];
            if (ch == '\n') {
                line[lp] = 0;
                lp = 0;
                int pos = 0;
                uintptr_t lo = lp_parse_hex_tok(line, &pos);
                if (pos == 0 || line[pos] != '-') continue;
                pos++;
                int h0 = pos;
                (void)lp_parse_hex_tok(line, &pos);
                if (pos == h0 || line[pos] != ' ') continue;
                while (line[pos] == ' ') pos++;
                if (line[pos] != 'r' || line[pos + 2] != 'x') continue;
                while (line[pos] && line[pos] != ' ') pos++;
                while (line[pos] == ' ') pos++;
                uintptr_t off = lp_parse_hex_tok(line, &pos);
                if (off != 0u || line[pos] != ' ') continue;
                while (line[pos] == ' ') pos++;
                int llen = 0;
                while (line[pos + llen]) llen++;
                if (llen < slen) continue;
                int k = 0;
                while (k < slen && line[pos + llen - slen + k] == suffix[k]) k++;
                if (k == slen) found = lo;
            } else if (lp < (int)sizeof(line) - 1) {
                line[lp++] = ch;
            }
        }
        if (found) break;
    }
    sc3(6, fd, 0, 0);
    return found;
}

/* ------------------------------------------------------------------ Fsys bridge */
typedef uint32_t (*lp_fsys_drive_fn)(const char *);
typedef int (*lp_fsys_open_fn)(const char *, uint32_t *, int);
typedef int (*lp_fsys_read_fn)(uint32_t, void *, int32_t);
typedef int (*lp_fsys_write_fn)(uint32_t, const void *, int32_t);
typedef int (*lp_fsys_close_fn)(uint32_t);
typedef int (*lp_fsys_flush_fn)(uint32_t);
typedef int (*lp_fsys_seek_fn)(uint32_t, int64_t, int, uint64_t *);
typedef int (*lp_fsys_find_fn)(const char *, uint32_t, void *);
typedef int (*lp_fsys_next_fn)(void *);
typedef int (*lp_fsys_stat_fn)(const char *, void *);
typedef int (*lp_fsys_remove_fn)(const char *);
typedef int (*lp_fsys_rename_fn)(const char *, const char *);
typedef int (*lp_fsys_mkdir_fn)(const char *);

struct lp_fsys_sig { uint32_t off, w0, w1; };
static const struct lp_fsys_sig LP_FSYS_SIGS[] = {
    { 0x18d50u, 0xe92d4939u, 0x460541f0u },
    { 0x18e54u, 0xb5f0492cu, 0xb0834604u },
    { 0x18f1cu, 0x4ff0e92du, 0x497f460eu },
    { 0x19138u, 0x43f0e92du, 0x4937460eu },
    { 0x19720u, 0x4ff0e92du, 0xaf04b08du },
    { 0x19bccu, 0x4602494au, 0xb083b5f0u },
    { 0x19d1cu, 0x43f0e92du, 0xf5ad4688u },
    { 0x19f08u, 0xe92d4954u, 0x460443f8u },
    { 0x1a070u, 0xf5adb5f0u, 0x49736d8au },
    { 0x1a558u, 0x43f0e92du, 0xf5ad460eu },
    { 0x1a774u, 0xf5adb5f0u, 0x49766d8au },
    { 0x1ae98u, 0x41f0e92du, 0x4971460eu },
    { 0x1e410u, 0x43f0e92du, 0x4939460du },
};

static int lp_fsys_open(const char *path, uint32_t *h, int flags) {
    lp_fsys_open_fn f = (lp_fsys_open_fn)(uintptr_t)(LP_BSS->fsys_base + LP_FSYS_OFF_OPEN);
    return f(path, h, flags);
}
static int lp_fsys_create(const char *path, uint32_t *h) {
    *h = 0u;
    if (lp_fsys_open(path, h, 6) == 0) return 0;
    *h = 0u;
    return lp_fsys_open(path, h, 0x0e);
}
static int lp_fsys_read(uint32_t h, void *buf, int32_t n) {
    lp_fsys_read_fn f = (lp_fsys_read_fn)(uintptr_t)(LP_BSS->fsys_base + LP_FSYS_OFF_READ);
    return f(h, buf, n);
}
static int lp_fsys_write(uint32_t h, const void *buf, int32_t n) {
    lp_fsys_write_fn f = (lp_fsys_write_fn)(uintptr_t)(LP_BSS->fsys_base + LP_FSYS_OFF_WRITE);
    return f(h, buf, n);
}
static int lp_fsys_close(uint32_t h) {
    lp_fsys_close_fn f = (lp_fsys_close_fn)(uintptr_t)(LP_BSS->fsys_base + LP_FSYS_OFF_CLOSE);
    return f(h);
}
static int lp_fsys_flush(uint32_t h) {
    lp_fsys_flush_fn f = (lp_fsys_flush_fn)(uintptr_t)(LP_BSS->fsys_base + LP_FSYS_OFF_FLUSH);
    return f(h);
}
static int lp_fsys_seek(uint32_t h, int64_t off, int whence, uint64_t *pos) {
    lp_fsys_seek_fn f = (lp_fsys_seek_fn)(uintptr_t)(LP_BSS->fsys_base + LP_FSYS_OFF_SEEK);
    return f(h, off, whence, pos);
}
static int lp_fsys_find_first(const char *pat, uint32_t mask, void *fb) {
    lp_fsys_find_fn f = (lp_fsys_find_fn)(uintptr_t)(LP_BSS->fsys_base + LP_FSYS_OFF_FIRST);
    return f(pat, mask, fb);
}
static int lp_fsys_find_next(void *fb) {
    lp_fsys_next_fn f = (lp_fsys_next_fn)(uintptr_t)(LP_BSS->fsys_base + LP_FSYS_OFF_NEXT);
    return f(fb);
}
static int lp_fsys_stat(const char *path, void *st) {
    lp_fsys_stat_fn f = (lp_fsys_stat_fn)(uintptr_t)(LP_BSS->fsys_base + LP_FSYS_OFF_STAT);
    return f(path, st);
}
static int lp_fsys_remove(const char *path) {
    lp_fsys_remove_fn f = (lp_fsys_remove_fn)(uintptr_t)(LP_BSS->fsys_base + LP_FSYS_OFF_REMOVE);
    return f(path);
}
static int lp_fsys_rename(const char *from, const char *to) {
    lp_fsys_rename_fn f = (lp_fsys_rename_fn)(uintptr_t)(LP_BSS->fsys_base + LP_FSYS_OFF_RENAME);
    return f(from, to);
}
static int lp_fsys_path(const struct lp_state *s, char *out, int cap, const char *tail) {
    int n = 0;
    if (!s->sd_letter || cap < 4) return 0;
    out[n++] = s->sd_letter;
    out[n++] = ':';
    while (*tail && n < cap - 1) out[n++] = *tail++;
    out[n] = 0;
    return n;
}
static int lp_fsys_mkdir(struct lp_state *s, const char *tail) {
    if (!s->fsys_ready) return -1;
    char path[64];
    if (lp_fsys_path(s, path, (int)sizeof(path), tail) <= 0) return -2;
    lp_fsys_mkdir_fn f = (lp_fsys_mkdir_fn)(uintptr_t)(s->fsys_base + LP_FSYS_OFF_MKDIR);
    return f(path);
}
static int lp_fsys_write_all(uint32_t h, const void *buf, size_t len) {
    const uint8_t *p = (const uint8_t *)buf;
    while (len > 0u) {
        uint32_t take = (len > 65536u) ? 65536u : (uint32_t)len;
        int r = lp_fsys_write(h, p, (int32_t)take);
        if (r <= 0) return -1;
        if ((uint32_t)r > take) return -1;
        p += (uint32_t)r;
        len -= (uint32_t)r;
    }
    return 0;
}
static int lp_fsys_stat_path(const char *path, uint64_t *size_out, uint32_t *stamp_out, uint8_t *attr_out) {
    uint8_t st[64] __attribute__((aligned(8)));
    lp_zero_bytes(st, sizeof(st));
    if (lp_fsys_stat(path, st) != 0) return -1;
    uint64_t sz = (uint64_t)lp_rd32(st) | ((uint64_t)lp_rd32(st + 4) << 32);
    uint32_t stamp = lp_rd32(st + 12);
    if (stamp == 0u) stamp = lp_rd32(st + 8);
    if (size_out) *size_out = sz;
    if (stamp_out) *stamp_out = stamp;
    if (attr_out) *attr_out = st[30];
    return 0;
}
static void lp_fsys_log_line(const char *buf, int n) {
    struct lp_state *s = LP_BSS;
    if (!s->fsys_ready || !s->sd_letter || n <= 0) return;
    char path[32];
    if (lp_fsys_path(s, path, (int)sizeof(path), "/mods/LPPROBE.log") <= 0) return;
    uint32_t h = 0u;
    int rc = lp_fsys_open(path, &h, 3);
    if (rc == 0) {
        uint64_t pos = 0u;
        if (lp_fsys_seek(h, 0, 2, &pos) != 0 || pos >= 65536u) {
            (void)lp_fsys_close(h);
            h = 0u;
            if (lp_fsys_remove(path) != 0) return;
            if (lp_fsys_create(path, &h) != 0) return;
        }
    } else {
        if (lp_fsys_create(path, &h) != 0) return;
    }
    if (lp_fsys_write_all(h, buf, (size_t)n) == 0) (void)lp_fsys_flush(h);
    (void)lp_fsys_close(h);
}
static int lp_fsys_init(struct lp_state *s) {
    s->fsys_base = 0u;
    s->fsys_ready = 0u;
    s->sd_letter = 0;
    s->sd_root[0] = 0;
    uintptr_t base = lp_find_lib_base("/libInfraFsys.so");
    if (!base || (base & 4095u) != 0u) return -1;
    if (!lp_range_mapped(base, 0x30000u)) return -20;
    if (lp_fnv32_mem((const uint8_t *)base, 204) != LP_FSYS_FNV204) return -21;
    unsigned nsig = (unsigned)(sizeof(LP_FSYS_SIGS) / sizeof(LP_FSYS_SIGS[0]));
    for (unsigned i = 0; i < nsig; ++i) {
        const uint8_t *q = (const uint8_t *)(base + (uintptr_t)LP_FSYS_SIGS[i].off);
        if (lp_rd32(q) != LP_FSYS_SIGS[i].w0 || lp_rd32(q + 4) != LP_FSYS_SIGS[i].w1) return -22;
    }
    s->fsys_base = (uint32_t)base;
    lp_fsys_drive_fn drvfn = (lp_fsys_drive_fn)(base + LP_FSYS_OFF_DRIVE);
    uint32_t drv = drvfn("/dev/mmca");
    if (drv < (uint32_t)'A' || drv > (uint32_t)'Z') {
        s->fsys_base = 0u;
        return -23;
    }
    s->sd_letter = (char)drv;
    s->sd_root[0] = (char)drv;
    s->sd_root[1] = ':';
    s->sd_root[2] = 0;
    s->fsys_ready = 1u;
    return 0;
}

/* ------------------------------------------------------------------ misc helpers */
static void lp_futex_wake(volatile int32_t *addr, int n) {
    sc6(240, (long)(uintptr_t)addr, 129, n, 0, 0, 0);
}
static void lp_wait_ms(volatile int32_t *addr, int32_t val, uint32_t ms) {
    uint32_t ts[2];
    ts[0] = ms / 1000u;
    ts[1] = (ms % 1000u) * 1000000u;
    sc6(240, (long)(uintptr_t)addr, 128, val, (long)(uintptr_t)ts, 0, 0);
}
static void lp_nanosleep_ms(uint32_t ms) {
    uint32_t ts[2];
    ts[0] = ms / 1000u;
    ts[1] = (ms % 1000u) * 1000000u;
    sc3(162, (long)(uintptr_t)ts, 0, 0);
}
static uint32_t lp_now_ms(void) {
    uint32_t ts[2] = { 0u, 0u };
    if (sc3(263, 1, (long)(uintptr_t)ts, 0) < 0) return 0u;
    uint32_t ms = ts[1] / 1000000u;
    return ts[0] * 1000u + ms;
}
static int lp_cstr_len(const char *s) { int n = 0; while (s[n]) n++; return n; }
static int lp_cstr_eq(const char *a, const char *b) {
    while (*a && *a == *b) { a++; b++; }
    return *a == *b;
}
static void lp_copy(char *dst, int cap, const char *src) {
    int i = 0;
    while (src[i] && i < cap - 1) { dst[i] = src[i]; i++; }
    dst[i] = 0;
}
static int lp_join2(char *out, int cap, const char *a, const char *b) {
    /* alias-safe: b may point into out (callers do lp_join2(tail, n, prefix, tail)) */
    char tmp[96];
    int bm = 0;
    while (b[bm] && bm < (int)sizeof(tmp) - 1) { tmp[bm] = b[bm]; bm++; }
    tmp[bm] = 0;
    int n = 0;
    while (*a && n < cap - 1) out[n++] = *a++;
    int i = 0;
    while (tmp[i] && n < cap - 1) out[n++] = tmp[i++];
    out[n] = 0;
    return n;
}
static int lp_fb_name_ok(const uint8_t *fb) {
    uintptr_t p = (uintptr_t)lp_rd32(fb);
    return p >= (uintptr_t)fb && p + 1u < (uintptr_t)fb + LP_FIND_BYTES;
}
static const char *lp_fb_name(const uint8_t *fb) {
    if (lp_fb_name_ok(fb)) return (const char *)(uintptr_t)lp_rd32(fb);
    const char *s83 = (const char *)(fb + 0x4a2u);
    if (s83[0]) return s83;
    return "";
}
static int lp_dos_cmp(uint32_t a, uint32_t b) {
    uint32_t da = a & 0xffffu, db = b & 0xffffu;
    if (da != db) return (da > db) ? 1 : -1;
    uint32_t ta = a >> 16, tb = b >> 16;
    if (ta != tb) return (ta > tb) ? 1 : -1;
    return 0;
}
static int lp_dos_newer(uint32_t a, uint32_t b) {
    uint32_t da = a & 0xffffu, db = b & 0xffffu;
    if (da != db) return da > db;
    return (a >> 16) > (b >> 16);
}

/* ------------------------------------------------------------------ logging */
/* Last-ditch log channel: raw syscalls, no Fsys needed. Opens <letter>:/mods/LP.log with
 * O_APPEND for every drive letter and keeps the first one the VFS accepts. */
static void lp_raw_log_line(const char *buf, int n) {
    char path[32];
    for (char L = 'A'; L <= 'Z'; ++L) {
        int k = 0;
        path[k++] = L;
        path[k++] = ':';
        const char *tail = "/mods/LPPROBE.log";
        while (*tail) path[k++] = *tail++;
        path[k] = 0;
        long fd = sc3(5, (long)path, 01 | 0100 | 02000 /* O_WRONLY|O_CREAT|O_APPEND */, 0644);
        if (fd < 0) continue;
        sc3(19, fd, 0, 2 /* SEEK_END */);
        sc3(4, fd, (long)buf, (long)n);
        sc3(118, fd, 0, 0 /* fsync */);
        sc3(6, fd, 0, 0);
        return;
    }
}
static void lp_log(const char *buf, int n) {
    struct lp_state *st = LP_BSS;
    int got = 0;
    for (int i = 0; i < 200; ++i) {
        if (__atomic_exchange_n(&st->log_lock, 1u, __ATOMIC_ACQ_REL) == 0u) { got = 1; break; }
        uint32_t ts[2] = { 0u, 1000000u };
        sc3(162, (long)(uintptr_t)ts, 0, 0);
    }
    if (!got) return;
    if (st->fsys_ready) lp_fsys_log_line(buf, n);
    else lp_raw_log_line(buf, n);
    __atomic_store_n(&st->log_lock, 0u, __ATOMIC_RELEASE);
}
static void lp_log_kv(const char *tag, const char *name, uint32_t a, uint32_t b, uint32_t c) {
    lp_lbuf_t l;
    l.n = 0;
    hl_str(&l, tag);
    if (name && name[0]) { hl_ch(&l, ' '); hl_str(&l, name); }
    hl_ch(&l, ' '); hl_hex(&l, a, 8);
    hl_ch(&l, ' '); hl_hex(&l, b, 8);
    hl_ch(&l, ' '); hl_hex(&l, c, 8);
    hl_ch(&l, '\n');
    lp_log(l.b, l.n);
}

/* ------------------------------------------------------------------ on-screen progress overlay
 * Native Sony HUD widgets (same primitives LookPicker uses on FW 2.00):
 *   wgtsys layer -> GEN_Panel (dark glass box) + 2x GEN_Label (CJK font) + hidden ticker widget.
 * The ticker widget's on_animate vtable slot runs on the camera UI thread each frame and is the
 * only place that touches widgets. The worker thread just writes ui_state/ui_pct/ui_seq.
 */
#define LP_UI_LIBOBJ      0x05d00000u
/* Function addresses live in a volatile read-only table so the compiler cannot fold them
 * into movw/movt immediates: literal-pool words inside a $d region are what pack_smod's
 * RLC1 reloc table scans, and without them the module would carry nlib=0 and be rejected. */
enum {
    LP_FN_WIDGET_CTOR,
    LP_FN_PANEL_CTOR,
    LP_FN_LABEL_CTOR,
    LP_FN_WIDGET_LAYER,
    LP_FN_WIDGET_POS,
    LP_FN_WIDGET_COLOR,
    LP_FN_WIDGET_SCALE,
    LP_FN_PANEL_SIZE,
    LP_FN_PANEL_COLOR,
    LP_FN_PANEL_ESIZE,
    LP_FN_PANEL_ECOLOR,
    LP_FN_LABEL_SIZE,
    LP_FN_LABEL_TEXT,
    LP_FN_LABEL_HALIGN,
    LP_FN_LABEL_VALIGN,
    LP_FN_LABEL_FONT,
    LP_FN_LAYER_ACTIVE,
    LP_FN_LAYER_CLEAR,
    LP_FN_WGT_ANIMATE,
    LP_FN_WGT_ON_ANIM,
    LP_FN_LAYER_LAST,
    LP_FN_ID_GEN,
    LP_FN_WS_INSTANCE,
    LP_FN_WS_CREATE,
    LP_FN_WS_GET_LAYER,
    LP_FN_WS_DEL_LAYER,
    LP_FN_LABEL_DTOR,
    LP_FN_PANEL_DTOR,
    LP_FN_WIDGET_DTOR,
};
static volatile const uint32_t lp_fn_tab[] = {
    [ LP_FN_WIDGET_CTOR ] = LP_UI_LIBOBJ + 0x006192edu,
    [ LP_FN_PANEL_CTOR ] = LP_UI_LIBOBJ + 0x00435ff9u,
    [ LP_FN_LABEL_CTOR ] = LP_UI_LIBOBJ + 0x003e8aa9u,
    [ LP_FN_WIDGET_LAYER ] = LP_UI_LIBOBJ + 0x0061924du,
    [ LP_FN_WIDGET_POS ] = LP_UI_LIBOBJ + 0x0061919du,
    [ LP_FN_WIDGET_COLOR ] = LP_UI_LIBOBJ + 0x006191d5u,
    [ LP_FN_WIDGET_SCALE ] = LP_UI_LIBOBJ + 0x006191f1u,
    [ LP_FN_PANEL_SIZE ] = LP_UI_LIBOBJ + 0x0043643bu,
    [ LP_FN_PANEL_COLOR ] = LP_UI_LIBOBJ + 0x00435f31u,
    [ LP_FN_PANEL_ESIZE ] = LP_UI_LIBOBJ + 0x0043641fu,
    [ LP_FN_PANEL_ECOLOR ] = LP_UI_LIBOBJ + 0x00435efbu,
    [ LP_FN_LABEL_SIZE ] = LP_UI_LIBOBJ + 0x003e90e9u,
    [ LP_FN_LABEL_TEXT ] = LP_UI_LIBOBJ + 0x003e8637u,
    [ LP_FN_LABEL_HALIGN ] = LP_UI_LIBOBJ + 0x003e86a5u,
    [ LP_FN_LABEL_VALIGN ] = LP_UI_LIBOBJ + 0x003e87f3u,
    [ LP_FN_LABEL_FONT ] = LP_UI_LIBOBJ + 0x003e8717u,
    [ LP_FN_LAYER_ACTIVE ] = LP_UI_LIBOBJ + 0x0061ae6fu,
    [ LP_FN_LAYER_CLEAR ] = LP_UI_LIBOBJ + 0x0061ae99u,
    [ LP_FN_WGT_ANIMATE ] = LP_UI_LIBOBJ + 0x00632691u,
    [ LP_FN_WGT_ON_ANIM ] = LP_UI_LIBOBJ + 0x00632333u,
    [ LP_FN_LAYER_LAST ] = LP_UI_LIBOBJ + 0x0062d071u,
    [ LP_FN_ID_GEN ] = LP_UI_LIBOBJ + 0x0066d49du,
    [ LP_FN_WS_INSTANCE ] = LP_UI_LIBOBJ + 0x0061ca71u,
    [ LP_FN_WS_CREATE ] = LP_UI_LIBOBJ + 0x0061cc89u,
    [ LP_FN_WS_GET_LAYER ] = LP_UI_LIBOBJ + 0x0061e791u,
    [ LP_FN_WS_DEL_LAYER ] = LP_UI_LIBOBJ + 0x0061e7afu,
    [ LP_FN_LABEL_DTOR ] = LP_UI_LIBOBJ + 0x003e94d9u,
    [ LP_FN_PANEL_DTOR ] = LP_UI_LIBOBJ + 0x00435f69u,
    [ LP_FN_WIDGET_DTOR ] = LP_UI_LIBOBJ + 0x006192a9u,
};

#define LP_UI_FONT_CJK      0x02076000u
#define LP_UI_FONT_EN       0x02066005u
#define LP_UI_HALIGN_CENTER 0x02066026u

typedef void (*lp_ctor_fn)(void *);
typedef void (*lp_unary_fn)(void *);
typedef void (*lp_bool_fn)(void *, int);
typedef void (*lp_u32_fn)(void *, uint32_t);
typedef void (*lp_layerfn_t)(void *, const uint32_t *);
typedef void (*lp_vec2_fn)(void *, const float *);
typedef void (*lp_size_fn)(void *, float, float);
typedef void (*lp_text_fn)(void *, const char *);
typedef void (*lp_color_fn)(void *, const unsigned char *);
typedef uint32_t (*lp_id_fn)(const char *);
typedef uint32_t (*lp_inst_fn)(void);
typedef uint32_t (*lp_lcreate_fn)(void *, const uint32_t *);

static const unsigned char LP_C_BOX[4]    = { 14, 17, 24, 226 };
static const unsigned char LP_C_BOXEDGE[4] = { 130, 148, 176, 120 };
static const unsigned char LP_C_BAR[4]    = { 248, 174, 76, 255 };
static const unsigned char LP_C_ZERO[4]   = { 0, 0, 0, 0 };
static const unsigned char LP_C_TITLE[4]  = { 248, 250, 252, 255 };
static const unsigned char LP_C_BODY[4]   = { 206, 216, 232, 255 };

static void lp_ui_tick(void *self);
static void lp_worker_loop(void *arg);

static void lp_ui_put_panel(uint32_t w, int x, int y, int width, int height,
                            const unsigned char *fill, const unsigned char *edge, float ew) {
    const float xy[2] = { (float)x, (float)y };
    ((lp_vec2_fn)(uintptr_t)lp_fn_tab[LP_FN_WIDGET_POS])((void *)(uintptr_t)w, xy);
    ((lp_size_fn)(uintptr_t)lp_fn_tab[LP_FN_PANEL_SIZE])((void *)(uintptr_t)w, (float)width, (float)height);
    ((lp_color_fn)(uintptr_t)lp_fn_tab[LP_FN_PANEL_COLOR])((void *)(uintptr_t)w, fill);
    ((lp_size_fn)(uintptr_t)lp_fn_tab[LP_FN_PANEL_ESIZE])((void *)(uintptr_t)w, ew, ew);
    if (edge) ((lp_color_fn)(uintptr_t)lp_fn_tab[LP_FN_PANEL_ECOLOR])((void *)(uintptr_t)w, edge);
}

static void lp_ui_put_label(uint32_t w, int x, int y, int width, int height,
                            float scale, float inv_scale, const unsigned char *tint) {
    const float xy[2] = { (float)x, (float)y };
    const float sc[2] = { scale, scale };
    ((lp_vec2_fn)(uintptr_t)lp_fn_tab[LP_FN_WIDGET_POS])((void *)(uintptr_t)w, xy);
    ((lp_size_fn)(uintptr_t)lp_fn_tab[LP_FN_LABEL_SIZE])((void *)(uintptr_t)w, (float)width * inv_scale, (float)height * inv_scale);
    ((lp_vec2_fn)(uintptr_t)lp_fn_tab[LP_FN_WIDGET_SCALE])((void *)(uintptr_t)w, sc);
    if (tint) ((lp_color_fn)(uintptr_t)lp_fn_tab[LP_FN_WIDGET_COLOR])((void *)(uintptr_t)w, tint);
}

static int lp_ui_make_label(uint8_t *buf, uint32_t layer_id) {
    lp_zero_bytes(buf, 0x400u);
    ((lp_ctor_fn)(uintptr_t)lp_fn_tab[LP_FN_LABEL_CTOR])((void *)buf);
    uint32_t attrs[6] = { LP_UI_FONT_CJK, 0x0207a00fu, 0x0207a000u,
                          LP_UI_HALIGN_CENTER, 0x02076002u, 0xffffffffu };
    for (int i = 0; i < 6; ++i) *(uint32_t *)(buf + 0x2b4u + 4u * i) = attrs[i];
    ((lp_u32_fn)(uintptr_t)lp_fn_tab[LP_FN_LABEL_FONT])((void *)buf, LP_UI_FONT_CJK);
    if (!*(void *const *)(buf + 0x1f4u)) {
        attrs[0] = LP_UI_FONT_EN;
        for (int i = 0; i < 6; ++i) *(uint32_t *)(buf + 0x2b4u + 4u * i) = attrs[i];
        ((lp_u32_fn)(uintptr_t)lp_fn_tab[LP_FN_LABEL_FONT])((void *)buf, LP_UI_FONT_EN);
    }
    ((lp_u32_fn)(uintptr_t)lp_fn_tab[LP_FN_LABEL_HALIGN])((void *)buf, LP_UI_HALIGN_CENTER);
    ((lp_u32_fn)(uintptr_t)lp_fn_tab[LP_FN_LABEL_VALIGN])((void *)buf, 1u);
    if (!*(void *const *)(buf + 0x1f4u)) return -1;
    ((lp_layerfn_t)(uintptr_t)lp_fn_tab[LP_FN_WIDGET_LAYER])((void *)buf, &layer_id);
    return 0;
}

static void lp_ui_show(struct lp_state *s, int on) {
    if (!s->ui_ready || !s->ui_layer) return;
    if (on) {
        if (!s->ui_visible) {
            ((lp_unary_fn)(uintptr_t)lp_fn_tab[LP_FN_LAYER_LAST])((void *)(uintptr_t)s->ui_layer);
            ((lp_bool_fn)(uintptr_t)lp_fn_tab[LP_FN_LAYER_ACTIVE])((void *)(uintptr_t)s->ui_layer, 1);
            s->ui_visible = 1u;
            lp_log_kv("lp_show", "on", s->ui_layer, s->ui_layer_id, s->ui_ticks);
        }
    } else if (s->ui_visible) {
        ((lp_bool_fn)(uintptr_t)lp_fn_tab[LP_FN_LAYER_ACTIVE])((void *)(uintptr_t)s->ui_layer, 0);
        s->ui_visible = 0u;
        lp_log_kv("lp_show", "off", s->ui_layer, s->ui_layer_id, s->ui_ticks);
    }
}

static void lp_ui_set_text(struct lp_state *s, const char *title, const char *body) {
    int i = 0;
    while (title[i] && i < (int)sizeof(s->ui_title) - 1) { s->ui_title[i] = title[i]; i++; }
    s->ui_title[i] = 0;
    i = 0;
    while (body[i] && i < (int)sizeof(s->ui_body) - 1) { s->ui_body[i] = body[i]; i++; }
    s->ui_body[i] = 0;
    ((lp_text_fn)(uintptr_t)lp_fn_tab[LP_FN_LABEL_TEXT])((void *)s->ui_lbl_title, s->ui_title);
    ((lp_text_fn)(uintptr_t)lp_fn_tab[LP_FN_LABEL_TEXT])((void *)s->ui_lbl_body, s->ui_body);
}

static void lp_ui_set_text_pct(struct lp_state *s, const char *title, const char *prefix, uint32_t pct) {
    lp_lbuf_t l;
    l.n = 0;
    hl_str(&l, prefix);
    hl_str(&l, " ");
    lp_udec(&l, pct);
    hl_str(&l, "%");
    hl_ch(&l, '\0');
    lp_ui_set_text(s, title, l.b);
}

static void lp_ui_tick(void *self) {
    struct lp_state *s = LP_BSS;
    if (s->ui_tick_logged == 0u) {
        s->ui_tick_logged = 1u;
        lp_log_kv("lp_tick1", "", (uint32_t)(uintptr_t)self, s->ui_ticker_p, s->ui_ready);
    }
    if (s->magic != LP_MAGIC || !s->ui_ready) return;
    if (self != (void *)(uintptr_t)s->ui_ticker_p) return;
    s->ui_ticks++;
    if (s->ui_ticks == 2u || s->ui_ticks == 3u || s->ui_ticks == 10u || s->ui_ticks == 100u) {
        lp_log_kv("lp_tickn", "", s->ui_ticks, lp_now_ms(), s->ui_last_poll);
    }
    uint32_t now = lp_now_ms();
    if (now != 0u) {
        if ((uint32_t)(now - s->ui_last_poll) < 80u) return;
        s->ui_last_poll = now;
    }
    uint32_t seq = __atomic_load_n(&s->ui_seq, __ATOMIC_ACQUIRE);
    uint32_t st = __atomic_load_n(&s->ui_state, __ATOMIC_ACQUIRE);
    uint32_t pct = __atomic_load_n(&s->ui_pct, __ATOMIC_ACQUIRE);
    if (pct > 100u) pct = 100u;
    if (seq != s->ui_seq_seen) {
        s->ui_seq_seen = seq;
        if (st == 1u) {
            s->ui_shown_pct = 0xffffffffu;
            s->ui_deadline = 0u;
            lp_ui_set_text(s, "实况照片处理中", "正在准备…");
            lp_ui_show(s, 1);
        } else if (st == 2u) {
            lp_ui_set_text(s, "实况照片", s->ui_name);
            lp_ui_show(s, 1);
            s->ui_deadline = now + 2600u;
        } else {
            lp_ui_set_text(s, "实况照片", s->ui_name);
            lp_ui_show(s, 1);
            s->ui_deadline = now + 2600u;
        }
        return;
    }
    if (!s->ui_visible) return;
    if (st == 1u) {
        if (pct != s->ui_shown_pct) {
            s->ui_shown_pct = pct;
            lp_ui_set_text_pct(s, "实况照片处理中", "正在写入", pct);
        }
    } else if (s->ui_deadline != 0u && (int32_t)(now - s->ui_deadline) >= 0) {
        s->ui_deadline = 0u;
        lp_ui_show(s, 0);
    }
}

static void lp_ui_destroy_layer(struct lp_state *s, uint32_t id) {
    if (!s->ui_sys || !id) return;
    if (((lp_lcreate_fn)(uintptr_t)lp_fn_tab[LP_FN_WS_GET_LAYER])((void *)(uintptr_t)s->ui_sys, &id))
        ((lp_lcreate_fn)(uintptr_t)lp_fn_tab[LP_FN_WS_DEL_LAYER])((void *)(uintptr_t)s->ui_sys, &id);
}

static void lp_ui_teardown(struct lp_state *s) {
    if (!s->ui_ready) return;
    lp_ui_show(s, 0);
    if (s->ui_ready) {
        ((lp_unary_fn)(uintptr_t)lp_fn_tab[LP_FN_LABEL_DTOR])((void *)s->ui_lbl_title);
        ((lp_unary_fn)(uintptr_t)lp_fn_tab[LP_FN_LABEL_DTOR])((void *)s->ui_lbl_body);
    }
    ((lp_unary_fn)(uintptr_t)lp_fn_tab[LP_FN_PANEL_DTOR])((void *)s->ui_panel);
    ((lp_unary_fn)(uintptr_t)lp_fn_tab[LP_FN_PANEL_DTOR])((void *)s->ui_accent);
    if (s->ui_ticker_p) {
        ((lp_bool_fn)(uintptr_t)lp_fn_tab[LP_FN_WGT_ANIMATE])((void *)(uintptr_t)s->ui_ticker_p, 0);
        if (s->ui_orig_vptr) *(uint32_t *)(uintptr_t)s->ui_ticker_p = s->ui_orig_vptr;
        ((lp_unary_fn)(uintptr_t)lp_fn_tab[LP_FN_WIDGET_DTOR])((void *)(uintptr_t)s->ui_ticker_p);
        s->ui_ticker_p = 0u;
    }
    lp_ui_destroy_layer(s, s->ui_layer_id);
    lp_ui_destroy_layer(s, s->ui_tick_layer_id);
    s->ui_layer = 0u;
    s->ui_tick_layer = 0u;
    s->ui_ready = 0u;
}

static void lp_ui_create(struct lp_state *s) {
    lp_log_kv("lp_ui_s1", "", 0u, 0u, 0u);
    uint32_t sys = ((lp_inst_fn)(uintptr_t)lp_fn_tab[LP_FN_WS_INSTANCE])();
    if (sys < 0x10000u) { lp_log_kv("lp_ui_nosys", "", sys, 0u, 0u); return; }
    lp_log_kv("lp_ui_s2", "", sys, 0u, 0u);
    s->ui_sys = sys;
    s->ui_layer_id = ((lp_id_fn)(uintptr_t)lp_fn_tab[LP_FN_ID_GEN])("A7C_LIVEPHOTO_UI");
    lp_ui_destroy_layer(s, s->ui_layer_id);
    uint32_t lyr = ((lp_lcreate_fn)(uintptr_t)lp_fn_tab[LP_FN_WS_CREATE])((void *)(uintptr_t)sys, &s->ui_layer_id);
    if (!lyr) { lp_log_kv("lp_ui_nolayer", "", 0u, 0u, 0u); s->ui_sys = 0u; return; }
    s->ui_layer = lyr;
    lp_log_kv("lp_ui_s3", "", s->ui_layer_id, lyr, 0u);
    ((lp_bool_fn)(uintptr_t)lp_fn_tab[LP_FN_LAYER_ACTIVE])((void *)(uintptr_t)lyr, 0);
    ((lp_bool_fn)(uintptr_t)lp_fn_tab[LP_FN_LAYER_CLEAR])((void *)(uintptr_t)lyr, 1);

    lp_zero_bytes(s->ui_panel, 0x200u);
    ((lp_ctor_fn)(uintptr_t)lp_fn_tab[LP_FN_PANEL_CTOR])((void *)s->ui_panel);
    ((lp_layerfn_t)(uintptr_t)lp_fn_tab[LP_FN_WIDGET_LAYER])((void *)s->ui_panel, &s->ui_layer_id);
    lp_zero_bytes(s->ui_accent, 0x200u);
    ((lp_ctor_fn)(uintptr_t)lp_fn_tab[LP_FN_PANEL_CTOR])((void *)s->ui_accent);
    ((lp_layerfn_t)(uintptr_t)lp_fn_tab[LP_FN_WIDGET_LAYER])((void *)s->ui_accent, &s->ui_layer_id);
    lp_log_kv("lp_ui_s4", "", 0u, 0u, 0u);

    if (lp_ui_make_label(s->ui_lbl_title, s->ui_layer_id) != 0 ||
        lp_ui_make_label(s->ui_lbl_body, s->ui_layer_id) != 0) {
        lp_log_kv("lp_ui_nolabel", "", 0u, 0u, 0u);
        return;
    }
    lp_log_kv("lp_ui_s5", "", 0u, 0u, 0u);

    /* dark glass popup, 440x118 centered on the 640x480 rear screen */
    lp_ui_put_panel((uint32_t)(uintptr_t)s->ui_panel, 100, 176, 440, 124, LP_C_BOX, LP_C_BOXEDGE, 1.0f);
    lp_ui_put_panel((uint32_t)(uintptr_t)s->ui_accent, 101, 177, 438, 4, LP_C_BAR, LP_C_ZERO, 0.0f);
    lp_ui_put_label((uint32_t)(uintptr_t)s->ui_lbl_title, 112, 190, 416, 36, 1.0f, 1.0f, LP_C_TITLE);
    lp_ui_put_label((uint32_t)(uintptr_t)s->ui_lbl_body, 112, 236, 416, 34, 0.85f, 1.1765f, LP_C_BODY);
    lp_ui_set_text(s, "实况照片", "就绪");
    lp_log_kv("lp_ui_s6", "", 0u, 0u, 0u);

    /* hidden ticker widget: its animate slot becomes lp_ui_tick (UI thread) */
    lp_zero_bytes(s->ui_ticker, 0x200u);
    ((lp_ctor_fn)(uintptr_t)lp_fn_tab[LP_FN_WIDGET_CTOR])((void *)s->ui_ticker);
    uint32_t orig_vt = *(const uint32_t *)s->ui_ticker;
    lp_log_kv("lp_ui_s7", "", orig_vt, lp_fn_tab[LP_FN_WGT_ON_ANIM], 0u);
    if (!orig_vt || *(uint32_t *)(uintptr_t)(orig_vt + 128u) != lp_fn_tab[LP_FN_WGT_ON_ANIM]) {
        lp_log_kv("lp_ui_novt", "", orig_vt, 0u, 0u);
        return;
    }
    s->ui_orig_vptr = orig_vt;
    for (int i = 0; i < 42; ++i)
        s->ui_vtable[i] = *(const uint32_t *)(uintptr_t)(orig_vt - 8u + 4u * (uint32_t)i);
    {
        /* self address without an absolute relocation: runtime bss base + link-time delta */
        uint32_t off = (uint32_t)((uintptr_t)lp_ui_tick - (uintptr_t)__smod_bss);
        s->ui_vtable[34] = (uint32_t)((uintptr_t)__smod_bss + off);
    }
    *(uint32_t *)s->ui_ticker = (uint32_t)(uintptr_t)&s->ui_vtable[2];
    lp_log_kv("lp_ui_s8", "", s->ui_vtable[34], (uint32_t)(uintptr_t)&s->ui_vtable[2], 0u);

    s->ui_tick_layer_id = ((lp_id_fn)(uintptr_t)lp_fn_tab[LP_FN_ID_GEN])("A7C_LIVEPHOTO_TICK");
    lp_ui_destroy_layer(s, s->ui_tick_layer_id);
    uint32_t tlyr = ((lp_lcreate_fn)(uintptr_t)lp_fn_tab[LP_FN_WS_CREATE])((void *)(uintptr_t)sys, &s->ui_tick_layer_id);
    if (!tlyr) { lp_log_kv("lp_ui_notick", "", 0u, 0u, 0u); return; }
    s->ui_tick_layer = tlyr;
    lp_log_kv("lp_ui_s9", "", s->ui_tick_layer_id, tlyr, 0u);
    ((lp_bool_fn)(uintptr_t)lp_fn_tab[LP_FN_LAYER_CLEAR])((void *)(uintptr_t)tlyr, 0);
    ((lp_layerfn_t)(uintptr_t)lp_fn_tab[LP_FN_WIDGET_LAYER])((void *)s->ui_ticker, &s->ui_tick_layer_id);
    ((lp_bool_fn)(uintptr_t)lp_fn_tab[LP_FN_LAYER_ACTIVE])((void *)(uintptr_t)tlyr, 1);
    s->ui_ticker_p = (uint32_t)(uintptr_t)s->ui_ticker;
    s->ui_ready = 1u;
    __atomic_store_n(&s->ui_state, 0u, __ATOMIC_RELEASE);
    s->ui_seq_seen = __atomic_load_n(&s->ui_seq, __ATOMIC_ACQUIRE);
    ((lp_bool_fn)(uintptr_t)lp_fn_tab[LP_FN_WGT_ANIMATE])((void *)s->ui_ticker, 1);
    lp_log_kv("lp_ui_on", "", sys, lyr, s->ui_ticker_p);
}

static void lp_ui_begin(struct lp_state *s) {
    __atomic_store_n(&s->ui_pct, 0u, __ATOMIC_RELEASE);
    __atomic_store_n(&s->ui_state, 1u, __ATOMIC_RELEASE);
    __atomic_fetch_add(&s->ui_seq, 1u, __ATOMIC_ACQ_REL);
}
static void lp_ui_progress(struct lp_state *s, uint32_t pct) {
    if (pct > 100u) pct = 100u;
    __atomic_store_n(&s->ui_pct, pct, __ATOMIC_RELEASE);
}
static void lp_ui_note(struct lp_state *s, const char *tag, const char *detail, uint32_t state) {
    int i = 0;
    while (*tag && i < 20) s->ui_name[i++] = *tag++;
    int j = 0;
    while (detail[j] && i < 31) s->ui_name[i++] = detail[j++];
    s->ui_name[i] = 0;
    __atomic_store_n(&s->ui_state, state, __ATOMIC_RELEASE);
    __atomic_fetch_add(&s->ui_seq, 1u, __ATOMIC_ACQ_REL);
}

/* ------------------------------------------------------------------ seen list */
static int lp_is_seen(const struct lp_state *s, const char *base) {
    for (uint32_t i = 0; i < s->seen_n && i < 12u; ++i) {
        if (lp_cstr_eq(s->seen[i], base)) return 1;
    }
    return 0;
}
/* ---- recording auto-stop: inject the MOVIE (red) button via InfraInput -----------------
 * Same channel FocusBracket uses on FW 2.00: OSAL queue 0x007A0020,
 * 16-byte msg { key, sub, status, ex_info }, key 0x1A00000C = KEY_REMOTE_MOV_REC (toggle).
 * The osal GOT slots live inside libObj.so; our live libObj base is recoverable from the
 * already-relocated lp_fn_tab (LP_FN_WIDGET_CTOR = libObj + 0x6192ed). */
typedef int (*lp_osal_valloc_fn)(uint32_t, void **, uint32_t, uint32_t);
typedef int (*lp_osal_snd_fn)(uint32_t, void *);
static int lp_key_inject(uint32_t key, uint32_t status) {
    uint32_t base = lp_fn_tab[LP_FN_WIDGET_CTOR] - 0x006192edu;
    if (!base || (base & 4095u) != 0u) return -1;
    uint32_t v = *(volatile const uint32_t *)(uintptr_t)(base + 0x013d0fe8u);
    uint32_t d = *(volatile const uint32_t *)(uintptr_t)(base + 0x013d173cu);
    if (!(v & 1u) || v < 0x00100000u) return -2;
    if (!(d & 1u) || d < 0x00100000u) return -3;
    lp_osal_valloc_fn valloc = (lp_osal_valloc_fn)(uintptr_t)v;
    lp_osal_snd_fn snd = (lp_osal_snd_fn)(uintptr_t)d;
    void *msg = 0;
    int rc = valloc(0x007a0020u, &msg, 16u, 100u);
    if (rc != 0 || !msg) return -4;
    volatile uint32_t *w = (volatile uint32_t *)msg;
    w[0] = key; w[1] = 0u; w[2] = status; w[3] = 0u;
    __asm__ volatile("dsb" ::: "memory");
    rc = snd(0x007a0020u, msg);
    if (rc != 0) return -5;
    return 0;
}
static int lp_movie_toggle(void) {
    int a = lp_key_inject(0x1a00000cu, 1u);
    if (a != 0) return a;
    lp_nanosleep_ms(90u);
    int b = lp_key_inject(0x1a00000cu, 0u);
    if (b != 0) return -100 + b;
    return 0;
}

/* A stopped Sony clip is only complete once the moov atom (and the trailing meta atom)
 * have been appended. While recording the file grows in 4 MiB chunks and contains mdat
 * only, so "size stopped moving" alone is not enough. */
static int lp_make_name(char *out, const char *base, const char *suffix);
static int lp_clip_finalized(struct lp_state *s, const char *base, uint32_t mp4_lo) {
    if (mp4_lo < 65536u) return 0;
    char tail[64], path[96];
    lp_make_name(tail, base, ".MP4");
    lp_join2(tail, (int)sizeof(tail), "/PRIVATE/M4ROOT/CLIP/", tail);
    if (lp_fsys_path(s, path, (int)sizeof(path), tail) <= 0) return 0;
    uint64_t sz = 0u;
    if (lp_fsys_stat_path(path, &sz, NULL, NULL) != 0) return 0;
    if ((uint32_t)sz != mp4_lo) return 0;
    uint8_t *buf = (uint8_t *)lp_mmap_anon(32768u);
    if (!buf) return 0;
    int found = 0;
    uint32_t h = 0u;
    if (lp_fsys_open(path, &h, 1) == 0) {
        uint32_t tail_len = 32768u;
        if (tail_len > mp4_lo) tail_len = mp4_lo;
        uint64_t pos = 0u;
        if (lp_fsys_seek(h, (int64_t)(mp4_lo - tail_len), 0, &pos) == 0) {
            uint32_t got = 0u;
            while (got < tail_len) {
                int r = lp_fsys_read(h, buf + got, (int32_t)(tail_len - got));
                if (r <= 0) break;
                got += (uint32_t)r;
            }
            for (uint32_t i = 0u; i + 4u <= got; ++i) {
                if (buf[i] == 0x6du && buf[i + 1] == 0x6fu &&
                    buf[i + 2] == 0x6fu && buf[i + 3] == 0x76u) { found = 1; break; }
            }
        }
        (void)lp_fsys_close(h);
    }
    lp_munmap_anon(buf, 32768u);
    return found;
}

static void lp_mark_seen(struct lp_state *s, const char *base) {
    if (s->seen_n < 12u) {
        lp_copy(s->seen[s->seen_n], 12, base);
        s->seen_n++;
        return;
    }
    for (int i = 0; i < 11; ++i) {
        for (int k = 0; k < 12; ++k) s->seen[i][k] = s->seen[i + 1][k];
    }
    lp_copy(s->seen[11], 12, base);
}

/* ------------------------------------------------------------------ clip scanning */
/* Returns 1 and fills name (5 chars, e.g. "C0108"), size and stamp of the newest
 * unprocessed CLIP mp4; 0 if none; <0 on failure. */
static int lp_clip_scan(struct lp_state *s, char *name_out, uint32_t *sz_lo, uint32_t *sz_hi, uint32_t *stamp_out) {
    if (!s->fsys_ready || !s->sd_letter) return -1;
    uint8_t *fb = (uint8_t *)lp_mmap_anon(LP_FIND_BYTES);
    if (!fb) return -2;
    char pat[64];
    int n = lp_fsys_path(s, pat, (int)sizeof(pat), "/PRIVATE/M4ROOT/CLIP/*");
    if (n <= 0 || n >= (int)sizeof(pat) - 1) { lp_munmap_anon(fb, LP_FIND_BYTES); return -3; }
    int rc = lp_fsys_find_first(pat, 0x80u, fb);
    int guard = 0;
    int found = 0;
    char best[12];
    best[0] = 0;
    uint32_t best_lo = 0u, best_hi = 0u, best_stamp = 0u;
    while (rc == 0 && guard++ < 128) {
        const char *nm = lp_fb_name(fb);
        uint8_t attr = fb[0x26];
        if (!(attr & 0x10u) && nm[0]) {
            /* Cxxxx.MP4 */
            int valid = (nm[0] == 'C');
            for (int i = 1; i <= 4 && valid; ++i) {
                if (!(nm[i] >= '0' && nm[i] <= '9')) valid = 0;
            }
            if (valid && nm[5] == '.' && (nm[6] == 'M' || nm[6] == 'm') &&
                (nm[7] == 'P' || nm[7] == 'p') && nm[8] == '4' && nm[9] == 0) {
                char base[12];
                for (int i = 0; i < 5; ++i) base[i] = nm[i];
                base[5] = 0;
                uint32_t lo = lp_rd32(fb + 8);
                uint32_t hi = lp_rd32(fb + 12);
                uint32_t stamp = lp_rd32(fb + 0x14);
                if (stamp == 0u) stamp = lp_rd32(fb + 0x10);
                int ok = (hi != 0u || lo >= 100000u);
                if (ok && s->floor_valid) {
                    int c = lp_dos_cmp(stamp, s->floor_stamp);
                    if (c < 0) ok = 0;
                    else if (c == 0) {
                        int i = 0;
                        while (base[i] && s->floor_name[i] && base[i] == s->floor_name[i]) i++;
                        if ((unsigned char)base[i] <= (unsigned char)s->floor_name[i]) ok = 0;
                    }
                }
                if (ok && !lp_is_seen(s, base)) {
                    int better = 0;
                    if (!found) better = 1;
                    else if (stamp == best_stamp) {
                        int i = 0;
                        while (base[i] && best[i] && base[i] == best[i]) i++;
                        if ((unsigned char)base[i] > (unsigned char)best[i]) better = 1;
                    } else if (lp_dos_newer(stamp, best_stamp)) {
                        better = 1;
                    }
                    if (better) {
                        found = 1;
                        lp_copy(best, 12, base);
                        best_lo = lo; best_hi = hi; best_stamp = stamp;
                    }
                }
            }
        }
        rc = lp_fsys_find_next(fb);
    }
    lp_munmap_anon(fb, LP_FIND_BYTES);
    if (!found) return 0;
    lp_copy(name_out, 12, best);
    *sz_lo = best_lo; *sz_hi = best_hi; *stamp_out = best_stamp;
    return 1;
}

/* ------------------------------------------------------------------ destination naming */
/* Fixed output folder at the SD card root. Real hardware shows Fsys_Mkdir("/LIVEPHOTO")
 * failing with 0x80000041 (probably VFAT LFN creation not allowed by the camera's FAT layer;
 * "LIVEPHOTO" is 9 chars > 8.3), so probe a candidate list (long desired name first, then
 * 8.3-safe names, then existing /DCIM) and adopt the first that is created or already there. */
static int lp_ci_eq(const char *a, const char *b) {
    while (*a && *b) {
        char x = *a++, y = *b++;
        if (x >= 'a' && x <= 'z') x = (char)(x - 32);
        if (y >= 'a' && y <= 'z') y = (char)(y - 32);
        if (x != y) return 0;
    }
    return *a == 0 && *b == 0;
}
static int lp_dir_exists(struct lp_state *s, const char *tail) {
    const char *want = tail;
    if (want[0] == '/') want++;
    uint8_t *fb = (uint8_t *)lp_mmap_anon(LP_FIND_BYTES);
    if (!fb) return 0;
    char pat[32];
    if (lp_fsys_path(s, pat, (int)sizeof(pat), "/*") <= 0) { lp_munmap_anon(fb, LP_FIND_BYTES); return 0; }
    int rc = lp_fsys_find_first(pat, 0x80u, fb);
    int found = 0, guard = 0;
    while (rc == 0 && guard++ < 256) {
        const char *nm = lp_fb_name(fb);
        if ((fb[0x26] & 0x10u) && nm[0] && lp_ci_eq(nm, want)) { found = 1; break; }
        rc = lp_fsys_find_next(fb);
    }
    lp_munmap_anon(fb, LP_FIND_BYTES);
    return found;
}
/* NOTE: never use a `static const char *table[]` here. The ELF is linked at vaddr 0 with
 * no relocation entries, so such a table would hold raw link-time offsets (0x3a90...) instead
 * of runtime addresses -> data abort when dereferenced. Always pass literals directly. */
static int lp_try_dir(struct lp_state *s, const char *c) {
    int mr = lp_fsys_mkdir(s, c);
    int ex = lp_dir_exists(s, c);
    lp_log_kv("lp_mkd", c, (uint32_t)mr, (uint32_t)ex, 0u);
    if (mr == 0 || ex) {
        lp_copy(s->dest_dir, (int)sizeof(s->dest_dir), c);
        return 1;
    }
    return 0;
}
static int lp_pick_dest_dir(struct lp_state *s) {
    {   /* one-time probe: existing short dir -> learn what Fsys_Mkdir returns for "already exists" */
        int pr = lp_fsys_mkdir(s, "/mods");
        lp_log_kv("lp_mkd", "/mods", (uint32_t)pr, (uint32_t)lp_dir_exists(s, "/mods"), 0u);
    }
    if (lp_try_dir(s, "/LIVEPHOTO")) return 0;
    if (lp_try_dir(s, "/LIVPHOTO")) return 0;
    if (lp_try_dir(s, "/LIVEPHO")) return 0;
    if (lp_try_dir(s, "/DCIM")) return 0;
    lp_copy(s->dest_dir, (int)sizeof(s->dest_dir), "/DCIM");
    return 0;
}
static uint32_t lp_next_seq(struct lp_state *s) {
    uint8_t *fb = (uint8_t *)lp_mmap_anon(LP_FIND_BYTES);
    if (!fb) return 0u;
    char dir[48], pat[64];
    lp_copy(dir, (int)sizeof(dir), s->dest_dir);
    int n = lp_fsys_path(s, pat, (int)sizeof(pat), dir);
    if (n <= 0 || n >= (int)sizeof(pat) - 1) { lp_munmap_anon(fb, LP_FIND_BYTES); return 0u; }
    pat[n] = '/'; pat[n + 1] = '*'; pat[n + 2] = 0;
    int rc = lp_fsys_find_first(pat, 0x80u, fb);
    int guard = 0;
    uint32_t maxv = 0u;
    while (rc == 0 && guard++ < 512) {
        const char *nm = lp_fb_name(fb);
        /* "LV00001.JPG": L(0) V(1) ddddd(2..6) then '.' / end / 8.3 pad; extension is JPG */
        if (nm[0] == 'L' && nm[1] == 'V' &&
            (nm[7] == '.' || nm[7] == 0 || nm[7] == ' ')) {
            uint32_t v = 0u;
            int ok = 1;
            for (int i = 2; i <= 6; ++i) {
                if (!(nm[i] >= '0' && nm[i] <= '9')) { ok = 0; break; }
                v = v * 10u + (uint32_t)(nm[i] - '0');
            }
            if (ok && v > maxv) maxv = v;
        }
        rc = lp_fsys_find_next(fb);
    }
    lp_munmap_anon(fb, LP_FIND_BYTES);
    return maxv + 1u;
}

/* ------------------------------------------------------------------ compose + write */
static int lp_read_small(const char *path, uint8_t *buf, uint32_t cap, uint32_t *out_len) {
    uint64_t sz = 0u;
    if (lp_fsys_stat_path(path, &sz, NULL, NULL) != 0) return -1;
    if (sz < 1024u || sz > (uint64_t)cap) return -2;
    uint32_t h = 0u;
    if (lp_fsys_open(path, &h, 1) != 0) return -3;
    uint32_t got = 0u;
    while (got < (uint32_t)sz) {
        int r = lp_fsys_read(h, buf + got, (int32_t)((uint32_t)sz - got));
        if (r <= 0) break;
        got += (uint32_t)r;
    }
    (void)lp_fsys_close(h);
    if (got != (uint32_t)sz) return -4;
    *out_len = got;
    return 0;
}

/* Builds the XMP APP1 segment (FF E1 len payload) into seg, returns segment length. */
static int lp_build_xmp_seg(uint8_t *seg, int cap, uint32_t mp4_size) {
    char xml[480];
    int x = 0;
    const char *p1 = "<x:xmpmeta xmlns:x=\"adobe:ns:meta/\">\n"
                     "  <rdf:RDF xmlns:rdf=\"http://www.w3.org/1999/02/22-rdf-syntax-ns#\">\n"
                     "    <rdf:Description rdf:about=\"\"\n"
                     "      xmlns:GCamera=\"http://ns.google.com/photos/1.0/camera/\"\n"
                     "      GCamera:MicroVideoVersion=\"1\"\n"
                     "      GCamera:MicroVideo=\"1\"\n"
                     "      GCamera:MicroVideoOffset=\"";
    for (int i = 0; p1[i] && x < (int)sizeof(xml) - 1; ++i) xml[x++] = p1[i];
    char num[12];
    int nn = 0;
    uint32_t v = mp4_size;
    if (v == 0u) num[nn++] = '0';
    while (v > 0u) {
        uint32_t q = 0u, r = v;
        while (r >= 10u) { r -= 10u; q++; }
        num[nn++] = (char)('0' + r);
        v = q;
    }
    while (nn > 0 && x < (int)sizeof(xml) - 1) xml[x++] = num[--nn];
    const char *p2 = "\"\n"
                     "      GCamera:MicroVideoPresentationTimestampUs=\"0\">\n"
                     "    </rdf:Description>\n"
                     "  </rdf:RDF>\n"
                     "</x:xmpmeta>\n";
    for (int i = 0; p2[i] && x < (int)sizeof(xml) - 1; ++i) xml[x++] = p2[i];
    const char *payload = "http://ns.adobe.com/xap/1.0/";
    int pl = 0;
    while (payload[pl]) pl++;
    int payload_len = pl + 1 + x;       /* prefix + NUL + xml */
    int lenfield = payload_len + 2;     /* per JPEG: length field counts itself */
    int total = 2 + lenfield;
    if (total > cap || lenfield > 65535) return -1;
    int o = 0;
    seg[o++] = 0xff; seg[o++] = 0xe1;
    seg[o++] = (uint8_t)(lenfield >> 8); seg[o++] = (uint8_t)(lenfield & 0xff);
    for (int i = 0; i < pl; ++i) seg[o++] = (uint8_t)payload[i];
    seg[o++] = 0;
    for (int i = 0; i < x; ++i) seg[o++] = (uint8_t)xml[i];
    return o;
}

static int lp_make_name(char *out, const char *base, const char *suffix);
static int lp_thumb_exists(struct lp_state *s, const char *base) {
    char tail[64], path[96];
    uint64_t sz = 0u;
    lp_make_name(tail, base, "T01.JPG");
    lp_join2(tail, (int)sizeof(tail), "/PRIVATE/M4ROOT/THMBNL/", tail);
    if (lp_fsys_path(s, path, (int)sizeof(path), tail) <= 0) return 0;
    if (lp_fsys_stat_path(path, &sz, NULL, NULL) != 0) return 0;
    return sz >= 1024u;
}

static int lp_make_name(char *out, const char *base, const char *suffix) {
    int n = 0;
    while (base[n] && n < 10) { out[n] = base[n]; n++; }
    int k = 0;
    while (suffix[k] && n < 23) out[n++] = suffix[k++];
    out[n] = 0;
    return n;
}

/* Returns 0 on success, negative code on failure. */
static int lp_process(struct lp_state *s, const char *base, uint32_t mp4_lo, uint32_t mp4_hi) {
    uint32_t t0 = lp_now_ms();
    if (mp4_hi != 0u) return -10; /* >4 GiB not expected for a 1-2 s clip */
    uint32_t mp4_size = mp4_lo;

    char tail[64], clip_path[96], thm_path[96];
    lp_make_name(tail, base, ".MP4");
    lp_join2(tail, (int)sizeof(tail), "/PRIVATE/M4ROOT/CLIP/", tail);
    if (lp_fsys_path(s, clip_path, (int)sizeof(clip_path), tail) <= 0) return -11;
    lp_make_name(tail, base, "T01.JPG");
    lp_join2(tail, (int)sizeof(tail), "/PRIVATE/M4ROOT/THMBNL/", tail);
    if (lp_fsys_path(s, thm_path, (int)sizeof(thm_path), tail) <= 0) return -12;

    uint8_t *thumb = (uint8_t *)lp_mmap_anon(LP_THUMB_CAP);
    uint8_t *chunk = (uint8_t *)lp_mmap_anon(LP_CHUNK);
    if (!thumb || !chunk) {
        if (thumb) lp_munmap_anon(thumb, LP_THUMB_CAP);
        if (chunk) lp_munmap_anon(chunk, LP_CHUNK);
        return -13;
    }
    uint32_t thm_len = 0u;
    int rc = lp_read_small(thm_path, thumb, LP_THUMB_CAP, &thm_len);
    if (rc != 0) { rc = -20 + rc; goto out; }
    if (thm_len < 4u || thumb[0] != 0xff || thumb[1] != 0xd8) { rc = -30; goto out; }

    if (lp_pick_dest_dir(s) != 0) { rc = -31; goto out; }
    uint32_t seq = lp_next_seq(s);
    if (seq == 0u || seq > 99999u) { rc = -32; goto out; }
    s->out_seq = seq;

    char out_name[16];
    out_name[0] = 'L'; out_name[1] = 'V';
    uint32_t v = seq;
    for (int i = 6; i >= 2; --i) { out_name[i] = (char)('0' + (v % 10u)); v = v / 10u; }
    out_name[7] = '.'; out_name[8] = 'J'; out_name[9] = 'P'; out_name[10] = 'G'; out_name[11] = 0;

    char dest_tail[48], dest_path[96];
    lp_copy(dest_tail, (int)sizeof(dest_tail), s->dest_dir);
    {
        int n = lp_cstr_len(dest_tail);
        if (n < (int)sizeof(dest_tail) - 2) dest_tail[n++] = '/';
        for (int i = 0; out_name[i] && n < (int)sizeof(dest_tail) - 1; ++i) dest_tail[n++] = out_name[i];
        dest_tail[n] = 0;
    }
    if (lp_fsys_path(s, dest_path, (int)sizeof(dest_path), dest_tail) <= 0) { rc = -33; goto out; }

    uint8_t seg[512];
    int seg_len = lp_build_xmp_seg(seg, (int)sizeof(seg), mp4_size);
    if (seg_len <= 0) { rc = -34; goto out; }

    lp_ui_begin(s);
    uint32_t dh = 0u;
    if (lp_fsys_create(dest_path, &dh) != 0) { rc = -35; goto out; }
    int wrc = 0;
    if (lp_fsys_write_all(dh, thumb, 2u) != 0) wrc = -40;
    if (wrc == 0 && lp_fsys_write_all(dh, seg, (size_t)seg_len) != 0) wrc = -41;
    if (wrc == 0 && lp_fsys_write_all(dh, thumb + 2, (size_t)(thm_len - 2u)) != 0) wrc = -42;

    uint32_t sh = 0u;
    uint32_t copied = 0u;
    if (wrc == 0) {
        if (lp_fsys_open(clip_path, &sh, 1) != 0) {
            wrc = -43;
        } else {
            for (;;) {
                int r = lp_fsys_read(sh, chunk, (int32_t)LP_CHUNK);
                if (r < 0) { wrc = -44; break; }
                if (r == 0) break;
                if (lp_fsys_write_all(dh, chunk, (size_t)r) != 0) { wrc = -45; break; }
                copied += (uint32_t)r;
                {
                    uint32_t den = mp4_size >> 10;
                    uint32_t num = (copied >> 10) * 100u;
                    if (den == 0u) den = 1u;
                    /* no libgcc / no __aeabi_uidiv on cortex-a5: small quotient, plain loop */
                    uint32_t q = 0u;
                    while (num >= den && q < 1000u) { num -= den; q++; }
                    lp_ui_progress(s, q);
                }
                if (copied > mp4_size + 1024u * 1024u) { wrc = -46; break; }
            }
            (void)lp_fsys_close(sh);
        }
    }
    int fl = 1, cl = 1;
    if (wrc == 0) {
        fl = lp_fsys_flush(dh);
        cl = lp_fsys_close(dh);
        if (fl != 0 || cl != 0) wrc = -47;
    } else {
        (void)lp_fsys_close(dh);
    }
    if (wrc == 0 && copied != mp4_size) wrc = -48;

    if (wrc != 0) {
        (void)lp_fsys_remove(dest_path);
        lp_ui_note(s, "处理失败 ", "", 3u);
        lp_log_kv("lp_fail", base, (uint32_t)(-wrc), copied, mp4_size);
        lp_munmap_anon(thumb, LP_THUMB_CAP);
        lp_munmap_anon(chunk, LP_CHUNK);
        return wrc;
    }
    uint32_t dt = lp_now_ms() - t0;
    lp_ui_note(s, "已生成 ", out_name, 2u);
    lp_log_kv("lp_done", base, mp4_size, thm_len, dt);
    {
        lp_lbuf_t l;
        l.n = 0;
        hl_str(&l, "lp_out ");
        hl_str(&l, dest_tail);
        hl_ch(&l, '\n');
        lp_log(l.b, l.n);
    }
    lp_munmap_anon(thumb, LP_THUMB_CAP);
    lp_munmap_anon(chunk, LP_CHUNK);
    return 0;

out:
    if (__atomic_load_n(&s->ui_state, __ATOMIC_ACQUIRE) == 1u) lp_ui_note(s, "处理失败 ", "", 3u);
    lp_log_kv("lp_err", base, (uint32_t)(-rc), mp4_size, 0u);
    lp_munmap_anon(thumb, LP_THUMB_CAP);
    lp_munmap_anon(chunk, LP_CHUNK);
    return rc;
}

/* ------------------------------------------------------------------ pthread bridge */
#define LP_PTH_OFF_CREATE       0x000052f1u
#define LP_PTH_OFF_ATTR_INIT    0x0000625du
#define LP_PTH_OFF_SETSTACK     0x000063d9u
#define LP_PTH_OFF_SETDETACH    0x000062a9u
struct lp_pth_sig { uint32_t off, word0; };
static const struct lp_pth_sig LP_PTH_SIGS[] = {
    { 0x000052f0u, 0x4ff0e92du },
    { 0x0000625cu, 0x2400b538u },
    { 0x000063d8u, 0x4f80f5b1u },
    { 0x000062a8u, 0x46032901u },
};
typedef int (*lp_pth_attr_init_fn)(void *);
typedef int (*lp_pth_setstack_fn)(void *, uint32_t);
typedef int (*lp_pth_setdetach_fn)(void *, int);
typedef int (*lp_pth_create_fn)(uint32_t *, const void *, void *(*)(void *), void *);

static int lp_pthread_resolve(struct lp_state *s) {
    if (s->pthread_base) return 0;
    uintptr_t base = lp_find_lib_base("libpthread-2.11.2.so");
    if (!base) base = lp_find_lib_base("libpthread.so.0");
    if (!base) return -30;
    if ((base & 4095u) != 0u) return -31;
    if (!lp_range_mapped(base, 0x70000u)) return -32;
    unsigned nsig = (unsigned)(sizeof(LP_PTH_SIGS) / sizeof(LP_PTH_SIGS[0]));
    for (unsigned i = 0; i < nsig; ++i) {
        const uint8_t *q = (const uint8_t *)(base + (uintptr_t)LP_PTH_SIGS[i].off);
        if (lp_rd32(q) != LP_PTH_SIGS[i].word0) return -33;
    }
    s->pthread_base = (uint32_t)base;
    return 0;
}
static int lp_spawn_thread(void (*fn)(void *), void *arg) {
    struct lp_state *s = LP_BSS;
    int pr = lp_pthread_resolve(s);
    if (pr != 0) return pr;
    uintptr_t base = (uintptr_t)s->pthread_base;
    lp_pth_attr_init_fn attr_init = (lp_pth_attr_init_fn)(base + LP_PTH_OFF_ATTR_INIT);
    lp_pth_setstack_fn setstack = (lp_pth_setstack_fn)(base + LP_PTH_OFF_SETSTACK);
    lp_pth_setdetach_fn setdetach = (lp_pth_setdetach_fn)(base + LP_PTH_OFF_SETDETACH);
    lp_pth_create_fn create = (lp_pth_create_fn)(base + LP_PTH_OFF_CREATE);
    uint8_t attr[64] __attribute__((aligned(8)));
    lp_zero_bytes(attr, (uint32_t)sizeof(attr));
    int rc = attr_init(attr);
    if (rc != 0) return -40;
    rc = setstack(attr, LP_WORKER_STACK);
    if (rc != 0) return -41;
    rc = setdetach(attr, 1);
    if (rc != 0) return -42;
    uint32_t tid = 0u;
    rc = create(&tid, attr, (void *(*)(void *))(uintptr_t)fn, arg);
    if (rc != 0) return -43;
    s->worker_tid = tid;
    return tid ? (int)tid : 1;
}

/* ------------------------------------------------------------------ worker */
static void lp_worker_demote(void) {
    int prm = 0;
    int r1 = (int)sc3(156, 0, 0, (long)(uintptr_t)&prm);
    int r2 = (int)sc3(97, 0, 0, 0);
    uint32_t mask = 3u;
    int r3 = (int)sc3(241, 0, 4, (long)(uintptr_t)&mask);
    lp_log_kv("lp_wsched", "", (uint32_t)r1, (uint32_t)r2, (uint32_t)r3);
}
static void __attribute__((unused)) lp_worker_loop_legacy(void *arg) {
    (void)arg;
    struct lp_state *s = LP_BSS;
    lp_worker_demote();
    __atomic_store_n(&s->worker_alive, 1, __ATOMIC_RELEASE);
    uint32_t wtid = (uint32_t)sc3(224, 0, 0, 0);
    lp_log_kv("lp_wgo", "", wtid, s->pthread_base, 0u);
    for (;;) {
        if (__atomic_load_n(&s->active, __ATOMIC_ACQUIRE) == 0u) break;
        s->polls++;
        uint32_t stop_ms = __atomic_load_n(&s->stop_ms, __ATOMIC_ACQUIRE);
        if (stop_ms != s->dur_logged) {
            s->dur_logged = stop_ms;
            lp_log_kv("lp_dur", "", stop_ms, (uint32_t)s->sub_dur, 0u);
        }
        char nm[12];
        uint32_t slo = 0u, shi = 0u, stamp = 0u;
        int r = lp_clip_scan(s, nm, &slo, &shi, &stamp);
        if (s->polls <= 3u || (s->polls % 100u) == 0u) {
            lp_log_kv("lp_poll", nm, s->polls, (uint32_t)r, slo);
        }
        if (r == 1) {
            uint32_t now = lp_now_ms();
            if (lp_cstr_eq(nm, s->cand) && s->cand_sz_lo == slo && s->cand_sz_hi == shi) {
                if (s->cand_stable < 1000u) s->cand_stable++;
            } else if (lp_cstr_eq(nm, s->cand) && s->cand[0]) {
                /* same clip, still growing */
                s->cand_sz_lo = slo; s->cand_sz_hi = shi;
                s->cand_stable = 1u;
                s->cand_chg_t = now;
                lp_log_kv("lp_cand", nm, slo, shi, stamp);
            } else {
                /* brand new clip: arm the auto-stop timer */
                lp_copy(s->cand, 12, nm);
                s->cand_sz_lo = slo; s->cand_sz_hi = shi;
                s->cand_stable = 1u;
                s->cand_t0 = now;
                s->cand_chg_t = now;
                s->cand_stop = 0u;
                s->cand_stop_t = 0u;
                s->cand_tmo = 0u;
                lp_log_kv("lp_cand", nm, slo, shi, stamp);
            }

            int fin = 0;
            if (s->cand_stable >= 2u) {
                int th = lp_thumb_exists(s, s->cand);
                fin = lp_clip_finalized(s, s->cand, s->cand_sz_lo);
                if (s->cand_stable == 2u)
                    lp_log_kv("lp_ready", s->cand, (uint32_t)th, (uint32_t)fin, s->cand_stop);
                if (fin && th) {
                    lp_log_kv("lp_proc", s->cand, s->cand_sz_lo, s->cand_sz_hi, s->polls);
                    int rc = lp_process(s, s->cand, s->cand_sz_lo, s->cand_sz_hi);
                    lp_mark_seen(s, s->cand);
                    if (rc == 0) s->clips_done++;
                    else { s->clips_fail++; s->last_code = (uint32_t)(-rc); }
                    s->cand[0] = 0;
                    s->cand_stable = 0u;
                    s->cand_stop = 0u;
                    continue;
                }
            }

            /* auto-stop: once the clip has been recording for stop_ms (2..5 s from the
             * submenu), press the red MOVIE button for the user (toggle = stop). Skip if
             * already finalized. */
            if (!fin && (s->cand_stop == 0u) && s->cand_t0 != 0u && now != 0u &&
                (uint32_t)(now - s->cand_t0) >= stop_ms) {
                int kr = lp_movie_toggle();
                s->cand_stop = (kr == 0) ? 1u : 2u;
                s->cand_stop_t = now;
                lp_log_kv("lp_autostop", s->cand, (uint32_t)kr,
                          (uint32_t)(now - s->cand_t0), s->cand_sz_lo);
            } else if (s->cand_stop == 1u && now != 0u &&
                       (uint32_t)(now - s->cand_stop_t) >= 2500u &&
                       s->cand_chg_t != 0u && (uint32_t)(now - s->cand_chg_t) < 1500u) {
                /* stop did not take: file is still growing -> one retry */
                int kr = lp_movie_toggle();
                s->cand_stop = (kr == 0) ? 4u : 2u;
                s->cand_stop_t = now;
                lp_log_kv("lp_autoretry", s->cand, (uint32_t)kr,
                          (uint32_t)(now - s->cand_chg_t), s->cand_sz_lo);
            } else if ((s->cand_stop == 1u || s->cand_stop == 4u) && now != 0u &&
                       s->cand_tmo == 0u && (uint32_t)(now - s->cand_stop_t) >= 6000u) {
                s->cand_tmo = 1u;
                lp_log_kv("lp_stoptmo", s->cand, (uint32_t)(now - s->cand_stop_t),
                          s->cand_sz_lo, s->cand_stop);
            }
        } else {
            s->cand[0] = 0;
            s->cand_stable = 0u;
            s->cand_stop = 0u;
        }
        lp_wait_ms(&s->wake, 0, 250);
        if (__atomic_load_n(&s->wake, __ATOMIC_ACQUIRE) != 0) {
            __atomic_store_n(&s->wake, 0, __ATOMIC_RELEASE);
        }
    }
    __atomic_store_n(&s->worker_alive, 0, __ATOMIC_RELEASE);
    __atomic_store_n(&s->worker_exited, 0, __ATOMIC_RELEASE);
    lp_futex_wake(&s->worker_alive, 1);
    lp_log_kv("lp_wexit", "", s->clips_done, s->clips_fail, s->last_code);
}

/* ------------------------------------------------------------------ module entries */
__attribute__((visibility("default"), used))
/* SMNU cfg callback: while the mod is ON and the user changes 时长 in the submenu, the
 * core syncs the new index into s->sub_dur and calls this with reason=2 (UI thread).
 * Memory-only: the worker reads stop_ms directly and logs the change as lp_dur. */
__attribute__((visibility("default"), used))
int lp_cfg(int reason) {
    struct lp_state *s = LP_BSS;
    if (reason != 2) return 0;
    if (__atomic_load_n(&s->magic, __ATOMIC_ACQUIRE) != LP_MAGIC) return 0;
    uint32_t dur_i = (uint32_t)(*(volatile uint8_t *)&s->sub_dur);
    if (dur_i > 3u) dur_i = 0u;
    __atomic_store_n(&s->stop_ms, lp_dur_ms(dur_i), __ATOMIC_RELEASE);
    return 0;
}

void lp_on(int on) {
    (void)on;
    struct lp_state *s = LP_BSS;
    /* The core writes the submenu selection (__smod_bss + 41) right before calling on();
     * keep it across the one-time state wipe. */
    uint32_t dur_i = (uint32_t)(*(volatile uint8_t *)&s->sub_dur);
    if (dur_i > 3u) dur_i = 0u;
    if (__atomic_load_n(&s->magic, __ATOMIC_ACQUIRE) != LP_MAGIC) {
        lp_zero_bytes(s, (uint32_t)sizeof(*s));
        __atomic_store_n(&s->magic, LP_MAGIC, __ATOMIC_RELEASE);
    }
    s->sub_dur = (uint8_t)dur_i;
    __atomic_store_n(&s->stop_ms, lp_dur_ms(dur_i), __ATOMIC_RELEASE);
    s->dur_logged = 0u;
    lp_log_kv("lp_enter", "", 0u, 0u, 0u);
    int ir = lp_fsys_init(s);
    lp_log_kv("lp_s0", s->sd_root, (uint32_t)(-ir), s->fsys_base, 0u);
    lp_ui_create(s);
    if (!s->fsys_ready) {
        lp_log_kv("lp_nofsys", "", (uint32_t)(-ir), 0u, 0u);
    } else if (!s->floor_valid) {
        /* pre-existing clips are never converted: only clips newer than the newest
         * clip present when the mod was switched ON are picked up. */
        char fn[12];
        uint32_t flo = 0u, fhi = 0u, fst = 0u;
        if (lp_clip_scan(s, fn, &flo, &fhi, &fst) == 1) {
            s->floor_stamp = fst;
            lp_copy(s->floor_name, 12, fn);
            s->floor_valid = 1u;
            lp_log_kv("lp_floor", s->floor_name, fst, flo, fhi);
        }
    }
    if (__atomic_load_n(&s->worker_exited, __ATOMIC_ACQUIRE) != 0) {
        __atomic_store_n(&s->active, 0u, __ATOMIC_RELEASE);
        __atomic_store_n(&s->wake, 1, __ATOMIC_RELEASE);
        lp_futex_wake(&s->wake, 1);
        for (int i = 0; i < 150 && __atomic_load_n(&s->worker_exited, __ATOMIC_ACQUIRE) != 0; ++i)
            lp_nanosleep_ms(20u);
    }
    __atomic_store_n(&s->active, 1u, __ATOMIC_RELEASE);
    __atomic_store_n(&s->wake, 0, __ATOMIC_RELEASE);
    if (__atomic_load_n(&s->worker_exited, __ATOMIC_ACQUIRE) == 0) {
        __atomic_store_n(&s->worker_alive, 0, __ATOMIC_RELEASE);
        int tid = lp_spawn_thread(lp_worker_loop, NULL);
        if (tid <= 0) {
            s->last_code = (uint32_t)(-tid);
            lp_log_kv("lp_spawnfail", "", (uint32_t)(-tid), 0u, 0u);
        } else {
            __atomic_store_n(&s->worker_exited, 1, __ATOMIC_RELEASE);
            s->worker_tid = (uint32_t)tid;
            lp_log_kv("lp_spawned", "", (uint32_t)tid, s->pthread_base, 0u);
        }
    } else {
        lp_log_kv("lp_workerbusy", "", 0u, 0u, 0u);
    }
    lp_log_kv("lp_on", s->sd_root, s->fsys_base, s->pthread_base, 0u);
}

__attribute__((visibility("default"), used))
void lp_off(int on) {
    (void)on;
    struct lp_state *s = LP_BSS;
    __atomic_store_n(&s->active, 0u, __ATOMIC_RELEASE);
    __atomic_store_n(&s->wake, 1, __ATOMIC_RELEASE);
    lp_futex_wake(&s->wake, 1);
    int waited = 0;
    while (__atomic_load_n(&s->worker_exited, __ATOMIC_ACQUIRE) != 0 && waited < 5000) {
        lp_nanosleep_ms(20u);
        waited += 20;
    }
    lp_ui_teardown(s);
    lp_log_kv("lp_off", "", s->clips_done, s->clips_fail, (uint32_t)waited);
    __atomic_store_n(&s->magic, 0u, __ATOMIC_RELEASE);
}


/* ===================================================================================
 * LPTaProbe2: T-A follow-up.
 *   R0: S2 photo -> wait until the new DSC is visible -> start recording
 *   R1: S2 photo -> wait DSC + 500ms -> start recording
 *   R2: S2 photo -> gap 1400ms -> start recording  (repeat of the round that produced
 *       no DSC last time: does starting the movie cancel the pending photo?)
 * Each round: record 2.6s after the clip path appears, stop, read mvhd duration.
 * Delta (photo exposure -> first video frame) = (stop_offset_from_S2 - duration).
 * Log = <sd>:/mods/LPPROBE.log
 * =================================================================================== */
#define PRB_WARM_MS   12000u
#define PRB_KEY_S1    0x1a00000du
#define PRB_KEY_S2    0x1a00000eu
#define PRB_KEY_PCRE  0x1a000014u

static uint32_t prb_be32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

static void prb_sleep(struct lp_state *s, uint32_t ms) {
    uint32_t done = 0u;
    while (done < ms) {
        if (__atomic_load_n(&s->active, __ATOMIC_ACQUIRE) == 0u) return;
        lp_nanosleep_ms(15u);
        done += 15u;
    }
}

static int prb_key_start(void) {
    int a = lp_key_inject(PRB_KEY_PCRE, 1u);
    if (a != 0) return a;
    lp_nanosleep_ms(90u);
    int b = lp_key_inject(PRB_KEY_PCRE, 0u);
    if (b != 0) return -100 + b;
    return 0;
}

static void prb_next_name(const char *base, char *out) {
    int i = 0;
    while (base[i] && i < 11) { out[i] = base[i]; ++i; }
    out[i] = 0;
    for (int k = 4; k >= 1; --k) {
        if (out[k] >= '0' && out[k] <= '9') {
            if (out[k] < '9') { out[k] = (char)(out[k] + 1); return; }
            out[k] = '0';
        }
    }
}

static int prb_exists(struct lp_state *s, const char *base, uint32_t *sz_out) {
    char tail[64], path[96];
    lp_make_name(tail, base, ".MP4");
    lp_join2(tail, (int)sizeof(tail), "/PRIVATE/M4ROOT/CLIP/", tail);
    if (lp_fsys_path(s, path, (int)sizeof(path), tail) <= 0) return 0;
    uint64_t sz64 = 0u;
    if (lp_fsys_stat_path(path, &sz64, NULL, NULL) != 0) return 0;
    if (sz_out) *sz_out = (uint32_t)sz64;
    return 1;
}

static int prb_clip_dur_raw(struct lp_state *s, const char *base, uint32_t mp4_lo, uint32_t *d_out, uint32_t *ts_out) {
    *d_out = 0u; *ts_out = 0u;
    if (mp4_lo < 512u) return 0;
    char tail[64], path[96];
    lp_make_name(tail, base, ".MP4");
    lp_join2(tail, (int)sizeof(tail), "/PRIVATE/M4ROOT/CLIP/", tail);
    if (lp_fsys_path(s, path, (int)sizeof(path), tail) <= 0) return 0;
    uint8_t *buf = (uint8_t *)lp_mmap_anon(16384u);
    if (!buf) return 0;
    int ok = 0;
    uint32_t h = 0u;
    if (lp_fsys_open(path, &h, 1) == 0) {
        uint32_t len = 16384u;
        if (len > mp4_lo) len = mp4_lo;
        uint64_t pos = 0u;
        if (lp_fsys_seek(h, (int64_t)(mp4_lo - len), 0, &pos) == 0) {
            uint32_t got = 0u;
            while (got < len) {
                int r = lp_fsys_read(h, buf + got, (int32_t)(len - got));
                if (r <= 0) break;
                got += (uint32_t)r;
            }
            for (uint32_t i = 0u; i + 32u <= got; ++i) {
                if (buf[i] == 'm' && buf[i+1] == 'v' && buf[i+2] == 'h' && buf[i+3] == 'd') {
                    if (buf[i+4] == 1u) {
                        *ts_out = prb_be32(buf + i + 24u);
                        *d_out  = prb_be32(buf + i + 28u);
                    } else {
                        *ts_out = prb_be32(buf + i + 16u);
                        *d_out  = prb_be32(buf + i + 20u);
                    }
                    ok = 1;
                    break;
                }
            }
        }
        (void)lp_fsys_close(h);
    }
    lp_munmap_anon(buf, 16384u);
    return ok;
}

static int prb_scan_dsc(struct lp_state *s, char *name_out, uint32_t *sz_out, uint32_t *stamp_out) {
    if (!s->fsys_ready || !s->sd_letter) return -1;
    uint8_t *fb = (uint8_t *)lp_mmap_anon(LP_FIND_BYTES);
    uint8_t *fb2 = (uint8_t *)lp_mmap_anon(LP_FIND_BYTES);
    if (!fb || !fb2) {
        if (fb) lp_munmap_anon(fb, LP_FIND_BYTES);
        if (fb2) lp_munmap_anon(fb2, LP_FIND_BYTES);
        return -2;
    }
    int found = 0;
    uint32_t best_sz = 0u, best_stamp = 0u;
    char best[32];
    best[0] = 0;
    char pat[96];
    int rc = 0;
    if (lp_fsys_path(s, pat, (int)sizeof(pat), "/DCIM/*") <= 0) rc = -3;
    if (rc == 0) rc = lp_fsys_find_first(pat, 0x80u, fb);
    int g1 = 0;
    while (rc == 0 && g1++ < 32) {
        const char *dn = lp_fb_name(fb);
        if ((fb[0x26] & 0x10u) && dn[0] && dn[0] != '.') {
            char tail[96], full[96];
            lp_join2(tail, (int)sizeof(tail), "/DCIM/", dn);
            lp_join2(tail, (int)sizeof(tail), tail, "/*.JPG");
            if (lp_fsys_path(s, full, (int)sizeof(full), tail) > 0) {
                int r2 = lp_fsys_find_first(full, 0x80u, fb2);
                int g2 = 0;
                while (r2 == 0 && g2++ < 64) {
                    const char *nm = lp_fb_name(fb2);
                    if (!(fb2[0x26] & 0x10u) && nm[0] == 'D' && nm[1] == 'S' && nm[2] == 'C') {
                        uint32_t lo = lp_rd32(fb2 + 8);
                        uint32_t stamp = lp_rd32(fb2 + 0x14);
                        if (stamp == 0u) stamp = lp_rd32(fb2 + 0x10);
                        int ok = 1;
                        if (s->prb_dsc_have && stamp <= s->prb_dsc_stamp) ok = 0;
                        if (ok && (!found || stamp >= best_stamp)) {
                            found = 1;
                            best_stamp = stamp;
                            best_sz = lo;
                            int q = 0;
                            while (nm[q] && q < 30) { best[q] = nm[q]; ++q; }
                            best[q] = 0;
                        }
                    }
                    r2 = lp_fsys_find_next(fb2);
                }
            }
        }
        rc = lp_fsys_find_next(fb);
    }
    lp_munmap_anon(fb, LP_FIND_BYTES);
    lp_munmap_anon(fb2, LP_FIND_BYTES);
    if (found) {
        lp_copy(name_out, 32, best);
        if (sz_out) *sz_out = best_sz;
        if (stamp_out) *stamp_out = best_stamp;
        return 1;
    }
    return 0;
}

/* helper: scan for new DSC until deadline_s2 (ms after t_s2); 1 found, 0 timeout */
static int prb_wait_dsc(struct lp_state *s, uint32_t t_s2, uint32_t deadline_ms, uint32_t *dsc_ms_out) {
    for (;;) {
        if (__atomic_load_n(&s->active, __ATOMIC_ACQUIRE) == 0u) return 0;
        char dn[32];
        uint32_t ds = 0u, dst = 0u;
        int dr = prb_scan_dsc(s, dn, &ds, &dst);
        if (dr == 1) {
            *dsc_ms_out = lp_now_ms() - t_s2;
            lp_log_kv("lp_tb_dsc", dn, dst, ds, *dsc_ms_out);
            lp_copy(s->prb_dsc, 16, dn);
            s->prb_dsc_stamp = dst;
            s->prb_dsc_have = 1u;
            return 1;
        }
        if ((int32_t)(lp_now_ms() - (t_s2 + deadline_ms)) >= 0) break;
        lp_nanosleep_ms(40u);
    }
    lp_log_kv("lp_tb_dsno", "", 0u, 0u, 0u);
    return 0;
}

/* one round; mode: 0 = wait DSC then start, 1 = wait DSC + 500ms then start,
 * 2 = gap 1400ms then start (no wait for DSC) */
static void prb_tb_round(struct lp_state *s, uint32_t round, uint32_t mode, char *cur) {
    char n1[12];
    prb_next_name(cur, n1);
    lp_log_kv("lp_tb_beg", n1, round, mode, 0u);

    int r1 = lp_key_inject(PRB_KEY_S1, 1u);
    lp_nanosleep_ms(150u);
    uint32_t t_s2 = lp_now_ms();
    int r2 = lp_key_inject(PRB_KEY_S2, 1u);
    lp_nanosleep_ms(90u);
    int r3 = lp_key_inject(PRB_KEY_S2, 0u);
    lp_nanosleep_ms(50u);
    int r4 = lp_key_inject(PRB_KEY_S1, 0u);
    uint32_t rb = 0u;
    if (r1) rb |= 1u;
    if (r2) rb |= 2u;
    if (r3) rb |= 4u;
    if (r4) rb |= 8u;
    lp_log_kv("lp_tb_s2", n1, 0u, rb, 0u);

    if (mode == 0u || mode == 1u) {
        uint32_t dms = 0u;
        prb_wait_dsc(s, t_s2, 10000u, &dms);
        if (mode == 1u) prb_sleep(s, 500u);
    } else {
        while ((int32_t)(lp_now_ms() - (t_s2 + 1400u)) < 0) {
            if (__atomic_load_n(&s->active, __ATOMIC_ACQUIRE) == 0u) return;
            lp_nanosleep_ms(15u);
        }
    }

    uint32_t t_start = lp_now_ms();
    int kr = prb_key_start();
    lp_log_kv("lp_tb_go", n1, t_start - t_s2, (uint32_t)(int32_t)kr, 0u);

    uint32_t ex_ms = 0u, ex_sz = 0u;
    int found = 0;
    uint32_t dl = t_start + 7000u;
    for (;;) {
        if (__atomic_load_n(&s->active, __ATOMIC_ACQUIRE) == 0u) return;
        if (prb_exists(s, n1, &ex_sz)) { ex_ms = lp_now_ms() - t_start; found = 1; break; }
        if ((int32_t)(lp_now_ms() - dl) >= 0) break;
        lp_nanosleep_ms(15u);
    }
    lp_log_kv(found ? "lp_tb_exist" : "lp_tb_exnone", n1, found ? ex_ms : 0xffffffffu, ex_sz, 0u);

    if (!found) {
        if (mode == 2u) { uint32_t d2 = 0u; prb_wait_dsc(s, t_s2, 14000u, &d2); }
        return;
    }

    uint32_t t_stop_at = t_start + ex_ms + 2600u;
    while ((int32_t)(lp_now_ms() - t_stop_at) < 0) {
        if (__atomic_load_n(&s->active, __ATOMIC_ACQUIRE) == 0u) return;
        lp_nanosleep_ms(15u);
    }
    uint32_t ts_stop = lp_now_ms();
    int k2 = lp_movie_toggle();
    lp_log_kv("lp_tb_stop", n1, ts_stop - t_s2, (uint32_t)(int32_t)k2, 0u);

    char cn2[12];
    lp_copy(cn2, 12, n1);
    uint32_t slo = 0u;
    int fin = 0;
    uint32_t fdl = lp_now_ms() + 9000u;
    for (;;) {
        char tn[12];
        uint32_t tl = 0u, th = 0u, tt = 0u;
        if (lp_clip_scan(s, tn, &tl, &th, &tt) == 1) { lp_copy(cn2, 12, tn); slo = tl; }
        if (slo >= 65536u && lp_clip_finalized(s, cn2, slo)) { fin = 1; break; }
        if ((int32_t)(lp_now_ms() - fdl) >= 0) break;
        if (__atomic_load_n(&s->active, __ATOMIC_ACQUIRE) == 0u) break;
        lp_nanosleep_ms(40u);
    }
    uint32_t dur = 0u, tsc = 0u;
    prb_clip_dur_raw(s, cn2, slo, &dur, &tsc);
    lp_log_kv("lp_tb_dur", cn2, dur, tsc, slo);
    lp_log_kv("lp_tb_fin", cn2, (uint32_t)fin, 0u, 0u);
    lp_copy(cur, 12, cn2);

    if (mode == 2u) { uint32_t d2 = 0u; prb_wait_dsc(s, t_s2, 14000u, &d2); }
}

static void prb_worker(void) {
    struct lp_state *s = LP_BSS;
    lp_log_kv("lp_pwgo", "", lp_now_ms(), 0u, 0u);
    prb_sleep(s, PRB_WARM_MS);
    if (__atomic_load_n(&s->active, __ATOMIC_ACQUIRE) == 0u) return;
    lp_log_kv("lp_pstart", "", lp_now_ms(), 0u, 0u);

    {
        char nm[32];
        uint32_t sz = 0u, st = 0u;
        int rr = prb_scan_dsc(s, nm, &sz, &st);
        lp_log_kv("lp_dfnd", "", (uint32_t)(rr < 0 ? -rr : rr), 0u, 0u);
        if (rr == 1) {
            lp_copy(s->prb_dsc, 16, nm);
            s->prb_dsc_stamp = st;
            s->prb_dsc_have = 1u;
            lp_log_kv("lp_dfloor", nm, st, sz, 0u);
        }
    }

    char cur[12];
    lp_copy(cur, 12, s->floor_name);
    lp_log_kv("lp_tb_floor", cur, 0u, 0u, 0u);

    for (uint32_t i = 0u; i < 3u; ++i) {
        if (__atomic_load_n(&s->active, __ATOMIC_ACQUIRE) == 0u) return;
        prb_tb_round(s, i, i, cur);
        prb_sleep(s, 1000u);
    }
    lp_log_kv("lp_pend", "", lp_now_ms(), 0u, 0u);
}

static void lp_worker_loop(void *arg) {
    (void)arg;
    struct lp_state *s = LP_BSS;
    lp_worker_demote();
    __atomic_store_n(&s->worker_alive, 1, __ATOMIC_RELEASE);
    prb_worker();
    __atomic_store_n(&s->worker_alive, 0, __ATOMIC_RELEASE);
    __atomic_store_n(&s->worker_exited, 0, __ATOMIC_RELEASE);
    lp_futex_wake(&s->worker_alive, 1);
    lp_log_kv("lp_pwexit", "", 0u, 0u, 0u);
}
