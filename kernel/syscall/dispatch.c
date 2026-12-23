#include "vantage/abi/graphics.h"
#include <vantage/abi/syscall.h>
#include <vantage/abi/bluetooth.h>
#include <vantage/abi/console.h>
#include <vantage/abi/net.h>
#include <vantage/kernel/syscall.h>
#include <vantage/kernel/canvas.h>
#include <vantage/kernel/platform.h>
#include <vantage/kernel/files.h>
#include <vantage/kernel/events.h>
#include <vantage/kernel/net.h>
#include <vantage/kernel/user_access.h>
#include <vantage/kernel/usb_media.h>

#ifndef VANTAGE_SIM
#include <vantage/platform/pi4/io.h>
#include <vantage/platform/pi4/drivers.h>
#include <vantage/kernel/memory.h>
#include <vantage/kernel/process.h>
#endif

/* Payloads are copied between the calling process and the kernel stack; no
 * service ever receives a user pointer. Alignment is part of the ABI. */
static uint32_t fetch(void* payload, uint64_t address, size_t size, unsigned int alignment) {
    return !(address % alignment) && user_copy_in(payload, (uintptr_t)address, size);
}

static uint32_t writable(uint64_t address, size_t size, unsigned int alignment) {
    return !(address % alignment) && user_access_ok((uintptr_t)address, size, 1);
}

static int bluetooth_call(uint64_t id, uint64_t arg) {
    if (id == SYS_BT_STATUS) {
        BtStatus status = {0};
        if (!writable(arg, sizeof(status), sizeof(uint32_t))) return BT_PROTOCOL;
#if VANTAGE_BLUETOOTH && !defined(VANTAGE_SIM)
        pi4_bt_status(&status);
#endif
        return user_copy_out((uintptr_t)arg, &status, sizeof(status)) ? BT_OK : BT_PROTOCOL;
    }
    if (id == SYS_BT_SCAN_START) {
        if (arg) return BT_PROTOCOL;
#if VANTAGE_BLUETOOTH && !defined(VANTAGE_SIM)
        return pi4_bt_scan_start();
#else
        return BT_UNAVAILABLE;
#endif
    }
    BtDeviceCall request;
    if (!fetch(&request, arg, sizeof(request), sizeof(uint32_t)) ||
        !writable(arg, sizeof(request), sizeof(uint32_t)) ||
        request.reserved || request.index >= BT_DEVICE_LIMIT) return BT_PROTOCOL;
#if VANTAGE_BLUETOOTH && !defined(VANTAGE_SIM)
    int result = pi4_bt_device(request.index, &request.device);
    if (result == BT_OK && !user_copy_out((uintptr_t)arg, &request, sizeof(request))) return BT_PROTOCOL;
    return result;
#else
    return BT_UNAVAILABLE;
#endif
}

uint64_t handle_sys_call(uint64_t syscall_id, uint64_t arg0) {
#ifndef VANTAGE_SIM
    /* Scheduling syscalls are available on all cores. Existing device/file
     * services remain exclusive to boot or immutable core-0-pinned tasks. */
    if (syscall_id == SYS_TASK_ID) return task_current();
    if (syscall_id == SYS_TASK_YIELD) return task_yield();
    if (syscall_id == SYS_TASK_EXIT) {
        if (task_current()) task_exit((int)(uint32_t)arg0);
        return 0;
    }
    if (!task_services_allowed()) {
        if (syscall_id >= SYS_FILE_OPEN && syscall_id <= SYS_USB_FILES)
            return (uint64_t)(int64_t)FILE_UNAVAILABLE;
        if (syscall_id >= SYS_NET_STATUS && syscall_id <= SYS_NET_RANDOM)
            return (uint64_t)(int64_t)NET_UNAVAILABLE;
        if (syscall_id >= SYS_BT_STATUS && syscall_id <= SYS_BT_DEVICE)
            return (uint64_t)(int64_t)BT_UNAVAILABLE;
        if (syscall_id == SYS_EVENT_WAIT) return (uint64_t)(int64_t)-1;
        return 0;
    }
#endif
#ifdef VANTAGE_SIM
    const uint64_t owner = 1; /* One host app, without emulated task contexts. */
#else
    const uint64_t owner = process_current() ? process_current() : task_current();
#endif
    if (syscall_id >= SYS_FILE_OPEN && syscall_id <= SYS_FILE_DIRECTORY_LONG)
        return (uint64_t)handle_file_call(syscall_id, (uintptr_t)arg0, owner);
    if (syscall_id == SYS_USB_FILES) {
        UsbFileCall call;
        if (!fetch(&call, arg0, sizeof(call), 4) || !writable(arg0, sizeof(call), 4))
            return (uint64_t)(int64_t)FILE_BAD;
        int result = usb_media_call(owner, &call);
        if (!result && !user_copy_out((uintptr_t)arg0, &call, sizeof(call))) result = FILE_BAD;
        return (uint64_t)(int64_t)result;
    }
    if (syscall_id >= SYS_NET_STATUS && syscall_id <= SYS_NET_RANDOM)
        return (uint64_t)handle_net_call(syscall_id, (uintptr_t)arg0, owner);
    if (syscall_id >= SYS_BT_STATUS && syscall_id <= SYS_BT_DEVICE)
        return (uint64_t)(int64_t)bluetooth_call(syscall_id, arg0);
    if (syscall_id == SYS_EVENT_WAIT)
        return (uint64_t)(int64_t)event_wait((uint32_t)arg0, (uint32_t)(arg0 >> 32));
    if (syscall_id == SYS_TOUCH_READ || syscall_id == SYS_TOUCH_CONTACT_READ) {
        TouchContact contact = {0};
        const void* payload = &contact.event;
        size_t size = sizeof(contact.event);
        if (syscall_id == SYS_TOUCH_CONTACT_READ) {
            payload = &contact;
            size = sizeof(contact);
        }
        if (!writable(arg0, size, sizeof(uint32_t))) return 0;
        uint32_t result = event_read_touch(&contact);
        return user_copy_out((uintptr_t)arg0, payload, size) ? result : 0;
    }
    else if (syscall_id == SYS_CANVAS_SET_COLOR) {
        // Set Color (arg0 is the color value)
        canvas_set_color((uint32_t)arg0);
    }
    else if (syscall_id == SYS_CANVAS_CLEAR) {
        // Clear Canvas
        canvas_clear();
    }
    else if (syscall_id == SYS_CANVAS_FILL_CIRCLE) {
        // Fill Circle (arg0 is pointer to struct circle_args)
        struct circle_args args;
        if (!fetch(&args, arg0, sizeof(args), sizeof(uint32_t))) return 0;
        canvas_fill_circle(args.x, args.y, args.r);
    }
    else if (syscall_id == SYS_CANVAS_PRESENT) {
        // Present Canvas
        canvas_present();
#ifdef VANTAGE_SIM
        net_poll();
#else
        pi4_drivers_poll();
        task_yield();
#endif
    }
    else if (syscall_id == SYS_KEY_READ) {
        KeyEvent event;
        if (!writable(arg0, sizeof(event), sizeof(uint32_t))) return 0;
        uint32_t result = event_read_key(&event);
        return user_copy_out((uintptr_t)arg0, &event, sizeof(event)) ? result : 0;
    }
    else if (syscall_id == SYS_CANVAS_TEXT_ROW) {
        TextRow row;
        if (!fetch(&row, arg0, sizeof(row), sizeof(uint32_t))) return 0;
        return canvas_text_row(&row);
    }
    else if (syscall_id == SYS_CONSOLE_INFO) {
        ConsoleInfo info = {0};
        if (!writable(arg0, sizeof(info), sizeof(uint64_t))) return 0;
        info.columns = canvas_text_columns();
        info.rows = canvas_text_rows();
#ifdef VANTAGE_SIM
        info.memory_kind = CONSOLE_MEMORY_HOST;
        info.host_backbuffer_bytes = sim_backbuffer_bytes();
#else
        if (mm_stats(&info.memory)) info.memory_kind = CONSOLE_MEMORY_KERNEL;
#endif
        return user_copy_out((uintptr_t)arg0, &info, sizeof(info));
    }
    else if (syscall_id == SYS_FRAME_WAIT) {
        fb_wait_frame();
#ifdef VANTAGE_SIM
        net_poll();
#else
        pi4_drivers_poll();
        task_yield();
#endif
    }
    else if (syscall_id == SYS_CONSOLE_WRITE) {
        ConsoleWrite request;
        if (!fetch(&request, arg0, sizeof(request), sizeof(uint32_t))) return 0;
        if (request.length > CONSOLE_WRITE_MAX) return 0;
#ifndef VANTAGE_SIM
        uart_write_bytes(request.text, request.length);
#endif
        return request.length;
    }

    else if (syscall_id == SYS_CANVAS_BUTTON) {
        CanvasButton button;
        if (!fetch(&button, arg0, sizeof(button), sizeof(uint32_t))) return 0;
        return canvas_button(&button);
    }
    else if (syscall_id == SYS_TIME_US) return time_us();
    else if (syscall_id == SYS_CANVAS_FILL_RECT) {
        struct rect_args args;
        if (!fetch(&args, arg0, sizeof(args), sizeof(uint32_t))) return 0;
        canvas_fill_rect(args.x, args.y, args.w, args.h);
    }
    else if (syscall_id == SYS_CANVAS_FILL_ROUND_RECT) {
        struct rounded_rect_args args;
        if (!fetch(&args, arg0, sizeof(args), sizeof(uint32_t))) return 0;
        canvas_fill_rounded_rect(args.x, args.y, args.w, args.h, args.r);
    }
    else if (syscall_id == SYS_CANVAS_INIT) {
        struct canvas_init_args args;
        if (!fetch(&args, arg0, sizeof(args), sizeof(uint32_t))) return 0;
        canvas_init(args.w, args.h);
    }

    return 0;
}
