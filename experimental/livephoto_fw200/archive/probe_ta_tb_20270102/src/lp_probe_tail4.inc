
/* ===================================================================================
 * LPTryProbe: brute-force "start recording" candidates in idle M mode.
 *   idx 0 : key 0x1a000014 (KEY_REMOTE_PC_MOV_REC)  normal toggle
 *   idx 1 : key 0x1a00000c long press (400 ms)
 *   idx 2 : key 0x1a00000c payload w[1]=1
 *   idx 3 : key 0x1a00000c payload w[3]=1
 *   idx 4 : key 0x1a00000c payload w[1]=1,w[3]=1
 *   idx 5 : key 0x1a00000c hold (no release for 3 s)
 * Log = <sd>:/mods/LPPROBE.log
 * =================================================================================== */
#define PRB_WARM_MS   12000u
#define PRB_KEY_REC   0x1a00000cu
#define PRB_KEY_PCRE  0x1a000014u

static void prb_sleep(struct lp_state *s, uint32_t ms) {
    uint32_t done = 0u;
    while (done < ms) {
        if (__atomic_load_n(&s->active, __ATOMIC_ACQUIRE) == 0u) return;
        lp_nanosleep_ms(20u);
        done += 20u;
    }
}

static int prb_send(uint32_t key, uint32_t w1, uint32_t st, uint32_t w3) {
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
    w[0] = key; w[1] = w1; w[2] = st; w[3] = w3;
    __asm__ volatile("dsb" ::: "memory");
    rc = snd(0x007a0020u, msg);
    if (rc != 0) return -5;
    return 0;
}

/* wait up to wait_ms for a fresh CLIP; returns 1 + latency, 0 none */
static int prb_wait_clip(struct lp_state *s, uint32_t t0, uint32_t wait_ms, char *cn,
                         uint32_t *slo, uint32_t *shi, uint32_t *cst, uint32_t *lat) {
    int found = 0;
    uint32_t deadline = t0 + wait_ms;
    for (;;) {
        if (__atomic_load_n(&s->active, __ATOMIC_ACQUIRE) == 0u) return -1;
        if (lp_clip_scan(s, cn, slo, shi, cst) == 1) { found = 1; break; }
        if ((int32_t)(lp_now_ms() - deadline) >= 0) break;
        lp_nanosleep_ms(20u);
    }
    *lat = lp_now_ms() - t0;
    return found;
}

static void prb_stop_fin(struct lp_state *s, const char *cn, uint32_t slo) {
    /* cn/slo updated by caller loop; stop now, wait moov */
    (void)cn; (void)slo;
    lp_movie_toggle();
    prb_sleep(s, 900u);
}

static void prb_worker(void) {
    struct lp_state *s = LP_BSS;
    lp_log_kv("lp_pwgo", "", lp_now_ms(), 0u, 0u);
    prb_sleep(s, PRB_WARM_MS);
    if (__atomic_load_n(&s->active, __ATOMIC_ACQUIRE) == 0u) return;
    lp_log_kv("lp_pstart", "", lp_now_ms(), 0u, 0u);

    /* idx 0: PC remote movie key */
    {
        uint32_t t0 = lp_now_ms();
        int a = prb_send(PRB_KEY_PCRE, 0u, 1u, 0u);
        prb_sleep(s, 90u);
        int b = prb_send(PRB_KEY_PCRE, 0u, 0u, 0u);
        lp_log_kv("lp_try", "", 0u, t0, (uint32_t)((a & 0xff) << 8 | (b & 0xff)));
        char cn[12]; uint32_t lo=0,hi=0,st=0,lat=0;
        cn[0]=0;
        int r = prb_wait_clip(s, t0, 3500u, cn, &lo, &hi, &st, &lat);
        lp_log_kv(r==1?"lp_hit":"lp_no", cn, 0u, lat, lo);
        if (r == 1) { prb_sleep(s, 1300u); lp_movie_toggle(); prb_sleep(s, 900u); lp_log_kv("lp_pend", "", lp_now_ms(), 0u, 0u); return; }
    }

    /* idx 1: long press 400ms */
    {
        uint32_t t0 = lp_now_ms();
        int a = prb_send(PRB_KEY_REC, 0u, 1u, 0u);
        prb_sleep(s, 400u);
        int b = prb_send(PRB_KEY_REC, 0u, 0u, 0u);
        lp_log_kv("lp_try", "", 1u, t0, (uint32_t)((a & 0xff) << 8 | (b & 0xff)));
        char cn[12]; uint32_t lo=0,hi=0,st=0,lat=0;
        cn[0]=0;
        int r = prb_wait_clip(s, t0, 3500u, cn, &lo, &hi, &st, &lat);
        lp_log_kv(r==1?"lp_hit":"lp_no", cn, 1u, lat, lo);
        if (r == 1) { prb_sleep(s, 1300u); lp_movie_toggle(); prb_sleep(s, 900u); lp_log_kv("lp_pend", "", lp_now_ms(), 0u, 0u); return; }
    }

    /* idx 2..4: payload variants */
    {
        uint32_t t0 = lp_now_ms();
        int a = prb_send(PRB_KEY_REC, 1u, 1u, 0u);
        prb_sleep(s, 90u);
        int b = prb_send(PRB_KEY_REC, 1u, 0u, 0u);
        lp_log_kv("lp_try", "", 2u, t0, (uint32_t)((a & 0xff) << 8 | (b & 0xff)));
        char cn[12]; uint32_t lo=0,hi=0,st=0,lat=0;
        cn[0]=0;
        int r = prb_wait_clip(s, t0, 3500u, cn, &lo, &hi, &st, &lat);
        lp_log_kv(r==1?"lp_hit":"lp_no", cn, 2u, lat, lo);
        if (r == 1) { prb_sleep(s, 1300u); lp_movie_toggle(); prb_sleep(s, 900u); lp_log_kv("lp_pend", "", lp_now_ms(), 0u, 0u); return; }
    }
    {
        uint32_t t0 = lp_now_ms();
        int a = prb_send(PRB_KEY_REC, 0u, 1u, 1u);
        prb_sleep(s, 90u);
        int b = prb_send(PRB_KEY_REC, 0u, 0u, 1u);
        lp_log_kv("lp_try", "", 3u, t0, (uint32_t)((a & 0xff) << 8 | (b & 0xff)));
        char cn[12]; uint32_t lo=0,hi=0,st=0,lat=0;
        cn[0]=0;
        int r = prb_wait_clip(s, t0, 3500u, cn, &lo, &hi, &st, &lat);
        lp_log_kv(r==1?"lp_hit":"lp_no", cn, 3u, lat, lo);
        if (r == 1) { prb_sleep(s, 1300u); lp_movie_toggle(); prb_sleep(s, 900u); lp_log_kv("lp_pend", "", lp_now_ms(), 0u, 0u); return; }
    }
    {
        uint32_t t0 = lp_now_ms();
        int a = prb_send(PRB_KEY_REC, 1u, 1u, 1u);
        prb_sleep(s, 90u);
        int b = prb_send(PRB_KEY_REC, 1u, 0u, 1u);
        lp_log_kv("lp_try", "", 4u, t0, (uint32_t)((a & 0xff) << 8 | (b & 0xff)));
        char cn[12]; uint32_t lo=0,hi=0,st=0,lat=0;
        cn[0]=0;
        int r = prb_wait_clip(s, t0, 3500u, cn, &lo, &hi, &st, &lat);
        lp_log_kv(r==1?"lp_hit":"lp_no", cn, 4u, lat, lo);
        if (r == 1) { prb_sleep(s, 1300u); lp_movie_toggle(); prb_sleep(s, 900u); lp_log_kv("lp_pend", "", lp_now_ms(), 0u, 0u); return; }
    }

    /* idx 5: hold press 3s without releasing, watch while held */
    {
        uint32_t t0 = lp_now_ms();
        int a = prb_send(PRB_KEY_REC, 0u, 1u, 0u);
        lp_log_kv("lp_try", "", 5u, t0, (uint32_t)(a & 0xff));
        char cn[12]; uint32_t lo=0,hi=0,st=0,lat=0;
        cn[0]=0;
        int r = prb_wait_clip(s, t0, 3000u, cn, &lo, &hi, &st, &lat);
        int b = prb_send(PRB_KEY_REC, 0u, 0u, 0u);
        lp_log_kv(r==1?"lp_hit":"lp_no", cn, 5u, lat, (uint32_t)(b & 0xff));
        if (r == 1) { prb_sleep(s, 1300u); lp_movie_toggle(); prb_sleep(s, 900u); }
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
