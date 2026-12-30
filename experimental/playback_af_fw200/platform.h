#ifndef PLAYBACK_AF_PLATFORM_H
#define PLAYBACK_AF_PLATFORM_H
#include "overlay.h"
#include "firmware.h"

extern __attribute__((visibility("hidden"))) const uint32_t pa_fs, pa_obj, pa_view;
#define SONY(base, off, ret, ...) ((ret (*)(__VA_ARGS__))((base) + (off)))
#define WORD(addr) (*(const volatile uint32_t *)(uintptr_t)(addr))
#define BYTE(addr) (*(const volatile uint8_t *)(uintptr_t)(addr))
#define GET(p) __atomic_load_n((p), __ATOMIC_ACQUIRE)
#define PUT(p, n) __atomic_store_n((p), (n), __ATOMIC_RELEASE)
enum { PA_BSS = 160 * 1024, PA_PATH = 64 };

typedef struct {
    int io[2];
    unsigned live;
    PaSpan spans[PA_LIMIT];
    uint16_t pixels[PA_LIMIT], patch[PA_LIMIT];
    uint8_t changes[PA_LIMIT];
    char chunk[4096], line[256];
} PaBus;

typedef struct {
    uint8_t color, orientation; /* SMNU values */
    uint32_t running, worker;
    PaBus bus;
    PaLayer layers[PA_N];
    PaShape shape;
    StPhoto photo;
    char current[PA_PATH];
    unsigned pending, shown, choice, turn;
    uint8_t head[ST_HEAD + 63];
} Playback;

extern Playback __smod_bss __attribute__((visibility("hidden")));
_Static_assert(sizeof(Playback) <= PA_BSS, "Playback AF exceeds its memory budget");
_Static_assert(2 * PA_LIMIT <= 4096, "pipe transfer must be atomic");

int pa_pin_cpu0(void);
int pa_begin(PaBus *bus);
void pa_end(PaBus *bus);
int pa_copy(PaBus *bus, void *dest, unsigned addr, unsigned bytes);
int pa_discover(PaBus *bus, PaPair *pair);
int pa_draw(PaBus *bus, const PaShape *shape, PaLayer *layer, uint32_t surface, int show);
int pa_photo(PaBus *bus, unsigned *turn);
int pa_selected(PaBus *bus, char *path, unsigned *turn);
int pa_read(Playback *s, const char *name, StPhoto *photo);
void pa_tick(Playback *s);
void pa_clear(Playback *s);
#endif
