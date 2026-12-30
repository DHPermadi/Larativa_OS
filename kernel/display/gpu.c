#include "gpu.h"
#include "../bus/pci/pci.h"
#include "../include/larativa_kernel.h"

static larativa_gpu_stats_t g_gpu;

const char *larativa_gpu_vendor_name(uint16_t vendor_id) {
    switch (vendor_id) {
        case 0x8086u: return "INTEL";
        case 0x10DEu: return "NVIDIA";
        case 0x1002u: return "AMD";
        case 0x1234u: return "QEMU/VIRTUAL";
        case 0x1AF4u: return "VIRTIO";
        default: return "UNKNOWN";
    }
}

bool larativa_gpu_init(const larativa_video_mode_t *mode) {
    g_gpu = (larativa_gpu_stats_t){0};
    for (uint32_t i = 0; i < larativa_pci_device_count(); ++i) {
        const larativa_pci_device_t *d = larativa_pci_get_device(i);
        if (!d || d->class_code != 0x03u) continue;
        if (g_gpu.display_controllers == 0u) {
            g_gpu.primary_vendor = d->vendor_id;
            g_gpu.primary_device = d->device_id;
        }
        ++g_gpu.display_controllers;
    }
    g_gpu.gop_framebuffer_available = mode && mode->framebuffer_base &&
        mode->framebuffer_size && mode->width && mode->height;
    g_gpu.software_renderer_ready = g_gpu.gop_framebuffer_available;
    g_gpu.hardware_acceleration_ready = false;
    larativa_serial_write("[GPU] Display controllers discovered: "); larativa_serial_write_u64(g_gpu.display_controllers);
    if (g_gpu.display_controllers) {
        larativa_serial_write("; primary: "); larativa_serial_write(larativa_gpu_vendor_name(g_gpu.primary_vendor));
        larativa_serial_write(" (vendor 0x"); larativa_serial_write_hex64(g_gpu.primary_vendor);
        larativa_serial_write(", device 0x"); larativa_serial_write_hex64(g_gpu.primary_device); larativa_serial_write(").\n");
    } else larativa_serial_write("; none reported by PCI.\n");
    larativa_serial_write("[GPU] GOP software framebuffer path: ");
    larativa_serial_write(g_gpu.software_renderer_ready ? "ready\n" : "unavailable\n");
    larativa_serial_write("[GPU] Vendor GPU command submission/3D acceleration: not implemented in M8.\n");
    return true;
}

void larativa_gpu_get_stats(larativa_gpu_stats_t *out_stats) {
    if (out_stats) *out_stats = g_gpu;
}
