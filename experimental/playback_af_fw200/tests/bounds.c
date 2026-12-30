/* Portable invariants. No camera APIs or external files. */
#include <assert.h>
#include <limits.h>
#include "overlay.h"

int main(void) {
    PaShape shape;
    PaSpan spans[PA_LIMIT];
    unsigned cases = 0;
    unsigned dimensions[][2] = {{6000, 4000}, {5328, 4000}, {4000, 6000},
                                {6000, 3376}, {4000, 4000}, {65535, 65535},
                                {1600, 1200}, {1, 6000}, {3000, 1}, {32, 32}};
    for (unsigned k = 0; k < sizeof(dimensions) / sizeof(*dimensions); ++k) {
        StPhoto m = {.af = 1, .width = dimensions[k][0], .height = dimensions[k][1]};
        m.ref_w = m.width;
        m.ref_h = m.height;
        for (unsigned orient = 1; orient <= 8; ++orient) {
            for (unsigned step = 0; step <= 100; ++step) {
                for (unsigned zone = 0; zone < 4; ++zone) {
                    m.box_w = zone == 3 ? m.width : zone * 123;
                    m.box_h = zone == 3 ? m.height : zone * 87;
                    m.x = (m.width - 1) * step / 100;
                    m.y = (m.height - 1) * (100 - step) / 100;
                    StRect r;
                    ++cases;
                    if (!st_frame(&m, ST_PHOTO, orient, 0, 1, &r))
                        continue;
                    assert(r.x >= 0 && r.y >= 0 && r.x + r.w <= ST_WIDTH &&
                           r.y + r.h <= ST_HEIGHT);
                    if (!pa_shape(&shape, &r, PA_YELLOW)) {
                        assert(r.w < 8 || r.h < 8);
                        continue;
                    }
                    assert(shape.count <= PA_LIMIT && shape.count);
                    for (unsigned i = 0; i < shape.count; ++i) {
                        assert(shape.offset[i] < PA_SURFACE && !(shape.offset[i] & 1u));
                        assert(!i || shape.offset[i-1] < shape.offset[i]);
                    }
                    unsigned n = pa_spans(spans, 0, &shape, NULL), bytes = 0;
                    for (unsigned i = 0; i < n; ++i) {
                        assert(spans[i].addr + spans[i].bytes <= PA_SURFACE);
                        bytes += spans[i].bytes;
                    }
                    assert(bytes == 2 * shape.count);
                }
            }
        }
    }
    assert(cases == 32320);
    StRect bad[] = {{-1,0,12,12},{0,INT_MIN,12,12},{INT_MAX,0,12,12},
                    {0,0,INT_MAX,8},{0,0,8,INT_MAX},{0,0,640,481},{1,1,640,480}};
    for (unsigned i = 0; i < sizeof(bad) / sizeof(*bad); ++i)
        assert(!pa_shape(&shape, bad+i, PA_GREEN));
    return 0;
}
