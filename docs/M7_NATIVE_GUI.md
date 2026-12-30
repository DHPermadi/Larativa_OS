# M7 — Native GUI & Desktop

## Scope

M7 adds a UEFI GOP handoff, framebuffer validation/mapping, software graphics renderer, basic alpha compositor, two-window desktop shell, and PS/2 polling input.

## UEFI GOP handoff

The EFI loader locates `EFI_GRAPHICS_OUTPUT_PROTOCOL` through `LocateProtocol` before `ExitBootServices`. The mode descriptor is copied into kernel entry arguments: framebuffer base/size, horizontal/vertical resolution, pixels per scan line, and GOP pixel format. The loader does not call GOP after `ExitBootServices`.

The loader accepts only GOP pixel formats 0 (RGB reserved) and 1 (BGR reserved). It checks dimensions, stride, required byte size, and framebuffer range overflow. Unsupported bitmask and BLT-only modes fall back to serial-only kernel mode.

## Graphics engine

`kernel/gui/graphics.c` provides:

- framebuffer descriptor validation;
- identity-map check and page mapping for the framebuffer range;
- PCD marking for newly mapped pages and pages requiring write access;
- RGB/BGR pixel conversion;
- full-screen clear, clipped fill, horizontal/vertical lines;
- software source-over alpha blend;
- built-in 5x7 bitmap text.

The framebuffer path is direct software rendering. M7 does not provide GPU acceleration, double buffering, vsync, hardware cursor, arbitrary GOP bitmasks, or color management. It still depends on the current firmware page-table identity-map model; the dedicated physical direct map is not yet implemented.

## Desktop/window manager

`kernel/gui/desktop.c` draws a dark desktop with top bar, taskbar, pointer and two native windows: System Overview and File Browser. Windows have z-order/focus, title-bar drag, close controls, and taskbar launch. F1 opens System Overview, F2 opens File Browser, Tab switches focus, and Esc closes the focused window. File Browser queries `larativa_vfs_list("/tmp", ...)`, so shown entries are sourced from current tmpfs rather than hardcoded demo entries.

The desktop runs as a scheduler task after M6 services are initialized and waits for the periodic interrupt between polling passes instead of spinning continuously. It is still kernel ring 0 and shares the kernel address space. This is not yet a user-mode desktop server or application runtime.

## Input

`kernel/gui/input.c` has a bounded event queue, set-1 keyboard parser, shift/caps handling, basic ASCII mapping, standard three-byte PS/2 mouse parser, relative cursor movement, three buttons, and edge events. `kernel/gui/ps2.c` initializes the i8042-compatible controller and polls the output buffer from the desktop task. Device initialization is bounded and the controller IRQ bits remain disabled.

M7 supports legacy PS/2 or firmware/VM PS/2 emulation only. USB HID/xHCI, I2C-HID, Bluetooth, touch input, mouse wheel/five-button extensions, and interrupt-driven input are deferred.

## Host tests

- `tests/test_graphics_host.c`: RGB/BGR packing, invalid geometry, framebuffer size validation, clipping, software alpha blending and text rasterization.
- `tests/test_input_host.c`: set-1 make codes, shift/caps behavior, three-byte mouse packets, signed movement, cursor clipping and button edges.

These tests exercise parser/renderer logic in a host process. They do not execute privileged PS/2 I/O, UEFI GOP, APIC scheduling, or real framebuffer MMIO.

## Runtime validation required

Before calling M7 hardware-ready, boot the EFI image under QEMU + OVMF with GOP enabled and PS/2 keyboard/mouse devices. Confirm visible desktop, serial logs, pointer movement, key handling, dragging, closing, taskbar activation, and no page faults. Then test a documented physical machine matrix. If the machine has no i8042/PS/2 emulation, desktop rendering may work while input stays unavailable.
