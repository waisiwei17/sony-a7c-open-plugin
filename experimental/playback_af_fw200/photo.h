/* Playback subset of the Shooting Tools photo layout and helpers. */
#ifndef PLAYBACK_AF_PHOTO_H
#define PLAYBACK_AF_PHOTO_H
#include <stdint.h>
#include <stddef.h>

enum { ST_WIDTH = 640, ST_HEIGHT = 480, ST_HEAD = 128 * 1024, ST_PHOTO = 2 };

/* Keep the original Shooting Tools layout. Only geometry, orientation
 * and af are populated. */
typedef struct {
    uint32_t width, height, orientation, ref_w, ref_h, x, y, box_w, box_h;
    uint32_t iso, exposure_num, exposure_den, f100, focal100, white_balance;
    int32_t ev100;
    uint32_t wb_present, af, exposure_mode, metering, kelvin;
    char date[20], lens[64], model[32];
} StPhoto;
typedef struct { int32_t x, y, w, h; } StRect;

int st_frame(const StPhoto *photo, uint32_t view, int orient, int panel_flip,
             int native_lcd, StRect *out);
int st_photo_path(const char *path);
void st_zero(void *dst, uint32_t size);
void st_copy(void *dst, const void *src, uint32_t size);
unsigned st_quot(unsigned a, unsigned b);
unsigned st_len(const char *s, unsigned cap);
#endif
