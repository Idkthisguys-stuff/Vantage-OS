#pragma once

#include <stdint.h>

struct trap_frame {
    uint64_t x[31];
    uint64_t elr_el1;
    uint64_t spsr_el1;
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
    SYS_TOUCH_CONTACT_READ = 13
};


void canvas_set_color(uint32_t color);
void canvas_clear(void);
void canvas_present(void);
void wait_frame(void);