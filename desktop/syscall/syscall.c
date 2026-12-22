#include <stdint.h>
#include "syscall.h"

static inline uint64_t sys_call(uint64_t id, uint64_t arg) {
    register uint64_t x8 __asm__("x8") = id;
    register uint64_t x0 __asm__("x0") = arg;
    __asm__ volatile("svc #0" : "+r"(x0) : "r"(x8) : "memory");
    return x0;
}

void canvas_set_color(uint32_t color) {
    sys_call(SYS_CANVAS_SET_COLOR, color);
}

void canvas_clear(void) {
    sys_call(SYS_CANVAS_CLEAR, 0);
}

void canvas_present(void) {
    sys_call(SYS_CANVAS_PRESENT, 0);
}

void wait_frame() {
    sys_call(SYS_FRAME_WAIT, 0);
}