#pragma once

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    bool candidate;
    bool pressed;
    uint32_t changed_ms;
} touch_edge_t;

static inline bool touch_edge_update(touch_edge_t *touch, bool down, uint32_t now_ms)
{
    if (down != touch->candidate) {
        touch->candidate = down;
        touch->changed_ms = now_ms;
    }
    if (touch->candidate != touch->pressed &&
        (uint32_t)(now_ms - touch->changed_ms) >= 20) {
        touch->pressed = touch->candidate;
        return touch->pressed;
    }
    return false;
}
