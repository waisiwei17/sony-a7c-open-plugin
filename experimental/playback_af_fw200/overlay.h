/* Playback AF, original ILCE-7C 2.00. LCD geometry and overlay ownership. */
#ifndef PLAYBACK_AF_OVERLAY_H
#define PLAYBACK_AF_OVERLAY_H
#include "photo.h"

enum { PA_LIMIT = 288, PA_N = 2, PA_SURFACE = ST_WIDTH * ST_HEIGHT * 2,
       PA_GREEN = 0x1f5f, PA_YELLOW = 0xff2f, PA_SHADE = 0x000d };

typedef struct {
    uint32_t offset[PA_LIMIT]; /* byte offsets, never virtual addresses */
    uint16_t ink[PA_LIMIT];
    unsigned count;
} PaShape;

typedef struct {
    uint16_t original[PA_LIMIT];
    uint8_t owns[PA_LIMIT];
} PaLayer;

typedef struct {
    uint32_t base[PA_N];
    unsigned invalid;
} PaPair;

typedef struct {
    uint32_t addr, bytes;
} PaSpan;

void pa_surface(PaPair *pair, const char *line, unsigned size);
int pa_valid(const PaPair *pair);
int pa_shape(PaShape *shape, const StRect *rect, unsigned color);
unsigned pa_spans(PaSpan *spans, uint32_t addr, const PaShape *shape,
                  const uint8_t *mask);
unsigned pa_changes(const PaShape *shape, PaLayer *layer, int show, const uint16_t *sample,
                    uint8_t *changes, uint16_t *values);
int pa_focus(const uint8_t *p, unsigned size, unsigned type, StPhoto *out);
#endif
