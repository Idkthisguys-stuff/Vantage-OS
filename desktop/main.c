#include "syscall/syscall.h"

int main() {
    while (1) {
        wait_frame();
        canvas_set_color(0x000078D7 );
        canvas_clear();
        canvas_present();
    }

    return 0;
}