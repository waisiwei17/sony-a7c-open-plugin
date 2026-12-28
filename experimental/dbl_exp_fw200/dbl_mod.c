/* 机内双重曝光 v2 —— 按快门后显示残影
 *
 * 行为：
 *   开 mod 时只记住当前最新照片名，不显示任何东西
 *   之后每 0.5 秒列一次目录：
 *     - 最新文件名变了 = 刚拍了一张
 *     - 第一张：读出来 → 解码 → 作为残影显示在取景屏
 *     - 第二张起：自动合成"前一张 + 这张" → 只在最后一张编码并写 DCIM/DSC0xxxx.JPG
 *
 * 复用：Fsys 文件 API（P5 实测）、fp_jpeg.h、ghostd 的 OSD 方案、clone 线程
 */
#include "mod_rt.h"
#include "fp_jpeg.h"

typedef unsigned char  u8;
typedef unsigned int   u32;
typedef unsigned short u16;

/* ---------- Fsys ---------- */
typedef int (*ff_fn)(const char *pattern, u32 attr, u8 *fb);
typedef int (*fn_fn)(u8 *fb);
typedef int (*st_fn)(const char *path, u8 *st);
typedef int (*op_fn)(const char *path, u32 *handle, u32 mode);
typedef int (*rd_fn)(u32 handle, void *buf, u32 n);
typedef int (*wr_fn)(u32 handle, const void *buf, u32 n);
typedef int (*cl_fn)(u32 handle);

static ff_fn f_findfirst;
static fn_fn f_findnext;
static st_fn f_stat;
static op_fn f_open;
static rd_fn f_read;
static wr_fn f_write;
static cl_fn f_close;
typedef int (*rm_fn)(const char *path);
static rm_fn f_remove;
typedef int (*fl_fn)(u32 handle);
static fl_fn f_flush;

/* ---------- 常量 ---------- */
#define OSD_W 640
#define OSD_H 480
#define OSD_BYTES (OSD_W * OSD_H * 2)

/* 5x7 点阵字形下标（font_glyph 表在后面；进度条在表定义之前也要用到） */
#define GLYPH_DIGIT0 12
#define GLYPH_PCT    22

/* ---------- 状态 ---------- */
static u8   fb[2112] __attribute__((aligned(8)));
static char folder[16];
static char cur_name[20];
static char prev_name[20];
static int  shot_count;

__attribute__((section(".bss.zvccfg"), used)) static u8 sel[8];

static u16 *osd_frame;
static void *osd_targets[8];
static int  osd_ntargets;
static volatile int g_wr_pct;   /* 写卡进度参与进度条 */
static volatile int g_progress_on;  /* 合成中：允许刷屏显示进度条 */
static volatile int g_banner_on;   /* DONE 横幅保持期间由同步 hook 重画 */
static volatile int g_vdf_active;  /* A7C VdfIf::update_osd 同步补绘已接管 */
static volatile u32 g_vdf_calls;   /* sync hook 调用计数（诊断） */
static volatile u32 g_vdf_paints;  /* sync hook 成功补绘次数 */
static volatile u32 g_vdf_logged;  /* bit0=已从 worker 记录首次进入, bit1=首次补绘 */
static char dirs0[16];        /* 第一个存在的 MSDCF 目录（卡上没有照片时用） */
static char g_out_name[24];   /* 我们自己生成的合成文件名，检测时排除 */
static volatile int g_busy;      /* 正在处理快门（防自触发） */
static int g_ignore_until;      /* 在此之前忽略快门消息 */
static volatile int g_auto_close;  /* 拍完自动关闭 mod */
static volatile int g_pending;   /* 处理期间又拍了一张：补做 */
static volatile int g_ghost_on;   /* 是否应显示残影（g_rgb 是否有效） */
static volatile int g_stop;
static volatile int g_running;
static int  g_alpha = 8;
static int  g_mode;

static u8  *g_rgb;      /* 残影 RGB */
static u8  *acc_y;      /* 累积亮度（尺寸 = W*H） */
static u8  *acc_c;      /* 累积色度（W*(H/2)，CbCr 交错） */
static int  acc_n;      /* 已累积张数 */
static int  acc_w, acc_h, acc_pw;
static int  g_w, g_h;
static int  g_rx, g_ry, g_rw, g_rh;   /* 图片在 OSD 上的区域 */
static volatile int g_idle;           /* 相机多久没重绘 */

/* ---------- 原生 WriteStill 双曝状态机（A6400 同型架构） ----------
 * 钩子在相机存图线程里运行：第一张复制 screenNail 后马上放行；
 * 第二张复制 screenNail、通知解析线程，并等待合成结果（最多 N_WAIT_MS）。
 * 成功后把合成 JPEG 原地写回 still_info 的主图/screenNail/缩略图缓冲，再调原 WriteStill。 */
#define N_WAIT_MS 20000
#define N_SCR_CAP (2u * 1024u * 1024u)
#define N_OUT_CAP (4u * 1024u * 1024u)   /* v0.11.14: main JPEG is 2x upscaled (3232x2160) */
#define N_SCR_OUT_CAP (2u * 1024u * 1024u) /* screenNail 1616x1080 output stays 2MB */
#define N_THUMB_CAP (32u * 1024u)
static volatile int n_enabled;
static volatile int n_busy;
static volatile u32 n_phase;          /* 0 等第一张；1 已收到第一张、等第二张 */
static volatile u32 n_job_id;
static volatile u32 n_first_ready;
static volatile u32 n_first_done;
static volatile u32 n_second_ready;
static volatile u32 n_second_done;
static volatile u32 n_saved_id;
static volatile u32 n_saved_rc;
static volatile int n_result;         /* 0 未完成；1 成功；<0 失败 */
static volatile int n_applied;        /* 本次原 WriteStill 前是否成功替换了缓冲 */
static volatile u32 n_hook_info;      /* 第二次 WriteStill 的 still_info（日志/核对用） */
static u8 *n_scr1, *n_scr2;
static u32 n_scr1_cap, n_scr2_cap;
static u8 *n_out_main, *n_out_scr, *n_out_thumb;
static u32 n_out_main_cap, n_out_scr_cap, n_out_thumb_cap;
static volatile u32 n_out_main_len, n_out_scr_len, n_out_thumb_len;
static u32 n_src_scr1_sz, n_src_scr2_sz;
static volatile u32 n_src_thumb_sz;
static volatile u32 n_thumb_ptr_live;
static volatile int g_preview_on;     /* 40% 取景叠层开关 */
static u32 n_rgb_cap;

/* ---------- 基础 ---------- */
static int slen(const char *s) { int n = 0; while (s[n]) n++; return n; }
static int streq(const char *a, const char *b)
{
    while (*a && *a == *b) { a++; b++; }
    return *a == *b;
}
/* a < b ? 1 : 0（同长度 DCF 名，字典序即时间序） */
static int namelt(const char *a, const char *b)
{
    while (*a && *a == *b) { a++; b++; }
    return *a < *b;
}

static void strcpyn(char *d, const char *s, int cap)
{
    int i = 0;
    while (s[i] && i < cap - 1) { d[i] = s[i]; i++; }
    d[i] = 0;
}
static void ast(char *p, int *o, const char *s) { while (*s) p[(*o)++] = *s++; }

static long sys_mmap2(void *addr, unsigned len, int prot, int flags, int fd, unsigned pgoff)
{
    register long r0 asm("r0") = (long)addr;
    register long r1 asm("r1") = (long)len;
    register long r2 asm("r2") = (long)prot;
    register long r3 asm("r3") = (long)flags;
    register long r4 asm("r4") = (long)fd;
    register long r5 asm("r5") = (long)pgoff;
    register long r7 asm("r7") = 192;
    asm volatile("svc 0" : "+r"(r0) : "r"(r1), "r"(r2), "r"(r3), "r"(r4), "r"(r5), "r"(r7) : "memory");
    return r0;
}

static u8 *alloc(u32 n)
{
    n = (n + 4095u) & ~4095u;
    long m = sys_mmap2((void *)0, n, 3, 0x22, -1, 0);
    if (m <= 0) return 0;
    return (u8 *)(unsigned long)m;
}

static void sleep_ms(int ms)
{
    long ts[2];
    ts[0] = ms / 1000;
    ts[1] = (long)(ms % 1000) * 1000000L;
    mr_sc3(162, (long)ts, 0, 0);
}

static u32 now_ms(void)
{
    u32 ts[2] = { 0u, 0u };
    if (mr_sc3(263, 1, (long)ts, 0) < 0) return 0u;   /* clock_gettime(CLOCK_MONOTONIC) */
    return ts[0] * 1000u + ts[1] / 1000000u;
}

/* ---------- OSD ---------- */
/* FW 2.00 实测（maps162.txt）：OSD 是两块 /dev/stream 映射
 *   0e0a5000-0e13b000  size 0x96000 = 614400
 *   0e5fd000-0e693000  size 0x96000 = 614400
 * 双缓冲，必须两块都写，否则翻页时残影消失。
 */
#define OSD_A_ADDR 0x0E0A5000u
#define OSD_B_ADDR 0x0E5FD000u

/* 确认地址在自身 maps 里且大小正确，避免误写 */
static int osd_addr_ok(u32 addr)
{
    long fd = mr_sc3(MR_NR_open, (long)"/proc/self/maps", 0, 0);
    if (fd < 0) return 0;
    static char buf[8192];
    static char line[512];
    int li = 0, found = 0;
    for (;;) {
        long n = mr_sc3(MR_NR_read, fd, (long)buf, (long)sizeof buf);
        if (n <= 0) break;
        for (long i = 0; i < n; i++) {
            char c = buf[i];
            if (c != '\n') { if (li < (int)sizeof line - 1) line[li++] = c; continue; }
            line[li] = 0;
            u32 st = 0, en = 0;
            int k = 0;
            while (line[k] && line[k] != '-') {
                char d = line[k++];
                st = (st << 4) | ((d >= '0' && d <= '9') ? (u32)(d - '0') : (u32)((d | 32) - 'a' + 10));
            }
            if (line[k] == '-') {
                k++;
                while (line[k] && line[k] != ' ') {
                    char d = line[k++];
                    en = (en << 4) | ((d >= '0' && d <= '9') ? (u32)(d - '0') : (u32)((d | 32) - 'a' + 10));
                }
                if (st == addr && (en - st) == OSD_BYTES) found = 1;
            }
            li = 0;
        }
    }
    mr_sc3(MR_NR_close, fd, 0, 0);
    return found;
}

static void osd_find_fixed(void)
{
    osd_ntargets = 0;
    if (osd_addr_ok(OSD_A_ADDR)) osd_targets[osd_ntargets++] = (void *)(unsigned long)OSD_A_ADDR;
    if (osd_addr_ok(OSD_B_ADDR)) osd_targets[osd_ntargets++] = (void *)(unsigned long)OSD_B_ADDR;
    mr_log("dbl-fixed", (u32)osd_ntargets);
}

static void osd_find(void)
{
    osd_ntargets = 0;
    long fd = mr_sc3(MR_NR_open, (long)"/proc/self/maps", 0, 0);
    if (fd < 0) return;

    static char buf[8192];
    static char line[512];
    int li = 0;
    for (;;) {
        long n = mr_sc3(MR_NR_read, fd, (long)buf, (long)sizeof buf);
        if (n <= 0) break;
        for (long i = 0; i < n; i++) {
            char c = buf[i];
            if (c != '\n') {
                if (li < (int)sizeof line - 1) line[li++] = c;
                continue;
            }
            line[li] = 0;
            u32 start = 0, end = 0;
            int k = 0;
            while (line[k] && line[k] != '-') {
                char d = line[k++];
                u32 v = (d >= '0' && d <= '9') ? (u32)(d - '0') : (u32)((d | 32) - 'a' + 10);
                start = (start << 4) | v;
            }
            if (line[k] == '-') {
                k++;
                while (line[k] && line[k] != ' ') {
                    char d = line[k++];
                    u32 v = (d >= '0' && d <= '9') ? (u32)(d - '0') : (u32)((d | 32) - 'a' + 10);
                    end = (end << 4) | v;
                }
                while (line[k] == ' ') k++;
                int writable = (line[k] && line[k+1] == 'w');
                u32 sz = end - start;
                if (!writable || (sz != OSD_BYTES && sz != OSD_BYTES * 2u)) { li = 0; continue; }

                /* 跳过 5 个字段找路径；无路径=匿名映射，或必须是 /dev/stream */
                int fld = 0;
                while (line[k] && fld < 5) {
                    if (line[k] == ' ') { while (line[k] == ' ') k++; fld++; }
                    else k++;
                }
                int ok = 0;
                if (!line[k]) ok = 1;                       /* 匿名 */
                else {
                    const char *dm = "/dev/stream";
                    int same = 1;
                    for (int t = 0; dm[t]; t++) if (line[k + t] != dm[t]) { same = 0; break; }
                    if (same) ok = 1;
                }
                if (ok && osd_ntargets < 8)
                    osd_targets[osd_ntargets++] = (void *)(unsigned long)start;
            }
            li = 0;
        }
    }
    mr_sc3(MR_NR_close, fd, 0, 0);
}

/* 在候选中挑 OSD：透明图层应含大量 0x0000；解码缓冲几乎全非零 */
static void osd_pick(void)
{
    if (osd_ntargets <= 1) return;
    int best = 0;
    u32 best_zero = 0;
    for (int i = 0; i < osd_ntargets; i++) {
        const u16 *q = (const u16 *)osd_targets[i];
        u32 zeros = 0;
        for (int k = 0; k < 2048; k++) if (q[k] == 0) zeros++;
        mr_log("dbl-sc", (u32)((i << 16) | (zeros & 0xFFFF)));
        if (zeros > best_zero) { best_zero = zeros; best = i; }
    }
    osd_targets[0] = osd_targets[best];
    osd_ntargets = 1;
    mr_log("dbl-pick", (u32)(unsigned long)osd_targets[0]);
}
static void osd_build(void)
{
    if (!osd_frame || !g_rgb) return;
    int w = g_w, h = g_h;
    int fit_w = OSD_W;
    int fit_h = (int)((long)OSD_W * h / w);
    if (fit_h > OSD_H) { fit_h = OSD_H; fit_w = (int)((long)OSD_H * w / h); }
    int y0 = (OSD_H - fit_h) / 2;
    int x0 = (OSD_W - fit_w) / 2;
    for (int y = 0; y < OSD_H; y++) {
        for (int x = 0; x < OSD_W; x++) {
            u16 v = 0;
            int sy = y - y0, sx = x - x0;
            if (sy >= 0 && sy < fit_h && sx >= 0 && sx < fit_w) {
                int yy = (int)((long)sy * h / fit_h);
                int xx = (int)((long)sx * w / fit_w);
                if (yy >= h) yy = h - 1;
                if (xx >= w) xx = w - 1;
                const u8 *p = g_rgb + ((u32)yy * (u32)w + (u32)xx) * 3u;
                /* FW 2.00 的 OSD 实际按 A-B-G-R 解释：高 nibble 之后依次是 B/G/R。
                 * 之前按 A-R-G-B 打包，残影的红蓝通道是反的（v0.10.62 已实测确认）。 */
                v = (u16)((g_alpha << 12) | ((p[2] >> 4) << 8) | ((p[1] >> 4) << 4) | (p[0] >> 4));
            }
            osd_frame[y * OSD_W + x] = v;
        }
    }
}

/* 照抄 ghostd 验证过的写法：整幅拷贝（alpha 已在像素里） */
/* 合成进度遮罩：中央面板 + 进度条（alpha 8 = 半透明） */
/* 把 EXIF 里的 PixelXDimension/PixelYDimension 改成实际输出尺寸，
 * 否则相机发现"EXIF 写的尺寸 ≠ JPEG 实际尺寸"会拒绝回放 */
static void exif_patch_dims(u8 *app, u32 len, u32 w, u32 h)
{
    if (!app || len < 16) return;
    for (u32 i = 0; i + 12u <= len; i++) {
        int be;
        u16 tag;
        if (app[i] == 0xA0 && app[i + 1] == 0x02) { tag = 0xA002u; be = 1; }
        else if (app[i] == 0x02 && app[i + 1] == 0xA0) { tag = 0xA002u; be = 0; }
        else if (app[i] == 0xA0 && app[i + 1] == 0x03) { tag = 0xA003u; be = 1; }
        else if (app[i] == 0x03 && app[i + 1] == 0xA0) { tag = 0xA003u; be = 0; }
        else continue;

        /* 类型必须是 LONG(4)，数量 1 */
        u16 typ = be ? ((u16)app[i + 2] << 8 | app[i + 3]) : ((u16)app[i + 3] << 8 | app[i + 2]);
        u32 cnt = be ? ((u32)app[i + 4] << 24 | (u32)app[i + 5] << 16 | (u32)app[i + 6] << 8 | app[i + 7])
                     : ((u32)app[i + 7] << 24 | (u32)app[i + 6] << 16 | (u32)app[i + 5] << 8 | app[i + 4]);
        if (typ != 4u || cnt != 1u) continue;

        u32 v = (tag == 0xA002u) ? w : h;
        if (be) {
            app[i + 8] = (u8)(v >> 24); app[i + 9] = (u8)(v >> 16);
            app[i + 10] = (u8)(v >> 8); app[i + 11] = (u8)v;
        } else {
            app[i + 8] = (u8)v; app[i + 9] = (u8)(v >> 8);
            app[i + 10] = (u8)(v >> 16); app[i + 11] = (u8)(v >> 24);
        }
        mr_log(tag == 0xA002u ? "exif-w" : "exif-h", v);
    }
}
/* 写入成功提示：中央绿框 + "DONE" */
static void osd_blit(void);
static void osd_text_col(int glyph, int px, int py, int scale, u16 color);
static void osd_frame_clear(void)
{
    if (!osd_frame) return;
    for (u32 k = 0; k < OSD_W * OSD_H; k++) osd_frame[k] = 0;
}
static void osd_progress(int pct)
{
    if (!osd_frame) return;        /* 只画进度条（残影已在最后一张时清除） */
    if (pct < 0) pct = 0;
    if (pct > 100) pct = 100;

    /* 紧凑横幅：居中 360x76 */
    int x0 = 140, y0 = 202, w = 360, h = 76;
    /* 背板 */
    for (int y = y0; y < y0 + h; y++) {
        for (int x = x0; x < x0 + w; x++) {
            if (x < 0 || x >= (int)OSD_W || y < 0 || y >= (int)OSD_H) continue;
            osd_frame[y * OSD_W + x] = (u16)0x8000;   /* 底：纯黑 50% */
        }
    }
    /* 边框：3px 纯白 */
    for (int t2 = 0; t2 < 3; t2++) {
        for (int x = x0; x < x0 + w; x++) {
            osd_frame[(y0 + t2) * OSD_W + x] = 0x8FFF;
            osd_frame[(y0 + h - 1 - t2) * OSD_W + x] = 0x8FFF;
        }
        for (int y = y0; y < y0 + h; y++) {
            osd_frame[y * OSD_W + x0 + t2] = 0x8FFF;
            osd_frame[y * OSD_W + x0 + w - 1 - t2] = 0x8FFF;
        }
    }
    /* 顶部百分比（与边框同色，已验证可见） */
    int d[3], nd = 0;
    if (pct >= 100) { d[0] = 1; d[1] = 0; d[2] = 0; nd = 3; }
    else if (pct >= 10) { d[0] = pct / 10; d[1] = pct % 10; nd = 2; }
    else { d[0] = pct; nd = 1; }
    int sc = 3, adv = 6 * sc;
    int tw = nd * adv + 5 * sc;
    int tx = x0 + (w - tw) / 2;
    int ty = y0 + 10;
    for (int i = 0; i < nd; i++)
        osd_text_col(GLYPH_DIGIT0 + d[i], tx + i * adv, ty, sc, 0x8FFF);
    osd_text_col(GLYPH_PCT, tx + nd * adv, ty, sc, 0x8FFF);

    /* 进度条：高 20px */
    int bx = x0 + 14, by = y0 + h - 34, bw = w - 28, bh = 20;
    for (int y = by; y < by + bh; y++)
        for (int x = bx; x < bx + bw; x++)
            osd_frame[y * OSD_W + x] = 0x8222;   /* 槽：深灰 */
    int fill = bw * pct / 100;
    for (int y = by; y < by + bh; y++)
        for (int x = bx; x < bx + fill; x++)
            osd_frame[y * OSD_W + x] = 0x8FFF;   /* 填充：纯白 */

    osd_blit();
}
/* 把 EXIF 里的 PixelXDimension/PixelYDimension 改成实际输出尺寸，
 * 否则相机发现"EXIF 写的尺寸 ≠ JPEG 实际尺寸"会拒绝回放 */
/* 写入成功提示：中央绿框 + "DONE" */
static void osd_blit(void)
{
    if (!osd_frame || osd_ntargets <= 0) return;
    if (g_vdf_active) {
        /* A7C alpha is the HIGH nibble (g_alpha=6 -> 0x6RGB).  In sync mode
         * paint only our pixels over transparent OSD slots; never overwrite a
         * Sony HUD glyph that the GPU has just rendered. */
        for (int i = 0; i < osd_ntargets; i++) {
            u16 *dst = (u16 *)osd_targets[i];
            const u16 *src = (const u16 *)osd_frame;
            for (u32 k = 0; k < OSD_W * OSD_H; k++) {
                u16 s = src[k];
                if (s && (dst[k] & 0xF000u) == 0u) dst[k] = s;
            }
        }
        return;
    }
    for (int i = 0; i < osd_ntargets; i++) {
        u32 *dst = (u32 *)osd_targets[i];
        const u32 *src = (const u32 *)osd_frame;
        for (u32 k = 0; k < OSD_BYTES / 4u; k++) dst[k] = src[k];
    }
}
/* 把 OSD 恢复成"透明"（清掉我们的叠加） */
static void osd_blit_clear(void)
{
    if (osd_ntargets <= 0) return;
    for (int i = 0; i < osd_ntargets; i++) {
        u16 *dst = (u16 *)osd_targets[i];
        for (u32 k = 0; k < OSD_W * OSD_H; k++) dst[k] = (u16)(dst[k] & 0x0FFF);
    }
}

/* 相机进出取景/拍完照会重建 /dev/stream 映射：定期重查两块 OSD 地址 */
static void osd_revalidate(void)
{
    static char mbuf[8192];
    static char mline[512];
    long fd = mr_sc3(MR_NR_open, (long)"/proc/self/maps", 0, 0);
    if (fd < 0) return;
    int li = 0;
    u32 fa = 0, fb2 = 0;
    for (;;) {
        long n = mr_sc3(MR_NR_read, fd, (long)mbuf, (long)sizeof mbuf);
        if (n <= 0) break;
        for (long i = 0; i < n; i++) {
            char c = mbuf[i];
            if (c != '\n') { if (li < (int)sizeof mline - 1) mline[li++] = c; continue; }
            mline[li] = 0;
            u32 st = 0, en = 0;
            int k = 0;
            while (mline[k] && mline[k] != '-') {
                char d = mline[k++];
                st = (st << 4) | ((d >= '0' && d <= '9') ? (u32)(d - '0') : (u32)((d | 32) - 'a' + 10));
            }
            if (mline[k] == '-') {
                k++;
                while (mline[k] && mline[k] != ' ') {
                    char d = mline[k++];
                    en = (en << 4) | ((d >= '0' && d <= '9') ? (u32)(d - '0') : (u32)((d | 32) - 'a' + 10));
                }
                if ((en - st) == OSD_BYTES) {
                    const char *p = mline + k;
                    while (*p && *p != '/') p++;
                    const char *dm = "/dev/stream";
                    int same = 1;
                    for (int t2 = 0; dm[t2]; t2++) if (p[t2] != dm[t2]) { same = 0; break; }
                    if (same) {
                        if (!fa) fa = st;
                        else if (!fb2 && st != fa) fb2 = st;
                    }
                }
            }
            li = 0;
        }
    }
    mr_sc3(MR_NR_close, fd, 0, 0);

    if (fa && (fa != (u32)(unsigned long)osd_targets[0] || (fb2 && fb2 != (u32)(unsigned long)osd_targets[1]))) {
        osd_targets[0] = (void *)(unsigned long)fa;
        if (fb2) osd_targets[1] = (void *)(unsigned long)fb2;
        osd_ntargets = fb2 ? 2 : 1;
        mr_log("dbl-osdmove", fa);
    }
}
static void osd_clear(void)
{
    g_banner_on = 0;
    if (g_vdf_active) {
        /* GPU clears the OSD every frame; stopping the sync painter is the
         * actual clear.  Zeroing all 614400 bytes here would wipe Sony HUD. */
        return;
    }
    for (int i = 0; i < osd_ntargets; i++) {
        u8 *dst = (u8 *)osd_targets[i];
        for (u32 k = 0; k < OSD_BYTES; k++) dst[k] = 0;
    }
}

/* ---------- 快门消息钩子（对焦包围同款，真机验证） ---------- */
#define GOT_RCV   0x013d1568u
#define CAP_MSG   0x202d0006u

typedef int (*rcv_fn)(u32 qid, void **out, u32 b, u32 c);
static rcv_fn g_orig_rcv;
static volatile int g_caps;
static volatile int g_s2;        /* 快门全按次数（0x1a00000e） */
static volatile int g_hooked;

/* 合成图入相机影像库的试验：调用 MprIf::Import（相机自己的 DCF 导入通道）。
 * 调 Import 时短暂屏蔽拍照完成消息，避免把“入库”误当成又按了一次快门。 */
static volatile u32 g_cap_mute_until_ms;
static volatile int g_caps_muted;
typedef int (*mpr_import_fn)(void *self, const char *orig, const char *inbox);
typedef int (*mpr_import3_fn)(void *self, const char *orig, const char *inbox, const void *time);
static mpr_import_fn g_mpr_import;
static mpr_import3_fn g_mpr_import3;
static void *g_mpr_self;
static int g_mpr_inited;
static char g_imp_path[64];

static void mpr_import_init(void)
{
    if (g_mpr_inited) return;
    g_mpr_inited = 1;
    void **slot = (void **)mr_sym("_ZN7MprCtrl8mp_mprIfE");
    g_mpr_self = slot ? *slot : 0;
    g_mpr_import  = (mpr_import_fn)mr_sym("_ZN5MprIf6ImportEPKcS1_");
    g_mpr_import3 = (mpr_import3_fn)mr_sym("_ZN5MprIf6ImportEPKcS1_PKN3MPR5T_LTME");
    mr_log("dbl-mprself", (u32)(unsigned long)g_mpr_self);
    mr_log("dbl-mprimp", (u32)(unsigned long)g_mpr_import);
    mr_log("dbl-mprimp3", (u32)(unsigned long)g_mpr_import3);
}

static void mpr_import_output(const char *path)
{
    mpr_import_init();
    u32 self_addr = (u32)(unsigned long)g_mpr_self;
    if (!g_mpr_self || self_addr < 0x01000000u || self_addr >= 0x40000000u ||
        (!g_mpr_import && !g_mpr_import3)) {
        mr_log("dbl-mprskip", self_addr);
        return;
    }
    strcpyn(g_imp_path, path, sizeof g_imp_path);
    g_caps_muted = 0;
    g_cap_mute_until_ms = now_ms() + 2500u;
    int rc = -999;
    if (g_mpr_import) {
        rc = g_mpr_import(g_mpr_self, 0, g_imp_path);
        mr_log("dbl-mprrc", (u32)rc);
        if (rc) {
            rc = g_mpr_import(g_mpr_self, g_imp_path, 0);
            mr_log("dbl-mprrc2", (u32)rc);
        }
        if (rc) {
            rc = g_mpr_import(g_mpr_self, g_imp_path, g_imp_path);
            mr_log("dbl-mprrc3", (u32)rc);
        }
    } else if (g_mpr_import3) {
        rc = g_mpr_import3(g_mpr_self, 0, g_imp_path, 0);
        mr_log("dbl-mprrc", (u32)rc);
    }
    sleep_ms(500);
    mr_log("dbl-mprmuted", (u32)g_caps_muted);
}

static long sys_mprotect(void *addr, unsigned len, int prot)
{
    return mr_sc3(125, (long)addr, (long)len, (long)prot);
}

static int dbl_rcv(u32 qid, void **out, u32 b, u32 c)
{
    int rc = -1;
    if (g_orig_rcv) rc = g_orig_rcv(qid, out, b, c);
    if (rc == 0 && out && *out) {
        volatile u32 *m = (volatile u32 *)*out;
        if (m[0] == 0x1a00000eu) g_s2++;      /* S2 全按：真正拍照 */
        if (m[0] == CAP_MSG) {
            if (g_cap_mute_until_ms && (int)(now_ms() - g_cap_mute_until_ms) < 0)
                g_caps_muted++;                 /* 我们 Import 时附带产生的消息，不计入快门 */
            else
                g_caps++;
        }
    }
    return rc;
}

static void hook_recv_remove(void)
{
    if (!g_hooked || !mr_libs.obj_base) return;
    u32 addr = mr_libs.obj_base + GOT_RCV;
    u32 page = addr & 0xFFFFF000u;
    if (mr_sc3(125, (long)(unsigned long)page, 4096, 7) != 0) return;
    if (g_orig_rcv) *(u32 *)(unsigned long)addr = (u32)(unsigned long)g_orig_rcv;
    asm volatile("dsb" ::: "memory"); mr_sc3(125, (long)(unsigned long)(addr & 0xFFFFF000u), 4096, 3);
    g_hooked = 0;
    mr_log("dbl-recvoff", 1);
}

static int hook_install(void)
{
    if (g_hooked) return 1;
    if (!mr_libs.obj_base) return 0;
    u32 addr = mr_libs.obj_base + GOT_RCV;
    u32 page = addr & 0xFFFFF000u;
    if (sys_mprotect((void *)(unsigned long)page, 4096, 7) != 0) return 0;
    u32 old = *(u32 *)(unsigned long)addr;
    if ((old & ~1u) == ((u32)(unsigned long)&dbl_rcv & ~1u)) {   /* 已经是我们自己的钩子 */
        mr_sc3(125, (long)(unsigned long)addr & ~0xFFFu, 4096, 3);
        g_hooked = 1;
        return 1;
    }
    g_orig_rcv = (rcv_fn)(unsigned long)old;
    *(u32 *)(unsigned long)addr = (u32)(unsigned long)&dbl_rcv | 1u;
    asm volatile("dsb" ::: "memory"); mr_sc3(125, (long)(unsigned long)(addr & 0xFFFFF000u), 4096, 3);
    g_hooked = 1;
    return 1;
}
/* ---------- UI 事件钩子：在相机的 UI 回调里重画，残影才稳 ----------
 * 做法照 film_sim_live.c：挂 EventManager::push，靠取景时的周期事件当刷新节拍。
 * A7C FW 2.00：符号 _ZN12EventManager4pushEP5Eventb，GOT 槽 0x013d04c0。
 */
/* ---------- 写照片完成钩子（比轮询目录准） ----------
 * MprIf::FlushWriteStill(FlushWriteStillParam*, unsigned long)
 * A7C FW 2.00：libObj GOT 0x013cfcb0
 */
#define GOT_FLUSH 0x013cfcb0u

typedef unsigned int (*flush_fn)(void *param, unsigned long flags);
static flush_fn g_orig_flush;
static volatile int g_flush_hooked;
static volatile int g_saved;      /* 相机写完一张照片就 +1 */

static unsigned int dbl_flush(void *param, unsigned long flags)
{
    unsigned int rc = 0;
    if (g_orig_flush) rc = g_orig_flush(param, flags);
    g_saved++;
    return rc;
}

static int hook_flush_install(void)
{
    if (g_flush_hooked) return 1;
    if (!mr_libs.obj_base) return 0;
    u32 addr = mr_libs.obj_base + GOT_FLUSH;
    u32 page = addr & 0xFFFFF000u;
    if (mr_sc3(125, (long)(unsigned long)page, 4096, 7) != 0) return 0;
    u32 old = *(u32 *)(unsigned long)addr;
    if (!old) return 0;
    if ((old & ~1u) == ((u32)(unsigned long)&dbl_flush & ~1u)) { g_flush_hooked = 1; return 1; }
    g_orig_flush = (flush_fn)(unsigned long)old;
    *(u32 *)(unsigned long)addr = (u32)(unsigned long)&dbl_flush | 1u;
    asm volatile("dsb" ::: "memory");
    mr_sc3(125, (long)(unsigned long)page, 4096, 3);
    g_flush_hooked = 1;
    mr_log("dbl-flushhook", 1);
    return 1;
}

/* ---------- WriteStill GOT 探针（v0.10.75 试验） ----------
 * libmpr.so :: MprIf::WriteStill(this, WriteStillParam*, MPR::StillInfo*, count)
 * libObj GOT 0x013d0e68。旧 wsprobe 只保存了 r0/r1（漏掉 r2），这里保存 r0-r3。
 * 钩子本体不压栈、不调 C 函数、不写日志：只做 4 次存储后尾跳原函数。
 * 指针内容由工作线程随后读取/记录（先确认 /proc/self/maps 可读，避免硬崩）。
 */
#define GOT_WRITESTILL 0x013d0e68u
struct ws_probe_mem {
    volatile u32 this_v;
    volatile u32 param_v;
    volatile u32 info_v;
    volatile u32 cnt_v;
    volatile u32 hit_v;
    volatile u32 orig_v;
    volatile int hooked_v;
};
/* 必须和 dbl_ws_hook 在同一个输入节里，adr 才够得到。
 * （v0.10.75 第一版把变量放 .text.mrdata，链接后离钩子 0x6000 多，
 *   adr 被缩成 +20 的错误地址；旧 wsprobe 很可能也是这个问题。）
 * C 里写 section(".text.dbl_ws_hook") 会和函数节的 AX/WA 类型冲突，
 * 所以用顶层汇编定义一块带 ax 属性的数据区，C 侧只作 extern 访问。 */
extern volatile struct ws_probe_mem ws_mem __attribute__((visibility("hidden")));
__asm__(
    ".pushsection .text.dbl_ws_hook,\"ax\",%progbits\n"
    ".balign 4\n"
    ".global ws_mem\n"
    ".hidden ws_mem\n"
    ".type ws_mem,%object\n"
    ".size ws_mem,28\n"
    "ws_mem:\n"
    ".space 28\n"
    ".popsection\n");

static void ws_dispatch(u32 self, u32 param, u32 info, u32 count) __attribute__((used));

/* GOT 替换入口：进入 C 调度器。与旧探针相比这里开始会调用 C（A6400 原生双曝
 * 的钩子同样是在存图线程里调 C、等 worker），所以必须保存 lr 并用正规函数调用。 */
__attribute__((naked, used, noinline)) static void dbl_ws_hook(void)
{
    __asm__ volatile(
        "push {r4, lr}\n\t"
        "bl ws_dispatch\n\t"
        "pop {r4, pc}\n\t");
}

static int ws_readable(u32 addr, u32 bytes)
{
    char buf[512];
    char line[160];
    u32 ll = 0;
    long fd, got;
    int ok = 0;
    if (!addr || addr + bytes < addr) return 0;
    fd = mr_sc3(MR_NR_open, (long)"/proc/self/maps", 0, 0);
    if (mr_err(fd)) return 0;
    while (!ok && (got = mr_sc3(MR_NR_read, fd, (long)buf, 512)) > 0) {
        for (long k = 0; k < got; k++) {
            if (buf[k] != '\n') {
                if (ll + 1u < sizeof line) line[ll++] = buf[k];
                continue;
            }
            line[ll] = 0; ll = 0;
            u32 i = 0;
            u32 lo = mr_hexval(line, &i);
            if (line[i] != '-') continue;
            i++;
            u32 hi = mr_hexval(line, &i);
            if (line[i] != ' ') continue;
            i++;
            if (line[i] == 'r' && lo <= addr && addr + bytes <= hi) { ok = 1; break; }
        }
    }
    mr_sc3(MR_NR_close, fd, 0, 0);
    return ok;
}

static void ws_dump_words(const char *prefix, u32 addr, int words)
{
    static const char hx[] = "0123456789abcdef";
    char tag[16];
    if (!ws_readable(addr, (u32)words * 4u)) {
        mr_log("ws-unmapped", addr);
        return;
    }
    for (int i = 0; i < words; i++) {
        int n = 0;
        while (prefix[n] && n < 10) { tag[n] = prefix[n]; n++; }
        tag[n++] = hx[(i >> 4) & 15];
        tag[n++] = hx[i & 15];
        tag[n] = 0;
        mr_log(tag, *(volatile u32 *)(unsigned long)(addr + (u32)i * 4u));
    }
}

static void ws_report_hit(void)
{
    if (!ws_mem.hit_v) return;
    u32 th = ws_mem.this_v, p = ws_mem.param_v, si = ws_mem.info_v, cnt = ws_mem.cnt_v;
    ws_mem.hit_v = 0;
    mr_log("ws-hit", 1);
    mr_log("ws-this", th);
    mr_log("ws-p", p);
    mr_log("ws-si", si);
    mr_log("ws-cnt", cnt);
    ws_dump_words("wsi", si, 80);
    ws_dump_words("wsp", p, 32);
}

static int hook_ws_install(void)
{
    if (ws_mem.hooked_v) return 1;
    if (!mr_libs.obj_base) return 0;
    /* GOT 在第一次调用前还是懒绑定值（实测 0611c6b4 = libObj PLT0，不是 libmpr 的
     * WriteStill）。直接尾跳它会在解引用/恢复栈时崩。必须用 dlsym 取真正的函数地址。 */
    void *realp = mr_sym("_ZN5MprIf10WriteStillEPNS_15WriteStillParamEPN3MPR9StillInfoEm");
    if (!realp) { mr_log("dbl-wsnosym", 0); return 0; }
    u32 addr = mr_libs.obj_base + GOT_WRITESTILL;
    u32 page = addr & 0xFFFFF000u;
    if (mr_sc3(125, (long)(unsigned long)page, 4096, 7) != 0) return 0;
    u32 old = *(volatile u32 *)(unsigned long)addr;
    if (!old) {
        mr_sc3(125, (long)(unsigned long)page, 4096, 3);
        return 0;
    }
    ws_mem.orig_v = (u32)(unsigned long)realp;
    mr_log("dbl-wsgot0", old);
    mr_log("dbl-wsreal", ws_mem.orig_v);
    if ((old & ~1u) == ((u32)(unsigned long)&dbl_ws_hook & ~1u)) {
        /* 已经是自己的钩子（重复 ON）：确认原函数地址后直接返回。 */
        __asm__ volatile("dsb" ::: "memory");
        mr_sc3(125, (long)(unsigned long)page, 4096, 3);
        ws_mem.hooked_v = 1;
        return 1;
    }
    __asm__ volatile("dsb" ::: "memory");
    *(volatile u32 *)(unsigned long)addr = (u32)(unsigned long)&dbl_ws_hook | 1u;
    __asm__ volatile("dsb" ::: "memory");
    mr_sc3(125, (long)(unsigned long)page, 4096, 3);
    ws_mem.hooked_v = 1;
    mr_log("dbl-wson", addr);
    return 1;
}

static void hook_ws_remove(void)
{
    if (!ws_mem.hooked_v || !mr_libs.obj_base) return;
    u32 addr = mr_libs.obj_base + GOT_WRITESTILL;
    u32 page = addr & 0xFFFFF000u;
    if (mr_sc3(125, (long)(unsigned long)page, 4096, 7) == 0) {
        u32 cur = *(volatile u32 *)(unsigned long)addr;
        if ((cur & ~1u) == ((u32)(unsigned long)&dbl_ws_hook & ~1u))
            *(volatile u32 *)(unsigned long)addr = ws_mem.orig_v;   /* 已解析的真实函数地址 */
        __asm__ volatile("dsb" ::: "memory");
        mr_sc3(125, (long)(unsigned long)page, 4096, 3);
    }
    ws_mem.hooked_v = 0;
    mr_log("dbl-wsoff", 1);
}

/* ---------- A6400 同型同步 OSD 补绘：A7C 的 VdfIf::update_osd ----------
 * A7C libObj 2.00 的入口：libObj+0x75a66e；原前10字节是
 *   stmdb sp!, {r4,r5,r6,r7,r8,r9,sl,lr}; add.w r8,r0,#8
 *   add r7,sp,#0
 * 然后 r6=recs, r5=count 的循环。caller 在 GPU 画完当帧 back-buffer、
 * vdf_if_port_send_update 翻页之前调用它。我们就在此同步调用 observer，
 * 再原样重放前10字节并跳回 +10，保证原函数照常提交。
 * 注意入口(…66e)只 mod4=2：Thumb-2 LDR.W PC literal 的基址是 Align(addr+4,4)=…670，
 * 所以 `ldr.w pc,[pc,#0]` 会读670而撞上指令字节（v0.11.9 重启根因）。这里改用
 * `ldr.w pc,[pc,#4]` 读674，把目标字放在 p[6..9]，672放一个 NOP。
 * 只有指纹匹配才 patch；失败时 g_vdf_active=0 继续旧 15Hz 轮询回退。 */
#define OFF_VDF_UPDATE 0x0075a66eu
#define OFF_VDF_RESUME 0x0075a678u
#define VDF_PATCH_LEN 10u
static const u8 k_vdf_orig[VDF_PATCH_LEN] = {0x2d,0xe9,0xf0,0x47,0x00,0xf1,0x08,0x08,0x00,0xaf};
static u32 g_vdf_base;
static u32 g_vdf_off;
static u8  g_vdf_saved[12];
static volatile int g_vdf_patched;

__attribute__((used, noinline, retain)) static u32 dbl_vdf_resume_addr(void)
{
    return (g_vdf_base + OFF_VDF_RESUME) | 1u;
}

static void __attribute__((used,noinline,retain)) dbl_vdf_observe(u32 self, u32 recs, u32 count)
{
    (void)self; (void)recs; (void)count;
    g_vdf_calls++;
    /* NEVER do file I/O on this hot render/vsync path.  v0.11.10 called
     * mr_log ~12 times on each of the first 4 callbacks; that is dozens of
     * open/write/close on SD inside update_osd and stalled the render thread
     * into a watchdog reset before any vdf-call line was persisted.
     * native_loop (worker thread) logs these counters when it next wakes. */
    if (!g_vdf_active) return;
    if (!(g_ghost_on || g_progress_on || g_banner_on)) return;
    if (osd_frame && osd_ntargets > 0) {
        osd_blit();              /* g_vdf_active => alpha-only repaint */
        g_vdf_paints++;
    }
}

__attribute__((naked, used, noinline, retain)) static void dbl_vdf_trampoline(void)
{
    __asm__ volatile(
        "push {r0, r1, r2, r3, lr}\n\t"
        "sub sp, #4\n\t"
        "bl dbl_vdf_observe\n\t"
        "bl dbl_vdf_resume_addr\n\t"
        "mov r12, r0\n\t"
        "add sp, #4\n\t"
        "pop {r0, r1, r2, r3, lr}\n\t"
        ".short 0xe92d, 0x47f0\n\t"     /* stmdb sp!, {r4-r9,sl,lr} (original) */
        ".short 0xf100, 0x0808\n\t"     /* add.w r8, r0, #8         (original) */
        ".short 0xaf00\n\t"             /* add r7, sp, #0           (original) */
        "bx r12\n\t");
}

__attribute__((used,noinline)) static int hook_vdf_install(void)
{
    if (g_vdf_patched) return 1;
    g_vdf_base = mr_libs.obj_base;
    if (!g_vdf_base) return 0;
    g_vdf_off = g_vdf_base + OFF_VDF_UPDATE;
    for (int i = 0; i < (int)VDF_PATCH_LEN; i++)
        if (*(volatile u8 *)(unsigned long)(g_vdf_off + (u32)i) != k_vdf_orig[i]) {
            mr_log("vdf-mismatch", g_vdf_off);
            return 0;
        }
    u32 page = g_vdf_off & 0xFFFFF000u;
    if (mr_err(mr_sc3(125, (long)page, 4096, 7))) {
        mr_log("vdf-mprot1", page);
        return 0;
    }
    for (int i = 0; i < (int)VDF_PATCH_LEN; i++)
        g_vdf_saved[i] = *(volatile u8 *)(unsigned long)(g_vdf_off + (u32)i);
    /* Do NOT use inline-asm `adr` for a symbol in another function section:
     * the assembler resolves it section-relative and --gc-sections then moves
     * the sections, leaving a wrong target.  A C function-address expression
     * makes the linker emit a real relocation to the retained trampoline. */
    u32 target = ((u32)(unsigned long)&dbl_vdf_trampoline) | 1u;
    volatile u8 *p = (volatile u8 *)(unsigned long)g_vdf_off;
    p[0] = 0xdf; p[1] = 0xf8; p[2] = 0x04; p[3] = 0xf0; /* ldr.w pc,[pc,#4] -> 0x674 */
    p[4] = 0x00; p[5] = 0xbf;                         /* nop at 0x672 */
    p[6] = (u8)(target & 0xff); p[7] = (u8)((target >> 8) & 0xff);
    p[8] = (u8)((target >> 16) & 0xff); p[9] = (u8)((target >> 24) & 0xff);
    __asm__ volatile("dsb sy" ::: "memory");
    __asm__ volatile("isb sy" ::: "memory");
    mr_sc3(0x0f0002, (long)g_vdf_off, (long)(g_vdf_off + 12), 0);
    /* Keep PROT_EXEC!  mprotect(3)=RW removes X from this live libObj code
     * page; the next update_osd call would instruction-abort before reaching
     * our trampoline (v0.11.10/.11 reboot with no vdf-first).  Leave RWX. */
    mr_sc3(125, (long)page, 4096, 7);
    g_vdf_patched = 1;
    g_vdf_active = 1;
    mr_log("vdf-on", g_vdf_off);
    mr_log("vdf-tramp", target);
    return 1;
}

__attribute__((used,noinline)) static void hook_vdf_remove(void)
{
    g_vdf_active = 0;
    if (!g_vdf_patched) return;
    u32 page = g_vdf_off & 0xFFFFF000u;
    if (!mr_err(mr_sc3(125, (long)page, 4096, 7))) {
        volatile u8 *p = (volatile u8 *)(unsigned long)g_vdf_off;
        for (int i = 0; i < (int)VDF_PATCH_LEN; i++) p[i] = g_vdf_saved[i];
        __asm__ volatile("dsb sy" ::: "memory");
        __asm__ volatile("isb sy" ::: "memory");
        mr_sc3(0x0f0002, (long)g_vdf_off, (long)(g_vdf_off + 12), 0);
        mr_sc3(125, (long)page, 4096, 7);   /* keep page executable after restore */
    }
    g_vdf_patched = 0;
    mr_log("vdf-off", 1);
}

#define GOT_PUSH 0x013d04c0u

typedef unsigned int (*push_fn)(void *mgr, void *ev, unsigned int notify);
static push_fn g_orig_push;
static volatile int g_push_hooked;

static unsigned int dbl_push(void *mgr, void *ev, unsigned int notify)
{
    unsigned int rc = 0;
    if (g_orig_push) rc = g_orig_push(mgr, ev, notify);

    if (ev) {
        /* 不再每次事件写日志（每次 mr_log 都是 open/write/close，
         * UI 事件密集时会把相机 UI 线程拖死） */

        /* 有残影时节流重画：每 3 个事件最多写一次屏，
         * 否则相机写卡期间 UI 线程会全部耗在 1.2MB 的写屏上（表现为卡死） */
        if (!g_vdf_active && (g_ghost_on || g_progress_on || g_banner_on) &&
            osd_frame && osd_ntargets > 0) {
            static unsigned int throttle;
            if ((++throttle % 3u) == 1u) osd_blit();
        }
    }
    return rc;
}

static void hook_push_remove(void)
{
    if (!g_push_hooked || !mr_libs.obj_base) return;
    u32 addr = mr_libs.obj_base + GOT_PUSH;
    u32 page = addr & 0xFFFFF000u;
    if (mr_sc3(125, (long)(unsigned long)page, 4096, 7) != 0) return;
    *(u32 *)(unsigned long)addr = (u32)(unsigned long)g_orig_push;
    asm volatile("dsb" ::: "memory"); mr_sc3(125, (long)(unsigned long)(addr & 0xFFFFF000u), 4096, 3);
    g_push_hooked = 0;
    mr_log("dbl-pushoff", 1);
}
static int hook_push_install(void)
{
    if (g_push_hooked) return 1;
    if (!mr_libs.obj_base) return 0;
    u32 addr = mr_libs.obj_base + GOT_PUSH;
    u32 page = addr & 0xFFFFF000u;
    if (mr_sc3(125, (long)(unsigned long)page, 4096, 7) != 0) return 0;
    u32 old = *(u32 *)(unsigned long)addr;
    if (!old) return 0;
    if ((old & ~1u) == ((u32)(unsigned long)&dbl_push & ~1u)) {   /* 已经是我们的钩子 */
        mr_sc3(125, (long)(unsigned long)page, 4096, 3);
        g_push_hooked = 1;
        return 1;
    }
    g_orig_push = (push_fn)(unsigned long)old;
    *(u32 *)(unsigned long)addr = (u32)(unsigned long)&dbl_push | 1u;
    asm volatile("dsb" ::: "memory"); mr_sc3(125, (long)(unsigned long)(addr & 0xFFFFF000u), 4096, 3);
    g_push_hooked = 1;
    return 1;
}
/* ---------- 状态文字（5x7 点阵） ---------- */
static const u8 font_glyph[][7] = {
    /* B */ {0x0F,0x11,0x11,0x0F,0x11,0x11,0x0F},
    /* U */ {0x11,0x11,0x11,0x11,0x11,0x11,0x0E},
    /* S */ {0x0E,0x11,0x01,0x0E,0x10,0x11,0x0E},
    /* Y */ {0x11,0x11,0x0A,0x04,0x04,0x04,0x04},
    /* D */ {0x0F,0x11,0x11,0x11,0x11,0x11,0x0F},
    /* O */ {0x0E,0x11,0x11,0x11,0x11,0x11,0x0E},
    /* N */ {0x11,0x19,0x15,0x15,0x13,0x11,0x11},
    /* E */ {0x1F,0x01,0x01,0x0F,0x01,0x01,0x1F},
    /* F */ {0x1F,0x01,0x01,0x0F,0x01,0x01,0x01},
    /* A */ {0x0E,0x11,0x11,0x1F,0x11,0x11,0x11},
    /* I */ {0x1F,0x04,0x04,0x04,0x04,0x04,0x1F},
    /* L */ {0x01,0x01,0x01,0x01,0x01,0x01,0x1F},
    /* 0 */ {0x0E,0x11,0x13,0x15,0x19,0x11,0x0E},
    /* 1 */ {0x04,0x0C,0x04,0x04,0x04,0x04,0x0E},
    /* 2 */ {0x0E,0x11,0x01,0x02,0x04,0x08,0x1F},
    /* 3 */ {0x1F,0x02,0x04,0x02,0x01,0x11,0x0E},
    /* 4 */ {0x02,0x06,0x0A,0x12,0x1F,0x02,0x02},
    /* 5 */ {0x1F,0x10,0x1E,0x01,0x01,0x11,0x0E},
    /* 6 */ {0x06,0x08,0x10,0x1E,0x11,0x11,0x0E},
    /* 7 */ {0x1F,0x01,0x02,0x04,0x08,0x08,0x08},
    /* 8 */ {0x0E,0x11,0x11,0x0E,0x11,0x11,0x0E},
    /* 9 */ {0x0E,0x11,0x11,0x0F,0x01,0x02,0x0C},
    /* % */ {0x18,0x19,0x02,0x04,0x08,0x13,0x03}
};
#define GLYPH_B 0
#define GLYPH_U 1
#define GLYPH_S 2
#define GLYPH_Y 3
#define GLYPH_D 4
#define GLYPH_O 5
#define GLYPH_N 6
#define GLYPH_E 7
#define GLYPH_F 8
#define GLYPH_A 9
#define GLYPH_I 10
#define GLYPH_L 11
/* GLYPH_DIGIT0 / GLYPH_PCT 定义在文件顶部（osd_progress 先用） */

/* 状态：0=无 1=处理中 2=完成 3=失败 */
static int g_status;
static int g_status_n;
static u32 g_status_until_ms;

static void osd_text_col(int glyph, int px, int py, int scale, u16 color)
{
    if (glyph < 0 || glyph >= (int)(sizeof font_glyph / 7)) return;
    for (int r = 0; r < 7; r++) {
        u8 bits = font_glyph[glyph][r];
        for (int c = 0; c < 5; c++) {
            if (!(bits & (1u << (4 - c)))) continue;
            for (int dy = 0; dy < scale; dy++) {
                int y = py + r * scale + dy;
                if (y < 0 || y >= OSD_H) continue;
                for (int dx = 0; dx < scale; dx++) {
                    int x = px + c * scale + dx;
                    if (x < 0 || x >= OSD_W) continue;
                    osd_frame[y * OSD_W + x] = color;
                }
            }
        }
    }
}

static void osd_text(int glyph, int px, int py, int scale)
{
    osd_text_col(glyph, px, py, scale, 0xFFFF);   /* 不透明白 */
}

/* 把 EXIF 里的 PixelXDimension/PixelYDimension 改成实际输出尺寸，
 * 否则相机发现"EXIF 写的尺寸 ≠ JPEG 实际尺寸"会拒绝回放 */
/* 写入成功提示：中央绿框 + "DONE" */
static void osd_ok_banner(void)
{
    if (!osd_frame) return;
    int x0 = 180, y0 = 200, w = 280, h = 80;
    for (int y = y0; y < y0 + h; y++) {
        for (int x = x0; x < x0 + w; x++) {
            if (x < 0 || x >= (int)OSD_W || y < 0 || y >= (int)OSD_H) continue;
            osd_frame[y * OSD_W + x] = (u16)0x8200;   /* 半透明深蓝底 */
        }
    }
    for (int x = x0; x < x0 + w; x++) {
        osd_frame[y0 * OSD_W + x] = 0x8F00;
        osd_frame[(y0 + 1) * OSD_W + x] = 0x8F00;
        osd_frame[(y0 + h - 2) * OSD_W + x] = 0x8F00;
        osd_frame[(y0 + h - 1) * OSD_W + x] = 0x8F00;
    }
    for (int y = y0; y < y0 + h; y++) {
        osd_frame[y * OSD_W + x0] = 0x8F00;
        osd_frame[y * OSD_W + x0 + 1] = 0x8F00;
        osd_frame[y * OSD_W + x0 + w - 2] = 0x8F00;
        osd_frame[y * OSD_W + x0 + w - 1] = 0x8F00;
    }
    int sc = 5;
    int px = x0 + 40;
    int py = y0 + 22;
    osd_text(GLYPH_D, px, py, sc);
    osd_text(GLYPH_O, px + 6 * sc, py, sc);
    osd_text(GLYPH_N, px + 12 * sc, py, sc);
    osd_text(GLYPH_E, px + 18 * sc, py, sc);
    g_banner_on = 1;
    osd_blit();
}

static void osd_status(void)
{
    if (!osd_frame || g_status == 0) return;

    int glyphs[6];
    int ng = 0;
    if (g_status == 1) { glyphs[ng++] = GLYPH_B; glyphs[ng++] = GLYPH_U;
                         glyphs[ng++] = GLYPH_S; glyphs[ng++] = GLYPH_Y; }
    else if (g_status == 2) { glyphs[ng++] = GLYPH_D; glyphs[ng++] = GLYPH_O;
                              glyphs[ng++] = GLYPH_N; glyphs[ng++] = GLYPH_E; }
    else { glyphs[ng++] = GLYPH_F; glyphs[ng++] = GLYPH_A;
           glyphs[ng++] = GLYPH_I; glyphs[ng++] = GLYPH_L; }

    int digits = 0, tmp = g_status_n;
    if (tmp > 0) { while (tmp) { digits++; tmp /= 10; } }
    if (digits > 0 && ng < 6) glyphs[ng++] = -1;   /* 占位：数字 */

    int scale = 3;
    int gw = 5 * scale + scale;      /* 含字距 */
    int total = (ng - (digits ? 1 : 0)) * gw + (digits ? digits * gw : 0);

    int x0 = 12;
    int y0 = OSD_H - 7 * scale - 12;

    /* 半透明底衬，便于阅读 */
    for (int y = y0 - 6; y < y0 + 7 * scale + 6; y++) {
        if (y < 0 || y >= OSD_H) continue;
        for (int x = x0 - 6; x < x0 + total + 6; x++) {
            if (x < 0 || x >= OSD_W) continue;
            osd_frame[y * OSD_W + x] = 0x8000;      /* 黑，50% 透明 */
        }
    }

    int px = x0;
    for (int i = 0; i < ng; i++) {
        if (glyphs[i] == -1) {
            /* 画张数 */
            char d[8]; int nd = 0, v = g_status_n;
            if (v == 0) { d[nd++] = '0'; }
            while (v && nd < 8) { d[nd++] = (char)('0' + v % 10); v /= 10; }
            for (int k = nd - 1; k >= 0; k--) {
                osd_text(GLYPH_DIGIT0 + (d[k] - '0'), px, y0, scale);
                px += gw;
            }
        } else {
            osd_text(glyphs[i], px, y0, scale);
            px += gw;
        }
    }
}
/* ---------- 文件 ---------- */
static const char *folder_name_at(int i)
{
    return (i == 0) ? "101MSDCF" : (i == 1) ? "100MSDCF" : (i == 2) ? "102MSDCF" : "103MSDCF";
}

static int stat_size(const char *path, u32 *sz);

/* 从卡上找"最新那张照片"，用它所在的文件夹。
 * 不猜名字、不新建、不修改任何目录结构。
 */
static int find_folder(void)
{
    char best_name[24];
    char best_folder[16];
    best_name[0] = 0;
    best_folder[0] = 0;

    /* 1) 列出 B:/DCIM 下的子目录 */
    char dpat[32];
    int o = 0;
    ast(dpat, &o, "B:/DCIM/*"); dpat[o] = 0;
    for (int i = 0; i < 2112; i++) fb[i] = 0;
    if (f_findfirst(dpat, 0x10u, fb) == 0) {
        char dirs[8][16];
        int nd = 0;
        for (int k = 0; k < 64 && nd < 8; k++) {
            u32 np = *(u32 *)&fb[0];
            if (np >= 0x01000000u && np < 0x40000000u) {
                const char *s = (const char *)(unsigned long)np;
                char nm[24];
                int n = 0;
                for (int i = 0; i < 23; i++) { char ch = s[i]; if (!ch) break; nm[n++] = ch; }
                nm[n] = 0;
                if (n > 0 && n < 16) {
                    int fo = 0;
                    while (nm[fo] && fo < 15) { dirs[nd][fo] = nm[fo]; fo++; }
                    dirs[nd][fo] = 0;
                    nd++;
                }
            }
            if (f_findnext(fb) != 0) break;
        }

        if (nd > 0) strcpyn(dirs0, dirs[0], sizeof dirs0);

        /* 2) 每个子目录里找最大编号的 JPG，取全局最新的那个目录 */
        for (int d = 0; d < nd; d++) {
            char fpat[64];
            int o2 = 0;
            ast(fpat, &o2, "B:/DCIM/"); ast(fpat, &o2, dirs[d]); ast(fpat, &o2, "/*"); fpat[o2] = 0;
            for (int i = 0; i < 2112; i++) fb[i] = 0;
            if (f_findfirst(fpat, 0x80u, fb) != 0) continue;

            char local[24];
            local[0] = 0;
            for (int k = 0; k < 500; k++) {
                u32 np = *(u32 *)&fb[0];
                if (np >= 0x01000000u && np < 0x40000000u) {
                    const char *s = (const char *)np;
                    char nm[24];
                    int n = 0;
                    for (int i = 0; i < 23; i++) { char ch = s[i]; if (!ch) break; nm[n++] = ch; }
                    nm[n] = 0;
                    if (n >= 5 && nm[n-3] == 'J' && nm[n-2] == 'P' && nm[n-1] == 'G') {
                        int ismix = (n >= 7 && nm[3] == '_' && nm[4] == 'M');
                        int isdcf = (n >= 9 && nm[3]=='0' && nm[4]=='9' && nm[5]=='9' && nm[6]=='9');
                        int isout = (g_out_name[0] && streq(nm, g_out_name));
                        if (!ismix && !isdcf && !isout && namelt(local, nm)) strcpyn(local, nm, sizeof local);
                    }
                }
                if (f_findnext(fb) != 0) break;
            }
            /* 我们的合成图只有几百 KB，真实照片至少数 MB：
             * 小于 2 MB 的候选不算"你拍的照片" */
            if (local[0]) {
                char lp[64];
                int o3 = 0;
                ast(lp, &o3, "B:/DCIM/"); ast(lp, &o3, dirs[d]); ast(lp, &o3, "/"); ast(lp, &o3, local);
                lp[o3] = 0;
                u32 lsz = 0;
                if (stat_size(lp, &lsz) != 0 || lsz < 2000000u) local[0] = 0;
            }
            if (local[0] && namelt(best_name, local)) {
                strcpyn(best_name, local, sizeof best_name);
                strcpyn(best_folder, dirs[d], sizeof best_folder);
            }
        }
    }

    if (!best_folder[0]) {
        /* 卡上一张照片都没有：用第一个存在的 MSDCF 目录（拍第一张后自然就有照片） */
        if (dirs0[0]) {
            strcpyn(folder, dirs0, sizeof folder);
            mr_log("dbl-folderE", *(u32 *)&folder[0]);
            return 0;
        }
        return -1;
    }
    strcpyn(folder, best_folder, sizeof folder);
    mr_log("dbl-folder", *(u32 *)&folder[0]);
    return 0;
}
/* 枚举可能失效：按编号探测下一个文件名（Stat 是实时查询） */
static int probe_next(const char *base, char *out, int cap)
{
    if (!base || base[0] == 0) return -1;
    u32 num = 0;
    int digits = 0;
    for (int i = 3; i < 8; i++) {
        char ch = base[i];
        if (ch < '0' || ch > '9') break;
        num = num * 10u + (u32)(ch - '0');
        digits++;
    }
    if (digits < 4) return -2;

    char path[64];
    for (u32 k = 1; k <= 20u; k++) {
        u32 v = num + k;
        char d[6];
        d[5] = 0;
        for (int i = 4; i >= 0; i--) { d[i] = (char)('0' + v % 10u); v /= 10u; }
        char nm[20];
        int o = 0;
        ast(nm, &o, "DSC"); ast(nm, &o, d); ast(nm, &o, ".JPG");
        int o2 = 0;
        ast(path, &o2, "B:/DCIM/"); ast(path, &o2, folder); ast(path, &o2, "/"); ast(path, &o2, nm);
        path[o2] = 0;
        u32 sz2 = 0;
        if (stat_size(path, &sz2) == 0 && sz2 > 0) {
            /* 不能把自己刚写的合成图当成下一张。newest_name() 已经有这个排除，
             * 但枚举缓存看不到新图时会走 probe_next()；之前漏了这层检查，
             * 导致完成后多出来的完成消息把 g_out_name 当成“第一张”再次处理。 */
            if (g_out_name[0] && streq(nm, g_out_name)) continue;
            if (nm[3] == '0' && nm[4] == '9' && nm[5] == '9' && nm[6] == '9' && nm[7] == '9')
                continue;
            strcpyn(out, nm, cap);
            mr_log("dbl-probe", k);
            return 0;
        }
    }
    return -3;
}

static int newest_name(char *out, int cap)
{
    char pat[64];
    int o = 0;
    ast(pat, &o, "B:/DCIM/"); ast(pat, &o, folder); ast(pat, &o, "/*"); pat[o] = 0;
    for (int i = 0; i < 2112; i++) fb[i] = 0;
    if (f_findfirst(pat, 0x80u, fb) != 0) return -1;

    char best[20];
    best[0] = 0;
    for (int k = 0; k < 500; k++) {
        u32 np = *(u32 *)&fb[0];
        if (np >= 0x01000000u && np < 0x40000000u) {
            const char *str = (const char *)(unsigned long)np;
            char nm[24];
            int n = 0;
            for (int i = 0; i < 23; i++) { char ch = str[i]; if (!ch) break; nm[n++] = ch; }
            nm[n] = 0;
            if (n >= 5 && nm[n-3] == 'J' && nm[n-2] == 'P' && nm[n-1] == 'G') {
                /* 排除我们自己生成的两个文件 */
                int ismix = (n >= 7 && nm[3] == '_' && nm[4] == 'M');
                int isdcf = (n >= 9 && nm[3]=='0' && nm[4]=='9' && nm[5]=='9' && nm[6]=='9' && nm[7]=='9');
                int isout = (g_out_name[0] && streq(nm, g_out_name));
                if (!ismix && !isdcf && !isout && namelt(best, nm)) strcpyn(best, nm, sizeof best);
            }
        }
        if (f_findnext(fb) != 0) break;
    }
    if (!best[0]) return -2;
    strcpyn(out, best, cap);
    return 0;
}

/* 由 "DSC07682.JPG" 生成 "DSC07683.JPG"（编号 + 1，5 位补零） */
static int next_name_after(const char *base, char *out, int cap)
{
    if (!base || base[0] == 0) return -1;
    u32 num = 0;
    int digits = 0;
    for (int i = 3; i < 8; i++) {
        char ch = base[i];
        if (ch < '0' || ch > '9') break;
        num = num * 10u + (u32)(ch - '0');
        digits++;
    }
    if (digits < 4) return -2;
    num += 1u;
    char d[6];
    d[5] = 0;
    for (int i = 4; i >= 0; i--) { d[i] = (char)('0' + num % 10u); num /= 10u; }
    int o = 0;
    ast(out, &o, "DSC"); ast(out, &o, d); ast(out, &o, ".JPG");
    out[o] = 0;
    if (o >= cap) return -3;
    return 0;
}

static int build_path(char *dst, const char *name)
{
    int o = 0;
    ast(dst, &o, "B:/DCIM/"); ast(dst, &o, folder); ast(dst, &o, "/"); ast(dst, &o, name);
    dst[o] = 0;
    return o;
}

static int stat_size(const char *path, u32 *sz)
{
    /* 注意：Fsys 的查找上下文就存在 fb 里，这里必须用独立缓冲，
     * 否则调用 Stat 会把 FindFirst 的状态踩坏，之后枚举什么都找不到。 */
    static u8 stbuf[2112] __attribute__((aligned(8)));
    for (int i = 0; i < 2112; i++) stbuf[i] = 0;
    if (f_stat(path, (u8 *)stbuf) != 0) return -1;
    *sz = *(u32 *)&stbuf[0];
    return *sz ? 0 : -2;
}

static int read_whole(const char *path, u8 *dst, u32 cap, u32 *got)
{
    u32 h = 0;
    if (f_open(path, &h, 1u) != 0 || !h) return -1;
    u32 total = 0;
    for (;;) {
        u32 room = cap - total;
        if (!room) break;
        u32 chunk = room > 65536u ? 65536u : room;
        int n = f_read(h, dst + total, chunk);
        if (n <= 0) break;
        total += (u32)n;
    }
    f_close(h);
    *got = total;
    return total ? 0 : -2;
}

static int write_sd(const char *path, const u8 *src, u32 n)
{
    /* 先删旧文件：mode=6 打开已存在文件不截断，会留旧尾巴 */
    if (f_remove) mr_log("dbl-rm", (u32)f_remove(path));

    u32 h = 0;
    int r6 = f_open(path, &h, 6u);
    mr_log("dbl-o6", (u32)r6);
    if (r6 != 0 || !h) {
        h = 0;
        int r2 = f_open(path, &h, 2u);
        mr_log("dbl-o2", (u32)r2);
        if (r2 != 0 || !h) return -1;
    }

    /* 4 KB 分块：64 KB 一次太大，实测会丢字节 */
    u32 done = 0;
    int last_pct = -1;
    while (done < n) {
        u32 chunk = n - done;
        if (chunk > 4096u) chunk = 4096u;
        int w = f_write(h, src + done, chunk);
        if (w <= 0) { mr_log("dbl-wfail", (u32)done); break; }
        done += (u32)w;
        if (g_wr_pct && n) {                      /* 写卡阶段 90% → 100% */
            int pct = 90 + (int)((done * 10u) / n);
            if (pct > 100) pct = 100;
            /* 每 4KB 都刷 1.2MB OSD 太慢；只在百分比变化时刷。 */
            if (pct != last_pct) {
                last_pct = pct;
                if (osd_ntargets > 0) osd_progress(pct);
            }
        }
    }
    /* 必须 Flush：Fsys_Write 只是入缓冲，不 Flush 不会真正落盘 */
    if (f_flush) mr_log("dbl-flush", (u32)f_flush(h));
    f_close(h);
    mr_log("dbl-wrote", done);
    return done == n ? 0 : -2;
}

/* 从末尾找可解码的预览段 */
static const u8 *pick_preview(const u8 *d, u32 n, u32 *out_len)
{
    if (n < 512) return 0;
    u32 found = 0;
    for (u32 i = n - 3; i > 0 && found < 8; i--) {
        if (d[i] == 0xFF && d[i+1] == 0xD8 && d[i+2] == 0xFF) {
            found++;
            u32 seg = n - i;
            if (seg < 512) continue;
            fp_jdec_ctx_t c;
            fp_jpeg_info_t inf;
            if (fp_jdec_begin(d + i, seg, &c, &inf) == 0) {
                u32 area = (u32)inf.width * (u32)inf.height;
                if (area >= 100000u && area <= 4000000u) { *out_len = seg; return d + i; }
            }
        }
    }
    fp_jdec_ctx_t c;
    fp_jpeg_info_t inf;
    if (fp_jdec_begin(d, n, &c, &inf) == 0) { *out_len = n; return d; }
    return 0;
}

/* YCbCr(单像素) → RGB 写入 g_rgb */
static void put_rgb(int x, int y, int Y, int Cb, int Cr)
{
    int cb = Cb - 128, cr = Cr - 128;
    int R = Y + ((91881 * cr) >> 16);
    int G = Y - ((22554 * cb + 46802 * cr) >> 16);
    int B = Y + ((116130 * cb) >> 16);
    if (R < 0) R = 0;
    if (R > 255) R = 255;
    if (G < 0) G = 0;
    if (G > 255) G = 255;
    if (B < 0) B = 0;
    if (B > 255) B = 255;
    u8 *o = g_rgb + ((u32)y * (u32)g_w + (u32)x) * 3u;
    o[0] = (u8)R; o[1] = (u8)G; o[2] = (u8)B;
}

/* 把一张照片的预览解码成 RGB（作为残影） */
static int load_overlay(const char *name)
{
    char path[64];
    u32 sz = 0;
    build_path(path, name);
    if (stat_size(path, &sz)) { mr_log("dbl-nostat", 0); return -1; }

    /* 缓冲复用：只按容量增长分配一次，避免每张都吃掉 25 MB */
    static u8 *s_buf, *s_bufO, *s_yy, *s_cc, *s_sy, *s_sc, *s_bo;
    static u32 s_buf_cap, s_bufO_cap, s_strip_cap, s_bo_cap;

    u32 need_buf = sz + 4096u;
    if (!s_buf || s_buf_cap < need_buf) {
        s_buf = alloc(need_buf);
        if (!s_buf) return -2;
        s_buf_cap = need_buf;
    }
    u8 *buf = s_buf;
    u32 got = 0;
    if (read_whole(path, buf, sz + 4096u, &got)) { mr_log("dbl-noread", got); return -3; }
    mr_log("dbl-read", got);

    u32 pv = 0;
    const u8 *seg = pick_preview(buf, got, &pv);
    if (!seg) { mr_log("dbl-nopv", 0); return -4; }

    fp_jdec_ctx_t d;
    fp_jpeg_info_t info;
    if (fp_jdec_begin(seg, pv, &d, &info) != 0) { mr_log("dbl-nodec", 0); return -5; }

    int W = info.width, H = info.height, pw = (W + 15) & ~15;
    if (!g_rgb) g_rgb = alloc((u32)W * (u32)H * 3u);
    if (!g_rgb) return -6;
    g_w = W; g_h = H;
    mr_log("dbl-dims", (u32)((W << 16) | (H & 0xFFFF)));

    u8 *yy = alloc((u32)pw * 32u);
    u8 *cc = alloc((u32)pw * 32u);
    if (!yy || !cc) return -7;

    for (int my = 0; my < d.mcus_y; my++) {
        if (fp_jdec_decode_mcu_row(&d, my, yy, pw, cc, pw, 0) != 0) { mr_log("dbl-dfail", (u32)my); return -8; }
        int y0 = my * d.mcu_h;
        for (int r = 0; r < d.mcu_h && y0 + r < H; r++) {
            for (int x = 0; x < W; x++) {
                int Y = yy[(u32)r * (u32)pw + x];
                int ci = x >> 1;
                int Cb = cc[(u32)(r >> 1) * (u32)pw + ci * 2];
                int Cr = cc[(u32)(r >> 1) * (u32)pw + ci * 2 + 1];
                put_rgb(x, y0 + r, Y, Cb, Cr);
            }
        }
    }
    return 0;
}

/* 把一张照片的预览累积进 acc，并生成合成图写盘
 * 平均：acc += (new - acc) / N
 * 加法：acc = min(acc + new, 255)
 */
static int accumulate_shot(const char *name, int mode, const char *out_name)
{
    char path[64];
    int final = (out_name && out_name[0]) ? 1 : 0;
    u32 t_start = now_ms();
    u32 sz = 0;
    build_path(path, name);
    if (stat_size(path, &sz) || !sz) return -1;

    /* 读整文件（缓冲复用） */
    static u8 *s_buf;
    static u32 s_buf_cap;
    u32 need = sz + 4096u;
    if (!s_buf || s_buf_cap < need) {
        s_buf = alloc(need);
        if (!s_buf) return -2;
        s_buf_cap = need;
    }
    u32 got = 0;
    if (read_whole(path, s_buf, need, &got)) return -3;
    mr_log("acc-read", got);

    u32 pv = 0;
    const u8 *seg = pick_preview(s_buf, got, &pv);
    if (!seg) return -4;

    fp_jdec_ctx_t d;
    fp_jpeg_info_t info;
    if (fp_jdec_begin(seg, pv, &d, &info) != 0) return -5;

    int W = info.width, H = info.height, pw = (W + 15) & ~15;
    mr_log("acc-dims", (u32)((W << 16) | (H & 0xFFFF)));

    /* 全分辨率平面：Y / Cb / Cr */
    static u8 *pl_y, *pl_cb, *pl_cr;
    static int pl_w, pl_h;
    if (!pl_y || pl_w != W || pl_h != H) {
        pl_y  = alloc((u32)W * (u32)H);
        pl_cb = alloc((u32)W * (u32)H);
        pl_cr = alloc((u32)W * (u32)H);
        if (!pl_y || !pl_cb || !pl_cr) return -6;
        pl_w = W; pl_h = H;
        acc_n = 0;
    }
    acc_n++;
    int N = acc_n;
    mr_log("acc-n", (u32)N);
    g_ghost_on = 1;

    /* 进度条从干净帧开始：否则上一组的 DONE 横幅/残影会从帧里透出来。
     * 先显示 0%，让按下快门后的处理立即有反馈。 */
    osd_frame_clear();
    osd_progress(0);

    /* 解码条带缓冲（复用） */
    static u8 *s_yy, *s_cc;
    static u32 s_strip_cap;
    u32 strip_need = (u32)pw * 64u;
    if (!s_yy || s_strip_cap < strip_need) {
        s_yy = alloc(strip_need);
        s_cc = alloc(strip_need);
        if (!s_yy || !s_cc) return -7;
        s_strip_cap = strip_need;
    }

    /* 第一遍：解码并累积到平面。
     * 实测：不管 info.is_420 怎么说，色度都是"每 2 像素 1 样本、每 2 行 1 行"。
     * 首张不需要编码写卡（残影直接用平面生成），只有最后一张才编码。 */
    int decode_end_pct = final ? 60 : 100;
    for (int my = 0; my < d.mcus_y; my++) {
        if (g_stop) return -20;                     /* 关闭时立刻退出 */
        if (fp_jdec_decode_mcu_row(&d, my, s_yy, pw, s_cc, pw, 0) != 0) return -8;
        int y0 = my * d.mcu_h;
        for (int r = 0; r < d.mcu_h; r++) {
            int yrow = y0 + r;
            if (yrow >= H) break;
            u8 *src_y = s_yy + (u32)r * (u32)pw;
            const u8 *src_c = s_cc + (u32)(r >> 1) * (u32)pw;
            u8 *dy = pl_y + (u32)yrow * (u32)W;
            u8 *dcb = pl_cb + (u32)yrow * (u32)W;
            u8 *dcr = pl_cr + (u32)yrow * (u32)W;
            /* 把 mode / N 的分支移到像素循环外；平均用常数 2 除法（编译器会转成移位），
             * 避免每像素一次运行时除法。N==1 时四种模式都等于直接取新图。 */
            if (N == 1) {
                for (int x = 0; x < W; x++) {
                    int ci = x >> 1;
                    dy[x]  = src_y[x];
                    dcb[x] = src_c[ci * 2];
                    dcr[x] = src_c[ci * 2 + 1];
                }
            } else if (mode == 0) {
                if (N == 2) {
                    for (int x = 0; x < W; x++) {
                        int ci = x >> 1;
                        int av = dy[x], nv = src_y[x];
                        int acb = dcb[x], ncb = src_c[ci * 2];
                        int acr = dcr[x], ncr = src_c[ci * 2 + 1];
                        dy[x]  = (u8)(av + (nv - av) / 2);
                        dcb[x] = (u8)(acb + (ncb - acb) / 2);
                        dcr[x] = (u8)(acr + (ncr - acr) / 2);
                    }
                } else {
                    for (int x = 0; x < W; x++) {
                        int ci = x >> 1;
                        int av = dy[x], nv = src_y[x];
                        int acb = dcb[x], ncb = src_c[ci * 2];
                        int acr = dcr[x], ncr = src_c[ci * 2 + 1];
                        dy[x]  = (u8)(av + (nv - av) / N);
                        dcb[x] = (u8)(acb + (ncb - acb) / N);
                        dcr[x] = (u8)(acr + (ncr - acr) / N);
                    }
                }
            } else if (mode == 1) {
                for (int x = 0; x < W; x++) {
                    int ci = x >> 1;
                    int av = dy[x], nv = src_y[x];
                    int acb = dcb[x], ncb = src_c[ci * 2];
                    int acr = dcr[x], ncr = src_c[ci * 2 + 1];
                    dy[x]  = (u8)((av + nv > 255) ? 255 : av + nv);
                    dcb[x] = (u8)((acb + ncb > 255) ? 255 : acb + ncb);
                    dcr[x] = (u8)((acr + ncr > 255) ? 255 : acr + ncr);
                }
            } else if (mode == 2) {
                for (int x = 0; x < W; x++) {
                    int ci = x >> 1;
                    int av = dy[x], nv = src_y[x];
                    int acb = dcb[x], ncb = src_c[ci * 2];
                    int acr = dcr[x], ncr = src_c[ci * 2 + 1];
                    dy[x]  = (u8)(nv > av ? nv : av);
                    dcb[x] = (u8)(ncb > acb ? ncb : acb);
                    dcr[x] = (u8)(ncr > acr ? ncr : acr);
                }
            } else {
                for (int x = 0; x < W; x++) {
                    int ci = x >> 1;
                    int av = dy[x], nv = src_y[x];
                    int acb = dcb[x], ncb = src_c[ci * 2];
                    int acr = dcr[x], ncr = src_c[ci * 2 + 1];
                    dy[x]  = (u8)(nv < av ? nv : av);
                    dcb[x] = (u8)(ncb < acb ? ncb : acb);
                    dcr[x] = (u8)(ncr < acr ? ncr : acr);
                }
            }
        }
        if ((my & 15) == 0 && osd_ntargets > 0) {
            int pct = (d.mcus_y > 0) ? (my * decode_end_pct / d.mcus_y) : 0;
            osd_progress(pct);
        }
    }
    u32 t_dec_end = now_ms();
    mr_log("acc-dms", t_dec_end - t_start);

    if (!final) {
        /* 首张到此为止：只保留平面并生成残影，不编码、不写卡。
         * 这样每组的第二张才做一次编码，SD 卡只写最终一张。 */
        osd_progress(100);
        if (!g_rgb) g_rgb = alloc((u32)W * (u32)H * 3u);
        if (!g_rgb) return -14;
        g_w = W; g_h = H;
        for (int y = 0; y < H; y++) {
            for (int x = 0; x < W; x++) {
                put_rgb(x, y, pl_y[(u32)y * (u32)W + x],
                        pl_cb[(u32)y * (u32)W + x], pl_cr[(u32)y * (u32)W + x]);
            }
        }
        mr_log("acc-ms", now_ms() - t_start);
        return 0;
    }

    /* 第二遍：统一按 4:2:0 编码（16 行 Y + 8 行色度） */
    u32 capO = (u32)W * (u32)H / 2u + 1024u * 1024u;
    static u8 *s_bo;
    static u32 s_bo_cap;
    if (!s_bo || s_bo_cap < capO) {
        s_bo = alloc(capO);
        if (!s_bo) return -9;
        s_bo_cap = capO;
    }
    u8 *bufO = s_bo;

    static u8 *s_sy2, *s_sc2;
    if (!s_sy2 || s_strip_cap < strip_need) {
        s_sy2 = alloc(strip_need);
        s_sc2 = alloc(strip_need);
        if (!s_sy2 || !s_sc2) return -10;
    }

    fp_jenc_ctx_t enc;
    /* 统一输出 4:2:2（相机原照就是 0x21，回放可能只认这种） */
    if (fp_jenc_begin(W, H, 0, 92, info.has_soi, seg, pv, bufO, capO, &enc) != 0) return -11;

    int enc_rows = (H + 7) / 8;                 /* 4:2:2 的 MCU 高 8 行 */
    for (int my = 0; my < enc_rows; my++) {
        int ey0 = my * 8;
        for (int r = 0; r < 8; r++) {
            int yrow = ey0 + r;
            u8 *dst = s_sy2 + (u32)r * (u32)pw;
            if (yrow < H) {
                const u8 *srcp = pl_y + (u32)yrow * (u32)W;
                for (int x = 0; x < W; x++) dst[x] = srcp[x];
            } else {
                for (int x = 0; x < W; x++) dst[x] = 0;
            }
            for (int x = W; x < pw; x++) dst[x] = dst[W - 1];
        }
        /* 4:2:2 色度：垂直 1:1，水平 2 像素取 1 个样本 */
        for (int cr2 = 0; cr2 < 8; cr2++) {
            int yy2 = ey0 + cr2;
            u8 *dst = s_sc2 + (u32)cr2 * (u32)pw;
            for (int k = 0; k < pw / 2; k++) {
                int xa = k * 2, xb = xa + 1;
                if (xb >= W) xb = W - 1;
                unsigned sb = 128, sr = 128;
                if (yy2 < H) {
                    sb = ((unsigned)pl_cb[(u32)yy2 * (u32)W + xa] + pl_cb[(u32)yy2 * (u32)W + xb] + 1u) >> 1;
                    sr = ((unsigned)pl_cr[(u32)yy2 * (u32)W + xa] + pl_cr[(u32)yy2 * (u32)W + xb] + 1u) >> 1;
                }
                dst[k * 2]     = (u8)sb;
                dst[k * 2 + 1] = (u8)sr;
            }
        }
        if (fp_jenc_encode_mcu_row(&enc, s_sy2, pw, s_sc2, pw) != 0) return -12;
        if ((my & 7) == 0 && osd_ntargets > 0) {
            int pct = 60 + ((enc_rows > 0) ? (my * 30 / enc_rows) : 0);
            osd_progress(pct);
        }
    }
    u32 t_enc_end = now_ms();
    mr_log("acc-ems", t_enc_end - t_dec_end);

    u32 out_len = enc.pos;
    /* 把原照片的 EXIF(APP1) 搬到合成图里：相机回放要求有 EXIF 才认 */
    {
        u32 ap = 0, al = 0;
        if (got > 4 && s_buf[0] == 0xFF && s_buf[1] == 0xD8) {
            u32 q = 2;
            for (int seg = 0; seg < 8 && q + 4 < got; seg++) {
                if (s_buf[q] != 0xFF) break;
                u32 mk = s_buf[q + 1];
                u32 len = ((u32)s_buf[q + 2] << 8) | (u32)s_buf[q + 3];
                if (mk == 0xE1 && len > 2) { ap = q; al = len + 2u; break; }
                if (mk == 0xDA) break;
                q += 2u + len;
            }
        }
        if (ap && al && (out_len + al + 2u) < capO) {
            /* SOI 之后插入 APP1：把 [2, out_len) 整体后移 al 字节 */
            for (u32 k = out_len; k > 2; k--) bufO[k - 1 + al] = bufO[k - 1];
            for (u32 k = 0; k < al; k++) bufO[2 + k] = s_buf[ap + k];
            out_len += al;
            exif_patch_dims(bufO + 2, al, (u32)W, (u32)H);   /* 尺寸改成实际输出尺寸 */
            mr_log("acc-exif", al);
        } else {
            mr_log("acc-exif", 0);
        }
    }
    if (out_len + 2u < capO) {
        bufO[out_len++] = 0xFF;
        bufO[out_len++] = 0xD9;
    }
    mr_log("acc-enc", out_len);
    if (!out_len) return -13;

    /* 最终文件直接写成 DCF 名：不再先写 DSC_MIX 再复制一遍。 */
    char outpath[64];
    build_path(outpath, out_name);
    g_wr_pct = 1;                       /* 写卡阶段也走进度条 90→100% */
    int wr = write_sd(outpath, bufO, out_len);
    g_wr_pct = 0;
    mr_log("acc-wr", (u32)wr);
    mr_log("acc-ms", now_ms() - t_start);
    return wr;
}
/* 合成 a + b，写 DCIM/DSC_MIX.JPG，并把结果填进 g_rgb */
static int compose(const char *a, const char *b, int mode)
{
    char pa[64], pb[64];
    u32 sa = 0, sb = 0;
    build_path(pa, a);
    build_path(pb, b);
    if (stat_size(pa, &sa) || stat_size(pb, &sb)) return -1;
    mr_log("dbl-sa", sa);
    mr_log("dbl-sb", sb);

    u8 *bufA = alloc(sa + 4096u);
    u8 *bufB = alloc(sb + 4096u);
    u8 *bufO = alloc(sb + sb / 2u + 262144u);
    if (!bufA || !bufB || !bufO) return -2;

    u32 ga = 0, gb = 0;
    if (read_whole(pa, bufA, sa + 4096u, &ga)) return -3;
    if (read_whole(pb, bufB, sb + 4096u, &gb)) return -4;
    mr_log("dbl-ga", ga);
    mr_log("dbl-gb", gb);

    u32 pva = 0, pvb = 0;
    const u8 *sega = pick_preview(bufA, ga, &pva);
    const u8 *segb = pick_preview(bufB, gb, &pvb);
    if (!sega || !segb) return -5;

    fp_jdec_ctx_t da, db;
    fp_jpeg_info_t ia, ib;
    if (fp_jdec_begin(sega, pva, &da, &ia) != 0) return -6;
    if (fp_jdec_begin(segb, pvb, &db, &ib) != 0) return -7;
    if (ia.width != ib.width || ia.height != ib.height) return -8;

    int W = ia.width, H = ia.height, pw = (W + 15) & ~15;
    if (!g_rgb) g_rgb = alloc((u32)W * (u32)H * 3u);
    if (!g_rgb) return -9;
    g_w = W; g_h = H;
    mr_log("dbl-cdims", (u32)((W << 16) | (H & 0xFFFF)));

    u8 *ya = alloc((u32)pw * 32u), *ca = alloc((u32)pw * 32u);
    u8 *yb = alloc((u32)pw * 32u), *cb = alloc((u32)pw * 32u);
    if (!ya || !ca || !yb || !cb) return -10;

    fp_jenc_ctx_t enc;
    if (fp_jenc_begin(W, H, ia.is_420, 92, ia.has_soi, segb, pvb, bufO, sb + sb / 2u + 262144u, &enc) != 0)
        return -11;

    for (int my = 0; my < da.mcus_y; my++) {
        if (fp_jdec_decode_mcu_row(&da, my, ya, pw, ca, pw, 0) != 0) return -12;
        if (fp_jdec_decode_mcu_row(&db, my, yb, pw, cb, pw, 0) != 0) return -13;

        for (int r = 0; r < da.mcu_h; r++) {
            u8 *p1 = ya + (u32)r * (u32)pw;
            u8 *p2 = yb + (u32)r * (u32)pw;
            for (int x = 0; x < pw; x++) {
                int v1 = p1[x], v2 = p2[x], v;
                if (mode == 0)      v = 255 - ((255 - v1) * (255 - v2)) / 255;
                else if (mode == 1) v = v1 > v2 ? v1 : v2;
                else if (mode == 2) v = (v1 + v2 + 1) >> 1;
                else                v = (v1 * v2) / 255;
                p1[x] = (u8)v;
            }
            u8 *q1 = ca + (u32)r * (u32)pw;
            u8 *q2 = cb + (u32)r * (u32)pw;
            for (int x = 0; x < pw; x++) q1[x] = (u8)((q1[x] + q2[x] + 1) >> 1);

            /* 同步生成残影 RGB */
            int yrow = my * da.mcu_h + r;
            if (yrow < H) {
                for (int x = 0; x < W; x++) {
                    int ci = x >> 1;
                    put_rgb(x, yrow, p1[x], q1[ci * 2], q1[ci * 2 + 1]);
                }
            }
        }
        if (fp_jenc_encode_mcu_row(&enc, ya, pw, ca, pw) != 0) return -14;
    }

    u32 out_len = enc.pos;
    mr_log("dbl-enc", out_len);
    if (!out_len) return -15;

    /* 写死路径：与 P5 真机验证成功时完全一致 */
    char outpath[64];
    build_path(outpath, "DSC_MIX.JPG");   /* 跟着实际文件夹走 */
    int o = 29;
    int wr = write_sd(outpath, bufO, out_len);
    mr_log("dbl-wr", (u32)wr);
    return wr;
}

static void refresh_screen(void)
{
    if (!osd_frame) osd_frame = (u16 *)alloc(OSD_BYTES);
    if (!osd_frame) return;
    if (osd_ntargets <= 0) osd_find_fixed();
    if (osd_ntargets <= 0) return;

    if (!g_ghost_on) return;     /* 没有可显示图像：不写屏，别把已有残影擦掉 */
    osd_build();

    osd_status();
    osd_blit();
}

/* =====================================================================
 * A6400 同型原生双曝：WriteStill 入口状态机 + 原地写回 still_info
 * ===================================================================== */
static u8 *np_y, *np_cb, *np_cr, *np_sy, *np_sc;
static u32 np_cap, np_stripcap;
static int np_w, np_h, np_pw;

static int n_clamp(int v)
{
    if (v < 0) return 0;
    if (v > 255) return 255;
    return v;
}

static int n_take_scr(u32 info, u8 *dst, u32 cap)
{
    volatile u32 *iv = (volatile u32 *)(unsigned long)info;
    u32 p = iv[0xB8 / 4], sz = iv[0xBC / 4];
    if (p < 0x00100000u || sz < 4096u || sz > cap) return -1;
    const u8 *src = (const u8 *)(unsigned long)p;
    for (u32 i = 0; i < sz; i++) dst[i] = src[i];
    return (int)sz;
}

typedef u32 (*ws_real_fn)(u32, u32, u32, u32);

__attribute__((used, noinline)) static void ws_dispatch(u32 self, u32 param, u32 info, u32 count)
{
    u32 saved_id = 0u;
    if (n_enabled && count >= 1u && info >= 0x00100000u && (info & 3u) == 0u) {
        if (__atomic_exchange_n(&n_busy, 1, __ATOMIC_ACQ_REL) == 0) {
            volatile u32 *iv = (volatile u32 *)(unsigned long)info;
            u32 mp = iv[0x98 / 4], ms = iv[0x9C / 4];
            u32 sp = iv[0xB8 / 4], ss = iv[0xBC / 4];
            if (mp >= 0x00100000u && ms >= 8192u && sp >= 0x00100000u &&
                ss >= 4096u && ss <= N_SCR_CAP) {
                if (n_phase == 0u) {
                    int got = n_take_scr(info, n_scr1, n_scr1_cap);
                    if (got > 0) {
                        n_src_scr1_sz = (u32)got;
                        n_result = 0;
                        n_applied = 0;
                        u32 id = n_job_id + 1u;
                        if (id == 0u) id = 1u;
                        n_job_id = id;
                        __sync_synchronize();
                        __atomic_store_n(&n_first_ready, id, __ATOMIC_RELEASE);
                        n_phase = 1u;
                        mr_log("nat1-copy", (u32)got);
                    } else {
                        mr_log("nat1-err", (u32)got);
                    }
                } else {
                    int got = n_take_scr(info, n_scr2, n_scr2_cap);
                    if (got > 0) {
                        n_src_scr2_sz = (u32)got;
                        {
                            u32 tp0 = iv[0xA8 / 4], ts0 = iv[0xAC / 4];
                            n_thumb_ptr_live = (tp0 >= 0x00100000u && ts0 >= 512u) ? tp0 : 0u;
                            n_src_thumb_sz = (tp0 >= 0x00100000u && ts0 >= 512u) ? ts0 : 0u;
                            mr_log("nat-thum-tp", n_thumb_ptr_live);
                            mr_log("nat-thum-ts", n_src_thumb_sz);
                        }
                        n_hook_info = info;
                        u32 id = n_job_id;
                        __sync_synchronize();
                        __atomic_store_n(&n_second_ready, id, __ATOMIC_RELEASE);
                        mr_log("nat2-copy", (u32)got);
                        u32 t0 = now_ms();
                        while (__atomic_load_n(&n_second_done, __ATOMIC_ACQUIRE) != id && !g_stop) {
                            if ((u32)(now_ms() - t0) >= N_WAIT_MS) break;
                            sleep_ms(5);
                        }
                        __sync_synchronize();
                        if (__atomic_load_n(&n_second_done, __ATOMIC_ACQUIRE) == id && n_result > 0) {
                            u32 ml = n_out_main_len;
                            u32 sl = n_out_scr_len;
                            u32 tl = n_out_thumb_len;
                            /* 必须用等待前缓存的 thum_ptr/sz：等 worker 的 4-6 秒里
                             * still_info 的 +0xA8/+0xAC 可能已被清掉/改写；v0.10.79/.80
                             * 正是等完后重读，导致 nat-thum 从未执行、文件里仍是旧缩略图。 */
                            u32 tp = n_thumb_ptr_live, ts = n_src_thumb_sz;
                            u32 main_written = 0;
                            if (ml >= 1024u && ml <= ms) {
                                /* A6400 同款：Sony 主缓冲可能带或剥了 SOI，先看原 dst 头两字节。
                                 * 这里生成的主图不带 APP1，仅 SOI+DQT+... */
                                u8 *dst = (u8 *)(unsigned long)mp;
                                int keep_soi = (dst[0] == 0xFFu && dst[1] == 0xD8u);
                                mr_log("nat-keepsoi", (u32)keep_soi);
                                u32 cp = ml - (keep_soi ? 0u : 2u);
                                if (cp <= ms) {
                                    const u8 *s = n_out_main + (keep_soi ? 0u : 2u);
                                    for (u32 k = 0; k < cp; k++) dst[k] = s[k];
                                    iv[0x9C / 4] = cp;
                                    main_written = cp;
                                    n_applied = 1;
                                    mr_log("nat-main", cp);
                                }
                                mr_log("nat-hdr4", ((u32)dst[0] << 24) | ((u32)dst[1] << 16) |
                                                     ((u32)dst[2] << 8) | dst[3]);
                            }
                            if (sl >= 1024u && sl <= ss) {
                                u8 *dst = (u8 *)(unsigned long)sp;
                                for (u32 k = 0; k < sl; k++) dst[k] = n_out_scr[k];
                                /* A6400 load_file_to_sony_buf 对 screenNail 做零填充到原 cap；
                                 * 尾部若有旧 JPEG 残留，写卡/解码端可能扫到旧 EOI 后的数据。 */
                                for (u32 k = sl; k < ss; k++) dst[k] = 0;
                                iv[0xBC / 4] = sl;
                                mr_log("nat-scr", sl);
                            }
                            if (tl >= 256u && tp >= 0x00100000u && ts >= 512u && tl <= ts) {
                                u8 *dst = (u8 *)(unsigned long)tp;
                                int keep_soi = (dst[0] == 0xFFu && dst[1] == 0xD8u);
                                u32 cp = tl - (keep_soi ? 0u : 2u);
                                const u8 *s = n_out_thumb + (keep_soi ? 0u : 2u);
                                for (u32 k = 0; k < cp; k++) dst[k] = s[k];
                                for (u32 k = cp; k < ts; k++) dst[k] = 0;
                                mr_log("nat-thum", tl);
                            }
                            __asm__ volatile("dsb sy" ::: "memory");
                            if (main_written)
                                mr_sc3(0x0f0002, (long)mp, (long)(mp + main_written), 0);
                            if (sl >= 1024u && sl <= ss) mr_sc3(0x0f0002, (long)sp, (long)(sp + ss), 0);
                            if (tl >= 256u && tp >= 0x00100000u && tl <= ts) mr_sc3(0x0f0002, (long)tp, (long)(tp + ts), 0);
                            __asm__ volatile("dsb sy" ::: "memory");
                            mr_log("nat-swap", (u32)n_applied);
                        } else {
                            n_applied = 0;
                            mr_log("nat-timeout", (u32)(__atomic_load_n(&n_second_done, __ATOMIC_ACQUIRE) == id));
                        }
                        n_phase = 0u;
                        saved_id = id;
                    } else {
                        mr_log("nat2-err", (u32)got);
                        n_phase = 0u;
                    }
                }
            } else {
                mr_log("nat-badinfo", info);
            }
            __atomic_store_n(&n_busy, 0, __ATOMIC_RELEASE);
        }
    }
    /* 原函数一定调用；所有寄存器参数都还在原样。记住保存后的 id 供 worker 显示 DONE。 */
    ws_real_fn real = (ws_real_fn)(unsigned long)ws_mem.orig_v;
    u32 rv = 0xFFFFFFFFu;
    if (real) rv = real(self, param, info, count);
    /* FeaIf::WriteStill 成功返回 0（参数/环境错误时返回 9）。记下来，避免
     * 原函数失败但 worker 还显示 nat-done 的假成功。 */
    mr_log("nat-real", rv);
    if (saved_id) {
        n_saved_rc = rv;
        __sync_synchronize();
        __atomic_store_n(&n_saved_id, saved_id, __ATOMIC_RELEASE);
    }
}

static int n_decode_screen(const u8 *jpg, u32 len, int pfrom, int pto)
{
    fp_jdec_ctx_t d;
    fp_jpeg_info_t info;
    if (fp_jdec_begin(jpg, len, &d, &info) != 0) {
        u32 pv = 0;
        const u8 *seg = pick_preview(jpg, len, &pv);
        if (!seg || fp_jdec_begin(seg, pv, &d, &info) != 0) return -5;
    }
    int W = info.width, H = info.height, pw = (W + 15) & ~15;
    if (W < 64 || H < 64 || W > 4096 || H > 4096) return -6;
    mr_log("nat-dims", (u32)((W << 16) | (H & 0xFFFF)));
    u32 pneed = (u32)W * (u32)H;
    u32 sneed = (u32)pw * 64u;
    if (np_cap < pneed) {
        np_y = alloc(pneed);
        np_cb = alloc(pneed);
        np_cr = alloc(pneed);
        if (!np_y || !np_cb || !np_cr) return -7;
        np_cap = pneed;
    }
    if (np_stripcap < sneed) {
        np_sy = alloc(sneed);
        np_sc = alloc(sneed);
        if (!np_sy || !np_sc) return -7;
        np_stripcap = sneed;
    }
    for (int my = 0; my < d.mcus_y; my++) {
        if (g_stop) return -20;
        if (fp_jdec_decode_mcu_row(&d, my, np_sy, pw, np_sc, pw, 0) != 0) return -8;
        int y0 = my * d.mcu_h;
        for (int r = 0; r < d.mcu_h; r++) {
            int yrow = y0 + r;
            if (yrow >= H) break;
            u8 *sy = np_sy + (u32)r * (u32)pw;
            const u8 *sc = np_sc + (u32)(r >> 1) * (u32)pw;
            u8 *dy = np_y + (u32)yrow * (u32)W;
            u8 *dcb = np_cb + (u32)yrow * (u32)W;
            u8 *dcr = np_cr + (u32)yrow * (u32)W;
            for (int x = 0; x < W; x++) {
                int ci = x >> 1;
                dy[x] = sy[x];
                dcb[x] = sc[ci * 2];
                dcr[x] = sc[ci * 2 + 1];
            }
        }
        if ((my & 15) == 0 && osd_ntargets > 0) {
            int pct = pfrom + (int)((pto - pfrom) * my / d.mcus_y);
            osd_progress(pct);
        }
    }
    np_w = W; np_h = H; np_pw = pw;
    return 0;
}

static int n_blend_rgb(void)
{
    int W = np_w, H = np_h, mode = g_mode;
    for (int y = 0; y < H; y++) {
        for (int x = 0; x < W; x++) {
            u32 i = (u32)y * (u32)W + (u32)x;
            int Y = np_y[i], Cb = (int)np_cb[i] - 128, Cr = (int)np_cr[i] - 128;
            int r2 = n_clamp(Y + ((91881 * Cr) >> 16));
            int g2 = n_clamp(Y - ((22554 * Cb + 46802 * Cr) >> 16));
            int b2 = n_clamp(Y + ((116130 * Cb) >> 16));
            int aR = g_rgb[i * 3], aG = g_rgb[i * 3 + 1], aB = g_rgb[i * 3 + 2];
            int R, G, B;
            if (mode == 0) {                 /* Screen / 滤色 */
                int t = (255 - aR) * (255 - r2) + 128; R = 255 - ((t + (t >> 8)) >> 8);
                t = (255 - aG) * (255 - g2) + 128; G = 255 - ((t + (t >> 8)) >> 8);
                t = (255 - aB) * (255 - b2) + 128; B = 255 - ((t + (t >> 8)) >> 8);
            } else if (mode == 1) {          /* Lighten / 明亮 */
                R = aR > r2 ? aR : r2; G = aG > g2 ? aG : g2; B = aB > b2 ? aB : b2;
            } else if (mode == 2) {          /* Average / 平均 (round up like A6400) */
                R = (aR + r2 + 1) >> 1; G = (aG + g2 + 1) >> 1; B = (aB + b2 + 1) >> 1;
            } else if (mode == 3) {          /* Add / 加法 */
                R = aR + r2 > 255 ? 255 : aR + r2;
                G = aG + g2 > 255 ? 255 : aG + g2;
                B = aB + b2 > 255 ? 255 : aB + b2;
            } else {                         /* Darken / 黑暗 */
                R = aR < r2 ? aR : r2; G = aG < g2 ? aG : g2; B = aB < b2 ? aB : b2;
            }
            g_rgb[i * 3] = (u8)R; g_rgb[i * 3 + 1] = (u8)G; g_rgb[i * 3 + 2] = (u8)B;
            int yy = (19595 * R + 38470 * G + 7471 * B + 32768) >> 16;
            int cb = (-11056 * R - 21712 * G + 32768 * B + 8421376) >> 16;
            int cr = (32768 * R - 27440 * G - 5328 * B + 8421376) >> 16;
            np_y[i] = (u8)n_clamp(yy);
            np_cb[i] = (u8)n_clamp(cb);
            np_cr[i] = (u8)n_clamp(cr);
        }
        if ((y & 127) == 0 && osd_ntargets > 0) osd_progress(50 + y * 10 / H);
    }
    return 0;
}

static int n_encode_raw(int quality, int pfrom, int pto, u32 *out_len)
{
    fp_jenc_ctx_t enc;
    int W = np_w, H = np_h, pw = np_pw;
    if (fp_jenc_begin(W, H, 0, quality, 1, 0, 0, n_out_main, n_out_main_cap, &enc) != 0) return -11;
    int rows = (H + 7) / 8;
    u8 *sy = np_sy, *sc = np_sc;
    for (int my = 0; my < rows; my++) {
        int ey0 = my * 8;
        for (int r = 0; r < 8; r++) {
            int yrow = ey0 + r;
            u8 *dst = sy + (u32)r * (u32)pw;
            if (yrow < H) {
                const u8 *srcp = np_y + (u32)yrow * (u32)W;
                for (int x = 0; x < W; x++) dst[x] = srcp[x];
            } else {
                for (int x = 0; x < W; x++) dst[x] = 0;
            }
            for (int x = W; x < pw; x++) dst[x] = dst[W - 1];
        }
        for (int r = 0; r < 8; r++) {
            int yy2 = ey0 + r;
            u8 *dst = sc + (u32)r * (u32)pw;
            for (int k = 0; k < pw / 2; k++) {
                int xa = k * 2, xb = xa + 1;
                if (xb >= W) xb = W - 1;
                unsigned sb = 128, sr = 128;
                if (yy2 < H) {
                    u8 *pcb = np_cb + (u32)yy2 * (u32)W;
                    u8 *pcr = np_cr + (u32)yy2 * (u32)W;
                    sb = ((unsigned)pcb[xa] + pcb[xb] + 1u) >> 1;
                    sr = ((unsigned)pcr[xa] + pcr[xb] + 1u) >> 1;
                }
                dst[k * 2] = (u8)sb;
                dst[k * 2 + 1] = (u8)sr;
            }
        }
        if (fp_jenc_encode_mcu_row(&enc, sy, pw, sc, pw) != 0) return -12;
        if ((my & 7) == 0 && osd_ntargets > 0) {
            int pct = pfrom + (int)((pto - pfrom) * my / rows);
            osd_progress(pct);
        }
    }
    u32 n = enc.pos;
    if (n + 2u > n_out_main_cap) return -13;
    n_out_main[n++] = 0xFF;
    n_out_main[n++] = 0xD9;
    *out_len = n;
    return 0;
}

/* v0.11.14: playback zoom on Sony refuses a 1616x1080 main image ("cannot be
 * enlarged"), just like the A6400 double-exposure mod documents.  Encode the
 * blended 1616x1080 YCbCr as a 2x bilinear-upscaled 3232x2160 (7MP, larger
 * than the camera's S size) main JPEG while streaming 8-row MCU strips, so
 * extra memory stays tiny.  The screenNail second MPF frame stays 1616x1080. */
static int n_encode_raw_up(int quality, int pfrom, int pto, u32 *out_len)
{
    fp_jenc_ctx_t enc;
    int W = np_w, H = np_h;
    int W2 = W * 2, H2 = H * 2;
    int pw = (W2 + 15) & ~15;
    int rows = (H2 + 7) / 8;
    int my;
    if (W < 64 || H < 64) return -10;
    if (np_stripcap < (u32)pw * 8u) return -31;
    if (fp_jenc_begin(W2, H2, 0, quality, 1, 0, 0, n_out_main, n_out_main_cap, &enc) != 0) return -11;
    for (my = 0; my < rows; my++) {
        int r;
        for (r = 0; r < 8; r++) {
            int y2 = my * 8 + r;
            u8 *dy = np_sy + (u32)r * (u32)pw;
            u8 *dc = np_sc + (u32)r * (u32)pw;
            if (y2 < H2) {
                int y0 = y2 >> 1, y1 = y0 + 1, fy = y2 & 1;
                const u8 *ay, *by, *acb, *bcb, *acr, *bcr;
                int x;
                if (y1 >= H) y1 = H - 1;
                ay = np_y + (u32)y0 * (u32)W;
                by = np_y + (u32)y1 * (u32)W;
                acb = np_cb + (u32)y0 * (u32)W; bcb = np_cb + (u32)y1 * (u32)W;
                acr = np_cr + (u32)y0 * (u32)W; bcr = np_cr + (u32)y1 * (u32)W;
                for (x = 0; x < W2; x++) {
                    int x0 = x >> 1, x1 = x0 + 1, fx = x & 1;
                    int v0, v1;
                    if (x1 >= W) x1 = W - 1;
                    if (!fy) {
                        v0 = ay[x0]; v1 = ay[x1];
                    } else {
                        v0 = (ay[x0] + by[x0] + 1) >> 1;
                        v1 = (ay[x1] + by[x1] + 1) >> 1;
                    }
                    dy[x] = (u8)(fx ? ((v0 + v1 + 1) >> 1) : v0);
                }
                for (x = 0; x < W2; x += 2) {
                    int x0 = x >> 1, x1 = x0 + 1;
                    int c0, c1, e0, e1;
                    if (x1 >= W) x1 = W - 1;
                    if (!fy) {
                        c0 = acb[x0]; c1 = acb[x1];
                        e0 = acr[x0]; e1 = acr[x1];
                    } else {
                        c0 = (acb[x0] + bcb[x0] + 1) >> 1;
                        c1 = (acb[x1] + bcb[x1] + 1) >> 1;
                        e0 = (acr[x0] + bcr[x0] + 1) >> 1;
                        e1 = (acr[x1] + bcr[x1] + 1) >> 1;
                    }
                    /* bilinear at even x (=x0) and at odd x (=avg x0,x1), then
                     * average those two -> (3*v0 + v1 + 2) >> 2 */
                    dc[x]     = (u8)((3 * c0 + c1 + 2) >> 2);
                    dc[x + 1] = (u8)((3 * e0 + e1 + 2) >> 2);
                }
                for (x = W2; x < pw; x++) { dy[x] = dy[W2 - 1]; dc[x] = dc[W2 - 1]; }
            } else {
                int x;
                for (x = 0; x < pw; x++) { dy[x] = 0; dc[x] = 0; }
            }
        }
        if (fp_jenc_encode_mcu_row(&enc, np_sy, pw, np_sc, pw) != 0) return -12;
        if ((my & 7) == 0 && osd_ntargets > 0) {
            osd_progress(pfrom + (int)((pto - pfrom) * my / rows));
        }
    }
    {
        u32 n = enc.pos;
        if (n + 2u > n_out_main_cap) return -13;
        n_out_main[n++] = 0xFF;
        n_out_main[n++] = 0xD9;
        *out_len = n;
    }
    return 0;
}

static void n_put_le32(u8 *p, u32 v)
{
    p[0] = (u8)v; p[1] = (u8)(v >> 8); p[2] = (u8)(v >> 16); p[3] = (u8)(v >> 24);
}

static int n_make_scr(u32 raw_len, u32 *len_out)
{
    if (raw_len < 64u || raw_len + 162u > n_out_scr_cap) return -1;
    const u8 *s = n_scr2;
    int hasapp = (n_src_scr2_sz >= 164u && s[0] == 0xFFu && s[1] == 0xD8u &&
                  s[2] == 0xFFu && s[3] == 0xE1u && s[4] == 0x00u && s[5] == 0xA0u &&
                  s[6] == 'E' && s[7] == 'x' && s[8] == 'i' && s[9] == 'f');
    if (hasapp) {
        n_out_scr[0] = 0xFF; n_out_scr[1] = 0xD8;
        for (u32 i = 0; i < 162u; i++) n_out_scr[2u + i] = s[2u + i];
        n_put_le32(n_out_scr + 2u + 128u, raw_len);
        for (u32 i = 2u; i < raw_len; i++) n_out_scr[164u + (i - 2u)] = n_out_main[i];
        *len_out = raw_len + 162u;
    } else {
        for (u32 i = 0; i < raw_len; i++) n_out_scr[i] = n_out_main[i];
        *len_out = raw_len;
    }
    return 0;
}

static int native_first(void)
{
    u32 t0 = now_ms();
    g_status = 1; g_status_n = 1;
    g_progress_on = 1;
    g_ghost_on = 0;
    osd_frame_clear();
    osd_progress(0);
    int r = n_decode_screen(n_scr1, n_src_scr1_sz, 0, 100);
    if (r != 0) { g_progress_on = 0; mr_log("nat-first-err", (u32)r); return r; }
    int W = np_w, H = np_h;
    u32 need = (u32)W * (u32)H * 3u;
    if (!g_rgb || n_rgb_cap < need) {
        g_rgb = alloc(need);
        if (!g_rgb) { g_progress_on = 0; return -14; }
        n_rgb_cap = need;
    }
    g_w = W; g_h = H;
    for (int y = 0; y < H; y++) {
        for (int x = 0; x < W; x++) {
            u32 i = (u32)y * (u32)W + (u32)x;
            put_rgb(x, y, np_y[i], np_cb[i], np_cr[i]);
        }
        if ((y & 127) == 0 && osd_ntargets > 0) osd_progress(90 + y * 10 / H);
    }
    if (osd_ntargets > 0) osd_progress(100);
    g_progress_on = 0;
    g_status = 2;                  /* 与旧 watch_loop 一致：先短暂显示 DONE 1，再只留残影 */
    g_status_until_ms = now_ms() + 1800u;
    if (g_preview_on) {
        g_ghost_on = 1;
        refresh_screen();
    } else {
        g_ghost_on = 0;
        if (osd_frame) { osd_frame_clear(); if (osd_ntargets > 0) osd_blit(); }
    }
    mr_log("nat-first-ms", now_ms() - t0);
    return 0;
}

/* 160x120 IFD1 thumbnail：复用 np_y 作 Y 平面、np_sy 作交错 CbCr 平面。
 * 与原厂/A6400 一样把 3:2 画成 4:3 letterbox（上下黑边），多档 Q 直到塞进原 thum 容量。 */
static int n_make_thumb(void)
{
    u32 cap = n_src_thumb_sz;
    if (cap > N_THUMB_CAP) cap = N_THUMB_CAP;
    if (cap < 512u) return -1;
    int w = g_w, h = g_h;
    const int tw = 160, th = 120;
    int draw_w = tw, draw_h = th, ox = 0, oy = 0;
    if (w * th > h * tw) {
        draw_h = (h * tw) / w;
        if (draw_h < 1) draw_h = 1;
        if (draw_h > th) draw_h = th;
        oy = (th - draw_h) / 2;
    } else {
        draw_w = (w * th) / h;
        if (draw_w < 1) draw_w = 1;
        if (draw_w > tw) draw_w = tw;
        ox = (tw - draw_w) / 2;
    }
    for (int y = 0; y < th; y++) {
        for (int x = 0; x < tw; x++) {
            int R = 0, G = 0, B = 0;
            int yy = y - oy, xx = x - ox;
            if (yy >= 0 && yy < draw_h && xx >= 0 && xx < draw_w) {
                int sy = (int)((u32)yy * (u32)h / (u32)draw_h);
                int sx = (int)((u32)xx * (u32)w / (u32)draw_w);
                if (sy >= h) sy = h - 1;
                if (sx >= w) sx = w - 1;
                const u8 *p = g_rgb + ((u32)sy * (u32)w + (u32)sx) * 3u;
                R = p[0]; G = p[1]; B = p[2];
            }
            int Y = (19595 * R + 38470 * G + 7471 * B + 32768) >> 16;
            int cb = (-11056 * R - 21712 * G + 32768 * B + 8421376) >> 16;
            int cr = (32768 * R - 27440 * G - 5328 * B + 8421376) >> 16;
            np_y[y * tw + x] = (u8)n_clamp(Y);
            np_cb[y * tw + x] = (u8)n_clamp(cb);
            np_cr[y * tw + x] = (u8)n_clamp(cr);
        }
    }
    /* 4:2:2：两像素共用一个 Cb/Cr，按 fp_jenc 的 H2V1 交错格式排成每行 160 字节。 */
    for (int y = 0; y < th; y++) {
        for (int p = 0; p < tw / 2; p++) {
            int xa = p * 2, xb = xa + 1;
            int src = y * tw + xa;
            np_sy[y * tw + xa] = (u8)(((unsigned)np_cb[src] + np_cb[src + 1] + 1u) >> 1);
            np_sy[y * tw + xb] = (u8)(((unsigned)np_cr[src] + np_cr[src + 1] + 1u) >> 1);
        }
    }
    static const int tqs[] = { 75, 60, 45, 30, 18 };
    u32 out = 0;
    for (int i = 0; i < 5 && !out; i++) {
        fp_jenc_ctx_t e;
        if (fp_jenc_begin(tw, th, 0, tqs[i], 1, 0, 0, n_out_thumb, cap, &e) != 0) continue;
        int ok = 1;
        for (int yb = 0; yb < th; yb += 8) {
            if (fp_jenc_encode_mcu_row(&e, np_y + (u32)yb * tw, tw, np_sy + (u32)yb * tw, tw) != 0) {
                ok = 0; break;
            }
        }
        if (!ok) continue;
        u32 n = e.pos;
        if (n + 2u > cap) continue;
        n_out_thumb[n++] = 0xFF;
        n_out_thumb[n++] = 0xD9;
        out = n;
    }
    n_out_thumb_len = out;
    if (out) mr_log("nat-thum-enc", out);
    else mr_log("nat-thum-none", cap);
    return out ? 0 : -1;
}

static int native_second(void)
{
    u32 t0 = now_ms();
    g_status = 1; g_status_n = 2;
    g_status_until_ms = 0;
    g_ghost_on = 0;
    g_progress_on = 1;
    n_out_thumb_len = 0;
    if (osd_frame) { osd_frame_clear(); if (osd_ntargets > 0) osd_blit(); }
    osd_progress(0);
    int r = n_decode_screen(n_scr2, n_src_scr2_sz, 0, 50);
    if (r != 0) goto fail;
    if (np_w != g_w || np_h != g_h) { r = -21; goto fail; }
    n_blend_rgb();
    osd_progress(60);
    u32 raw_len = 0, scr_len = 0;
    static const int qs[] = { 92, 84, 72, 56, 40, 24 };
    int ok = 0, qgood = 0;
    for (int i = 0; i < 6; i++) {
        r = n_encode_raw(qs[i], 60, 90, &raw_len);
        if (r != 0) goto fail;
        r = n_make_scr(raw_len, &scr_len);
        if (r != 0) goto fail;
        if (scr_len <= n_src_scr2_sz) { ok = 1; qgood = qs[i]; break; }
    }
    if (!ok) { r = -18; goto fail; }
    n_make_thumb();                    /* 缩略图失败不阻断主图/screenNail */
    if (osd_ntargets > 0) osd_progress(100);
    /* v0.11.14: rebuild the main picture at 3232x2160 so playback zoom works.
     * n_out_scr already holds the 1616x1080 screenNail copied by n_make_scr. */
    {
        u32 big_len = 0;
        r = n_encode_raw_up(qgood, 95, 100, &big_len);
        if (r == 0) {
            n_out_main_len = big_len;
            mr_log("nat-up", big_len);
            mr_log("nat-updims", (u32)(((np_w * 2) << 16) | ((np_h * 2) & 0xFFFF)));
        } else {
            mr_log("nat-up-fail", (u32)r);
            /* fall back to the 1616x1080 main so double exposure still works */
            r = n_encode_raw(qgood, 90, 100, &raw_len);
            if (r != 0) goto fail;
            n_out_main_len = raw_len;
        }
        r = 0;
    }
    n_out_scr_len = scr_len;
    g_progress_on = 0;
    n_result = 1;
    __sync_synchronize();
    __atomic_store_n(&n_second_done, n_job_id, __ATOMIC_RELEASE);
    mr_log("nat-ready", n_job_id);
    u32 tw = now_ms();
    while (__atomic_load_n(&n_saved_id, __ATOMIC_ACQUIRE) != n_job_id && !g_stop) {
        if ((u32)(now_ms() - tw) >= 4000u) break;
        sleep_ms(5);
    }
    if (__atomic_load_n(&n_saved_id, __ATOMIC_ACQUIRE) == n_job_id && n_applied &&
        n_saved_rc == 0u) {
        mr_log("nat-done", n_job_id);
        g_status = 0; g_ghost_on = 0; g_progress_on = 0;
        if (osd_ntargets > 0) {
            osd_ok_banner();
            for (int k = 0; k < 45 && !g_stop; k++) sleep_ms(33);
            osd_clear();
        }
        mr_log("nat-cleared", 1);
    } else {
        mr_log("nat-notsaved", n_job_id);
        mr_log("nat-savedrc", n_saved_rc);
        g_progress_on = 0;
        g_status = 3; g_status_n = 2;
        if (osd_frame) { osd_frame_clear(); osd_status(); if (osd_ntargets > 0) osd_blit(); }
    }
    g_status = 0; g_status_n = 0; g_ghost_on = 0; g_progress_on = 0;
    if (g_auto_close) { n_enabled = 0; mr_log("nat-autoclose", 1); }
    mr_log("nat2-ms", now_ms() - t0);
    return 0;

fail:
    mr_log("nat-second-err", (u32)r);
    g_progress_on = 0;
    g_status = 3; g_status_n = 2;
    if (osd_frame) { osd_frame_clear(); osd_status(); if (osd_ntargets > 0) osd_blit(); }
    n_result = -1;
    __sync_synchronize();
    __atomic_store_n(&n_second_done, n_job_id, __ATOMIC_RELEASE);
    g_status = 0; g_status_n = 0; g_ghost_on = 0;
    return r;
}

static void native_loop(void)
{
    mr_log("nat-thread", 10);
    g_running = 1;
    int first_ok = 0;
    u32 t = 0;
    while (!g_stop) {
        if (g_vdf_calls && !(g_vdf_logged & 1u)) {
            mr_log("vdf-first", g_vdf_calls);
            g_vdf_logged |= 1u;
        }
        if (g_vdf_paints && !(g_vdf_logged & 2u)) {
            mr_log("vdf-paint1", g_vdf_calls);
            g_vdf_logged |= 2u;
        }
        u32 id = __atomic_load_n(&n_job_id, __ATOMIC_ACQUIRE);
        if (id && __atomic_load_n(&n_first_ready, __ATOMIC_ACQUIRE) == id &&
            __atomic_load_n(&n_first_done, __ATOMIC_ACQUIRE) != id) {
            int r = native_first();
            first_ok = (r == 0);
            mr_log("nat-first", (u32)r);
            __sync_synchronize();
            __atomic_store_n(&n_first_done, id, __ATOMIC_RELEASE);
        }
        id = __atomic_load_n(&n_job_id, __ATOMIC_ACQUIRE);
        if (id && __atomic_load_n(&n_second_ready, __ATOMIC_ACQUIRE) == id &&
            __atomic_load_n(&n_second_done, __ATOMIC_ACQUIRE) != id) {
            if (first_ok) {
                native_second();
            } else {
                n_result = -1;
                __sync_synchronize();
                __atomic_store_n(&n_second_done, id, __ATOMIC_RELEASE);
                g_progress_on = 0; g_ghost_on = 0;
                if (osd_frame) { osd_frame_clear(); if (osd_ntargets > 0) osd_blit(); }
            }
        }
        if (g_status == 2 && g_status_until_ms &&
            (int)(now_ms() - g_status_until_ms) >= 0) {
            g_status = 0;
            g_status_until_ms = 0;
            if (g_ghost_on) refresh_screen();
        }
        /* 残影必须有独立于 UI 事件的稳定节拍。v0.10.78 重写 native_loop 时漏掉了旧
         * watch_loop 的这部分，只剩 dbl_push 的每 3 事件一次 blit，相机重绘 OSD 后
         * 残影就忽隐忽现。恢复旧节奏：有残影时 33ms 一轮，每 2 轮 blit（约15Hz），
         * 每32轮重查 /dev/stream 的映射地址（相机重建映射后继续写对地方）。
         * 状态显示期间 5ms（准时清掉 DONE1）；平时 20ms；单次停后 100ms。 */
        if (g_ghost_on) {
            if ((t & 31u) == 0u) osd_revalidate();
            if (!g_vdf_active && (t & 1u) == 0u && osd_ntargets > 0) osd_blit();
            sleep_ms(33);
        } else {
            sleep_ms(!n_enabled ? 100 : (g_status ? 5 : 20));
        }
        t++;
    }
    g_running = 0;
}

/* ---------- 监视线程 ---------- */
static void watch_loop(void)
{
    mr_log("dbl-thread", 10);
    g_running = 1;

    int N = 2;                                 /* 固定两张 */
    mr_log("dbl-N", (u32)N);

    int last_caps = g_caps;
    int shots = 0;
    int t = 0;
    int done_tick = 0;
    int ms_elapsed = 0;
    int last_trig_ms = -100000;   /* 去抖用 */
    char last_name[20];
    /* 基线：开 mod 时卡上最新的照片名，用来挡掉"开取景"造成的假触发 */
    if (newest_name(last_name, sizeof last_name) != 0) last_name[0] = 0;
    mr_log("dbl-base", *(u32 *)&last_name[0]);
    int skipped_first = 0;             /* 开取景产生的那条消息只丢一次 */

    while (t < 216000 && !g_stop) {
        ws_report_hit();
        /* 处理期间又拍了一张：补做 */
        if (g_pending && !g_busy) {
            g_pending = 0;
            last_caps = g_caps - 1;          /* 让它重新进入下面的处理 */
            mr_log("dbl-replay", 1);
        }
        /* 相机发来"拍照完成"消息后动作（EventManager recv 钩子） */
        if (g_caps != last_caps) {
            last_caps = g_caps;
            mr_log("dbl-cap", (u32)g_caps);
            if (ms_elapsed < 2500) { mr_log("dbl-early", (u32)ms_elapsed); goto next_tick; }
            if (g_busy) {
                /* 正在处理上一张：挂起，处理完立刻补做，绝不丢 */
                g_pending = 1;
                mr_log("dbl-pend", (u32)t);
                goto next_tick;
            }
            g_busy = 1;

            g_status = 1;                       /* 处理中 */
            refresh_screen();

            /* 等待照片落盘：先给相机 1.2 秒安静写卡，再每 400ms 试一次。
             * 期间不画进度条（避免丢消息/重复弹），确认文件出现后再画。 */
            char nm[20];
            int rc = -1;
            sleep_ms(1200);
            for (int w = 0; w < 12; w++) {
                rc = newest_name(nm, sizeof nm);
                if (rc == 0 && !streq(nm, last_name)) break;
                /* 枚举看不到时再按编号探测 */
                if (probe_next(last_name, nm, sizeof nm) == 0) { rc = 0; break; }
                sleep_ms(400);
            }
            mr_log("d-new", (u32)rc);
            if (rc == 0 && streq(nm, last_name)) {
                /* 和基线/上一张相同：不是新拍的照片（开取景的假触发） */
                mr_log("dbl-dup", 1);
                g_busy = 0;
                g_ignore_until = 0;
                goto next_tick;
            }
            if (rc == 0) {
                strcpyn(last_name, nm, sizeof last_name);
                shots++;
                mr_log("dbl-shot", (u32)shots);
                g_status_n = shots;
                /* 最后一张：先清掉残影（保留 OSD 目标，进度条还要用），再后台合成 */
                if (shots >= N) {
                    if (osd_frame) {
                        for (u32 k2 = 0; k2 < OSD_W * OSD_H; k2++) osd_frame[k2] = 0;
                        if (osd_ntargets > 0) osd_blit();
                    }
                    g_ghost_on = 0;
                }
                hook_push_install();          /* 幂等：已装则直接返回 */
                g_progress_on = 1;            /* 合成期间允许刷屏，进度条才看得见 */
                /* 最后一张才编码并直接写成 DCF 名；第一张不编码、不写卡。 */
                char out_name[24];
                const char *outp = 0;
                if (shots >= N) {
                if (next_name_after(last_name, out_name, sizeof out_name) != 0)
                    strcpyn(out_name, "DSC09999.JPG", sizeof out_name);
                strcpyn(g_out_name, out_name, sizeof g_out_name);
                mr_log("dbl-out4", *(const u32 *)&out_name[5]);
                outp = out_name;
            }
                int r = accumulate_shot(nm, g_mode, outp);
                g_progress_on = 0;
                mr_log("dbl-work", (u32)r);
                g_status = (r == 0) ? 2 : 3;
                g_status_n = shots;
                if (shots < N) refresh_screen();   /* 最后一张不画残影（马上要清屏） */
                done_tick = t;
                g_busy = 0;
                g_ignore_until = 0;   /* 写盘后 2 秒内的消息忽略（防自触发） */
            }

                        /* 拍满设定张数：结束显示（连续清 2 秒，防止相机重绘把残影带回来） */
            if (shots >= N) {
                mr_log("dbl-finish", (u32)shots);
                g_ghost_on = 0;
                g_status = 0;
                /* 写入成功提示：显示约 1.5 秒后只清一次 OSD。
                 * 以前连续清 2 秒会不停擦掉相机自带 UI，造成回取景后图标闪烁。 */
                if (osd_ntargets > 0) {
                    osd_ok_banner();
                    for (int k = 0; k < 45 && !g_stop; k++) sleep_ms(33);
                    osd_clear();
                }
                /* 不要清零 osd_ntargets：下一组画进度条还要用 */
                mr_log("dbl-cleared", 1);
                /* 钩子不卸载：只把"显示/累积"状态归零，下一组直接能拍。
                 * 回放时 g_ghost_on=0，钩子只转调原始函数、什么都不做。 */
                shots = 0;
                acc_n = 0;
                g_ghost_on = 0;
                g_status = 0;
                g_busy = 0;
                mr_log("dbl-reset", 1);
                /* 第二张的完成消息可能在处理期间已经排进 g_caps。以前循环空闲后
                 * 会把它当成新一张；现在在复位时同步掉，并短暂忽略紧接着的重复消息。 */
                mr_log("dbl-drain", (u32)g_caps);
                g_cap_mute_until_ms = now_ms() + 800u;
                last_caps = g_caps;
                g_ignore_until = 0;   /* 3 秒内忽略消息，等相机稳定 */
                if (g_auto_close) {
                    mr_log("dbl-autoclose", 1);
                    hook_recv_remove();
                    hook_push_remove();
                    hook_ws_remove();
                    if (osd_ntargets > 0) osd_clear();
                    g_stop = 1;
                    break;
                }
            }
        }

        /* 完成/失败提示约 2 秒后消失 */
        if (g_status >= 2 && (t - done_tick) > 60) {
            g_status = 0;
            refresh_screen();
        }

        /* 只有"有残影"时才刷新与重查地址；空闲时完全不碰屏幕 */
        if (g_ghost_on) {
            if ((t & 31) == 0) osd_revalidate();
            if ((t & 1) == 0 && osd_ntargets > 0) osd_blit();   /* ~15Hz；有残影或进度条都刷 */
            sleep_ms(33);
            ms_elapsed += 33;
        } else {
            sleep_ms(120);          /* 空闲：降低占用，等下一次快门消息 */
            ms_elapsed += 120;
        }

next_tick:
        t++;
    }
    mr_log("dbl-thread-end", (u32)t);
    g_running = 0;
}
__attribute__((used, noinline)) void child_entry(void);
static long spawn_thread(void *stack_top)
{
    register long r0 asm("r0") = 0x00000100u | 0x00000200u | 0x00000400u
                               | 0x00000800u | 0x00010000u | 0x00200000u;
    register long r1 asm("r1") = (long)stack_top;
    register long r2 asm("r2") = 0;
    register long r3 asm("r3") = 0;
    register long r4 asm("r4") = 0;
    register long r7 asm("r7") = 120;
    asm volatile(
        "svc 0\n"
        "cmp r0, #0\n"
        "bne 1f\n"
        "bl child_entry\n"
        "mov r0, #1\n"
        "mov r7, #1\n"
        "svc 0\n"
        "1:\n"
        : "+r"(r0)
        : "r"(r1), "r"(r2), "r"(r3), "r"(r4), "r"(r7)
        : "memory", "lr"
    );
    return r0;
}

__attribute__((used, noinline)) void child_entry(void)
{
    native_loop();
}

/* ---------- 入口 ---------- */
static int syms_ok(void)
{
    if (!f_findfirst) {
        f_findfirst = (ff_fn)mr_sym("Fsys_FindFirst");
        f_findnext  = (fn_fn)mr_sym("Fsys_FindNext");
        f_stat      = (st_fn)mr_sym("Fsys_Stat");
        f_open      = (op_fn)mr_sym("Fsys_Open");
        f_read      = (rd_fn)mr_sym("Fsys_Read");
        f_write     = (wr_fn)mr_sym("Fsys_Write");
        f_close     = (cl_fn)mr_sym("Fsys_Close");
        f_remove    = (rm_fn)mr_sym("Fsys_Remove");
        f_flush     = (fl_fn)mr_sym("Fsys_Flush");
    }
    return f_findfirst && f_findnext && f_stat && f_open && f_read && f_write && f_close;
}

__attribute__((section(".text.arri_life"), used)) void zvc_life(int on)
{
    if (!mr_init()) return;
    if (!on) {
        mr_log("dblmod-off", 1);
        n_enabled = 0;
        g_stop = 1;
        for (int w = 0; w < 160 && g_running; w++) sleep_ms(50);  /* 等线程真正退出（最长 8s） */
        hook_ws_remove();
        hook_push_remove();
        mr_log("vdf-counts", g_vdf_calls);
        mr_log("vdf-paints", g_vdf_paints);
        hook_vdf_remove();
        g_ghost_on = 0;
        g_progress_on = 0;
        g_banner_on = 0;
        g_status = 0;
        if (osd_ntargets) osd_clear();
        return;
    }
    mr_log("dblmod-on", 8);

    /* A6400 同型移植：sel[0]=0 滤色 1 明亮 2 平均 3 加法 4 黑暗；
     * sel[1]=0 取景 40% 残影 / 1 关闭；sel[2]=1 单次拍完停。 */
    /* 旧版的 sel[1] 是 0/1/2（30/50/70%），新菜单只有 0=40% / 1=关闭；
     * 旧存值 2 若不夹回 0，升级后会被误当成“关闭”。 */
    if (sel[1] > 1) sel[1] = 0;
    g_mode = sel[0] < 5 ? sel[0] : 0;
    g_preview_on = (sel[1] == 0) ? 1 : 0;
    g_alpha = g_preview_on ? 6 : 0;
    g_auto_close = (sel[2] == 1) ? 1 : 0;
    mr_log("dbl-cfgv", (u32)((g_mode << 8) | (g_preview_on << 4) | g_auto_close));
    osd_find_fixed();
    mr_log("dbl-osd", (u32)osd_ntargets);
    if (!osd_frame) osd_frame = (u16 *)alloc(OSD_BYTES);
    if (!osd_frame) { mr_log("dbl-noosd", 0); return; }

    if (g_running) { g_stop = 1; for (int w = 0; w < 40 && g_running; w++) sleep_ms(50); }
    g_stop = 0;

    if (!n_scr1) {
        n_scr1 = alloc(N_SCR_CAP); n_scr2 = alloc(N_SCR_CAP);
        n_out_main = alloc(N_OUT_CAP); n_out_scr = alloc(N_SCR_OUT_CAP);
        n_out_thumb = alloc(N_THUMB_CAP);
        if (!n_scr1 || !n_scr2 || !n_out_main || !n_out_scr || !n_out_thumb) {
            mr_log("dbl-nonatmem", 0);
            return;
        }
        n_scr1_cap = n_scr2_cap = N_SCR_CAP;
        n_out_main_cap = N_OUT_CAP; n_out_scr_cap = N_SCR_OUT_CAP;
        n_out_thumb_cap = N_THUMB_CAP;
    }

    n_enabled = 0;
    n_busy = 0;
    n_phase = 0;
    n_job_id = 0;
    n_first_ready = n_first_done = 0;
    n_second_ready = n_second_done = 0;
    n_saved_id = 0;
    n_saved_rc = 0xFFFFFFFFu;
    n_result = 0;
    n_applied = 0;
    n_hook_info = 0;
    n_thumb_ptr_live = 0;
    n_src_thumb_sz = 0;
    n_out_main_len = n_out_scr_len = n_out_thumb_len = 0;
    g_status = 0; g_status_n = 0;
    g_ghost_on = 0; g_progress_on = 0;
    g_banner_on = 0;
    g_vdf_calls = 0; g_vdf_paints = 0;
    g_vdf_logged = 0;

    /* 不再安装 EventManager::recv 的 g_caps 钩子；命中入口只剩真正的 WriteStill。 */
    mr_log("dbl-push", (u32)hook_push_install());
    mr_log("dbl-wshook", (u32)hook_ws_install());
    mr_log("dbl-vdfhook", (u32)hook_vdf_install());
    n_enabled = 1;

    void *stk = alloc(192u * 1024u);
    if (!stk) { mr_log("dbl-nostk", 0); n_enabled = 0; return; }
    long tid = spawn_thread((u8 *)stk + 192u * 1024u - 32u);
    mr_log("dbl-clone", (u32)tid);
}

__attribute__((used)) void zvc_cfg(int reason)
{
    if (reason != 2) return;
    mr_log("dbl-cfg", (u32)((sel[0] << 8) | (sel[1] << 4) | sel[2]));
    g_mode = sel[0] < 5 ? sel[0] : 0;
    g_preview_on = (sel[1] == 0) ? 1 : 0;
    g_alpha = g_preview_on ? 6 : 0;
    g_auto_close = (sel[2] == 1) ? 1 : 0;
    if (osd_ntargets && g_ghost_on) {
        if (g_preview_on) { osd_build(); osd_blit(); }
        else { g_ghost_on = 0; osd_clear(); }
    }
}
