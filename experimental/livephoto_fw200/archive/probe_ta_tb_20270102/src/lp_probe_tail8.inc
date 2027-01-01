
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
