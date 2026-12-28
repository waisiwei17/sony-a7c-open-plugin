/* mod_rt.h —— SMOD v2 mod 的最小运行时（freestanding，无 libc / 无 PLT）
 *
 * 做法照抄 jbera123/sony-a7c-jerry 的 shutter_sound.c（那套在 A7C 真机验证过）：
 *   1. 读 /proc/self/maps 定位 libObj.so（文本段与可写段）与 libdl。
 *   2. 从 libObj 的 GOT 里取出 libdl 的 dlsym 真地址。
 *   3. 用 dlsym(0, "xxx") 把需要的 libc / Sony 函数拿成函数指针。
 *
 * 这一层是后面所有 mod 页面的地基。
 */
#ifndef A7C_MOD_RT_H
#define A7C_MOD_RT_H

#include <stdint.h>

/* 写闪存而不是 /tmp_bt：崩溃重启会清空 tmpfs，日志必须活下来 */
#define MR_LOG_PATH "/setting/zvc/zvc-mod.log"
/* 键码日志写 RAM：事件线程会高频触发，不能一直写闪存 */
#define MR_KEY_LOG  "/tmp_bt/zvc-key.log"

#define MR_GOT_DLSYM   0x013d08d4u   /* libObj: R_ARM_JUMP_SLOT dlsym */
#define MR_DL_DLSYM    0x00000c49u   /* libdl-2.11.2.so: dlsym@GLIBC_2.4 (Thumb) */

#define MR_NR_read    3
#define MR_NR_write   4
#define MR_NR_open    5
#define MR_NR_close   6

typedef void *(*mr_dlsym_fn)(void *, const char *);
typedef void *(*mr_memcpy_fn)(void *, const void *, unsigned);

static inline long mr_sc3(long n, long a, long b, long c)
{
    register long r7 __asm__("r7") = n;
    register long r0 __asm__("r0") = a;
    register long r1 __asm__("r1") = b;
    register long r2 __asm__("r2") = c;
    __asm__ volatile("svc 0" : "+r"(r0) : "r"(r1), "r"(r2), "r"(r7) : "memory", "cc");
    return r0;
}

static inline int mr_err(long r) { return (unsigned long)r >= 0xfffff001ul; }

struct mr_libs {
    uint32_t obj_base, obj_rx_hi;
    uint32_t obj_rw_lo, obj_rw_hi;
    uint32_t dl_base;
};

/* mod 映射为 RWX：可写数据必须落在 .text 里（.bss 会被链接脚本断言拒绝） */
static struct mr_libs mr_libs __attribute__((section(".text.mrdata")));
static mr_dlsym_fn mr_dlsym __attribute__((section(".text.mrdata")));

static inline int mr_streq(const char *a, const char *b)
{
    while (*a && *a == *b) { a++; b++; }
    return *a == *b;
}

static inline uint32_t mr_hexval(const char *l, uint32_t *i)
{
    uint32_t v = 0;
    for (;;) {
        char c = l[*i];
        uint32_t d;
        if (c >= '0' && c <= '9') d = (uint32_t)(c - '0');
        else if (c >= 'a' && c <= 'f') d = (uint32_t)(c - 'a' + 10);
        else break;
        v = v * 16u + d;
        (*i)++;
    }
    return v;
}

static void mr_maps_line(const char *l)
{
    uint32_t i = 0;
    uint32_t lo = mr_hexval(l, &i);
    uint32_t hi, off;
    char r, w, x;
    const char *leaf = 0;
    if (l[i] != '-') return;
    i++;
    hi = mr_hexval(l, &i);
    if (l[i] != ' ') return;
    i++;
    r = l[i]; w = l[i + 1]; x = l[i + 2];
    while (l[i] && l[i] != ' ') i++;
    while (l[i] == ' ') i++;
    off = mr_hexval(l, &i);
    for (uint32_t j = i; l[j]; j++) if (l[j] == '/') leaf = l + j + 1;
    if (!leaf) return;
    if (mr_streq(leaf, "libObj.so")) {
        if (off == 0 && r == 'r' && x == 'x' && !mr_libs.obj_base) {
            mr_libs.obj_base = lo; mr_libs.obj_rx_hi = hi;
        } else if (x == 'x' && mr_libs.obj_base && hi > mr_libs.obj_rx_hi) {
            mr_libs.obj_rx_hi = hi;
        } else if (r == 'r' && w == 'w' && x != 'x' && mr_libs.obj_base &&
                   lo <= mr_libs.obj_base + MR_GOT_DLSYM &&
                   mr_libs.obj_base + MR_GOT_DLSYM + 4u <= hi) {
            mr_libs.obj_rw_lo = lo; mr_libs.obj_rw_hi = hi;
        }
    } else if (mr_streq(leaf, "libdl.so.2") && off == 0 && x == 'x' && !mr_libs.dl_base) {
        mr_libs.dl_base = lo;
    } else if (mr_streq(leaf, "libdl-2.11.2.so") && off == 0 && x == 'x' && !mr_libs.dl_base) {
        mr_libs.dl_base = lo;
    }
}

static int mr_read_maps(void)
{
    char buf[512];
    char line[160];
    uint32_t len = 0;
    long fd, got;
    mr_libs.obj_base = mr_libs.obj_rx_hi = mr_libs.obj_rw_lo = mr_libs.obj_rw_hi = 0;
    mr_libs.dl_base = 0;
    fd = mr_sc3(MR_NR_open, (long)"/proc/self/maps", 0, 0);
    if (mr_err(fd)) return 0;
    while ((got = mr_sc3(MR_NR_read, fd, (long)buf, (long)sizeof buf)) > 0) {
        if (mr_err(got)) break;
        for (long k = 0; k < got; k++) {
            if (buf[k] != '\n') {
                if (len + 1u < sizeof line) line[len++] = buf[k];
                continue;
            }
            line[len] = 0;
            mr_maps_line(line);
            len = 0;
        }
    }
    (void)mr_sc3(MR_NR_close, fd, 0, 0);
    return mr_libs.obj_base && mr_libs.obj_rw_lo && mr_libs.dl_base;
}

/* 把 dlsym 取出来（从 libObj 的 GOT 槽里读到的是 libdl 里 dlsym 的真地址） */
static int mr_init(void)
{
    if (mr_dlsym) return 1;
    if (!mr_read_maps()) return 0;
    {
        uint32_t slot = mr_libs.obj_base + MR_GOT_DLSYM;
        uint32_t v = *(volatile uint32_t *)slot;
        mr_dlsym_fn f = (mr_dlsym_fn)(uintptr_t)(mr_libs.dl_base + MR_DL_DLSYM);
        if (v == (uint32_t)(uintptr_t)f || (v >= mr_libs.obj_base && v < mr_libs.obj_rx_hi)) {
            mr_dlsym = f;
            return 1;
        }
    }
    return 0;
}

static inline void *mr_sym(const char *name)
{
    return mr_dlsym ? mr_dlsym(0, name) : 0;
}

/* 键码日志（RAM） */
static void mr_klog(uint32_t v)
{
    char b[16];
    static const char hex[] = "0123456789abcdef";
    int n = 0;
    for (int k = 0; k < 8; k++) b[n++] = hex[(v >> (28 - k * 4)) & 0xfu];
    b[n++] = '\n';
    {
        long fd = mr_sc3(MR_NR_open, (long)MR_KEY_LOG, 0x441, 0644);
        if (!mr_err(fd)) { mr_sc3(MR_NR_write, fd, (long)b, n); mr_sc3(MR_NR_close, fd, 0, 0); }
    }
}

/* 简易日志：一行 <tag> <hex> */
static void mr_log(const char *tag, uint32_t v)
{
    char b[64];
    int n = 0;
    static const char hex[] = "0123456789abcdef";
    while (*tag && n < 24) b[n++] = *tag++;
    b[n++] = ' ';
    for (int k = 0; k < 8; k++) b[n++] = hex[(v >> (28 - k * 4)) & 0xfu];
    b[n++] = '\n';
    {
        long fd = mr_sc3(MR_NR_open, (long)MR_LOG_PATH, 0x441, 0644);
        if (!mr_err(fd)) {
            mr_sc3(MR_NR_write, fd, (long)b, n);
            mr_sc3(MR_NR_close, fd, 0, 0);
        }
    }
}

#endif /* A7C_MOD_RT_H */
