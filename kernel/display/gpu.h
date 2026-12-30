#ifndef LARATIVA_GPU_H
#define LARATIVA_GPU_H
#include <stdbool.h>
#include <stdint.h>
#include "../gui/video.h"
typedef struct {
    uint32_t display_controllers;
    uint16_t primary_vendor;
    uint16_t primary_device;
    bool gop_framebuffer_available;
    bool software_renderer_ready;
    bool hardware_acceleration_ready;
} larativa_gpu_stats_t;
bool larativa_gpu_init(const larativa_video_mode_t *mode);
void larativa_gpu_get_stats(larativa_gpu_stats_t *out_stats);
const char *larativa_gpu_vendor_name(uint16_t vendor_id);
#endif
