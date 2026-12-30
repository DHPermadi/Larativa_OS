#ifndef LARATIVA_GUI_VIDEO_H
#define LARATIVA_GUI_VIDEO_H

#include <stdbool.h>
#include <stdint.h>

typedef enum {
    LARATIVA_PIXEL_RGB_RESERVED = 0,
    LARATIVA_PIXEL_BGR_RESERVED = 1
} larativa_pixel_format_t;

typedef struct {
    uint64_t framebuffer_base;
    uint64_t framebuffer_size;
    uint32_t width;
    uint32_t height;
    uint32_t pixels_per_scanline;
    uint32_t pixel_format;
} larativa_video_mode_t;

bool larativa_graphics_init(const larativa_video_mode_t *mode);
bool larativa_graphics_map_framebuffer(void);
bool larativa_graphics_is_ready(void);
uint32_t larativa_graphics_width(void);
uint32_t larativa_graphics_height(void);
uint32_t larativa_graphics_pixel_format(void);
void larativa_graphics_clear(uint32_t rgb);
void larativa_graphics_fill_rect(int32_t x, int32_t y, int32_t width, int32_t height, uint32_t rgb);
void larativa_graphics_blend_rect(int32_t x, int32_t y, int32_t width, int32_t height,
                                  uint32_t rgb, uint8_t alpha);
void larativa_graphics_hline(int32_t x, int32_t y, int32_t width, uint32_t rgb);
void larativa_graphics_vline(int32_t x, int32_t y, int32_t height, uint32_t rgb);
void larativa_graphics_draw_text(int32_t x, int32_t y, const char *text,
                                 uint32_t rgb, uint32_t scale);
void larativa_graphics_draw_char(int32_t x, int32_t y, char ch,
                                 uint32_t rgb, uint32_t scale);
uint32_t larativa_graphics_rgb_to_pixel(uint32_t rgb);

#endif
