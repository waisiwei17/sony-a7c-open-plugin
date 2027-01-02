
/* ===================================================================================
 * LPPcProbe: precision timing of "start recording via KEY_REMOTE_PC_MOV_REC (0x1a000014)"
 *   round A: keep 2500 ms, round B: keep 6000 ms
 *   For each: predict next CLIP file name from floor_name and stat-poll it every ~15 ms
 *   from the injection moment (gives b = file-creation latency), then stop with
 *   0x1a00000c, wait for moov, parse mvhd for the exact recorded duration.
 * Log = <sd>:/mods/LPPROBE.log
 * =================================================================================== */
#define PRB_WARM_MS   12000u
#define PRB_KEY_REC   0x1a00000cu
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

/* start recording with KEY_REMOTE_PC_MOV_REC (0x1a000014): the REMOTE_MOV_REC key
 * (0x1a00000c, what lp_movie_toggle uses) can only STOP, never START. */
static int prb_key_start(void) {
    int a = lp_key_inject(PRB_KEY_PCRE, 1u);
    if (a != 0) return a;
    lp_nanosleep_ms(90u);
    int b = lp_key_inject(PRB_KEY_PCRE, 0u);
    if (b != 0) return -100 + b;
    return 0;
}

/* next clip name after floor_name: C0120 -> C0121 */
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

/* returns 1 if path exists and *sz>0 */
static int prb_stat_clip(struct lp_state *s, const char *base, uint32_t *sz) {
    char tail[64], path[96];
    lp_make_name(tail, base, ".MP4");
    lp_join2(tail, (int)sizeof(tail), "/PRIVATE/M4ROOT/CLIP/", tail);
    if (lp_fsys_path(s, path, (int)sizeof(path), tail) <= 0) return 0;
    uint64_t sz64 = 0u;
    if (lp_fsys_stat_path(path, &sz64, NULL, NULL) != 0) return 0;
    if (sz64 == 0u) return 0;
    if (sz) *sz = (uint32_t)sz64;
    return 1;
}

/* read mvhd from the last 16 KB of the clip -> raw duration & timescale (no division on device) */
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

static int prb_round(struct lp_state *s, uint32_t round, uint32_t keep_ms, const char *pred) {
    if (__atomic_load_n(&s->active, __ATOMIC_ACQUIRE) == 0u) return -1;
    uint32_t t0 = lp_now_ms();
    int kr = prb_key_start();
    lp_log_kv("lp_pctry", pred, round, t0, (uint32_t)(int32_t)kr);
    if (kr != 0) return -1;

    uint32_t t_first = 0u, sz_first = 0u;
    int found = 0;
    uint32_t deadline = t0 + 9000u;
    for (;;) {
        if (__atomic_load_n(&s->active, __ATOMIC_ACQUIRE) == 0u) return -1;
        if (prb_stat_clip(s, pred, &sz_first)) { t_first = lp_now_ms(); found = 1; break; }
        if ((int32_t)(lp_now_ms() - deadline) >= 0) break;
        lp_nanosleep_ms(15u);
    }
    lp_log_kv(found ? "lp_pcnew" : "lp_pcnone", pred, round, t_first - t0, sz_first);

    /* keep recording until keep_ms after t0 */
    while ((int32_t)(lp_now_ms() - (t0 + keep_ms)) < 0) {
        if (__atomic_load_n(&s->active, __ATOMIC_ACQUIRE) == 0u) return -1;
        lp_nanosleep_ms(20u);
    }
    uint32_t ts = lp_now_ms();
    int k2 = lp_movie_toggle();
    lp_log_kv("lp_pcstop", pred, round, ts - t0, (uint32_t)(int32_t)k2);

    /* wait finalized: stat size stable + moov in tail */
    char cn[12];
    lp_copy(cn, 12, pred);
    uint32_t slo = sz_first, shi = 0u, cst = 0u;
    int fin = 0;
    uint32_t fdl = lp_now_ms() + 7000u;
    for (;;) {
        char tn[12];
        uint32_t tl = 0u, th = 0u, tt = 0u;
        if (lp_clip_scan(s, tn, &tl, &th, &tt) == 1) { lp_copy(cn, 12, tn); slo = tl; shi = th; }
        if (slo >= 65536u && lp_clip_finalized(s, cn, slo)) { fin = 1; break; }
        if ((int32_t)(lp_now_ms() - fdl) >= 0) break;
        if (__atomic_load_n(&s->active, __ATOMIC_ACQUIRE) == 0u) break;
        lp_nanosleep_ms(40u);
    }
    uint32_t dur = 0u, tsc = 0u;
    prb_clip_dur_raw(s, cn, slo, &dur, &tsc);
    lp_log_kv("lp_pcdur", cn, dur, tsc, slo);
    lp_log_kv("lp_pcfin", cn, (uint32_t)fin, 0u, 0u);
    if (fin) lp_mark_seen(s, cn);
    /* floor_name advances only through mark_seen; keep our own prediction outside */
    prb_sleep(s, 1200u);
    return fin ? 1 : 0;
}

static void prb_worker(void) {
    struct lp_state *s = LP_BSS;
    lp_log_kv("lp_pwgo", "", lp_now_ms(), 0u, 0u);
    prb_sleep(s, PRB_WARM_MS);
    if (__atomic_load_n(&s->active, __ATOMIC_ACQUIRE) == 0u) return;
    lp_log_kv("lp_pstart", "", lp_now_ms(), 0u, 0u);

    char n1[12], n2[12];
    prb_next_name(s->floor_name, n1);
    lp_log_kv("lp_pcfloor", n1, 0u, 0u, 0u);
    prb_round(s, 0u, 2500u, n1);

    prb_next_name(n1, n2);
    prb_round(s, 1u, 6000u, n2);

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
