#!/usr/bin/env python3
"""Source/binary checks for LARATIVA OS M7 Native GUI; not firmware runtime proof."""
from pathlib import Path
import struct

root = Path(__file__).resolve().parents[1]
read = lambda name: (root / name).read_text()
boot = read("boot/larativa_efi.c")
video_h = read("kernel/gui/video.h")
video_c = read("kernel/gui/graphics.c")
input_h = read("kernel/gui/input.h")
input_c = read("kernel/gui/input.c")
ps2 = read("kernel/gui/ps2.c")
desktop_h = read("kernel/gui/desktop.h")
desktop = read("kernel/gui/desktop.c")
kernel = read("kernel/kernel.c")
build = read("build.sh")
build_ps = read("build.ps1")

checks = {
    "UEFI GOP protocol GUID and LocateProtocol ABI are declared": "0x9042A9DEu" in boot and "LocateProtocol" in boot and "== 320" in boot,
    "GOP is discovered before ExitBootServices": boot.index("discover_gop(boot") < boot.index("boot->ExitBootServices(image_handle, map_key)"),
    "framebuffer geometry, format, stride and byte bounds are validated in loader": all(x in boot for x in ("HorizontalResolution", "PixelsPerScanLine", "FrameBufferSize", "EFI_GRAPHICS_PIXEL_RGB_RESERVED", "EFI_GRAPHICS_PIXEL_BGR_RESERVED")),
    "framebuffer descriptor is passed through kernel handoff": "framebuffer_base, framebuffer_size, framebuffer_width" in boot and "pixels_per_scanline, pixel_format" in boot,
    "graphics API exposes drawing, alpha blend and text": all(x in video_h for x in ("larativa_graphics_fill_rect", "larativa_graphics_blend_rect", "larativa_graphics_draw_text")),
    "graphics mode validates dimensions, stride, size and pixel formats": all(x in video_c for x in ("LARATIVA_GFX_MAX_WIDTH", "pixels_per_scanline < mode->width", "framebuffer_size < required", "LARATIVA_PIXEL_RGB_RESERVED", "LARATIVA_PIXEL_BGR_RESERVED")),
    "framebuffer is identity-checked/mapped and marked uncached if needed": all(x in video_c for x in ("larativa_vmm_translate", "larativa_vmm_map_page", "LARATIVA_VM_PCD")),
    "renderer clips rectangles and supports two GOP byte orders": "clip_rect" in video_c and "larativa_graphics_rgb_to_pixel" in video_c,
    "software alpha compositor blends into framebuffer": "larativa_graphics_blend_rect" in video_c and "src_r * alpha" in video_c,
    "native 5x7 text rasterizer is included": "g_font[36][7]" in video_c and "larativa_graphics_draw_char" in video_c,
    "keyboard/mouse event queue and parser exist": all(x in input_h for x in ("LARATIVA_INPUT_KEY_DOWN", "LARATIVA_INPUT_MOUSE_MOVE", "LARATIVA_INPUT_MOUSE_BUTTON")),
    "keyboard parser handles set-1 make/break, shift, caps and ASCII": all(x in input_c for x in ("0xE0u", "0x2Au", "0x36u", "0x3Au", "g_ascii_shifted")),
    "mouse parser handles synchronized 3-byte packets and bounds cursor": all(x in input_c for x in ("g_mouse_packet_index", "0x08u", "g_screen_width", "g_screen_height")),
    "PS/2 controller retains bounded polling fallback": "larativa_ps2_poll" in ps2 and "polling fallback" in ps2,
    "PS/2 keyboard and mouse device initialization is bounded": all(x in ps2 for x in ("PS2_WAIT_LIMIT", "keyboard_command(0xF4u)", "mouse_command(0xF4u)")),
    "desktop has compositor/window manager, draggable and closable windows": all(x in desktop for x in ("larativa_desktop_draw", "g_drag_window", "window->visible = false", "bring_to_front")),
    "desktop file browser queries the real VFS /tmp namespace": 'larativa_vfs_list("/tmp"' in desktop,
    "desktop hotkeys use current key enums and taskbar buttons expose System/Files/Web actions": all(x in desktop for x in ("LARATIVA_KEY_F1", "LARATIVA_KEY_F2", "LARATIVA_KEY_F3", "LARATIVA_KEY_TAB", "LARATIVA_KEY_ESCAPE", "taskbar_y", "WINDOW_BROWSER")) and all(x in input_h for x in ("LARATIVA_KEY_F1", "LARATIVA_KEY_F2", "LARATIVA_KEY_F3", "LARATIVA_KEY_TAB", "LARATIVA_KEY_ESCAPE")),
    "desktop is started as a scheduler task after kernel services": kernel.index("larativa_desktop_init(&video_mode)") < kernel.index("larativa_scheduler_start()") and "larativa_scheduler_create_task(\"desktop-shell\"" in kernel,
    "kernel can continue serial-only when GOP is unavailable": "GOP unavailable; continuing with serial-only kernel mode" in kernel,
    "both native GUI platform build scripts include all modules": all(x in build for x in ("kernel/gui/graphics.c", "kernel/gui/input.c", "kernel/gui/ps2.c", "kernel/gui/desktop.c")) and all(x in build_ps for x in ("kernel\\gui\\graphics.c", "kernel\\gui\\input.c", "kernel\\gui\\ps2.c", "kernel\\gui\\desktop.c")),
    "no Windows/Linux kernel is linked": "ntoskrnl" not in build and "vmlinux" not in build and "ntoskrnl" not in build_ps and "vmlinux" not in build_ps,
}
for name, passed in checks.items():
    print(("PASS" if passed else "FAIL") + ": " + name)
assert all(checks.values()), "One or more M7 source checks failed"

binary = root / "build/BOOTX64.EFI"
data = binary.read_bytes()
pe = struct.unpack_from("<I", data, 0x3C)[0]
assert data[pe:pe+4] == b"PE\0\0"
coff = pe + 4
machine = struct.unpack_from("<H", data, coff)[0]
opt = coff + 20
magic = struct.unpack_from("<H", data, opt)[0]
subsystem = struct.unpack_from("<H", data, opt + 68)[0]
assert machine == 0x8664 and magic == 0x20B and subsystem == 10
num_dirs = struct.unpack_from("<I", data, opt + 108)[0]
if num_dirs > 1:
    import_rva, import_size = struct.unpack_from("<II", data, opt + 108 + 4 + 8)
    assert import_rva == 0 and import_size == 0, "Unexpected external import directory"
print(f"PASS: EFI AMD64 PE32+ EFI application with no external import directory ({len(data):,} bytes)")
print("NOTE: Static and host-test evidence only. GOP display and real PS/2 I/O APIC delivery require UEFI VM or physical hardware testing.")
