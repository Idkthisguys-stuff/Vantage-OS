#include <stdint.h>
#include "syscall.h"

static inline uint64_t sys_call(uint64_t id, uint64_t arg) {
    register uint64_t x8 __asm__("x8") = id;
    register uint64_t x0 __asm__("x0") = arg;
    __asm__ volatile("svc #0" : "+r"(x0) : "r"(x8) : "memory");
    return x0;
}

void canvas_set_color_env(uint32_t color) {
    sys_call(SYS_CANVAS_SET_COLOR, color);
}

void canvas_clear_env(void) {
    sys_call(SYS_CANVAS_CLEAR, 0);
}

void canvas_present_env(void) {
    sys_call(SYS_CANVAS_PRESENT, 0);
}

void wait_frame_env() {
    sys_call(SYS_FRAME_WAIT, 0);
}

void canvas_fill_circle_env(int cx, int cy, int r) {
    struct circle_args_env args = {
        .x = cx,
        .y = cy,
        .r = r,
    };

    sys_call(SYS_CANVAS_FILL_CIRCLE, (uint64_t)&args);
}

void canvas_fill_rounded_rect_env(int x, int y, int w, int h, int r) {
    struct rounded_rect_args_env args = {
        .x = y,
        .y = y,
        .w = w,
        .h = h,
        .r = r,
    };

    sys_call(SYS_CANVAS_FILL_ROUND_RECT, (uint64_t)&args);
}

void canvas_fill_rect_env(int x, int y, int w, int h) {
    struct rect_args_env args = {
        .x = x,
        .y = y,
        .w = w,
        .h = h
    };

    sys_call(SYS_CANVAS_FILL_RECT, (uint64_t)&args);
}

void canvas_init_env(uint32_t width, uint32_t height) {
    struct canvas_init_args_env args = {
        .w = width,
        .h = height
    };

    sys_call(SYS_CANVAS_INIT, (uint64_t)&args);
}