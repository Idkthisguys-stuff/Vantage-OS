#include "syscall/syscall.h"

int main() {
    while (1) {
        wait_frame_env();

        canvas_set_color_env(0x00151f31);
        canvas_clear_env();
        
        canvas_set_color_env(0x00FFFFFF);
        // Dots
        canvas_fill_circle_env(0, 0, 5);
        canvas_set_color_env(0x004287f5);
        canvas_fill_circle_env(480, 800, 5);
        canvas_set_color_env(0x00FFFFFF);

        static const int cols[3] = {108, 240, 372};
        static const int rows[2] = {108, 248};

        canvas_set_color_env(0x00FFFFFF);
        canvas_fill_rounded_rect_env(240, 701, 384, 100, 50);

        // App placeholders
        for (int r = 0; r < 2; r++) {
            for (int c = 0; c < 3; c++) {
                canvas_set_color_env(0x00FFFFFF);
                canvas_fill_rounded_rect_env(cols[c], rows[r], 120, 120, 38);
                canvas_set_color_env(0x001fde45);
                canvas_fill_circle_env(cols[c], rows[r], 10);
            }
        }

        canvas_present_env();
    }

    return 0;
}