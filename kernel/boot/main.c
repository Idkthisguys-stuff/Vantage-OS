#include "vantage/abi/files.h"
#include <vantage/kernel/window_manager.h>
#include <vantage/arch/mmu.h>
#include <vantage/arch/irq.h>
#include <vantage/kernel/parallel.h>
#include <vantage/kernel/memory.h>
#include <vantage/kernel/events.h>
#include <vantage/kernel/process.h>
#include <vantage/platform/pi4/storage.h>
#include <vantage/platform/pi4/io.h>
#include <vantage/platform/pi4/drivers.h>
#include <vantage/kernel/files.h>

#define KERNEL_FILE_OWNER 1ULL
#define DESKTOP_BIN_PATH  "/ram/bin"
#define DESKTOP_BUF_BYTES (1024U * 1024U)

static unsigned char desktop_raw[DESKTOP_BUF_BYTES] __attribute__((aligned(16)));

static int read_desktop_bin(const char* path, unsigned char* dst, size_t cap, size_t* out_len) {
    int64_t h = files_open(KERNEL_FILE_OWNER, path, FILE_READ);
    if (h < 0) return -1;

    size_t total = 0;
    while (total < cap) {
        uint32_t want = (uint32_t)((cap - total) < FILE_IO_MAX ? (cap - total) : FILE_IO_MAX);
        int n = files_read(KERNEL_FILE_OWNER, (uint64_t)h, dst + total, want);
        if (n < 0) {
            files_close(KERNEL_FILE_OWNER, (uint64_t)h);
            return -1;
        }
        if (n == 0) break;
        total += (size_t)n;
    }

    files_close(KERNEL_FILE_OWNER, (uint64_t)h);
    if (total == cap) return 1;
    *out_len = total;
    return 0;
}

#if (SD_BASE_CLOCK_HZ != 0 && (SD_BASE_CLOCK_HZ < 400000 || SD_BASE_CLOCK_HZ > 818400000)) || STORAGE_PARTITION > 3 || STORAGE_PARTITION < -1
#error Invalid storage clock or primary partition
#endif
#if VANTAGE_STORAGE_VALIDATION && (!VANTAGE_STORAGE || SD_BASE_CLOCK_HZ < 400000 || STORAGE_PARTITION < 0)
#error Storage validation requires an enabled mount, confirmed clock and primary partition
#endif

extern unsigned char _end[];
/* The built-in terminal program, linked separately for its user addresses. */
extern const unsigned char terminal_image[], terminal_image_end[];
unsigned int secondary_core_start(unsigned int core_id);

void main(uintptr_t dtb) {
    uart_init();
    if (!mm_prepare(dtb, (uintptr_t)_end))
        mm_halt("\n[ERR] Firmware memory discovery failed; boot halted\n\n");
    uart_writeText("\n[OK] Firmware RAM and reservations discovered\n\n");
    for (unsigned int core = 1; core < 4; core++) {
        if (secondary_core_start(core)) {
            if (core == 1) uart_writeText("[OK] Core 1 entry reached\n");
            if (core == 2) uart_writeText("[OK] Core 2 entry reached\n");
            if (core == 3) uart_writeText("[OK] Core 3 entry reached\n");
        } else {
            if (core == 1) uart_writeText("[ERR] Core 1 startup unconfirmed; boot halted\n");
            if (core == 2) uart_writeText("[ERR] Core 2 startup unconfirmed; boot halted\n");
            if (core == 3) uart_writeText("[ERR] Core 3 startup unconfirmed; boot halted\n");
            for (;;) __asm__ volatile("wfe");
        }
    }
    env_Init(480, 800);
    if (!mmu_is_enabled() || !irq_init_core())
        mm_halt("[ERR] GIC timer interrupt unavailable; boot halted\n");
    if (!parallel_init() || !parallel_self_test())
        parallel_halt("[ERR] Four-core parallel initialization failed; boot halted\n");
    uart_writeText("[OK] Four-core parallel self-test passed\n");
    pi4_drivers_start();
    if (task_init() != TASK_OK || !task_self_test())
        mm_halt("[ERR] Cooperative task self-test failed; boot halted\n");
    uart_writeText("[OK] Cooperative task self-test passed\n");
    if (!task_multicore_self_test())
        mm_halt("[ERR] Four-core task scheduling self-test failed; boot halted\n");
    uart_writeText("[OK] Tasks executed concurrently on cores 0, 1, 2 and 3\n");
    /* Without working ticks a looping process would keep its core forever. */
    if (!task_preemption_self_test())
        mm_halt("[ERR] Timer preemption self-test failed; boot halted\n");
    uart_writeText("[OK] Timer ticks preempted kernel tasks on cores 0, 1, 2 and 3\n");

#if VANTAGE_STORAGE && SD_BASE_CLOCK_HZ != 0 && STORAGE_PARTITION >= 0
    /* The board handoff and the provisioned partition must be confirmed. */
    int storage_result = storage_start(SD_BASE_CLOCK_HZ, STORAGE_PARTITION);
#if VANTAGE_STORAGE_VALIDATION
    if (storage_result < 0) mm_halt("[ERR] Persistent storage mount failed; validation boot halted\n");
#else
    if (storage_result < 0) uart_writeText("[WARN] Persistent storage mount failed; files unavailable\n");
#endif
    if (storage_result == STORE_MOUNT_RECOVERED)
        uart_writeText("[WARN] Storage recovered one valid snapshot; inspect card and validation logs\n");
#if VANTAGE_STORAGE_VALIDATION
    uart_writeText("[OK] Persistent storage mounted in hardware-validation image\n");
    int probe = storage_reboot_probe();
    if (probe < 0) mm_halt("[ERR] Storage reboot probe failed; validation boot halted\n");
    if (probe) uart_writeText("[TEST] Stored reboot probe matched; retain separate cold-boot logs\n");
    else uart_writeText("[TEST] Storage reboot probe written; power-cycle this validation image to check persistence\n");
#else
    if (storage_result >= 0) uart_writeText("[OK] Persistent storage mounted\n");
#endif
#elif VANTAGE_STORAGE
    uart_writeText("[INFO] SD storage skipped: confirm SD_BASE_CLOCK_HZ and STORAGE_PARTITION (0..3)\n");
#else
    uart_writeText("[INFO] SD storage disabled at build time (STORAGE=0)\n");
#endif

    uart_writeText("\n[OK] Vantage booted!...\n");

    size_t bin_len = 0;
    if (read_desktop_bin(DESKTOP_BIN_PATH, desktop_raw, sizeof(desktop_raw), &bin_len) != 0) {
        mm_halt("[ERR] Failed to read /ram/bin\n");
    }
    
    uart_writeText("[DEBUG] Creating desktop process...\n");
    ProcessId app = process_create(desktop_raw, bin_len, TASK_CORE0);
    if (!app) {
        mm_halt("[ERR] process_create rejected /ram/bin\n");
    }

    int run_res = task_run_with_service(event_service, EVENT_SERVICE_US);
    if (run_res != TASK_OK || process_reap(app, NULL) != TASK_OK) {
        mm_halt("[ERR] Desktop scheduling/reap failed\n");
    }
    uart_writeText("[INFO] Desktop process exited\n");

    for (;;) __asm__ volatile("wfe");
}
