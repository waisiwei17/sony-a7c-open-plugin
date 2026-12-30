#include "platform.h"

/* Check the library identities and each individual API entry used by
 * this build. A different layout or a conflicting patch stays inert. */
static uint32_t identity(PaBus *bus, uint32_t base, unsigned offset) {
    uint8_t bytes[204];
    unsigned n = offset ? 16 : sizeof(bytes);
    uint32_t hash = 2166136261u;
    if (base < 0x10000u || base >= 0xc0000000u || (base & 4095u) ||
        !pa_copy(bus, bytes, base + offset, n))
        return 0;
    for (unsigned i = 0; i < n; ++i)
        hash = (hash ^ bytes[i]) * 16777619u;
    return hash;
}

static int compatible(PaBus *bus) {
    return identity(bus, pa_obj, 0) == 0x444ea381u &&
           identity(bus, pa_view, 0) == 0xf2372dbcu &&
           identity(bus, pa_fs, 0) == 0xade51b89u &&
           identity(bus, pa_obj, 0x10be54) == 0xc3e009a6u &&
           identity(bus, pa_obj, 0x109508) == 0x095c8e70u &&
           identity(bus, pa_obj, 0x10f350) == 0x5eaaa4f9u &&
           identity(bus, pa_view, 0x1869c4) == 0xd25ac11fu &&
           identity(bus, pa_view, 0x185984) == 0x4d244972u &&
           identity(bus, pa_view, 0x230f74) == 0xcb82a7ebu &&
           identity(bus, pa_view, 0x230f6c) == 0xb47d0860u &&
           identity(bus, pa_view, 0x186224) == 0xce3d2269u &&
           identity(bus, pa_fs, 0x18d50) == 0x504bf7a3u &&
           identity(bus, pa_fs, 0x1e410) == 0x03f97523u &&
           identity(bus, pa_fs, 0x18f1c) == 0xdfe8617eu &&
           identity(bus, pa_fs, 0x18e54) == 0x15aa1988u;
}

static void delay(unsigned ms) {
    SONY(pa_obj, 0x10f350, int, unsigned)(ms * 1000);
}

static void *pa_worker(void *arg) {
    Playback *s = arg;
    /* A sleep on CPU 2/3 can stall OFF's join on FW 2.00. Pin only this
     * thread. On failure leave it joinable for pa_life(0) without sleeping. */
    if (!pa_pin_cpu0()) {
        pa_end(&s->bus);
        return NULL;
    }
    while (GET(&s->running)) {
        pa_tick(s);
        delay(s->current[0] || s->shown ? 85 : 180);
    }
    for (unsigned tries = 0; tries < 3 && s->shown; ++tries) {
        pa_clear(s);
        if (s->shown)
            delay(15);
    }
    pa_end(&s->bus);
    return NULL;
}

__attribute__((section(".text.arri_life"),used))
void pa_life(int on) {
    Playback *s = &__smod_bss;
    if (!on) {
        if (__atomic_exchange_n(&s->running, 0, __ATOMIC_ACQ_REL))
            SONY(pa_obj, 0x109508, int, unsigned, void *)(s->worker, NULL);
        return;
    }
    if (GET(&s->running))
        return;
    /* The first two bytes belong to the loader and retain its choices. */
    st_zero((uint8_t *)s + 2, offsetof(Playback, head) - 2);
    if (!pa_begin(&s->bus) || !compatible(&s->bus)) {
        pa_end(&s->bus);
        return;
    }
    PUT(&s->running, 1);
    int rc = SONY(pa_obj, 0x10be54, int, void *, void *, void *(*)(void *), void *)(
        &s->worker, NULL, pa_worker, s);
    if (rc) {
        PUT(&s->running, 0);
        pa_end(&s->bus);
    }
}
