#include "video.h"
#include "../mm/memory.h"
#include "../include/larativa_kernel.h"

#define LARATIVA_GFX_MAX_WIDTH 8192u
#define LARATIVA_GFX_MAX_HEIGHT 4320u
#define LARATIVA_GFX_MAX_BYTES (256ULL * 1024ULL * 1024ULL)
#define PAGE_PRESENT_WRITE (1ULL << 1)

static volatile uint32_t *g_framebuffer;
static larativa_video_mode_t g_mode;
static bool g_ready;

static bool checked_required_bytes(const larativa_video_mode_t *mode, uint64_t *out_bytes) {
    if (!mode || !out_bytes || mode->framebuffer_base == 0 || mode->width < 320u ||
        mode->height < 200u || mode->width > LARATIVA_GFX_MAX_WIDTH ||
        mode->height > LARATIVA_GFX_MAX_HEIGHT ||
        mode->pixels_per_scanline < mode->width ||
        (mode->pixel_format != LARATIVA_PIXEL_RGB_RESERVED &&
         mode->pixel_format != LARATIVA_PIXEL_BGR_RESERVED)) return false;
    if ((uint64_t)mode->pixels_per_scanline > UINT64_MAX / 4ULL) return false;
    uint64_t row_bytes = (uint64_t)mode->pixels_per_scanline * 4ULL;
    if ((uint64_t)mode->height > UINT64_MAX / row_bytes) return false;
    uint64_t required = row_bytes * mode->height;
    if (required == 0 || required > LARATIVA_GFX_MAX_BYTES ||
        mode->framebuffer_size < required || mode->framebuffer_base > UINT64_MAX - required) return false;
    *out_bytes = required;
    return true;
}

bool larativa_graphics_init(const larativa_video_mode_t *mode) {
    uint64_t required = 0;
    g_ready = false;
    g_framebuffer = NULL;
    if (!checked_required_bytes(mode, &required)) return false;
    (void)required;
    g_mode = *mode;
    g_framebuffer = (volatile uint32_t *)(uintptr_t)mode->framebuffer_base;
    g_ready = true;
    return true;
}

bool larativa_graphics_map_framebuffer(void) {
    if (!g_ready) return false;
    uint64_t required = 0;
    if (!checked_required_bytes(&g_mode, &required)) return false;
    uint64_t first = g_mode.framebuffer_base & ~(LARATIVA_PAGE_SIZE - 1ULL);
    uint64_t end = g_mode.framebuffer_base + required;
    if (end > UINT64_MAX - (LARATIVA_PAGE_SIZE - 1ULL)) return false;
    uint64_t aligned_end = (end + LARATIVA_PAGE_SIZE - 1ULL) & ~(LARATIVA_PAGE_SIZE - 1ULL);
    uint64_t page_count = (aligned_end - first) / LARATIVA_PAGE_SIZE;
    uint32_t flags = LARATIVA_VM_WRITE | LARATIVA_VM_PCD;
    if (!larativa_vmm_nx_available()) flags |= LARATIVA_VM_EXEC;

    for (uint64_t i = 0; i < page_count; ++i) {
        uint64_t page = first + i * LARATIVA_PAGE_SIZE;
        uint64_t physical = 0;
        uint64_t effective = 0;
        if (larativa_vmm_translate(page, &physical, &effective)) {
            if (physical != page) {
                larativa_serial_write("[GFX] Framebuffer virtual address is not identity-mapped.\n");
                return false;
            }
            if (!(effective & PAGE_PRESENT_WRITE) && !larativa_vmm_protect_page(page, flags)) {
                larativa_serial_write("[GFX] Could not enable framebuffer writes.\n");
                return false;
            }
        } else if (!larativa_vmm_map_page(page, page, flags)) {
            larativa_serial_write("[GFX] Could not map framebuffer MMIO page.\n");
            return false;
        }
    }
    return true;
}

bool larativa_graphics_is_ready(void) { return g_ready; }
uint32_t larativa_graphics_width(void) { return g_ready ? g_mode.width : 0u; }
uint32_t larativa_graphics_height(void) { return g_ready ? g_mode.height : 0u; }
uint32_t larativa_graphics_pixel_format(void) { return g_ready ? g_mode.pixel_format : 0xFFFFFFFFu; }

uint32_t larativa_graphics_rgb_to_pixel(uint32_t rgb) {
    uint32_t r = (rgb >> 16) & 0xFFu;
    uint32_t g = (rgb >> 8) & 0xFFu;
    uint32_t b = rgb & 0xFFu;
    if (g_mode.pixel_format == LARATIVA_PIXEL_RGB_RESERVED)
        return r | (g << 8) | (b << 16);
    return b | (g << 8) | (r << 16);
}

static bool clip_rect(int32_t *x, int32_t *y, int32_t *width, int32_t *height) {
    if (!g_ready || !x || !y || !width || !height || *width <= 0 || *height <= 0) return false;
    int64_t left = *x, top = *y, right = left + *width, bottom = top + *height;
    if (right <= 0 || bottom <= 0 || left >= g_mode.width || top >= g_mode.height) return false;
    if (left < 0) left = 0;
    if (top < 0) top = 0;
    if (right > g_mode.width) right = g_mode.width;
    if (bottom > g_mode.height) bottom = g_mode.height;
    *x = (int32_t)left; *y = (int32_t)top;
    *width = (int32_t)(right - left); *height = (int32_t)(bottom - top);
    return *width > 0 && *height > 0;
}

void larativa_graphics_clear(uint32_t rgb) {
    if (!g_ready) return;
    uint32_t pixel = larativa_graphics_rgb_to_pixel(rgb);
    for (uint32_t y = 0; y < g_mode.height; ++y) {
        volatile uint32_t *row = g_framebuffer + (uint64_t)y * g_mode.pixels_per_scanline;
        for (uint32_t x = 0; x < g_mode.width; ++x) row[x] = pixel;
    }
}

void larativa_graphics_fill_rect(int32_t x, int32_t y, int32_t width, int32_t height, uint32_t rgb) {
    if (!clip_rect(&x, &y, &width, &height)) return;
    uint32_t pixel = larativa_graphics_rgb_to_pixel(rgb);
    for (int32_t row_index = 0; row_index < height; ++row_index) {
        volatile uint32_t *row = g_framebuffer + (uint64_t)(y + row_index) * g_mode.pixels_per_scanline + (uint32_t)x;
        for (int32_t column = 0; column < width; ++column) row[column] = pixel;
    }
}

void larativa_graphics_blend_rect(int32_t x, int32_t y, int32_t width, int32_t height,
                                  uint32_t rgb, uint8_t alpha) {
    if (alpha == 255u) { larativa_graphics_fill_rect(x, y, width, height, rgb); return; }
    if (!clip_rect(&x, &y, &width, &height) || alpha == 0u) return;
    uint32_t src_r = (rgb >> 16) & 0xFFu, src_g = (rgb >> 8) & 0xFFu, src_b = rgb & 0xFFu;
    for (int32_t row_index = 0; row_index < height; ++row_index) {
        volatile uint32_t *row = g_framebuffer + (uint64_t)(y + row_index) * g_mode.pixels_per_scanline + (uint32_t)x;
        for (int32_t column = 0; column < width; ++column) {
            uint32_t old = row[column];
            uint32_t dst_r, dst_g, dst_b;
            if (g_mode.pixel_format == LARATIVA_PIXEL_RGB_RESERVED) {
                dst_r = old & 0xFFu; dst_g = (old >> 8) & 0xFFu; dst_b = (old >> 16) & 0xFFu;
            } else {
                dst_b = old & 0xFFu; dst_g = (old >> 8) & 0xFFu; dst_r = (old >> 16) & 0xFFu;
            }
            uint32_t inv = 255u - alpha;
            uint32_t r = (src_r * alpha + dst_r * inv + 127u) / 255u;
            uint32_t g = (src_g * alpha + dst_g * inv + 127u) / 255u;
            uint32_t b = (src_b * alpha + dst_b * inv + 127u) / 255u;
            uint32_t mixed = (r << 16) | (g << 8) | b;
            row[column] = larativa_graphics_rgb_to_pixel(mixed);
        }
    }
}

void larativa_graphics_hline(int32_t x, int32_t y, int32_t width, uint32_t rgb) {
    larativa_graphics_fill_rect(x, y, width, 1, rgb);
}

void larativa_graphics_vline(int32_t x, int32_t y, int32_t height, uint32_t rgb) {
    larativa_graphics_fill_rect(x, y, 1, height, rgb);
}

static const uint8_t g_font[36][7] = {
    {14,17,17,31,17,17,17}, {30,17,17,30,17,17,30}, {14,17,16,16,16,17,14},
    {30,17,17,17,17,17,30}, {31,16,16,30,16,16,31}, {31,16,16,30,16,16,16},
    {14,17,16,23,17,17,15}, {17,17,17,31,17,17,17}, {14,4,4,4,4,4,14},
    {7,2,2,2,18,18,12}, {17,18,20,24,20,18,17}, {16,16,16,16,16,16,31},
    {17,27,21,21,17,17,17}, {17,25,21,19,17,17,17}, {14,17,17,17,17,17,14},
    {30,17,17,30,16,16,16}, {14,17,17,17,21,18,13}, {30,17,17,30,20,18,17},
    {15,16,16,14,1,1,30}, {31,4,4,4,4,4,4}, {17,17,17,17,17,17,14},
    {17,17,17,17,17,10,4}, {17,17,17,21,21,21,10}, {17,17,10,4,10,17,17},
    {17,17,10,4,4,4,4}, {31,1,2,4,8,16,31},
    {14,17,19,21,25,17,14}, {4,12,4,4,4,4,14}, {14,17,1,2,4,8,31},
    {30,1,1,14,1,1,30}, {2,6,10,18,31,2,2}, {31,16,16,30,1,1,30},
    {14,16,16,30,17,17,14}, {31,1,2,4,8,8,8}, {14,17,17,14,17,17,14},
    {14,17,17,15,1,1,14}
};

static uint8_t glyph_row(char ch, uint32_t row) {
    if (row >= 7u) return 0;
    if (ch >= 'a' && ch <= 'z') ch = (char)(ch - 'a' + 'A');
    if (ch >= 'A' && ch <= 'Z') return g_font[(uint32_t)(ch - 'A')][row];
    if (ch >= '0' && ch <= '9') return g_font[26u + (uint32_t)(ch - '0')][row];
    switch (ch) {
        case ' ': return 0;
        case '-': return row == 3u ? 14u : 0u;
        case '_': return row == 6u ? 31u : 0u;
        case '.': return row == 6u ? 4u : 0u;
        case ':': return (row == 2u || row == 5u) ? 4u : 0u;
        case '/': { static const uint8_t slash[7] = {1u, 1u, 2u, 4u, 8u, 16u, 16u}; return slash[row]; }
        case '+': return (row == 3u) ? 31u : ((row >= 1u && row <= 5u) ? 4u : 0u);
        case '!': return (row <= 4u) ? 4u : (row == 6u ? 4u : 0u);
        case '?': { static const uint8_t q[7] = {14,17,1,2,4,0,4}; return q[row]; }
        case '[': return (row == 0u || row == 6u) ? 14u : 8u;
        case ']': return (row == 0u || row == 6u) ? 14u : 2u;
        case '<': return (row == 0u || row == 6u) ? 2u : (row == 1u || row == 5u ? 4u : 8u);
        case '>': return (row == 0u || row == 6u) ? 8u : (row == 1u || row == 5u ? 4u : 2u);
        case '#': return (row == 1u || row == 2u || row == 4u || row == 5u) ? 31u : 10u;
        case '|': return 4u;
        case '=': return (row == 2u || row == 4u) ? 31u : 0u;
        case '*': return (row == 2u || row == 3u || row == 4u) ? 10u : (row == 3u ? 31u : 0u);
        default: return 0;
    }
}

void larativa_graphics_draw_char(int32_t x, int32_t y, char ch, uint32_t rgb, uint32_t scale) {
    if (!g_ready) return;
    if (scale == 0 || scale > 4u) scale = 1u;
    for (uint32_t row = 0; row < 7u; ++row) {
        uint8_t bits = glyph_row(ch, row);
        for (uint32_t col = 0; col < 5u; ++col) {
            if (bits & (1u << (4u - col)))
                larativa_graphics_fill_rect(x + (int32_t)(col * scale), y + (int32_t)(row * scale),
                                            (int32_t)scale, (int32_t)scale, rgb);
        }
    }
}

void larativa_graphics_draw_text(int32_t x, int32_t y, const char *text,
                                 uint32_t rgb, uint32_t scale) {
    if (!text) return;
    if (scale == 0 || scale > 4u) scale = 1u;
    int32_t cursor = x;
    for (uint32_t i = 0; text[i] != '\0' && i < 512u; ++i) {
        if (text[i] == '\n') { y += (int32_t)(9u * scale); cursor = x; continue; }
        larativa_graphics_draw_char(cursor, y, text[i], rgb, scale);
        cursor += (int32_t)(6u * scale);
    }
}
