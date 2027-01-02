
/* ===================================================================================
 * LPRecProbe: can an injected MOV_REC *start* a recording in M (still) mode, and can
 * it start right after an injected S2 photo?  Log = <sd>:/mods/LPPROBE.log
 *
 *   idx 0,1 : plain toggle (press 90ms, release) — no S1/S2 around it
 *   idx 2..5: inject S2 photo, wait W ms (50 / 300 / 1000 / 1500), then toggle
 *
 * For every attempt: ms until the new CLIP file appears (b), then stop + wait moov.
 * =================================================================================== */
#define PRB_WARM_MS      12000u
#define PRB_KEY_S2       0x1a00000eu
#define PRB_KEY_REC      0x1a00000cu

static void prb_sleep(struct lp_state *s, uint32_t ms) {
    uint32_t done = 0u;
    while (done < ms) {
        if (__atomic_load_n(&s->active, __ATOMIC_ACQUIRE) == 0u) return;
        lp_nanosleep_ms(20u);
        done += 20u;
    }
}

static int prb_go_rec(struct lp_state *s, uint32_t idx, uint32_t wait_ms) {
    if (__atomic_load_n(&s->active, __ATOMIC_ACQUIRE) == 0u) return -1;
    uint32_t t0 = lp_now_ms();
    int kr = lp_movie_toggle();
    lp_log_kv("lp_recgo", "", idx, t0, (uint32_t)(int32_t)kr);
    if (kr != 0) return -1;

    char cn[12];
    cn[0] = 0;
    uint32_t slo = 0u, shi = 0u, cst = 0u;
    int found = 0;
    uint32_t deadline = t0 + wait_ms;
    for (;;) {
        if (__atomic_load_n(&s->active, __ATOMIC_ACQUIRE) == 0u) return -1;
        int cr = lp_clip_scan(s, cn, &slo, &shi, &cst);
        if (cr == 1) { found = 1; break; }
        if ((int32_t)(lp_now_ms() - deadline) >= 0) break;
        lp_nanosleep_ms(20u);
    }
    uint32_t tf = lp_now_ms();
    if (!found) {
        lp_log_kv("lp_recno", "", idx, tf - t0, (uint32_t)idx);
        prb_sleep(s, 300u);
        return 0;
    }
    lp_log_kv("lp_rec", cn, tf - t0, slo, idx);

    prb_sleep(s, 1300u);
    uint32_t ts = lp_now_ms();
    int k2 = lp_movie_toggle();
    lp_log_kv("lp_recstop", cn, ts - t0, (uint32_t)(int32_t)k2, idx);

    int fin = 0;
    uint32_t fdl = ts + 6000u;
    for (;;) {
        char tn[12];
        uint32_t tl = 0u, th = 0u, tt = 0u;
        if (lp_clip_scan(s, tn, &tl, &th, &tt) == 1) {
            lp_copy(cn, 12, tn);
            slo = tl; shi = th;
        }
        if (slo >= 65536u && lp_clip_finalized(s, cn, slo)) { fin = 1; break; }
        if ((int32_t)(lp_now_ms() - fdl) >= 0) break;
        if (__atomic_load_n(&s->active, __ATOMIC_ACQUIRE) == 0u) break;
        lp_nanosleep_ms(50u);
    }
    lp_log_kv("lp_recfin", cn, lp_now_ms() - t0, slo, (uint32_t)fin);
    if (fin) lp_mark_seen(s, cn);
    prb_sleep(s, 800u);
    return 1;
}

static void prb_shot(struct lp_state *s, uint32_t idx) {
    uint32_t t0 = lp_now_ms();
    int r1 = lp_key_inject(PRB_KEY_S2, 1u);
    lp_nanosleep_ms(90u);
    int r2 = lp_key_inject(PRB_KEY_S2, 0u);
    uint32_t kb = 0u;
    if (r1 == 0) kb |= 1u;
    if (r2 == 0) kb |= 2u;
    lp_log_kv("lp_pshot", "", idx, t0, kb);
}

static void prb_worker(void) {
    struct lp_state *s = LP_BSS;
    lp_log_kv("lp_pwgo", "", lp_now_ms(), 0u, 0u);
    prb_sleep(s, PRB_WARM_MS);
    if (__atomic_load_n(&s->active, __ATOMIC_ACQUIRE) == 0u) return;
    lp_log_kv("lp_pstart", "", lp_now_ms(), 0u, 0u);

    prb_go_rec(s, 0u, 4500u);
    prb_go_rec(s, 1u, 4500u);

    /* photo -> record, with growing gap (no tables: literals only) */
    if (__atomic_load_n(&s->active, __ATOMIC_ACQUIRE) != 0u) { prb_shot(s, 2u); prb_sleep(s, 50u);   prb_go_rec(s, 2u, 6000u); prb_sleep(s, 600u); }
    if (__atomic_load_n(&s->active, __ATOMIC_ACQUIRE) != 0u) { prb_shot(s, 3u); prb_sleep(s, 300u);  prb_go_rec(s, 3u, 6000u); prb_sleep(s, 600u); }
    if (__atomic_load_n(&s->active, __ATOMIC_ACQUIRE) != 0u) { prb_shot(s, 4u); prb_sleep(s, 1000u); prb_go_rec(s, 4u, 6000u); prb_sleep(s, 600u); }
    if (__atomic_load_n(&s->active, __ATOMIC_ACQUIRE) != 0u) { prb_shot(s, 5u); prb_sleep(s, 1500u); prb_go_rec(s, 5u, 6000u); prb_sleep(s, 600u); }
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
