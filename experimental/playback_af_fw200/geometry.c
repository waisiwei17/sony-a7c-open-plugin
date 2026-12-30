/* Adapted from @reproducepark's Shooting Tools core/metadata.c. */
#include "photo.h"

static unsigned clip(unsigned center, unsigned extent, unsigned size) {
    unsigned p = center >= size / 2 ? center - size / 2 : 0;
    return p > extent - size ? extent - size : p;
}

int st_frame(const StPhoto *m, uint32_t view, int orient, int flip,
             int native_lcd, StRect *out) {
    if (!out)
        return 0;
    st_zero(out, sizeof(*out));
    if (!m || view != ST_PHOTO || !m->af || !m->ref_w || !m->ref_h ||
        m->ref_w > 65535 || m->ref_h > 65535 || m->x >= m->ref_w || m->y >= m->ref_h)
        return 0;
    if (!orient)
        orient = (int)m->orientation;
    if (orient < 1 || orient > 8)
        return 0;
    int swap = orient >= 5;
    unsigned a = m->width ? m->width : m->ref_w;
    unsigned b = m->height ? m->height : m->ref_h;
    if (a > 65535 || b > 65535)
        return 0;
    /* The real 3:2 playback VA uses all 640x480 LCD samples. A square-pixel
     * monitor uses a centered aspect fit instead. */
    unsigned iw = (swap ? b : a) * (native_lcd ? 8 : 1);
    unsigned ih = (swap ? a : b) * (native_lcd ? 9 : 1);
    unsigned w = ST_WIDTH, h = ST_HEIGHT;
    if (iw * h > ih * w)
        h = st_quot(ih * w, iw);
    else
        w = st_quot(iw * h, ih);
    if (w < 2 || h < 2)
        return 0;
    unsigned rw = swap ? m->ref_h : m->ref_w, rh = swap ? m->ref_w : m->ref_h;
    unsigned x = swap ? m->y : m->x, y = swap ? m->x : m->y;
    if (orient == 2 || orient == 3 || orient == 6 || orient == 7)
        x = rw - x;
    if (orient == 3 || orient == 4 || orient == 7 || orient == 8)
        y = rh - y;
    /* Follow the fallback dimensions and axis swap in nolan2628/ZVE10-Plugin
     * (GPLv3), include/zvp_pb_focus.h at 7214ac9c. See README.md for credits. */
    unsigned bw = swap ? 32 : 44, bh = swap ? 44 : 32;
    if (m->box_w && m->box_h && m->box_w <= m->ref_w && m->box_h <= m->ref_h) {
        bw = st_quot((swap ? m->box_h : m->box_w) * w + rw / 2, rw);
        bh = st_quot((swap ? m->box_w : m->box_h) * h + rh / 2, rh);
    }
    if (bw < 18) bw = 18;
    if (bh < 18) bh = 18;
    if (bw > w) bw = w;
    if (bh > h) bh = h;
    unsigned left = (ST_WIDTH - w) / 2 + clip(st_quot(x * w + rw / 2, rw), w, bw);
    unsigned top = (ST_HEIGHT - h) / 2 + clip(st_quot(y * h + rh / 2, rh), h, bh);
    out->x = (int)(flip ? ST_WIDTH - left - bw : left);
    out->y = (int)(flip ? ST_HEIGHT - top - bh : top);
    out->w = (int)bw;
    out->h = (int)bh;
    return 1;
}
