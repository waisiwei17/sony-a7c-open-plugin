
/* ===================================================================================
 * LPProbe: on-device timing probe for the "photo first, then auto-record" plan.
 * Built by build_probe.sh -> build/LPProbe.mod, log = <sd>:/mods/LPPROBE.log
 *
 *   E3 (photos) : after PRB_WARM_MS, inject S1+S2 three times; does a new DSC*.JPG
 *                 appear under DCIM? how many ms after the S2 press?
 *   E4 (movies) : inject KEY_REMOTE_MOV_REC four times; measure ms from the toggle
 *                 until the new CLIP file shows up (= b, the video-start latency),
 *                 record 2.8 s, toggle stop, measure ms until moov is appended.
 *
 * Nothing is converted or written to the card besides the log. Camera stays in
 * whatever shooting mode the user left it in (stills mode expected for E3).
 * =================================================================================== */
#define PRB_WARM_MS      12000u        /* settle time after the mod is switched ON */
#define PRB_KEY_S1       0x1a00000du   /* KEY_REMOTE_S1 (half press), libObj key table */
#define PRB_KEY_S2       0x1a00000eu   /* KEY_REMOTE_S2 (full press), libObj key table */
#define PRB_KEY_REC      0x1a00000cu   /* KEY_REMOTE_MOV_REC (toggle), same as LivePhoto */

static int prb_name_cmp(const char *a, const char *b) {
    int i = 0;
    while (a[i] && a[i] == b[i]) i++;
    unsigned char ca = (unsigned char)a[i], cb = (unsigned char)b[i];
    if (ca == cb) return 0;
    return (ca > cb) ? 1 : -1;
}

static void prb_dump_dirs(struct lp_state *s) {
    uint8_t *fb = (uint8_t *)lp_mmap_anon(LP_FIND_BYTES);
    if (!fb) return;
    char pat[96];
    if (lp_fsys_path(s, pat, (int)sizeof(pat), "/DCIM/*") > 0) {
        int rc = lp_fsys_find_first(pat, 0x80u, fb);
        int g = 0;
        while (rc == 0 && g++ < 24) {
            const char *dn = lp_fb_name(fb);
            if ((fb[0x26] & 0x10u) && dn[0] && dn[0] != '.')
                lp_log_kv("lp_pdir", dn, (uint32_t)fb[0x26], lp_rd32(fb + 8), 0u);
            rc = lp_fsys_find_next(fb);
        }
    }
    lp_munmap_anon(fb, LP_FIND_BYTES);
}

/* Newest DSC*.JPG in any /DCIM/<dir>/ that is newer than the stored floor.
 * 1 + name/size/stamp, 0 if none, <0 on failure. Caller updates the floor. */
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
    int err = 0;
    if (lp_fsys_path(s, pat, (int)sizeof(pat), "/DCIM/*") <= 0) err = -3;
    int rc = err ? -1 : lp_fsys_find_first(pat, 0x80u, fb);
    int g1 = 0;
    while (err == 0 && rc == 0 && g1++ < 32) {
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
                        if (s->prb_dsc_have) {
                            int c = lp_dos_cmp(stamp, s->prb_dsc_stamp);
                            if (c < 0) ok = 0;
                            else if (c == 0 && prb_name_cmp(nm, s->prb_dsc) <= 0) ok = 0;
                        }
                        if (ok) {
                            int better = 0;
                            if (!found) better = 1;
                            else if (stamp == best_stamp) { if (prb_name_cmp(nm, best) > 0) better = 1; }
                            else if (lp_dos_newer(stamp, best_stamp)) better = 1;
                            if (better) {
                                found = 1;
                                lp_copy(best, (int)sizeof(best), nm);
                                best_sz = lo;
                                best_stamp = stamp;
                            }
                        }
                    }
                    r2 = lp_fsys_find_next(fb2);
                }
            }
        }
        rc = lp_fsys_find_next(fb);
    }
    if (found) {
        lp_copy(name_out, 32, best);
        if (sz_out) *sz_out = best_sz;
        if (stamp_out) *stamp_out = best_stamp;
    }
    lp_munmap_anon(fb, LP_FIND_BYTES);
    lp_munmap_anon(fb2, LP_FIND_BYTES);
    return err ? err : (found ? 1 : 0);
}

static void prb_worker(void) {
    struct lp_state *s = LP_BSS;
    lp_log_kv("lp_pwgo", "", lp_now_ms(), 0u, 0u);

    for (uint32_t i = 0u; i < PRB_WARM_MS / 100u; ++i) {
        if (__atomic_load_n(&s->active, __ATOMIC_ACQUIRE) == 0u) return;
        lp_nanosleep_ms(100u);
    }
    lp_log_kv("lp_pstart", "", lp_now_ms(), 0u, 0u);
    prb_dump_dirs(s);

    /* DSC floor: whatever still exists right now is ignored */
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

#ifndef PRB_NO_E3
    /* ---------------- E3: shutter injection ---------------- */
    for (uint32_t i = 0u; i < 3u; ++i) {
        if (__atomic_load_n(&s->active, __ATOMIC_ACQUIRE) == 0u) return;
        lp_log_kv("lp_shot", "", i, lp_now_ms(), 0u);
        int r1 = lp_key_inject(PRB_KEY_S1, 1u);
        lp_nanosleep_ms(500u);
        int r2 = lp_key_inject(PRB_KEY_S2, 1u);
        uint32_t t2 = lp_now_ms();
        lp_nanosleep_ms(90u);
        int r3 = lp_key_inject(PRB_KEY_S2, 0u);
        lp_nanosleep_ms(60u);
        int r4 = lp_key_inject(PRB_KEY_S1, 0u);
        uint32_t kb = 0u;
        if (r1) kb |= 1u;
        if (r2) kb |= 2u;
        if (r3) kb |= 4u;
        if (r4) kb |= 8u;
        lp_log_kv("lp_shot2", "", i, t2, kb);
        if (kb) {
            lp_log_kv("lp_sherr1", "", (uint32_t)(int32_t)r1, (uint32_t)(int32_t)r2, i);
            lp_log_kv("lp_sherr2", "", (uint32_t)(int32_t)r3, (uint32_t)(int32_t)r4, i);
        }
        int got = 0;
        uint32_t deadline = t2 + 6000u;
        for (;;) {
            if (__atomic_load_n(&s->active, __ATOMIC_ACQUIRE) == 0u) return;
            char cn[32];
            uint32_t cs = 0u, cst = 0u;
            int dr = prb_scan_dsc(s, cn, &cs, &cst);
            if (dr == 1) {
                uint32_t tf = lp_now_ms();
                lp_log_kv("lp_dsc", cn, cst, cs, tf - t2);
                lp_copy(s->prb_dsc, 16, cn);
                s->prb_dsc_stamp = cst;
                s->prb_dsc_have = 1u;
                got = 1;
                break;
            }
            if ((int32_t)(lp_now_ms() - deadline) >= 0) break;
            lp_nanosleep_ms(25u);
        }
        if (!got) lp_log_kv("lp_dsnoto", "", i, lp_now_ms() - t2, 0u);
        lp_nanosleep_ms(1500u);
    }

#endif

    /* ---------------- E4: inject MOV_REC, measure clip-start latency ---------------- */
    for (uint32_t i = 0u; i < 4u; ++i) {
        if (__atomic_load_n(&s->active, __ATOMIC_ACQUIRE) == 0u) return;
        /* half press then release: dismisses auto-review / focus prompt so the
         * MOVIE button lands on the live view instead of being swallowed */
        lp_key_inject(PRB_KEY_S1, 1u);
        lp_nanosleep_ms(80u);
        lp_key_inject(PRB_KEY_S1, 0u);
        lp_nanosleep_ms(250u);
        char cn[12];
        cn[0] = 0;
        uint32_t slo = 0u, shi = 0u, cst = 0u;
        int found = 0;
        uint32_t tf = 0u;
        uint32_t t0 = lp_now_ms();
        int kr = 0;
        for (int att = 0; att < 2 && !found; ++att) {
            t0 = lp_now_ms();
            kr = lp_movie_toggle();
            lp_log_kv("lp_movgo", "", i, t0, (uint32_t)(int32_t)kr);
            if (kr != 0) break;
            uint32_t deadline = t0 + 4000u;
            for (;;) {
                if (__atomic_load_n(&s->active, __ATOMIC_ACQUIRE) == 0u) return;
                int cr = lp_clip_scan(s, cn, &slo, &shi, &cst);
                if (cr == 1) { tf = lp_now_ms(); found = 1; break; }
                if ((int32_t)(lp_now_ms() - deadline) >= 0) break;
                lp_nanosleep_ms(20u);
            }
            if (!found) {
                lp_log_kv("lp_movno", "", i, lp_now_ms() - t0, (uint32_t)att);
                lp_key_inject(PRB_KEY_S1, 1u);
                lp_nanosleep_ms(80u);
                lp_key_inject(PRB_KEY_S1, 0u);
                lp_nanosleep_ms(300u);
            }
        }
        if (kr != 0) break;
        if (!found) break;
        lp_log_kv("lp_clip", cn, tf - t0, slo, i);

        while ((int32_t)(lp_now_ms() - (t0 + 2800u)) < 0) {
            if (__atomic_load_n(&s->active, __ATOMIC_ACQUIRE) == 0u) return;
            lp_nanosleep_ms(20u);
        }
        uint32_t ts = lp_now_ms();
        int k2 = lp_movie_toggle();
        lp_log_kv("lp_movstop", cn, ts - t0, (uint32_t)(int32_t)k2, 0u);

        uint32_t fdl = ts + 5000u;
        int fin = 0;
        for (;;) {
            char tn[12];
            uint32_t tl = 0u, th = 0u, tt = 0u;
            if (lp_clip_scan(s, tn, &tl, &th, &tt) == 1) {
                lp_copy(cn, 12, tn);
                slo = tl; shi = th;
            }
            if (slo >= 65536u && lp_clip_finalized(s, cn, slo)) { fin = 1; break; }
            if ((int32_t)(lp_now_ms() - fdl) >= 0) break;
            lp_nanosleep_ms(50u);
        }
        lp_log_kv("lp_movfin", cn, lp_now_ms() - t0, slo, (uint32_t)fin);
        lp_mark_seen(s, cn);
        lp_nanosleep_ms(900u);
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
