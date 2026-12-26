/* Adjustable zoom after Sony has entered the enlarged playback view.
 * SMNU index zero selects the Classic stepping algorithm. */
enum {
    FINE = 1, SMOOTH = 2, FAST = 3, REVERSE_SLOP = 6,
    FOLLOW_MS = 160, CONTROL_LIMIT = 32
};

static void pinch_start(volatile struct contacts *p, uint32_t span) {
    p->extreme = span;
    p->direction = 0;
    p->follow = p->previous = 0;
}

static int motion_pending(volatile struct contacts *p) {
    return p->dirty || (p->follow && p->view && p->slots == BOTH && p->type == ZOOM);
}

/* One native key per eligible tick. Retain the sub-step distance, but
 * abandon unsent steps on reversal or after a short gap in fresh input.
 * No timers, extra wakeups, or commands after a finger has lifted. */
static void pinch_move(volatile struct contacts *p, uint32_t span, uint32_t now) {
    uint32_t step = p->mode == FINE ? 32 : p->mode == SMOOTH ? 20 : 14;
    uint32_t interval = p->mode == FINE ? 55 : p->mode == SMOOTH ? 30 : 22;
    if (now - p->last_ms > FOLLOW_MS) {
        p->span = span;
        pinch_start(p, span);
        return;
    }
    int drift = (int)span - (int)p->extreme;
    int direction = p->direction;
    if ((direction > 0 && drift < -REVERSE_SLOP) ||
        (direction < 0 && drift > REVERSE_SLOP)) {
        p->span = p->extreme;
        p->direction = direction = -direction;
    }
    if (!direction && magnitude(drift) > REVERSE_SLOP)
        p->direction = direction = drift > 0 ? 1 : -1;
    if ((direction > 0 && drift > 0) || (direction < 0 && drift < 0))
        p->extreme = span;

    int change = (int)span - (int)p->span;
    uint32_t travel = magnitude(change);
    if (travel < step)
        return;
    if (now - p->stepped < interval) {
        p->follow = 1;
        return;
    }
    if (!post_key(change > 0 ? ZOOM_IN : ZOOM_OUT)) {
        p->view = 0;
        return;
    }
    p->span = change > 0 ? p->span + step : p->span - step;
    p->stepped = now;
    ++p->steps;
    p->follow = travel >= 2 * step && p->steps < CONTROL_LIMIT;
}
