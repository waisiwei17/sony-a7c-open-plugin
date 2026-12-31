/* A7C MiShare sender (Everyone mode) - stage 1: mDNS browse for the phone.
 * Freestanding ARMv7 SMOD v2 for Sony ILCE-7C FW 2.00.
 *
 * Uses glibc only through the already-loaded libObj.so GOT (dlsym and
 * pthread_create), the same pattern as the earlier focus_bracket mod.
 */
#include <stdint.h>
#include <stddef.h>
#include "mdns_query.h"
#include "ikcp.h"
#include "zvc_sd.h"

typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;

extern unsigned char __smod_bss[];

#define MAPBUF_OFF 0x8000u
#define MAPBUF_SIZE 65536u
#define KHEAP_OFF 0x18000u
#define KHEAP_SIZE 0x10000u
#define FILEBUF_OFF 0x28000u
#define FILEBUF_SIZE 0x10000u
#define WORK_OFF 0x38000u
#define WORK_SIZE 0x20000u

#define GOT_DLSYM          0x013D08D4u
#define GOT_DLOPEN         0x013D0D9Cu
#define GOT_PTHREAD_CREATE 0x013D065Cu

struct sockaddr_in {
    u16 sin_family;
    u16 sin_port;
    u32 sin_addr;
    u8  sin_zero[8];
};

struct ip_mreq {
    u32 imr_multiaddr;
    u32 imr_interface;
};

struct pollfd1 {
    int fd;
    short events;
    short revents;
};

struct timespec1 {
    u32 tv_sec;
    u32 tv_nsec;
};

struct State {
    volatile u32 started;
    u32 libobj_base;
    void *dlsym_fn;
    void *dlopen_fn;
    void *(*ds)(void *, const char *);
    int (*socket_)(int, int, int);
    int (*bind_)(int, const void *, unsigned int);
    int (*setsockopt_)(int, int, int, const void *, unsigned int);
    long (*sendto_)(int, const void *, unsigned long, int, const void *, unsigned int);
    long (*recvfrom_)(int, void *, unsigned long, int, void *, unsigned int *);
    int (*connect_)(int, const void *, unsigned int);
    int (*getsockname_)(int, void *, unsigned int *);
    int (*poll_)(void *, unsigned long, int);
    int (*ioctl_)(int, unsigned long, void *);
    int (*clock_gettime_)(int, void *);
    void *(*malloc_fn)(size_t);
    void (*free_fn)(void *);
    long (*time_fn)(long *);
    int (*gettimeofday_fn)(void *, void *);
    void *crypto;
    void *(*evp_ctx_new)(void);
    void (*evp_ctx_free)(void *);
    const void *(*evp_aes256)(void);
    const void *(*evp_aes128)(void);
    int (*evp_enc_init)(void *, const void *, void *, const void *, const void *);
    int (*evp_enc_update)(void *, void *, int *, const void *, int);
    int (*evp_enc_final)(void *, void *, int *);
    int (*evp_dec_init)(void *, const void *, void *, const void *, const void *);
    int (*evp_dec_update)(void *, void *, int *, const void *, int);
    int (*evp_dec_final)(void *, void *, int *);
    int (*evp_ctrl)(void *, int, int, void *);
    const void *(*evp_sha256)(void);
    unsigned char *(*hmac_fn)(const void *, const void *, int, const void *,
                              unsigned long, unsigned char *, unsigned int *);
    void *(*ec_key_new)(int);
    int (*ec_key_gen)(void *);
    const void *(*ec_get_pub)(const void *);
    const void *(*ec_get_group)(const void *);
    unsigned long (*ec_point_oct)(const void *, const void *, int, void *,
                                  unsigned long, void *);
    void *(*ec_point_new)(const void *);
    int (*ec_point_set_oct)(const void *, void *, const void *, unsigned long, void *);
    int (*ecdh_compute)(void *, unsigned long, const void *, const void *, void *);
    void (*ec_key_free)(void *);
    void (*ec_point_free)(void *);
    void *ec_key;
    u8 ag_nonce[32];
    u8 ag_point[65];
    u8 key[32];
    u32 key_set;
    u32 remote;
    u32 full;
    void *kcp;
    int main_sock;
    u32 channel;
    u32 kcpout_n;
    u32 kcpin_n;
    u16 lane_port;
    u16 lane_count;
    u8 lane_key[16];
    int lanes[8];
    u8 task[32];
    int tasklen;
    u32 fsize;
    char fname[256];
    int photo_fd;
    u32 photo_handle;
    int photo_use_fsys;
    struct zvc_fsys_api fsys;
    u8 plain[4096];
    u8 proxybuf[2048];
    int logfd;
    int netlog_fd;
    int mdns_sock;
    u32 localip;
    u32 peerip;
    u16 peerport;
    u32 found;
    u64 phone_ts;
    u64 ntp_ms;
    char peername[64];
    u8 buf[4096];
    u32 vu2_base;
    u32 fsys_base;
    u32 ui_tid;
    u32 gate;
    u32 hold_active;
    u32 hold_start;
    u32 hold_fired;
    u32 replay_guard;
    u32 ui_visible;
    u32 ui_confirm;
    u32 ui_cancel;
    u32 swallow_release;
    u32 send_busy;
    u32 mgr_save;
    u32 notify_save;
    u8 evsave[64];
    char cur_path[160];
    int cur_valid;
    char send_path[160];
    /* Integrated NFC WSC state (fields appended only, preserving existing offsets) */
    u32 nfc_installed;
    u32 nfc_base;
    u32 nfc_saved_got;
    u32 nfc_hook_calls;
    u32 nfc_rewrite_ok;
    u32 nfc_last_fail;
    int nfc_logfd_sd;
    int nfc_logfd_tmp;
};

extern u32 lyra_bss_addr(void);
#define ST ((struct State *)lyra_bss_addr())
#define MAPBUF ((char *)lyra_bss_addr() + MAPBUF_OFF)
typedef char a7c_state_size_check[(sizeof(struct State) <= MAPBUF_OFF) ? 1 : -1];

#define UI_OFF 0x58000u
struct UiState {
    u32 attached;
    u32 layer_id;
    u32 ticker_layer_id;
    void *system;
    void *layer;
    void *ticker_layer;
    u32 orig_ticker_vptr;
    u32 vtable[42];
    u8 panel_buf[512];
    u8 title_buf[1024];
    u8 hint_buf[1024];
    u8 ticker_buf[512];
};
#define UI ((struct UiState *)((u8 *)lyra_bss_addr() + UI_OFF))
typedef char a7c_ui_size_check[(sizeof(struct UiState) <= 0x8000u) ? 1 : -1];
typedef char a7c_ui_panel_align[(offsetof(struct UiState, panel_buf) % 4u) == 0u ? 1 : -1];

/* ---------- tiny freestanding libc bits ---------- */
void *memcpy(void *d, const void *s, size_t n)
{
    u8 *a = (u8 *)d; const u8 *b = (const u8 *)s;
    while (n--) *a++ = *b++;
    return d;
}
void *memset(void *d, int c, size_t n)
{
    u8 *a = (u8 *)d;
    while (n--) *a++ = (u8)c;
    return d;
}
void *memmove(void *d, const void *s, size_t n)
{
    u8 *a = (u8 *)d; const u8 *b = (const u8 *)s;
    if (a < b) { while (n--) *a++ = *b++; }
    else { a += n; b += n; while (n--) *--a = *--b; }
    return d;
}
int memcmp(const void *a, const void *b, size_t n)
{
    const u8 *x = a, *y = b;
    while (n--) { if (*x != *y) return (int)*x - (int)*y; x++; y++; }
    return 0;
}
size_t strlen(const char *s)
{
    const char *p = s; while (*p) p++; return (size_t)(p - s);
}

/* ---------- raw syscalls ---------- */
static long sys6(long n, long a, long b, long c, long d, long e, long f)
{
    register long r0 __asm__("r0") = a;
    register long r1 __asm__("r1") = b;
    register long r2 __asm__("r2") = c;
    register long r3 __asm__("r3") = d;
    register long r4 __asm__("r4") = e;
    register long r5 __asm__("r5") = f;
    __asm__ volatile("mov r7, %1\n\tsvc 0"
                     : "+r"(r0)
                     : "r"(n), "r"(r1), "r"(r2), "r"(r3), "r"(r4), "r"(r5)
                     : "memory", "cc", "r7");
    return r0;
}
static long sys3(long n, long a, long b, long c)
{
    register long r0 __asm__("r0") = a;
    register long r1 __asm__("r1") = b;
    register long r2 __asm__("r2") = c;
    __asm__ volatile("mov r7, %1\n\tsvc 0"
                     : "+r"(r0) : "r"(n), "r"(r1), "r"(r2)
                     : "memory", "cc", "r7");
    return r0;
}

/* ---------- logging to SD ---------- */
static void log_write(const char *b, int n);

static void log_str(const char *s)
{
    log_write(s, (int)strlen(s));
}
static void log_num(const char *label, u32 v)
{
    char b[96]; int i = 0;
    while (label[i] && i < 60) { b[i] = label[i]; i++; }
    b[i++] = '=';
    char t[16]; int n = 0;
    if (!v) t[n++] = '0';
    while (v) { t[n++] = (char)('0' + v % 10); v /= 10; }
    while (n) b[i++] = t[--n];
    b[i++] = '\n';
    log_write(b, i);
}
static void log_ip(const char *label, u32 ip)
{
    char b[96]; int i = 0;
    while (label[i] && i < 50) { b[i] = label[i]; i++; }
    b[i++] = '=';
    {
        const u8 *p = (const u8 *)&ip;
        int k;
        for (k = 0; k < 4; k++) {
            char t[4]; int n = 0; u32 v = p[k];
            if (!v) t[n++] = '0';
            while (v) { t[n++] = (char)('0' + v % 10); v /= 10; }
            while (n) b[i++] = t[--n];
            if (k != 3) b[i++] = '.';
        }
    }
    b[i++] = '\n';
    log_write(b, i);
}
static int log_open(void)
{
    int fd;
    ST->logfd = -1;
    if ((fd = (int)sys3(5, (long)"/mnt/mmca1/lyra.log", 0x441, 0666)) >= 0) goto ok;
    if ((fd = (int)sys3(5, (long)"/media/mmca1/lyra.log", 0x441, 0666)) >= 0) goto ok;
    if ((fd = (int)sys3(5, (long)"/mnt/sd/lyra.log", 0x441, 0666)) >= 0) goto ok;
    if ((fd = (int)sys3(5, (long)"/mnt/sdcard1/lyra.log", 0x441, 0666)) >= 0) goto ok;
    if ((fd = (int)sys3(5, (long)"/mnt/mmc/lyra.log", 0x441, 0666)) >= 0) goto ok;
    if ((fd = (int)sys3(5, (long)"/media/sd/lyra.log", 0x441, 0666)) >= 0) goto ok;
    if ((fd = (int)sys3(5, (long)"/tmp_bt/lyra.log", 0x441, 0666)) >= 0) goto ok;
    fd = (int)sys3(5, (long)"/tmp/lyra.log", 0x441, 0666);
ok:
    ST->logfd = fd;
    return fd;
}

/* ---------- /proc/self/maps -> libObj.so ELF base ---------- */
static int hx(int c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}
static int has_sub(const char *h, long n, const char *needle)
{
    long i; long m = (long)strlen(needle);
    for (i = 0; i + m <= n; i++) {
        if (h[i] == '\n' || h[i] == '\0') break;
        if (memcmp(h + i, needle, m) == 0) return 1;
    }
    return 0;
}
static u32 parse_hex_u32(const char **pp)
{
    const char *p = *pp; u32 v = 0; int d;
    while ((d = hx(*p)) >= 0) { v = (v << 4) | (u32)d; p++; }
    *pp = p;
    return v;
}
static u32 find_lib_base_named(const char *needle)
{
    int fd = (int)sys3(5, (long)"/proc/self/maps", 0, 0);
    long total = 0;
    if (fd < 0) return 0;
    while (total < (long)MAPBUF_SIZE - 1) {
        long n = sys3(3, fd, (long)(MAPBUF + total), (long)MAPBUF_SIZE - 1 - total);
        if (n <= 0) break;
        total += n;
    }
    sys3(6, fd, 0, 0);
    MAPBUF[total] = 0;
    for (long i = 0; i < total; i++) {
        if (i != 0 && MAPBUF[i - 1] != '\n') continue;
        if (!has_sub(MAPBUF + i, total - i, needle)) continue;
        const char *p = MAPBUF + i;
        u32 start = parse_hex_u32(&p);
        while (*p && *p != ' ') p++;
        while (*p == ' ') p++;
        while (*p && *p != ' ') p++;      /* perms */
        while (*p == ' ') p++;
        u32 off = parse_hex_u32(&p);
        u32 base = start - off;
        if (base < 0x1000u || (base & 0xFFFu)) return 0;
        if (*(volatile u32 *)(uintptr_t)base != 0x464C457Fu) return 0;
        return base;
    }
    return 0;
}

static u32 find_libobj_base(void)
{
    return find_lib_base_named("libObj.so");
}

static int get_syms(void)
{
    ST->dlsym_fn = (void *)*(volatile u32 *)(uintptr_t)(ST->libobj_base + GOT_DLSYM);
    ST->dlopen_fn = (void *)*(volatile u32 *)(uintptr_t)(ST->libobj_base + GOT_DLOPEN);
    if (!ST->dlsym_fn) return -1;
    ST->ds = (void *(*)(void *, const char *))ST->dlsym_fn;
    ST->socket_ = (int (*)(int, int, int))ST->ds(0, "socket");
    ST->bind_ = (int (*)(int, const void *, unsigned int))ST->ds(0, "bind");
    ST->setsockopt_ = (int (*)(int, int, int, const void *, unsigned int))ST->ds(0, "setsockopt");
    ST->sendto_ = (long (*)(int, const void *, unsigned long, int, const void *, unsigned int))ST->ds(0, "sendto");
    ST->recvfrom_ = (long (*)(int, void *, unsigned long, int, void *, unsigned int *))ST->ds(0, "recvfrom");
    ST->connect_ = (int (*)(int, const void *, unsigned int))ST->ds(0, "connect");
    ST->getsockname_ = (int (*)(int, void *, unsigned int *))ST->ds(0, "getsockname");
    ST->poll_ = (int (*)(void *, unsigned long, int))ST->ds(0, "poll");
    ST->ioctl_ = (int (*)(int, unsigned long, void *))ST->ds(0, "ioctl");
    ST->clock_gettime_ = (int (*)(int, void *))ST->ds(0, "clock_gettime");
    ST->malloc_fn = (void *(*)(size_t))ST->ds(0, "malloc");
    ST->free_fn = (void (*)(void *))ST->ds(0, "free");
    ST->time_fn = (long (*)(long *))ST->ds(0, "time");
    ST->gettimeofday_fn = (int (*)(void *, void *))ST->ds(0, "gettimeofday");
    return (ST->socket_ && ST->bind_ && ST->setsockopt_ && ST->sendto_ &&
            ST->recvfrom_ && ST->connect_ && ST->getsockname_ && ST->poll_ &&
            ST->malloc_fn && ST->free_fn) ? 0 : -1;
}

/* viewUnified2 FW 2.00 playback state functions (from PBFocus200). */
#define VU2_IS_PB_OPEN  0x49E953u
#define VU2_GET_PVB     0x4A14F1u
#define VU2_GET_MENU    0x4A0D79u
#define VU2_GET_CAUTION 0x4A1839u

static int playback_gate(void)
{
    u32 b = ST->vu2_base;
    int v;
    if (!b) return 0;
    v = ((int (*)(void))(uintptr_t)(b + VU2_IS_PB_OPEN))();
    if (!v) return 0;
    v = ((int (*)(void))(uintptr_t)(b + VU2_GET_PVB))();
    if (v != 0x10) return 0;
    v = ((int (*)(void))(uintptr_t)(b + VU2_GET_MENU))();
    if (v) return 0;
    v = ((int (*)(void))(uintptr_t)(b + VU2_GET_CAUTION))();
    if (v) return 0;
    return 1;
}

void *malloc(size_t n)
{
    if (!ST->malloc_fn) return 0;
    return ST->malloc_fn(n);
}
void free(void *p)
{
    if (p && ST->free_fn) ST->free_fn(p);
}
int printf(const char *fmt, ...) { (void)fmt; return 0; }
int vsprintf(char *s, const char *fmt, ...) { (void)s; (void)fmt; return 0; }
void abort(void) { for (;;) { } }

static int crypto_init(void)
{
    void *(*dl)(const char *, int) = (void *(*)(const char *, int))ST->dlopen_fn;
    if (!dl) { log_str("no dlopen ptr\n"); return -1; }
    ST->crypto = dl("libcrypto.so.1.1", 2);
    if (!ST->crypto) ST->crypto = dl("/usr/lib/libcrypto.so.1.1", 2);
    if (!ST->crypto) ST->crypto = dl("libcrypto.so.3", 2);
    if (!ST->crypto) { log_str("dlopen libcrypto failed\n"); return -1; }
    ST->evp_ctx_new = (void *(*)(void))ST->ds(ST->crypto, "EVP_CIPHER_CTX_new");
    ST->evp_ctx_free = (void (*)(void *))ST->ds(ST->crypto, "EVP_CIPHER_CTX_free");
    ST->evp_aes256 = (const void *(*)(void))ST->ds(ST->crypto, "EVP_aes_256_gcm");
    ST->evp_aes128 = (const void *(*)(void))ST->ds(ST->crypto, "EVP_aes_128_gcm");
    ST->evp_enc_init = (int (*)(void *, const void *, void *, const void *, const void *))ST->ds(ST->crypto, "EVP_EncryptInit_ex");
    ST->evp_enc_update = (int (*)(void *, void *, int *, const void *, int))ST->ds(ST->crypto, "EVP_EncryptUpdate");
    ST->evp_enc_final = (int (*)(void *, void *, int *))ST->ds(ST->crypto, "EVP_EncryptFinal_ex");
    ST->evp_dec_init = (int (*)(void *, const void *, void *, const void *, const void *))ST->ds(ST->crypto, "EVP_DecryptInit_ex");
    ST->evp_dec_update = (int (*)(void *, void *, int *, const void *, int))ST->ds(ST->crypto, "EVP_DecryptUpdate");
    ST->evp_dec_final = (int (*)(void *, void *, int *))ST->ds(ST->crypto, "EVP_DecryptFinal_ex");
    ST->evp_ctrl = (int (*)(void *, int, int, void *))ST->ds(ST->crypto, "EVP_CIPHER_CTX_ctrl");
    ST->evp_sha256 = (const void *(*)(void))ST->ds(ST->crypto, "EVP_sha256");
    ST->hmac_fn = (unsigned char *(*)(const void *, const void *, int, const void *,
                                      unsigned long, unsigned char *, unsigned int *))ST->ds(ST->crypto, "HMAC");
    ST->ec_key_new = (void *(*)(int))ST->ds(ST->crypto, "EC_KEY_new_by_curve_name");
    ST->ec_key_gen = (int (*)(void *))ST->ds(ST->crypto, "EC_KEY_generate_key");
    ST->ec_get_pub = (const void *(*)(const void *))ST->ds(ST->crypto, "EC_KEY_get0_public_key");
    ST->ec_get_group = (const void *(*)(const void *))ST->ds(ST->crypto, "EC_KEY_get0_group");
    ST->ec_point_oct = (unsigned long (*)(const void *, const void *, int, void *, unsigned long, void *))ST->ds(ST->crypto, "EC_POINT_point2oct");
    ST->ec_point_new = (void *(*)(const void *))ST->ds(ST->crypto, "EC_POINT_new");
    ST->ec_point_set_oct = (int (*)(const void *, void *, const void *, unsigned long, void *))ST->ds(ST->crypto, "EC_POINT_oct2point");
    ST->ecdh_compute = (int (*)(void *, unsigned long, const void *, const void *, void *))ST->ds(ST->crypto, "ECDH_compute_key");
    ST->ec_key_free = (void (*)(void *))ST->ds(ST->crypto, "EC_KEY_free");
    ST->ec_point_free = (void (*)(void *))ST->ds(ST->crypto, "EC_POINT_free");
    if (!ST->evp_ctx_new || !ST->evp_ctx_free || !ST->evp_aes256 || !ST->evp_aes128 ||
        !ST->evp_enc_init || !ST->evp_enc_update || !ST->evp_enc_final ||
        !ST->evp_dec_init || !ST->evp_dec_update || !ST->evp_dec_final || !ST->evp_ctrl ||
        !ST->evp_sha256 || !ST->hmac_fn || !ST->ec_key_new || !ST->ec_key_gen ||
        !ST->ec_get_pub || !ST->ec_get_group || !ST->ec_point_oct || !ST->ec_point_new ||
        !ST->ec_point_set_oct || !ST->ecdh_compute || !ST->ec_key_free || !ST->ec_point_free) {
        log_str("crypto symbol missing\n");
        return -1;
    }
    log_str("crypto init ok\n");
    return 0;
}

static u16 htons16(u16 x) { return (u16)((x >> 8) | (x << 8)); }
static u32 ip4(u32 a, u32 b, u32 c, u32 d)
{
    return a | (b << 8) | (c << 16) | (d << 24);
}

/* Raw-syscall UDP diagnostic log to a local PC address. No libc needed. */
static void log_write(const char *b, int n)
{
    struct sockaddr_in d;
    int fd;
    if (ST->logfd >= 0) sys3(4, ST->logfd, (long)b, n);
    fd = ST->netlog_fd;
    if (fd <= 0) {
        fd = (int)sys3(281, 2, 2, 0);       /* socket(AF_INET, SOCK_DGRAM, 0) */
        if (fd < 0) return;
        ST->netlog_fd = fd;
    }
    memset(&d, 0, sizeof(d));
    d.sin_family = 2;
    d.sin_port = htons16(55555);
    d.sin_addr = ip4(192, 168, 1, 211);
    (void)sys6(290, fd, (long)b, n, 0, (long)&d, 16);  /* sendto */
}

static void log_hex(const char *label, const u8 *d, int n)
{
    static const char hx[] = "0123456789abcdef";
    char b[400]; int i = 0, j;
    while (*label && i < 40) b[i++] = *label++;
    for (j = 0; j < n && i < 395; j++) {
        b[i++] = hx[(d[j] >> 4) & 15];
        b[i++] = hx[d[j] & 15];
    }
    b[i++] = '\n';
    log_write(b, i);
}

/* v1.0.2: prefer Wi-Fi Direct P2P / camera hotspot interface (p2p* or 192.168.49.*),
 * else wlan* (SoftAP on wlan0 or home Wi-Fi STA), then legacy route-based fallback.
 * Logs every AF_INET interface IP so hotspot topology can be verified from lyra.log. */
static u32 get_local_ip(void)
{
    struct sockaddr_in a;
    unsigned int alen = 16;
    int fd;
    u32 best_p2p = 0, best_wlan = 0;
    void *list = 0;
    int (*gif)(void **) = (int (*)(void **))ST->ds(0, "getifaddrs");
    void (*fif)(void *) = (void (*)(void *))ST->ds(0, "freeifaddrs");

    if (gif && fif && gif(&list) == 0 && list) {
        char *ifa = (char *)list;
        int guard = 0;
        while (ifa && guard++ < 64) {
            char *nm = *(char **)(ifa + 4);
            char *sa = *(char **)(ifa + 12);
            if (sa && *(u16 *)sa == 2) {
                u32 ip = *(u32 *)(sa + 4);
                const u8 *p = (const u8 *)&ip;
                log_ip(nm ? nm : "if", ip);
                if (ip != 0 && p[0] != 127) {
                    if (nm && nm[0] == 'p' && nm[1] == '2' && nm[2] == 'p') {
                        if (!best_p2p) best_p2p = ip;
                    } else if (p[0] == 192 && p[1] == 168 && p[2] == 49) {
                        if (!best_p2p) best_p2p = ip;
                    } else if (nm && nm[0] == 'w' && nm[1] == 'l' && nm[2] == 'a' && nm[3] == 'n') {
                        if (!best_wlan) best_wlan = ip;
                    }
                }
            }
            ifa = *(char **)ifa;
        }
        fif(list);
    }
    if (best_p2p) { ST->localip = best_p2p; log_str("localip pick=p2p/go\n"); return ST->localip; }
    if (best_wlan) { ST->localip = best_wlan; log_str("localip pick=wlan\n"); return ST->localip; }

    fd = ST->socket_(2, 2, 0);
    if (fd < 0) return 0;
    memset(&a, 0, sizeof(a));
    a.sin_family = 2;
    a.sin_port = htons16(80);
    a.sin_addr = 0x08080808u;
    if (ST->connect_(fd, &a, 16) == 0) {
        if (ST->getsockname_(fd, &a, &alen) == 0) ST->localip = a.sin_addr;
    }
    if (!ST->localip && ST->ioctl_) {
        char ifr[40];
        memset(ifr, 0, sizeof(ifr));
        memcpy(ifr, "wlan0", 5);
        if (ST->ioctl_(fd, 0x8915u, ifr) == 0)
            ST->localip = *(u32 *)(ifr + 20);
        if (!ST->localip) {
            memset(ifr, 0, sizeof(ifr));
            memcpy(ifr, "p2p0", 5);
            if (ST->ioctl_(fd, 0x8915u, ifr) == 0)
                ST->localip = *(u32 *)(ifr + 20);
        }
    }
    sys3(6, fd, 0, 0);
    log_str("localip pick=fallback\n");
    return ST->localip;
}

/* ---------- AppData TLV decode ---------- */
static int b64val(int c)
{
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+') return 62;
    if (c == '/') return 63;
    return -1;
}
static int b64decode(const u8 *in, int n, u8 *out, int cap)
{
    int v = 0, bits = 0, o = 0, i;
    for (i = 0; i < n; i++) {
        int c = in[i], d;
        if (c == '=') break;
        d = b64val(c);
        if (d < 0) break;
        v = (v << 6) | d; bits += 6;
        if (bits >= 8) { bits -= 8; if (o < cap) out[o++] = (u8)(v >> bits); }
    }
    return o;
}
static int appdata_decode(const u8 *d, int len, char *name, int namecap,
                          u16 *port, int *share)
{
    int start = 7, i;
    *port = 0; *share = 0; name[0] = 0;
    if (len < 7 || d[2] == 4 || d[2] == 14 || d[2] == 21) return 0;
    if (len >= 9 && d[1] == 0x41) start = 9;
    else {
        static const u8 widths[3] = {2, 2, 3};
        for (i = 0; i < 3; i++) if (d[1] & (1u << i)) start += widths[i];
    }
    i = start;
    while (i + 2 <= len) {
        int k = d[i], n = d[i + 1];
        const u8 *val = d + i + 2;
        if (i + 2 + n > len) break;
        if (k == 2) {
            int m = n < namecap - 1 ? n : namecap - 1;
            memcpy(name, val, m); name[m] = 0;
        } else if (k == 1 && n >= 1 && n <= 4) {
            *share = ((val[n - 1] & 0x80) != 0);
        } else if (k == 10 && n >= 3 && (val[0] & 1u)) {
            *port = (u16)((val[1] << 8) | val[2]);
        }
        i += 2 + n;
    }
    return (*port != 0);
}

/* ---------- mDNS browse ---------- */
static int try_appdata_packet(const u8 *data, int n, u32 src_ip)
{
    int i;
    u8 dec[512];
    char name[64];
    u16 port = 0; int share = 0;
    for (i = 0; i + 8 < n; i++) {
        if (memcmp(data + i, "AppData=", 8) == 0) {
            int j = i + 8, k = j;
            while (k < n && (b64val(data[k]) >= 0 || data[k] == '=')) k++;
            {
                int m = b64decode(data + j, k - j, dec, (int)sizeof(dec));
                if (m >= 7 && appdata_decode(dec, m, name, (int)sizeof(name),
                                              &port, &share) && share) {
                    ST->peerip = src_ip;
                    ST->peerport = port;
                    {
                        int z = 0; while (name[z] && z < 63) { ST->peername[z] = name[z]; z++; }
                        ST->peername[z] = 0;
                    }
                    ST->found = 1;
                    log_str("mdns AppData name="); log_str(ST->peername); log_str("\n");
                    log_ip("mdns peer ip", src_ip);
                    log_num("mdns lyra port", port);
                    for (i = 0; i + 3 < n; i++) {
                        if (data[i] == 'T' && data[i + 1] == 'S' && data[i + 2] == '=') {
                            u64 tv = 0; int p = i + 3;
                            while (p < n && data[p] >= '0' && data[p] <= '9') {
                                tv = tv * 10 + (u64)(data[p] - '0'); p++;
                            }
                            if (tv > 1000000000000ULL) ST->phone_ts = tv;
                            break;
                        }
                    }
                    if (ST->phone_ts) {
                        log_num("mdns TS hi", (u32)(ST->phone_ts >> 32));
                        log_num("mdns TS lo", (u32)ST->phone_ts);
                    }
                    return 1;
                }
            }
            break;
        }
    }
    return 0;
}

static void browse(void)
{
    int s;
    int one = 1, ttl = 255;
    struct sockaddr_in a, mcast, from;
    struct ip_mreq mr;
    int i;
    long n;
    u32 mcast_ip = ip4(224, 0, 0, 251);

    s = ST->socket_(2, 2, 0);
    if (s < 0) { log_str("socket fail\n"); return; }
    ST->mdns_sock = s;
    ST->setsockopt_(s, 1, 2, &one, 4);
    memset(&a, 0, sizeof(a));
    a.sin_family = 2; a.sin_port = htons16(5353); a.sin_addr = 0;
    if (ST->bind_(s, &a, 16) != 0) { log_str("bind 5353 fail\n"); return; }
    ST->setsockopt_(s, 0, 32, &ST->localip, 4);
    ST->setsockopt_(s, 0, 33, &ttl, 4);
    memset(&mr, 0, sizeof(mr));
    mr.imr_multiaddr = mcast_ip;
    mr.imr_interface = ST->localip;
    if (ST->setsockopt_(s, 0, 35, &mr, 8) != 0) { log_str("join mcast fail\n"); return; }
    memset(&mcast, 0, sizeof(mcast));
    mcast.sin_family = 2; mcast.sin_port = htons16(5353); mcast.sin_addr = mcast_ip;
    log_str("browse start\n");

    for (int round = 0; round < 60 && !ST->found; round++) {
        if ((round & 3) == 0)
            ST->sendto_(s, lyra_mdns_query, sizeof(lyra_mdns_query), 0, &mcast, 16);
        for (i = 0; i < 4 && !ST->found; i++) {
            struct pollfd1 pf;
            pf.fd = s; pf.events = 1; pf.revents = 0;
            int r = ST->poll_((void *)&pf, 1, 250);
            if (r == 1) {
                unsigned int flen = 16;
                memset(&from, 0, sizeof(from));
                n = ST->recvfrom_(s, ST->buf, sizeof(ST->buf), 0, &from, &flen);
                if (n > 0 && from.sin_addr != ST->localip &&
                    from.sin_addr != ip4(0, 0, 0, 0))
                    try_appdata_packet(ST->buf, (int)n, from.sin_addr);
            }
        }
    }
    if (ST->found) log_str("browse FOUND\n");
    else log_str("browse TIMEOUT\n");
}

/* ===================== stage 2a: protobuf helpers ===================== */
static int vget(const u8 *d, int n, int *ip, u64 *out)
{
    int p = *ip; u64 v = 0; int sh = 0; u8 c;
    while (p < n && sh < 64) {
        c = d[p++];
        v |= (u64)(c & 0x7F) << sh;
        if (!(c & 0x80)) { *out = v; *ip = p; return 0; }
        sh += 7;
    }
    return -1;
}
static int pb_next(const u8 *d, int n, int *pos, u32 *tag, u32 *wire,
                   u64 *iv, const u8 **bs, int *bl)
{
    int p = *pos; u64 key; int r;
    if (p >= n) return 0;
    r = vget(d, n, &p, &key); if (r) return -1;
    *tag = (u32)(key >> 3); *wire = (u32)(key & 7);
    *bs = 0; *bl = 0; *iv = 0;
    if (*wire == 0) {
        if (vget(d, n, &p, iv)) return -1;
    } else if (*wire == 2) {
        u64 L;
        if (vget(d, n, &p, &L) || L > (u64)(n - p)) return -1;
        *bs = d + p; *bl = (int)L; *iv = L; p += (int)L;
    } else if (*wire == 5) {
        if (p + 4 > n) return -1;
        *bs = d + p; *bl = 4; p += 4;
    } else if (*wire == 1) {
        if (p + 8 > n) return -1;
        *bs = d + p; *bl = 8; p += 8;
    } else return -1;
    *pos = p; return 1;
}
static int pb_get_bytes(const u8 *d, int n, u32 want, const u8 **bs, int *bl)
{
    int pos = 0, r; u32 tag, wire; u64 iv; const u8 *b; int l;
    while ((r = pb_next(d, n, &pos, &tag, &wire, &iv, &b, &l)) == 1)
        if (tag == want && wire == 2) { *bs = b; *bl = l; return 1; }
    return 0;
}
static int pb_get_int(const u8 *d, int n, u32 want, u64 *out)
{
    int pos = 0, r; u32 tag, wire; u64 iv; const u8 *b; int l;
    while ((r = pb_next(d, n, &pos, &tag, &wire, &iv, &b, &l)) == 1)
        if (tag == want && wire == 0) { *out = iv; return 1; }
    return 0;
}
static u32 pb_int_or(const u8 *d, int n, u32 want, u32 def)
{
    u64 v; return pb_get_int(d, n, want, &v) ? (u32)v : def;
}
static int pv(u8 *p, u64 v)
{
    int i = 0;
    do { u8 c = (u8)(v & 0x7F); v >>= 7; if (v) c |= 0x80; p[i++] = c; } while (v);
    return i;
}
static int put_int(u8 *p, u32 tag, u64 v)
{
    int n = pv(p, ((u64)tag << 3) | 0);
    return n + pv(p + n, v);
}
static int put_bytes(u8 *p, u32 tag, const u8 *d, int n)
{
    int o = pv(p, ((u64)tag << 3) | 2);
    o += pv(p + o, (u64)n);
    memcpy(p + o, d, n);
    return o + n;
}
static u16 be16(const u8 *p) { return (u16)(((u16)p[0] << 8) | p[1]); }
static u32 be32(const u8 *p)
{
    return ((u32)p[0] << 24) | ((u32)p[1] << 16) | ((u32)p[2] << 8) | p[3];
}
static u64 be64(const u8 *p)
{
    u64 v = 0; int i;
    for (i = 0; i < 8; i++) v = (v << 8) | p[i];
    return v;
}
static void pbe32(u8 *p, u32 v)
{
    p[0] = (u8)(v >> 24); p[1] = (u8)(v >> 16); p[2] = (u8)(v >> 8); p[3] = (u8)v;
}
static int x_tlv_put(u8 *out, u16 kind, u16 tag, const u8 *d, u32 n)
{
    out[0] = (u8)(kind >> 8); out[1] = (u8)kind;
    out[2] = (u8)(tag >> 8); out[3] = (u8)tag;
    pbe32(out + 4, n); memcpy(out + 8, d, n);
    return 8 + (int)n;
}
static int x_int_put(u8 *out, u16 tag, u32 v)
{
    u8 b[4]; pbe32(b, v); return x_tlv_put(out, 3, tag, b, 4);
}
static int x_bytes_put(u8 *out, u16 tag, const u8 *d, u32 n)
{
    return x_tlv_put(out, 5, tag, d, n);
}
static int x_frame_build(u8 *out, u16 kind, const u8 *f, int flen)
{
    int vlen = 10 + flen;
    out[0] = 1; out[1] = 1; out[2] = 0xff; out[3] = 0xff;
    pbe32(out + 4, (u32)vlen);
    out[8] = (u8)(kind >> 8); out[9] = (u8)kind;
    out[10] = 1; out[11] = 0;
    out[12] = out[8]; out[13] = out[9];
    pbe32(out + 14, (u32)flen);
    memcpy(out + 18, f, flen);
    return 18 + flen;
}
static int x_parse(const u8 *b, int n, u32 *kind, const u8 **f, int *flen)
{
    if (n < 18 || b[0] != 1 || b[1] != 1 || b[2] != 0xff || b[3] != 0xff ||
        be32(b + 4) != (u32)(n - 8) || be16(b + 10) != 0x0100 ||
        be16(b + 8) != be16(b + 12) || be32(b + 14) != (u32)(n - 18))
        return -1;
    *kind = be16(b + 8); *f = b + 18; *flen = n - 18;
    return 0;
}
static int x_get(const u8 *f, int flen, u16 want, const u8 **val, int *vl)
{
    int i = 0;
    while (i + 8 <= flen) {
        u16 tag = be16(f + i + 2); u32 n = be32(f + i + 4);
        if ((u64)i + 8 + n > (u64)flen) return 0;
        if (tag == want) { *val = f + i + 8; *vl = (int)n; return 1; }
        i += 8 + (int)n;
    }
    return 0;
}
static u64 x_num(const u8 *v, int n)
{
    u64 x = 0; int i;
    for (i = 0; i < n && i < 8; i++) x = (x << 8) | v[i];
    return x;
}
static int mesh_build(u8 *out, int kind, const u8 *body, int bn)
{
    out[0] = (u8)kind; out[1] = 4;
    out[2] = (u8)((bn + 4) >> 8); out[3] = (u8)(bn + 4);
    memcpy(out + 4, body, bn);
    return bn + 4;
}
static int mesh_ok(const u8 *m, int n, int kind)
{
    return n >= 4 && m[0] == kind && m[1] == 4 && be16(m + 2) == (u16)n;
}

/* ===================== stage 2a: crypto & KCP ===================== */
static int random_bytes(u8 *out, int n)
{
    int fd = (int)sys3(5, (long)"/dev/urandom", 0, 0);
    int got = 0;
    if (fd < 0) return -1;
    while (got < n) {
        long r = sys3(3, fd, (long)(out + got), n - got);
        if (r <= 0) break;
        got += (int)r;
    }
    sys3(6, fd, 0, 0);
    return got == n ? 0 : -1;
}
static u64 real_ms(void)
{
    struct { u32 sec, usec; } tv;
    if (ST->gettimeofday_fn && ST->gettimeofday_fn(&tv, 0) == 0 && tv.sec > 1000000000u)
        return (u64)tv.sec * 1000u + tv.usec / 1000u;
    if (ST->time_fn) {
        long t = ST->time_fn(0);
        if (t > 1000000000L) return (u64)t * 1000u;
    }
    if (ST->ntp_ms) return ST->ntp_ms;
    if (ST->phone_ts) return ST->phone_ts;
    return 0;
}
static u32 mono_ms(void)
{
    struct timespec1 ts;
    if (ST->clock_gettime_ && ST->clock_gettime_(1, &ts) == 0)
        return ts.tv_sec * 1000u + ts.tv_nsec / 1000000u;
    return 0;
}
static u64 ntp_query(u32 ip)
{
    u8 req[48], buf[128];
    struct sockaddr_in a, from;
    u32 end; int fd; unsigned int alen;
    fd = ST->socket_(2, 2, 0);
    if (fd < 0) return 0;
    memset(req, 0, sizeof(req)); req[0] = 0x1b;
    memset(&a, 0, sizeof(a));
    a.sin_family = 2; a.sin_port = htons16(123); a.sin_addr = ip;
    ST->sendto_(fd, req, 48, 0, &a, 16);
    end = mono_ms() + 1200;
    while ((int)(end - mono_ms()) > 0) {
        struct pollfd1 pf; pf.fd = fd; pf.events = 1; pf.revents = 0;
        if (ST->poll_((void *)&pf, 1, (int)(end - mono_ms())) > 0) {
            long n;
            alen = 16; memset(&from, 0, sizeof(from));
            n = ST->recvfrom_(fd, buf, sizeof(buf), 0, &from, &alen);
            if (n >= 48 && (buf[0] & 7) == 4) {
                u32 sec = be32(buf + 40), frac = be32(buf + 44);
                if (sec > 2208988800u + 1000000000u) {
                    sys3(6, fd, 0, 0);
                    return (u64)(sec - 2208988800u) * 1000u +
                           (((u64)frac * 1000u) >> 32);
                }
            }
        }
    }
    sys3(6, fd, 0, 0);
    return 0;
}
static void ntp_sync(void)
{
    u64 r = 0;
    log_str("ntp try\n");
    r = ntp_query(ip4(203, 107, 6, 88));
    if (!r) r = ntp_query(ip4(120, 25, 115, 20));
    if (!r) r = ntp_query(ip4(162, 159, 200, 1));
    if (!r) r = ntp_query(ip4(216, 239, 35, 0));
    if (r) {
        ST->ntp_ms = r;
        log_num("ntp hi", (u32)(r >> 32));
        log_num("ntp lo", (u32)r);
    } else log_str("ntp failed\n");
}
static int u64_dec(u64 v, u8 *out)
{
    static const u64 p10[20] = {
        1ULL, 10ULL, 100ULL, 1000ULL, 10000ULL, 100000ULL, 1000000ULL,
        10000000ULL, 100000000ULL, 1000000000ULL, 10000000000ULL,
        100000000000ULL, 1000000000000ULL, 10000000000000ULL,
        100000000000000ULL, 1000000000000000ULL, 10000000000000000ULL,
        100000000000000000ULL, 1000000000000000000ULL,
        10000000000000000000ULL
    };
    int i = 0, k, started = 0;
    for (k = 19; k >= 0; k--) {
        int d = 0;
        while (v >= p10[k]) { v -= p10[k]; d++; }
        if (d || started || k == 0) { out[i++] = (u8)('0' + d); started = 1; }
    }
    return i;
}

static const u8 hkdf_salt[32] = {
    0x5e,0xd5,0xa3,0xf8,0x36,0xf6,0xb5,0x4f,0x7b,0x1e,0xfa,0xd0,0x27,0x14,0xd5,0x17,
    0x7b,0x8a,0x1f,0x0f,0x19,0xe3,0x69,0xcc,0x0b,0xe8,0xd9,0x8b,0xa6,0x29,0x73,0x17
};

static int aes_seal(const u8 *key, int keylen, const u8 *pt, int n, u8 *out, int cap)
{
    void *ctx; const void *cipher; int l = 0, l2 = 0, total = 0;
    u8 nonce[12];
    if (n < 0 || cap < n + 28) return -1;
    if (random_bytes(nonce, 12)) return -1;
    ctx = ST->evp_ctx_new();
    if (!ctx) return -1;
    cipher = (keylen == 16) ? ST->evp_aes128() : ST->evp_aes256();
    if (ST->evp_enc_init(ctx, cipher, 0, 0, 0) != 1) goto fail;
    if (ST->evp_ctrl(ctx, 9, 12, 0) != 1) goto fail;
    if (ST->evp_enc_init(ctx, 0, 0, key, nonce) != 1) goto fail;
    if (ST->evp_enc_update(ctx, out + 12, &l, pt, n) != 1) goto fail;
    if (ST->evp_enc_final(ctx, out + 12 + l, &l2) != 1) goto fail;
    total = l + l2;
    if (ST->evp_ctrl(ctx, 0x10, 16, out + 12 + total) != 1) goto fail;
    memcpy(out, nonce, 12);
    ST->evp_ctx_free(ctx);
    return total + 28;
fail:
    ST->evp_ctx_free(ctx);
    return -1;
}
static int aes_open(const u8 *key, int keylen, const u8 *packet, int n, u8 *out, int cap)
{
    void *ctx; const void *cipher; int l = 0, l2 = 0, ctlen;
    if (n < 28) return -1;
    ctlen = n - 28;
    if (ctlen > cap) return -1;
    ctx = ST->evp_ctx_new();
    if (!ctx) return -1;
    cipher = (keylen == 16) ? ST->evp_aes128() : ST->evp_aes256();
    if (ST->evp_dec_init(ctx, cipher, 0, 0, 0) != 1) goto fail;
    if (ST->evp_ctrl(ctx, 9, 12, 0) != 1) goto fail;
    if (ST->evp_dec_init(ctx, 0, 0, key, packet) != 1) goto fail;
    if (ST->evp_dec_update(ctx, out, &l, packet + 12, ctlen) != 1) goto fail;
    if (ST->evp_ctrl(ctx, 0x11, 16, (void *)(packet + n - 16)) != 1) goto fail;
    if (ST->evp_dec_final(ctx, out + l, &l2) != 1) goto fail;
    ST->evp_ctx_free(ctx);
    return l + l2;
fail:
    ST->evp_ctx_free(ctx);
    return -1;
}
static int hkdf32(const u8 *ikm, int ikmlen, const u8 *info64, u8 *out32)
{
    u8 prk[32], buf[65]; unsigned int mdlen;
    mdlen = 32;
    if (!ST->hmac_fn(ST->evp_sha256(), hkdf_salt, 32, ikm, (unsigned long)ikmlen,
                     prk, &mdlen) || mdlen != 32) return -1;
    memcpy(buf, info64, 64); buf[64] = 1;
    mdlen = 32;
    if (!ST->hmac_fn(ST->evp_sha256(), prk, 32, buf, 65, out32, &mdlen) || mdlen != 32)
        return -1;
    return 0;
}
static int ag_begin(void)
{
    if (ST->ec_key) ST->ec_key_free(ST->ec_key);
    ST->ec_key = ST->ec_key_new(415);
    if (!ST->ec_key) { log_str("ag ec_key_new fail\n"); return -1; }
    if (ST->ec_key_gen(ST->ec_key) != 1) { log_str("ag keygen fail\n"); return -1; }
    if (ST->ec_point_oct(ST->ec_get_group(ST->ec_key), ST->ec_get_pub(ST->ec_key),
                         4, ST->ag_point, 65, 0) != 65) {
        log_str("ag point2oct fail\n"); return -1;
    }
    if (random_bytes(ST->ag_nonce, 32)) { log_str("ag nonce fail\n"); return -1; }
    return 0;
}
static int ag_make_offer(u8 *out)
{
    u8 kp[96], suite[256], wrap[300], prop[360]; int k = 0, s = 0, w = 0, p = 0, o = 0;
    k += put_int(kp + k, 1, 1);
    k += put_bytes(kp + k, 2, ST->ag_point, 65);
    s += put_int(suite + s, 1, 1);
    s += put_bytes(suite + s, 2, ST->ag_nonce, 32);
    s += put_int(suite + s, 3, 32);
    s += put_int(suite + s, 4, 2);
    s += put_bytes(suite + s, 5, kp, k);
    w = put_bytes(wrap, 1, suite, s);
    p = put_int(prop, 1, 1);
    p += put_bytes(prop + p, 2, wrap, w);
    o += put_int(out + o, 1, 5);
    o += put_int(out + o, 2, 6);
    o += put_bytes(out + o, 8, prop, p);
    return o;
}
static int ag_finish(const u8 *offer, int n)
{
    const u8 *phase, *wrap, *suite, *kp, *po, *nonce; int phl, wl, sl, kl, pol, nl;
    u64 v; const void *grp; void *pt; u8 shared[32], info[64]; int slen;
    if (!pb_get_int(offer, n, 1, &v) || v != 5) { log_str("auth outer1\n"); return -1; }
    if (!pb_get_int(offer, n, 2, &v) || v != 6) { log_str("auth outer2\n"); return -1; }
    if (!pb_get_bytes(offer, n, 8, &phase, &phl)) { log_str("auth phase missing\n"); return -1; }
    if (!pb_get_int(phase, phl, 1, &v) || v != 2) { log_str("auth phase !=\n"); return -1; }
    if (!pb_get_bytes(phase, phl, 3, &wrap, &wl)) { log_str("auth wrap missing\n"); return -1; }
    if (!pb_get_bytes(wrap, wl, 1, &suite, &sl)) { log_str("auth suite missing\n"); return -1; }
    if (!pb_get_int(suite, sl, 1, &v) || v != 1 ||
        !pb_get_int(suite, sl, 3, &v) || v != 32 ||
        !pb_get_int(suite, sl, 4, &v) || v != 2) { log_str("auth suite fields\n"); return -1; }
    if (!pb_get_bytes(suite, sl, 2, &nonce, &nl) || nl != 32) { log_str("auth nonce\n"); return -1; }
    if (!pb_get_bytes(suite, sl, 5, &kp, &kl)) { log_str("auth kp\n"); return -1; }
    if (!pb_get_int(kp, kl, 1, &v) || v != 1 ||
        !pb_get_bytes(kp, kl, 2, &po, &pol) || pol != 65 || po[0] != 4) {
        log_str("auth point\n"); return -1;
    }
    grp = ST->ec_get_group(ST->ec_key);
    pt = ST->ec_point_new(grp);
    if (!pt) { log_str("auth point_new fail\n"); return -1; }
    if (ST->ec_point_set_oct(grp, pt, po, 65, 0) != 1) {
        ST->ec_point_free(pt); log_str("auth oct2point fail\n"); return -1;
    }
    slen = ST->ecdh_compute(shared, 32, pt, ST->ec_key, 0);
    ST->ec_point_free(pt);
    if (slen != 32) { log_str("auth ecdh fail\n"); return -1; }
    memcpy(info, ST->ag_nonce, 32);
    memcpy(info + 32, nonce, 32);
    if (hkdf32(shared, 32, info, ST->key)) { log_str("auth hkdf fail\n"); return -1; }
    ST->key_set = 1;
    if (ST->ec_key) { ST->ec_key_free(ST->ec_key); ST->ec_key = 0; }
    return 0;
}

static int kcp_out_cb(const char *buf, int len, ikcpcb *kcp, void *user)
{
    struct sockaddr_in a;
    (void)kcp; (void)user;
    if (ST->kcpout_n < 8) {
        log_num("kcp_out len", (u32)len);
        ST->kcpout_n++;
    }
    memset(&a, 0, sizeof(a));
    a.sin_family = 2; a.sin_port = htons16(ST->peerport); a.sin_addr = ST->peerip;
    {
        long rr = ST->sendto_(ST->main_sock, buf, (unsigned long)len, 0, &a, 16);
        if (ST->kcpout_n <= 8) log_num("kcp_sendto rc", (u32)rr);
        return rr == len ? 0 : -1;
    }
}
static int kcp_start(void)
{
    struct sockaddr_in a;
    int one = 1;
    if (ST->mdns_sock >= 0) { sys3(6, ST->mdns_sock, 0, 0); ST->mdns_sock = -1; }
    log_str("kcp: closing mdns / opening socket\n");
    ST->main_sock = ST->socket_(2, 2, 0);
    if (ST->main_sock < 0) { log_str("main socket fail\n"); return -1; }
    ST->setsockopt_(ST->main_sock, 1, 2, &one, 4);
    memset(&a, 0, sizeof(a));
    a.sin_family = 2; a.sin_port = 0; a.sin_addr = ST->localip;
    if (ST->bind_(ST->main_sock, &a, 16) != 0) { log_str("main bind fail\n"); return -1; }
    log_str("kcp: bind ok\n");
    {
        struct sockaddr_in me; unsigned int ml = 16;
        memset(&me, 0, sizeof(me));
        if (ST->getsockname_(ST->main_sock, &me, &ml) == 0)
            log_num("kcp localport", (u32)htons16(me.sin_port));
    }
    memset(&a, 0, sizeof(a));
    a.sin_family = 2; a.sin_port = htons16(ST->peerport); a.sin_addr = ST->peerip;
    if (ST->connect_(ST->main_sock, &a, 16) != 0) { log_str("main connect fail\n"); return -1; }
    log_str("kcp: connect ok\n");
    ST->remote = 0; ST->full = 0x170002; ST->key_set = 0;
    ST->kcp = ikcp_create(0x12345678u, 0);
    if (!ST->kcp) { log_str("ikcp_create fail\n"); return -1; }
    log_str("kcp: ikcp_create ok\n");
    ikcp_setoutput(ST->kcp, kcp_out_cb);
    ikcp_nodelay(ST->kcp, 1, 10, 2, 1);
    ikcp_wndsize(ST->kcp, 4096, 4096);
    ikcp_update(ST->kcp, 0);
    log_str("kcp: started\n");
    return 0;
}
static void kcp_tick(void)
{
    if (!ST->kcp) return;
    ikcp_update(ST->kcp, mono_ms());
    ikcp_flush(ST->kcp);
}
static int kcp_send(const u8 *d, int n)
{
    int r = ikcp_send(ST->kcp, (const char *)d, n);
    if (r < 0) log_num("ikcp_send err", (u32)r);
    kcp_tick();
    return r;
}
static int next_message(u32 timeout)
{
    u32 end = mono_ms() + timeout;
    for (;;) {
        if (!ST->started) return 0;
        int ps = ikcp_peeksize(ST->kcp);
        if (ps > 0) {
            int r;
            if (ST->kcpin_n <= 8) log_num("next ps", (u32)ps);
            if (ps > (int)sizeof(ST->buf)) { log_num("recv too big", (u32)ps); return -1; }
            r = ikcp_recv(ST->kcp, (char *)ST->buf, ps);
            if (ST->kcpin_n <= 8) {
                log_num("recv msg len", (u32)r);
                log_num("recv msg0", (u32)ST->buf[0]);
            }
            if (r > 0) return r;
            continue;
        }
        if ((int)(end - mono_ms()) <= 0) return 0;
        kcp_tick();
        {
            u32 rem = end - mono_ms(); int wait = (int)rem;
            struct pollfd1 pf; u8 pkt[2048]; unsigned int alen = 16;
            struct sockaddr_in from; long nr;
            if (wait > 50) wait = 50;
            if (wait < 1) wait = 1;
            pf.fd = ST->main_sock; pf.events = 1; pf.revents = 0;
            if (ST->poll_((void *)&pf, 1, wait) == 1) {
                memset(&from, 0, sizeof(from));
                nr = ST->recvfrom_(ST->main_sock, pkt, sizeof(pkt), 0, &from, &alen);
                if (nr > 0) {
                    int ir = ikcp_input(ST->kcp, (char *)pkt, nr);
                    if (ST->kcpin_n < 8) {
                        log_num("kcp_in len", (u32)nr);
                        log_num("ikcp_input rc", (u32)ir);
                        ST->kcpin_n++;
                    }
                    kcp_tick();
                    if (ST->kcpin_n <= 8) log_num("peek after input", (u32)ikcp_peeksize(ST->kcp));
                }
            }
        }
    }
}
static int phys_frame(const u8 *m, int n, const u8 **fr, int *fl)
{
    const u8 *outer, *env, *ev; int ol, el, evl;
    if (!mesh_ok(m, n, 9)) return -1;
    outer = m + 4; ol = n - 4;
    if (!pb_get_bytes(outer, ol, 2, &env, &el)) return -1;
    if (!pb_get_bytes(env, el, 2, &ev, &evl)) return -1;
    *fr = ev; *fl = evl;
    return 0;
}
static void handle_phys_frame(const u8 *fr, int fl)
{
    const u8 *hb; int hbl;
    if (pb_get_bytes(fr, fl, 6, &hb, &hbl)) {
        u64 uptime = 0, status = 0;
        u8 ack[96], frame[128], env[160], env2[180], msg[220];
        int a, f, e, e2, m;
        pb_get_int(hb, hbl, 1, &uptime); pb_get_int(hb, hbl, 2, &status);
        a = put_int(ack, 1, real_ms());
        a += put_int(ack + a, 2, status);
        a += put_int(ack + a, 3, uptime);
        a += put_int(ack + a, 4, 0);
        f = put_int(frame, 1, 0); f += put_int(frame + f, 2, 5);
        f += put_bytes(frame + f, 7, ack, a);
        e = put_bytes(env, 2, frame, f); e2 = put_bytes(env2, 2, env, e);
        m = mesh_build(msg, 9, env2, e2);
        kcp_send(msg, m);
    } else if (pb_get_bytes(fr, fl, 8, &hb, &hbl)) {
        log_str("PHONE PhysicalClose\n");
    }
}
static int send_inner(const u8 *inner, int ilen, int encrypted)
{
    u8 body[1500], frame[2200], env[2300], out[2300]; int bl, f, e, o, n;
    if (ilen > 1200) { log_str("send_inner too big\n"); return -1; }
    if (encrypted) {
        n = aes_seal(ST->key, 32, inner, ilen, body, (int)sizeof(body));
        if (n < 0) { log_str("aes_seal fail\n"); return -1; }
        bl = n;
    } else {
        memcpy(body, inner, ilen); bl = ilen;
    }
    f = put_int(frame, 1, 1);
    f += put_int(frame + f, 2, ST->remote);
    f += put_int(frame + f, 3, ST->full);
    f += put_int(frame + f, 4, encrypted ? 1 : 0);
    f += put_bytes(frame + f, 5, body, bl);
    e = put_bytes(env, 1, frame, f);
    o = put_bytes(out, 2, env, e);
    {
        u8 msg[2300]; int m;
        memcpy(msg + 4, out, o);
        msg[0] = 17; msg[1] = 4;
        msg[2] = (u8)((o + 4) >> 8); msg[3] = (u8)(o + 4);
        m = o + 4;
        return kcp_send(msg, m);
    }
}
static int read_logical(u32 timeout)
{
    u32 end = mono_ms() + timeout;
    while ((int)(end - mono_ms()) > 0) {
        int n = next_message(end - mono_ms());
        if (n <= 0) return -1;
        if (n < 4) continue;
        if (ST->buf[0] == 9) {
            const u8 *fr; int fl;
            if (phys_frame(ST->buf, n, &fr, &fl) == 0) handle_phys_frame(fr, fl);
            continue;
        }
        if (ST->buf[0] != 17) { log_num("skip mesh", ST->buf[0]); continue; }
        {
            const u8 *outer = ST->buf + 4, *env, *ev, *fr, *body;
            int ol = n - 4, el, evl, fl, bl; u64 v;
            u32 full, local, enc;
            if (!pb_get_bytes(outer, ol, 2, &env, &el)) continue;
            if (!pb_get_bytes(env, el, 1, &ev, &evl)) continue;
            fr = ev; fl = evl;
            if (!pb_get_int(fr, fl, 3, &v)) continue;
            full = (u32)v;
            if (full != ST->full) { log_num("logical full mismatch", full); continue; }
            if (!pb_get_int(fr, fl, 1, &v)) continue;
            local = (u32)v; ST->remote = local;
            if (!pb_get_int(fr, fl, 4, &v)) v = 0;
            enc = (u32)v;
            if (!pb_get_bytes(fr, fl, 5, &body, &bl)) continue;
            if (ST->key_set) {
                int pl;
                if (!enc) { log_str("logical not encrypted\n"); continue; }
                pl = aes_open(ST->key, 32, body, bl, ST->plain, (int)sizeof(ST->plain));
                if (pl < 0) { log_str("logical aes_open fail\n"); continue; }
                return pl;
            } else {
                if (enc) { log_str("unexpected encrypted logical\n"); continue; }
                memcpy(ST->plain, body, bl);
                return bl;
            }
        }
    }
    return -1;
}
static int wait_sync_reply(u32 timeout)
{
    u32 end = mono_ms() + timeout;
    while ((int)(end - mono_ms()) > 0) {
        int n = next_message(end - mono_ms());
        const u8 *fr, *tmp; int fl, tl;
        if (n <= 0) return -1;
        log_num("wait next n", (u32)n);
        if (n < 4) continue;
        if (ST->buf[0] != 9) { log_num("connect skip mesh", ST->buf[0]); continue; }
        if (phys_frame(ST->buf, n, &fr, &fl) != 0) { log_str("wait phys_frame fail\n"); continue; }
        if (pb_get_bytes(fr, fl, 4, &tmp, &tl)) return 0;
        log_str("wait no field4\n");
        handle_phys_frame(fr, fl);
    }
    return -1;
}
static int sender_connect(void)
{
    u8 dev[64], sync[128], fr[180], env[200], out[240], msg[260];
    int d, s, f, e, o, m;
    {
        struct { u32 sec, usec; } tv; int gr; long t;
        memset(&tv, 0, sizeof(tv));
        gr = ST->gettimeofday_fn ? ST->gettimeofday_fn(&tv, 0) : -999;
        t = ST->time_fn ? ST->time_fn(0) : -999;
        log_num("gettimeofday rc", (u32)gr);
        log_num("gtod sec", tv.sec);
        log_num("time_fn sec", (u32)t);
    }
    {   u64 rt = real_ms();
      log_num("real_ms_hi", (u32)(rt >> 32));
      log_num("real_ms_lo", (u32)rt);
      d = put_bytes(dev, 2, (const u8 *)"A7C00001", 8);
      d += put_int(dev + d, 5, 21);
      d += put_bytes(dev + d, 6, (const u8 *)"A7C", 3);
    }
    s = put_int(sync, 1, real_ms());
    s += put_bytes(sync + s, 2, dev, d);
    s += put_int(sync + s, 3, 256);
    s += put_int(sync + s, 5, 128);
    f = put_int(fr, 1, 0x170001); f += put_int(fr + f, 2, 1);
    f += put_bytes(fr + f, 3, sync, s);
    e = put_bytes(env, 2, fr, f); o = put_bytes(out, 2, env, e);
    m = mesh_build(msg, 9, out, o);
    log_num("physical msglen", (u32)m);
    log_hex("physhex=", msg, m);
    kcp_send(msg, m);
    log_str("sent PhysicalSync request\n");
    log_num("mono now", mono_ms());
    if (wait_sync_reply(15000) != 0) { log_str("PhysicalSyncReply timeout\n"); return -1; }
    log_str("GOT PhysicalSyncReply\n");
    {
        u8 inner[256], sy[200]; int i;
        const char *share = "com.miui.mishare.connectivity:miLyraShareTransfer";
        int sl = (int)strlen(share);
        s = put_int(sy, 1, 10000);
        s += put_int(sy + s, 2, 48);
        s += put_bytes(sy + s, 5, (const u8 *)"", 0);
        s += put_bytes(sy + s, 4, (const u8 *)share, sl);
        i = put_int(inner, 1, 5);
        i += put_bytes(inner + i, 6, sy, s);
        send_inner(inner, i, 0);
    }
    for (;;) {
        int n = read_logical(20000);
        u64 kind, v; const u8 *sy; int syl;
        if (n < 0) { log_str("logical sync timeout\n"); return -1; }
        if (!pb_get_int(ST->plain, n, 1, &kind) || kind != 5) continue;
        if (!pb_get_bytes(ST->plain, n, 6, &sy, &syl)) continue;
        v = 0; pb_get_int(sy, syl, 2, &v);
        log_num("LOGICAL SYNC trust", (u32)v);
        if ((u32)v != 48) return -1;
        break;
    }
    if (ag_begin() != 0) return -1;
    {
        u8 offer[512], auth[560], inner[600]; int o, a, i;
        o = ag_make_offer(offer);
        a = put_int(auth, 1, 1);
        a += put_bytes(auth + a, 2, offer, o);
        i = put_int(inner, 1, 6);
        i += put_bytes(inner + i, 7, auth, a);
        send_inner(inner, i, 0);
    }
    for (;;) {
        int n = read_logical(20000);
        u64 kind; const u8 *auth, *offer; int al, ol;
        if (n < 0) { log_str("auth reply timeout\n"); return -1; }
        if (!pb_get_int(ST->plain, n, 1, &kind) || kind != 6) continue;
        if (!pb_get_bytes(ST->plain, n, 7, &auth, &al)) continue;
        if (!pb_get_bytes(auth, al, 2, &offer, &ol)) continue;
        if (ag_finish(offer, ol) != 0) return -1;
        log_str("GOT auth; key derived\n");
        break;
    }
    return 0;
}
static int sender_open_service(void)
{
    static const u8 profile[29] = {
        0x01,0x00,0xff,0xff,0x00,0x00,0x00,0x15,0x00,0x03,0x00,0x00,0x00,0x00,0x00,
        0x04,0x00,0x00,0xff,0x00,0x00,0x06,0x00,0x01,0x00,0x00,0x00,0x01,0x01
    };
    static const char digest_colon[] =
        "8A:F1:F2:35:7A:4E:60:CB:A4:00:49:C4:41:7E:DF:83:"
        "0D:D6:F8:AE:B6:A1:E5:B8:BB:5E:CB:C3:1C:48:88:56";
    static const char appid[] = "com.a7c.mishare";
    const char *share = "com.miui.mishare.connectivity:miLyraShareTransfer";
    u8 ident[256], sreq[512], inner[600]; int i, s, k;
    i = put_int(ident, 1, 2);
    i += put_bytes(ident + i, 2, (const u8 *)appid, (int)strlen(appid));
    i += put_bytes(ident + i, 3, (const u8 *)digest_colon, (int)strlen(digest_colon));
    i += put_bytes(ident + i, 5, profile, sizeof(profile));
    s = put_int(sreq, 1, 1);
    s += put_bytes(sreq + s, 2, (const u8 *)share, (int)strlen(share));
    s += put_bytes(sreq + s, 3, ident, i);
    s += put_int(sreq + s, 4, 48);
    s += put_int(sreq + s, 5, 10000);
    s += put_int(sreq + s, 6, 128);
    k = put_int(inner, 1, 1);
    k += put_bytes(inner + k, 2, sreq, s);
    send_inner(inner, k, 1);
    for (;;) {
        int n = read_logical(20000);
        u64 kind, status; const u8 *sr; int srl;
        if (n < 0) { log_str("service response timeout\n"); return -1; }
        if (!pb_get_int(ST->plain, n, 1, &kind) || kind != 2) continue;
        if (!pb_get_bytes(ST->plain, n, 3, &sr, &srl)) continue;
        status = 0; if (!pb_get_int(sr, srl, 1, &status)) status = 0;
        log_num("SERVICE RESPONSE status", (u32)status);
        return status == 0 ? 0 : -1;
    }
}

/* ===================== stage 2b: express + file send ===================== */
static int send_proxy(u8 kind, const u8 *body, int bn)
{
    u8 hd[1600], sealed[1700], msg[1800];
    int bl, s;
    if (bn < 0 || bn > 1500) return -1;
    hd[0] = 16; hd[1] = 0; hd[2] = kind; hd[3] = 16;
    hd[4] = (u8)((bn + 16) >> 8); hd[5] = (u8)(bn + 16);
    memset(hd + 6, 0, 10);
    memcpy(hd + 16, body, bn);
    bl = bn + 16;
    s = aes_seal(ST->key, 32, hd, bl, sealed, (int)sizeof(sealed));
    if (s < 0) { log_str("send_proxy aes fail\n"); return -1; }
    msg[0] = 33; msg[1] = 4;
    msg[2] = (u8)((s + 5) >> 8); msg[3] = (u8)(s + 5);
    msg[4] = (u8)ST->remote;
    memcpy(msg + 5, sealed, s);
    return kcp_send(msg, s + 5);
}

static int read_proxy(int expected, u32 timeout)
{
    u32 end = mono_ms() + timeout;
    while ((int)(end - mono_ms()) > 0) {
        int n = next_message(end - mono_ms());
        int pl;
        if (n <= 0) return -1;
        if (n >= 4 && ST->buf[0] == 9) {
            const u8 *fr; int fl;
            if (phys_frame(ST->buf, n, &fr, &fl) == 0) handle_phys_frame(fr, fl);
            continue;
        }
        if (n < 5 || ST->buf[0] != 33 || ST->buf[1] != 4) {
            log_num("read_proxy skip kind", ST->buf[0]); continue;
        }
        if (be16(ST->buf + 2) != (u16)n) { log_str("read_proxy bad len\n"); continue; }
        pl = aes_open(ST->key, 32, ST->buf + 5, n - 5,
                      ST->proxybuf, (int)sizeof(ST->proxybuf));
        if (pl < 16) { log_str("read_proxy aes fail\n"); continue; }
        if (ST->proxybuf[0] != 16 || ST->proxybuf[3] != 16 ||
            ST->proxybuf[2] != (u8)expected ||
            be16(ST->proxybuf + 4) != (u16)pl) {
            log_num("read_proxy hdr mismatch", expected); continue;
        }
        return pl - 16;
    }
    return -1;
}

static int read_event(int expected, u32 timeout, const u8 **fields, int *flen)
{
    int pn = read_proxy(1, timeout);
    const u8 *b; u32 kind;
    if (pn < 12) { log_str("read_event no body\n"); return -1; }
    b = ST->proxybuf + 16;
    if (b[4] != 0x82 || be16(b + 6) != (u16)(pn - 4) ||
        b[8] != 0 || b[9] != 0 || b[10] != 0 || b[11] != 1) {
        log_str("read_event bad rtm\n"); return -1;
    }
    if (x_parse(b + 12, pn - 12, &kind, fields, flen) != 0) {
        log_str("read_event x_parse fail\n"); return -1;
    }
    if (kind != (u32)expected) {
        log_num("read_event unexpected", kind); return -1;
    }
    return 0;
}

static int receipt(u32 kind, u32 serial, const u8 *task, int taskn)
{
    const u8 *ef, *rb, *res, *fv;
    int efl, rl, resl, fl, ftl;
    u64 v;
    if (read_event(2, 60000, &ef, &efl) != 0) { log_str("receipt event fail\n"); return -1; }
    if (taskn > 0) {
        if (x_get(ef, efl, 2, &fv, &fl) && x_num(fv, fl) != 0) {
            log_str("receipt multipart flag\n"); return -1;
        }
    }
    if (!x_get(ef, efl, 1, &rb, &rl)) { log_str("receipt no response\n"); return -1; }
    if (!pb_get_int(rb, rl, 1, &v) || v != kind) {
        log_num("receipt phase mismatch", (u32)v); return -1;
    }
    if (!pb_get_bytes(rb, rl, 2, &res, &resl)) { log_str("receipt no result\n"); return -1; }
    if (!pb_get_int(res, resl, 1, &v) || v != serial) {
        log_num("receipt serial mismatch", (u32)v); return -1;
    }
    v = 0; pb_get_int(res, resl, 3, &v);
    if (v != 0) { log_num("receipt rejected", (u32)v); return -1; }
    if (taskn > 0 && pb_get_bytes(res, resl, 2, &fv, &ftl)) {
        if (ftl != taskn || memcmp(fv, task, taskn) != 0) {
            log_str("receipt task mismatch\n"); return -1;
        }
    }
    log_num("RECEIPT accepted serial", serial);
    return 0;
}

static int post_frame(const u8 *data, int dn)
{
    u8 body[4096];
    if (dn < 0 || dn + 12 > (int)sizeof(body)) return -1;
    pbe32(body, ST->channel);
    body[4] = 0x82; body[5] = 0x38;
    body[6] = (u8)((dn + 8) >> 8); body[7] = (u8)(dn + 8);
    body[8] = 0; body[9] = 0; body[10] = 0; body[11] = 1;
    memcpy(body + 12, data, dn);
    return send_proxy(1, body, dn + 12);
}

static int make_business(u8 *out, u32 serial, u32 kind, const u8 *data, int dn)
{
    u8 body[3000], fld[3200];
    int bl = 0, fl = 0;
    bl = put_int(body, 1, kind);
    bl += put_bytes(body + bl, 2, data, dn);
    fl = x_int_put(fld, 0, serial);
    fl += x_bytes_put(fld + fl, 1, body, bl);
    fl += x_tlv_put(fld + fl, 1, 2, (const u8 *)"\0", 1);
    return x_frame_build(out, 2, fld, fl);
}

static int open_express(void)
{
    u8 inner[128], ack[16], req[64];
    const u8 *prox, *hf, *kv, *kk;
    int i, al, rl, pl, hi, klen;
    u64 v;
    u32 channel;

    al = put_int(ack, 1, 0);
    i = put_int(inner, 1, 3);
    i += put_bytes(inner + i, 4, ack, al);
    send_inner(inner, i, 1);

    rl = put_int(req, 1, 1);
    rl += put_int(req + rl, 2, ST->full);
    rl += put_int(req + rl, 3, 128);
    send_proxy(5, req, rl);

    pl = read_proxy(6, 10000);
    if (pl < 0) { log_str("open_express proxy6 timeout\n"); return -1; }
    prox = ST->proxybuf + 16;
    if (!pb_get_int(prox, pl, 2, &v)) { log_str("open_express no channel\n"); return -1; }
    channel = (u32)v;
    v = 0; pb_get_int(prox, pl, 3, &v);
    if (channel == 0 || v != 0) { log_str("open_express rejected\n"); return -1; }
    ST->channel = channel;
    log_num("EXPRESS channel", channel);

    if (read_event(1, 10000, &hf, &hi) != 0) {
        log_str("open_express hello timeout\n"); return -1;
    }
    if (!x_get(hf, hi, 3, &kv, &klen)) { log_str("hello no port\n"); return -1; }
    ST->lane_port = (u16)x_num(kv, klen);
    if (!x_get(hf, hi, 4, &kk, &klen) || klen != 16) {
        log_str("hello bad key\n"); return -1;
    }
    memcpy(ST->lane_key, kk, 16);
    if (!x_get(hf, hi, 5, &kv, &klen)) { log_str("hello no count\n"); return -1; }
    ST->lane_count = (u16)x_num(kv, klen);
    if (ST->lane_port < 1024 || ST->lane_count < 1 || ST->lane_count > 8) {
        log_str("hello invalid\n"); return -1;
    }
    log_num("EXPRESS port", ST->lane_port);
    log_num("EXPRESS lanes", ST->lane_count);
    log_str("EXPRESS hello ok\n");
    return 0;
}

static int lanes_connect(void)
{
    int i, nodelay = 1;
    for (i = 0; i < (int)ST->lane_count; i++) {
        struct sockaddr_in a;
        int s = ST->socket_(2, 1, 0);
        if (s < 0) { log_str("lane socket fail\n"); return -1; }
        memset(&a, 0, sizeof(a));
        a.sin_family = 2; a.sin_addr = ST->localip; a.sin_port = 0;
        if (ST->bind_(s, &a, 16) != 0) { log_str("lane bind fail\n"); return -1; }
        memset(&a, 0, sizeof(a));
        a.sin_family = 2; a.sin_addr = ST->peerip; a.sin_port = htons16(ST->lane_port);
        if (ST->connect_(s, &a, 16) != 0) {
            log_num("lane connect fail idx", (u32)i); return -1;
        }
        ST->setsockopt_(s, 6, 1, &nodelay, 4);
        ST->lanes[i] = s;
        log_num("lane connected", (u32)i);
    }
    return 0;
}

static int write_all_fd(int fd, const u8 *b, int n)
{
    int off = 0;
    while (off < n) {
        long r = sys3(4, fd, (long)(b + off), n - off);
        if (r <= 0) return -1;
        off += (int)r;
    }
    return 0;
}

static int send_express_chunk(int sock, u32 stream, u32 offset, const u8 *data, u32 dn)
{
    u8 fld[128], meta[160], v8[8], pre[10];
    u8 *clear = (u8 *)lyra_bss_addr() + WORK_OFF;
    u8 *sealed = clear + 0x9000;
    int f = 0, ml, cl, s, i;
    x_bytes_put(fld, 0, (const u8 *)"", 0); f = 8;
    f += x_int_put(fld + f, 1, stream);
    for (i = 0; i < 8; i++) v8[i] = (u8)((u64)offset >> (8 * (7 - i)));
    f += x_tlv_put(fld + f, 4, 2, v8, 8);
    f += x_int_put(fld + f, 3, dn);
    ml = x_frame_build(meta, 256, fld, f);
    memcpy(clear, data, dn);
    memcpy(clear + dn, meta, ml);
    clear[dn + ml] = (u8)(ml >> 8);
    clear[dn + ml + 1] = (u8)ml;
    cl = (int)dn + ml + 2;
    s = aes_seal(ST->lane_key, 16, clear, cl, sealed, (int)(WORK_SIZE - 0x9000));
    if (s < 0) { log_str("chunk aes fail\n"); return -1; }
    memset(pre, 0, 10); pbe32(pre + 6, (u32)s);
    if (write_all_fd(sock, pre, 10) ||
        write_all_fd(sock, sealed, 12) ||
        write_all_fd(sock, sealed + s - 16, 16) ||
        write_all_fd(sock, sealed + 12, s - 28)) {
        log_str("chunk write fail\n"); return -1;
    }
    return 0;
}

static int try_photo(const char *path)
{
    int fd = (int)sys3(5, (long)path, 0, 0);
    log_str("PHOTO try "); log_str(path); log_num(" fd", (u32)fd);
    return fd;
}

static void dump_mounts(void)
{
    int fd = (int)sys3(5, (long)"/proc/mounts", 0, 0);
    u8 *buf = (u8 *)lyra_bss_addr() + WORK_OFF;
    int n = 0, i;
    if (fd < 0) { log_num("mounts open fail", (u32)fd); return; }
    while (n < 8000) {
        long r = sys3(3, fd, (long)(buf + n), 8000 - n);
        if (r <= 0) break;
        n += (int)r;
    }
    sys3(6, fd, 0, 0);
    log_num("MOUNTS len", (u32)n);
    for (i = 0; i < n; i += 800) {
        int k = n - i; if (k > 800) k = 800;
        log_write((const char *)buf + i, k);
    }
}

static int fsys_photo_open(void)
{
    const char *p = ST->send_path;
    int rc, i, last = -1, z = 0;
    u32 mask, h = 0, lo = 0, hi = 0;
    u8 *dta;
    if (!p[0]) { log_str("fsys no send_path\n"); return -1; }
    rc = zsd_fsys_resolve(&ST->fsys);
    log_num("fsys resolve rc", (u32)rc);
    if (rc != 0) return -1;
    mask = ST->fsys.get_mounts();
    log_num("fsys mounts", mask);
    log_str("fsys open "); log_str(p); log_str("\n");
    rc = ST->fsys.open(p, &h, 1);
    log_num("fsys open rc", (u32)rc);
    if (rc != 0) return -1;
    log_num("fsys handle", h);
    dta = (u8 *)lyra_bss_addr() + WORK_OFF;
    rc = ST->fsys.find_first(p, 0x80u, dta);
    log_num("fsys find rc", (u32)rc);
    if (rc == 0) { lo = zsd_le32(dta + 8); hi = zsd_le32(dta + 0x0c); }
    log_num("fsys size lo", lo); log_num("fsys size hi", hi);
    if (rc != 0 || lo == 0 || hi != 0) {
        ST->fsys.close((int)h);
        log_str("fsys find fail\n");
        return -1;
    }
    ST->photo_handle = h;
    ST->photo_use_fsys = 1;
    ST->fsize = lo;
    for (i = 0; p[i]; i++) if (p[i] == '/' || p[i] == '\\') last = i;
    i = last + 1;
    while (p[i] && z < 250) ST->fname[z++] = p[i++];
    ST->fname[z] = 0;
    log_str("PHOTO FSYS OK "); log_str(ST->fname); log_str("\n");
    return 0;
}

static int open_photo(void)
{
    if (!ST->send_path[0]) { log_str("open_photo no path\n"); return -1; }
    return fsys_photo_open();
}

static int stage2b_send(void)
{
    u8 info[512], inv[1024], fld[512], ev[800], v8[8], val[16];
    const u8 *ef, *kv;
    int il, ivl, fl, el, klen, i;
    u32 mode, off, chn = 0;
    int li = 0;
    u8 *fb;

    if (open_photo() != 0) return -1;
    if (open_express() != 0) return -1;
    if (lanes_connect() != 0) return -1;

    ST->tasklen = u64_dec(real_ms(), ST->task);
    il = put_bytes(info, 1, (const u8 *)ST->fname, (int)strlen(ST->fname));
    il += put_int(info + il, 2, ST->fsize);
    il += put_bytes(info + il, 3, (const u8 *)"1", 1);
    il += put_bytes(info + il, 5, (const u8 *)"application/octet-stream", 24);
    ivl = put_int(inv, 1, 1);
    ivl += put_bytes(inv + ivl, 2, (const u8 *)"A7C", 3);
    ivl += put_bytes(inv + ivl, 3, ST->task, ST->tasklen);
    ivl += put_bytes(inv + ivl, 5, info, il);
    ivl += put_bytes(inv + ivl, 7, (const u8 *)"android.intent.action.SEND", 26);
    ivl += put_bytes(inv + ivl, 10, (const u8 *)"com.a7c.mishare", 15);
    fl = make_business(ev, 1, 1, inv, ivl);
    post_frame(ev, fl);
    if (receipt(2, 1, 0, 0) != 0) return -1;
    log_str("invitation accepted\n");

    fl = x_int_put(fld, 0, 0);
    fl += x_int_put(fld + fl, 1, 1);
    for (i = 0; i < 8; i++) v8[i] = (u8)((u64)ST->fsize >> (8 * (7 - i)));
    fl += x_tlv_put(fld + fl, 4, 2, v8, 8);
    fl += x_bytes_put(fld + fl, 3, (const u8 *)"", 0);
    fl += x_bytes_put(fld + fl, 4, (const u8 *)ST->fname, (int)strlen(ST->fname));
    fl += x_bytes_put(fld + fl, 5, (const u8 *)"1", 1);
    el = x_frame_build(ev, 3, fld, fl);
    post_frame(ev, el);
    if (read_event(4, 15000, &ef, &fl) != 0) return -1;
    if (!x_get(ef, fl, 1, &kv, &klen) || x_num(kv, klen) != 1) {
        log_str("bad stream begin id\n"); return -1;
    }
    if (!x_get(ef, fl, 2, &kv, &klen)) { log_str("no stream mode\n"); return -1; }
    mode = (u32)x_num(kv, klen);
    if (mode != 1 && mode != 2) { log_num("bad stream mode", mode); return -1; }
    log_num("STREAM mode", mode);

    fb = (u8 *)lyra_bss_addr() + FILEBUF_OFF;
    off = 0;
    if (ST->photo_use_fsys) {
        while (off < ST->fsize) {
            int want = (int)(ST->fsize - off), r;
            if (!ST->started) { log_str("send aborted OFF\n"); return -1; }
            if (want > 32768) want = 32768;
            r = ST->fsys.read((int)ST->photo_handle, fb, want);
            if (r <= 0) { log_num("fsys read fail", (u32)r); return -1; }
            if ((u32)r > (u32)want) { log_str("fsys read overflow\n"); return -1; }
            if (send_express_chunk(ST->lanes[li], 1, off, fb, (u32)r) != 0) return -1;
            off += (u32)r; chn++;
            if ((chn & 7u) == 0) log_num("SENT bytes", off);
            if (mode == 2) { li++; if (li >= (int)ST->lane_count) li = 0; }
        }
        if (send_express_chunk(ST->lanes[li], 1, off, fb, 0) != 0) return -1;
        ST->fsys.close((int)ST->photo_handle);
    } else {
        for (;;) {
            if (!ST->started) { log_str("send aborted OFF\n"); return -1; }
            long r = sys3(3, ST->photo_fd, (long)fb, 32768);
            if (r < 0) { log_num("read photo fail", (u32)r); return -1; }
            if (r == 0) {
                if (off != ST->fsize) { log_str("EOF size mismatch\n"); return -1; }
                if (send_express_chunk(ST->lanes[li], 1, off, fb, 0) != 0) return -1;
                break;
            }
            if (off + (u32)r > ST->fsize) { log_str("file grew\n"); return -1; }
            if (send_express_chunk(ST->lanes[li], 1, off, fb, (u32)r) != 0) return -1;
            off += (u32)r; chn++;
            if ((chn & 7u) == 0) log_num("SENT bytes", off);
            if (mode == 2) { li++; if (li >= (int)ST->lane_count) li = 0; }
        }
    }
    if (read_event(5, 60000, &ef, &fl) != 0) return -1;
    if (!x_get(ef, fl, 1, &kv, &klen) || x_num(kv, klen) != 1 ||
        !x_get(ef, fl, 2, &kv, &klen) || x_num(kv, klen) != 1) {
        log_str("stream end mismatch\n"); return -1;
    }
    log_str("STREAM complete ACK\n");

    il = put_int(val, 1, 2);
    il += put_bytes(val + il, 2, ST->task, ST->tasklen);
    fl = make_business(ev, 2, 7, val, il);
    post_frame(ev, fl);
    if (receipt(8, 2, ST->task, ST->tasklen) != 0) return -1;
    log_str("STAGE2B SEND SUCCESS\n");
    return 0;
}

static void *worker(void *arg)
{
    (void)arg;
    if (ST->logfd <= 0) log_open();
    log_str("=== A7C MiShare SEND start ===\n");
    log_num("libobj_base", ST->libobj_base);
    if (!ST->libobj_base) { log_str("no libobj base\n"); ST->send_busy = 0; return 0; }
    if (get_syms() != 0) { log_str("dlsym missing core symbol\n"); ST->send_busy = 0; return 0; }
    log_str("dlsym ok\n");
    ST->localip = 0;
    get_local_ip();
    log_ip("localip", ST->localip);
    if (!ST->localip) { log_str("no local ip\n"); ST->send_busy = 0; return 0; }
    ST->found = 0;
    ST->photo_use_fsys = 0;
    ST->ntp_ms = 0;
    ST->phone_ts = 0;
    browse();
    if (ST->found) {
        log_num("FOUND peerport", ST->peerport);
        log_ip("FOUND peerip", ST->peerip);
        log_str("stage1 ok\n");
        ntp_sync();
        log_num("clockptr", (u32)(uintptr_t)ST->clock_gettime_);
        log_num("mono0", mono_ms());
        if (crypto_init() != 0) {
            log_str("stage2a crypto_init failed\n");
        } else if (kcp_start() != 0) {
            log_str("stage2a kcp_start failed\n");
        } else if (sender_connect() != 0) {
            log_str("stage2a connect failed\n");
        } else if (sender_open_service() != 0) {
            log_str("stage2a service failed\n");
        } else {
            log_str("STAGE2A SERVICE OK\n");
            ST->kcpin_n = 0; ST->kcpout_n = 0;
            if (stage2b_send() != 0) log_str("stage2b failed\n");
        }
    }
    if (ST->logfd >= 0) sys3(118, ST->logfd, 0, 0);
    ST->send_busy = 0;
    return 0;
}

/* ===================== playback overlay / hooks ===================== */
static void *uj(u32 off)
{
    return (void *)(uintptr_t)(ST->libobj_base + off);
}

static void ui_place_panel(void *w, int x, int y, int ww, int hh)
{
    const float xy[2] = {(float)x, (float)y};
    ((void (*)(void *, const float *))uj(0x61919du))(w, xy);
    ((void (*)(void *, float, float))uj(0x43643bu))(w, (float)ww, (float)hh);
}

static void ui_style_panel(void *w, const u8 *fill, const u8 *edge, float ew)
{
    ((void (*)(void *, const u8 *))uj(0x435f31u))(w, fill);
    ((void (*)(void *, float, float))uj(0x43641fu))(w, ew, ew);
    if (edge) ((void (*)(void *, const u8 *))uj(0x435efbu))(w, edge);
}

static void ui_place_label(void *w, int x, int y, int ww, int hh, float sc,
                           float inv, const u8 *tint)
{
    const float xy[2] = {(float)x, (float)y};
    const float sv[2] = {sc, sc};
    ((void (*)(void *, const float *))uj(0x61919du))(w, xy);
    ((void (*)(void *, float, float))uj(0x3e90e9u))(w, (float)ww * inv, (float)hh * inv);
    ((void (*)(void *, const float *))uj(0x6191f1u))(w, sv);
    if (tint) ((void (*)(void *, const u8 *))uj(0x6191d5u))(w, tint);
}

static int ui_init_label_buf(void *buf, u32 layer_id, u32 halign)
{
    u32 attrs[6] = {
        0x02076000u, 0x0207a00fu, 0x0207a000u, halign, 0x02076002u, 0xffffffffu
    };
    memset(buf, 0, 1024);
    ((void (*)(void *))uj(0x3e8aa9u))(buf);
    memcpy((u8 *)buf + 0x2b4u, attrs, sizeof(attrs));
    ((void (*)(void *, u32))uj(0x3e8717u))(buf, 0x02076000u);
    if (!*(void *const *)((const u8 *)buf + 0x1f4u)) {
        attrs[0] = 0x02066005u;
        memcpy((u8 *)buf + 0x2b4u, attrs, sizeof(attrs));
        ((void (*)(void *, u32))uj(0x3e8717u))(buf, 0x02066005u);
    }
    ((void (*)(void *, u32))uj(0x3e86a5u))(buf, halign);
    ((void (*)(void *, u32))uj(0x3e87f3u))(buf, 1u);
    if (!*(void *const *)((const u8 *)buf + 0x1f4u)) return -1;
    ((void (*)(void *, const u32 *))uj(0x61924du))(buf, &layer_id);
    return 0;
}

static void ui_tick(void *self);
static void ui_show(int v);

static int ui_attach(void)
{
    struct UiState *u = UI;
    void *sys;
    u32 id;
    static const u8 bg[4] = {14, 17, 24, 232};
    static const u8 edge[4] = {120, 138, 166, 150};
    static const u8 tw[4] = {248, 250, 252, 255};
    static const u8 soft[4] = {198, 208, 224, 255};

    if (u->attached) return 0;
    if (!ST->libobj_base) return -1;
    sys = ((void *(*)(void))uj(0x61ca71u))();
    if ((u32)(uintptr_t)sys < 0x10000u) { log_str("ui no sys\n"); return -2; }
    u->system = sys;
    u->layer_id = ((u32 (*)(const char *))uj(0x66d49du))("A7C_MISH_PB");
    u->layer = ((void *(*)(void *, const u32 *))uj(0x61cc89u))(sys, &u->layer_id);
    if (!u->layer) { log_str("ui create layer fail\n"); return -3; }
    ((void (*)(void *, int))uj(0x61ae6fu))(u->layer, 0);
    ((void (*)(void *, int))uj(0x61ae99u))(u->layer, 1);

    memset(u->panel_buf, 0, 512);
    ((void (*)(void *))uj(0x435ff9u))(u->panel_buf);
    ((void (*)(void *, const u32 *))uj(0x61924du))(u->panel_buf, &u->layer_id);
    if (ui_init_label_buf(u->title_buf, u->layer_id, 0x02066025u) != 0) return -4;
    if (ui_init_label_buf(u->hint_buf, u->layer_id, 0x02066026u) != 0) return -4;
    ((void (*)(void *, const char *))uj(0x3e8637u))(u->title_buf, "发送这张照片？");
    ((void (*)(void *, const char *))uj(0x3e8637u))(u->hint_buf,
                                                    "确定：发送    MENU：取消");
    ui_place_panel(u->panel_buf, 110, 150, 420, 180);
    ui_style_panel(u->panel_buf, bg, edge, 1.0f);
    ui_place_label(u->title_buf, 130, 170, 380, 48, 0.90f, 1.11111f, tw);
    ui_place_label(u->hint_buf, 130, 235, 380, 52, 0.85f, 1.17647f, soft);

    memset(u->ticker_buf, 0, 512);
    ((void (*)(void *))uj(0x6192edu))(u->ticker_buf);
    u->orig_ticker_vptr = *(u32 *)(void *)u->ticker_buf;
    if (!u->orig_ticker_vptr ||
        ((u32 *)(uintptr_t)u->orig_ticker_vptr)[32] !=
            (u32)(uintptr_t)uj(0x632333u)) {
        log_num("ui ticker bad vt", u->orig_ticker_vptr);
        return -5;
    }
    memcpy(u->vtable, (void *)(uintptr_t)(u->orig_ticker_vptr - 8u),
           sizeof(u->vtable));
    u->vtable[34] = (u32)(uintptr_t)ui_tick;
    *(u32 *)(void *)u->ticker_buf = (u32)(uintptr_t)&u->vtable[2];

    u->ticker_layer_id = ((u32 (*)(const char *))uj(0x66d49du))("A7C_MISH_PBTICK");
    u->ticker_layer = ((void *(*)(void *, const u32 *))uj(0x61cc89u))(
        sys, &u->ticker_layer_id);
    if (!u->ticker_layer) { log_str("ui create ticker layer fail\n"); return -3; }
    ((void (*)(void *, int))uj(0x61ae99u))(u->ticker_layer, 0);
    ((void (*)(void *, const u32 *))uj(0x61924du))(u->ticker_buf,
                                                   &u->ticker_layer_id);
    ((void (*)(void *, int))uj(0x61ae6fu))(u->ticker_layer, 1);
    u->attached = 1;
    ((void (*)(void *, int))uj(0x632691u))(u->ticker_buf, 1);
    log_str("ui attached\n");
    return 0;
}

static void ui_show(int v)
{
    struct UiState *u = UI;
    if (!u->attached) return;
    if (v) {
        if (ST->ui_visible) return;
        ST->ui_visible = 1;
        ST->ui_confirm = 0;
        ST->ui_cancel = 0;
        ST->swallow_release = 1;
        ((void (*)(void *))uj(0x62d071u))(u->layer);
        ((void (*)(void *, int))uj(0x61ae6fu))(u->layer, 1);
        log_str("UI SHOW\n");
    } else {
        if (!ST->ui_visible) return;
        ST->ui_visible = 0;
        ((void (*)(void *, int))uj(0x61ae6fu))(u->layer, 0);
        log_str("UI HIDE\n");
    }
}

static int ui_spawn_send(void)
{
    void *pc;
    u32 th = 0;
    int rc;
    pc = (void *)*(volatile u32 *)(uintptr_t)(ST->libobj_base + GOT_PTHREAD_CREATE);
    if (!pc) return -1;
    rc = ((int (*)(u32 *, void *, void *(*)(void *), void *))pc)(&th, 0, worker, 0);
    return rc;
}

static void ui_tick(void *self)
{
    struct UiState *u = UI;
    u32 now, g;
    if (!u->attached || !ST->started) return;
    if (self != (void *)u->ticker_buf) return;
    if (ST->ui_tid && (u32)sys3(224, 0, 0, 0) != ST->ui_tid) return;
    now = mono_ms();
    g = (u32)playback_gate();
    if (g != ST->gate) {
        ST->gate = g;
        log_num("gate", g);
    }
    if (ST->ui_visible) {
        if (!g) { ST->ui_confirm = 0; ST->ui_cancel = 0; ui_show(0); return; }
        if (ST->ui_cancel) { ST->ui_cancel = 0; ui_show(0); return; }
        if (ST->ui_confirm) {
            ST->ui_confirm = 0;
            ui_show(0);
            if (!ST->send_busy && ST->cur_valid) {
                int i = 0;
                while (ST->cur_path[i] && i < 158) { ST->send_path[i] = ST->cur_path[i]; i++; }
                ST->send_path[i] = 0;
                ST->send_busy = 1;
                ST->kcpin_n = 0; ST->kcpout_n = 0;
                if (ui_spawn_send() != 0) {
                    ST->send_busy = 0;
                    log_str("spawn send fail\n");
                } else {
                    log_str("SEND STARTED\n");
                }
            } else if (!ST->cur_valid) {
                log_str("no current photo\n");
            }
            return;
        }
        return;
    }
    if (ST->hold_active && g && !ST->send_busy &&
        (now - ST->hold_start) >= 2000u) {
        ST->hold_active = 0;
        ST->hold_fired = 1;
        ui_show(1);
    }
}

__attribute__((used, visibility("hidden"), noinline))
void a7c_open_hook(const char *path)
{
    char tmp[160];
    int n = 0, i, last_dot = -1, last_sep = -1, has_dcim = 0, has_thm = 0;
    int ok;
    if (!path) return;
    if (!ST->started) return;
    while (path[n] && n < 159) n++;
    if (n < 8 || n >= 159) return;
    for (i = 0; i < n; i++) {
        char c = path[i];
        tmp[i] = (c == '\\') ? '/' : c;
        if (tmp[i] == '/' || tmp[i] == '\\') last_sep = i;
        else if (tmp[i] == '.') last_dot = i;
    }
    tmp[n] = 0;
    for (i = 0; i + 4 <= n; i++)
        if ((tmp[i] | 32) == 'd' && (tmp[i + 1] | 32) == 'c' &&
            (tmp[i + 2] | 32) == 'i' && (tmp[i + 3] | 32) == 'm') has_dcim = 1;
    for (i = 0; i + 6 <= n; i++)
        if ((tmp[i] | 32) == 't' && (tmp[i + 1] | 32) == 'h' &&
            (tmp[i + 2] | 32) == 'm' && (tmp[i + 3] | 32) == 'b' &&
            (tmp[i + 4] | 32) == 'n' && (tmp[i + 5] | 32) == 'l') has_thm = 1;
    if (!has_dcim || has_thm || last_dot <= last_sep) return;
    {
        const char *e = tmp + last_dot + 1;
        int el = n - last_dot - 1;
        ok = (el == 3 && (e[0] | 32) == 'j' && (e[1] | 32) == 'p' && (e[2] | 32) == 'g') ||
             (el == 4 && (e[0] | 32) == 'j' && (e[1] | 32) == 'p' && (e[2] | 32) == 'e' && (e[3] | 32) == 'g') ||
             (el == 3 && (e[0] | 32) == 'a' && (e[1] | 32) == 'r' && (e[2] | 32) == 'w');
        if (!ok) return;
    }
    if (ST->cur_valid && ST->cur_path[0]) {
        int same = 1;
        for (i = 0; i <= n; i++) if (ST->cur_path[i] != tmp[i]) { same = 0; break; }
        if (same) return;
    }
    memcpy(ST->cur_path, tmp, n + 1);
    ST->cur_valid = 1;
    log_str("CUR "); log_str(tmp); log_str("\n");
}

__attribute__((used, visibility("hidden"), noinline))
int a7c_event_hook(void *mgr, void *ev, u32 notify)
{
    u32 id;
    if (!ST->started) return 0;
    if (!ev) return 0;
    id = *(volatile u32 *)((u8 *)ev + 4);
    if (ST->replay_guard) return 0;
    if (id == 0x15010041u && ST->swallow_release) {
        ST->swallow_release = 0;
        return 1;
    }
    if (ST->ui_visible) {
        if (id == 0x15010042u) ST->ui_confirm = 1;
        else if (id == 0x150100f2u) ST->ui_cancel = 1;
        return 1;
    }
    if (ST->send_busy) return 0;
    if (id == 0x15010042u && ST->gate) {
        if (!ST->hold_active) {
            ST->hold_active = 1;
            ST->hold_start = mono_ms();
            ST->hold_fired = 0;
            ST->mgr_save = (u32)(uintptr_t)mgr;
            ST->notify_save = notify;
            memcpy(ST->evsave, ev, sizeof(ST->evsave));
        }
        return 1;
    }
    if (id == 0x15010041u && ST->hold_active) {
        ST->hold_active = 0;
        ST->replay_guard = 1;
        {
            int (*ep)(void *, void *, u32) =
                (int (*)(void *, void *, u32))(uintptr_t)(ST->libobj_base + 0x89a0bdu);
            ep((void *)(uintptr_t)ST->mgr_save, ST->evsave, ST->notify_save);
            ep(mgr, ev, notify);
        }
        ST->replay_guard = 0;
        return 1;
    }
    return 0;
}

#include "nfc_part.h"

__attribute__((visibility("hidden")))
void a7c_mishare_on(int on)
{
    if (!on) return;
    nfc_wsc_install();
    if (ST->started) return;
    ST->started = 1;
    if (ST->logfd <= 0) {
        log_open();
        log_str("on enter\n");
        if (ST->logfd >= 0) sys3(118, ST->logfd, 0, 0);
    }
    if (!ST->libobj_base) {
        ST->libobj_base = find_libobj_base();
        if (!ST->libobj_base) { ST->started = 0; return; }
    }
    log_num("on libobj_base", ST->libobj_base);
    if (ST->logfd >= 0) sys3(118, ST->logfd, 0, 0);
    if (get_syms() != 0) { log_str("on get_syms failed\n"); ST->started = 0; return; }
    ST->vu2_base = find_lib_base_named("viewUnified2.so");
    ST->fsys_base = find_lib_base_named("libInfraFsys.so");
    log_num("vu2_base", ST->vu2_base);
    log_num("fsys_base", ST->fsys_base);
    ST->ui_tid = (u32)sys3(224, 0, 0, 0);
    log_num("ui_tid", ST->ui_tid);
    if (ui_attach() != 0) {
        log_num("ui_attach failed", 1);
        ST->started = 0;
        return;
    }
    ((void (*)(void *, int))uj(0x61ae6fu))(UI->ticker_layer, 1);
    ((void (*)(void *, int))uj(0x632691u))(UI->ticker_buf, 1);
    ST->gate = 0;
    ST->hold_active = 0;
    ST->ui_visible = 0;
    ST->ui_confirm = 0;
    ST->ui_cancel = 0;
    ST->swallow_release = 0;
    log_str("MiShare service ready\n");
}

static void ui_destroy_layer_id(void *sys, u32 id)
{
    if (!sys || !id) return;
    if (((void *(*)(void *, const u32 *))uj(0x61e791u))(sys, &id))
        ((void (*)(void *, const u32 *))uj(0x61e7afu))(sys, &id);
}

static void ui_teardown(void)
{
    struct UiState *u = UI;
    if (!u->attached) return;
    if (u->layer) ((void (*)(void *, int))uj(0x61ae6fu))(u->layer, 0);
    if (u->ticker_layer) ((void (*)(void *, int))uj(0x61ae6fu))(u->ticker_layer, 0);
    ((void (*)(void *, int))uj(0x632691u))(u->ticker_buf, 0);
    ((void (*)(void *))uj(0x3e94d9u))(u->hint_buf);
    ((void (*)(void *))uj(0x3e94d9u))(u->title_buf);
    ((void (*)(void *))uj(0x435f69u))(u->panel_buf);
    if (u->orig_ticker_vptr) *(u32 *)(void *)u->ticker_buf = u->orig_ticker_vptr;
    ((void (*)(void *))uj(0x6192a9u))(u->ticker_buf);
    ui_destroy_layer_id(u->system, u->layer_id);
    ui_destroy_layer_id(u->system, u->ticker_layer_id);
    u->attached = 0;
    u->layer = 0;
    u->ticker_layer = 0;
    u->orig_ticker_vptr = 0;
}

__attribute__((visibility("hidden")))
void a7c_mishare_off(int off)
{
    nfc_wsc_uninstall();
    (void)off;
    if (!ST->started) return;
    if (ST->ui_visible) ui_show(0);
    ST->gate = 0;
    ST->hold_active = 0;
    ST->hold_fired = 0;
    ST->ui_confirm = 0;
    ST->ui_cancel = 0;
    ST->swallow_release = 0;
    ST->replay_guard = 0;
    ui_teardown();
    log_str("MiShare service off\n");
    ST->started = 0;
}
