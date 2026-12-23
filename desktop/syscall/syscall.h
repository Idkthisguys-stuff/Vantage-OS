#pragma once

#include <stdint.h>

struct trap_frame {
    uint64_t x[31];
    uint64_t elr_el1;
    uint64_t spsr_el1;
};

struct circle_args_env {
    int x;
    int y;
    int r;
};

struct rounded_rect_args_env {
    int x;
    int y;
    int w;
    int h;
    int r;
};

struct rect_args_env {
    int x;
    int y;
    int w;
    int h;
};

struct canvas_init_args_env {
    uint32_t w;
    uint32_t h;
};


enum {
    SYS_TOUCH_READ = 1,
    SYS_CANVAS_SET_COLOR = 2,
    SYS_CANVAS_CLEAR = 3,
    SYS_CANVAS_FILL_CIRCLE = 4,
    SYS_CANVAS_PRESENT = 5,
    SYS_KEY_READ = 6,
    SYS_CANVAS_TEXT_ROW = 7,
    SYS_CONSOLE_INFO = 8,
    SYS_FRAME_WAIT = 9,
    SYS_CONSOLE_WRITE = 10,
    SYS_CANVAS_BUTTON = 11,
    SYS_TIME_US = 12,
    SYS_TOUCH_CONTACT_READ = 13,
    SYS_CANVAS_FILL_RECT = 14,
    SYS_CANVAS_FILL_ROUND_RECT = 15,
    SYS_CANVAS_INIT = 16
};


void canvas_set_color_env(uint32_t color);
void canvas_clear_env(void);
void canvas_present_env(void);
void wait_frame_env(void);
void canvas_fill_circle_env(int x, int y, int r);
void canvas_fill_rounded_rect_env(int x, int y, int w, int h, int r);
void canvas_fill_rect_env(int x, int y, int w, int h);
void canvas_init_env(uint32_t width, uint32_t height);