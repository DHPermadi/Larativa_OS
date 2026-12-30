#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include "../kernel/gui/video.h"

bool larativa_vmm_nx_available(void) { return true; }
bool larativa_vmm_translate(uint64_t va, uint64_t *pa, uint64_t *flags) {
    (void)va; (void)pa; (void)flags; return false;
}
bool larativa_vmm_protect_page(uint64_t va, uint32_t flags) {
    (void)va; (void)flags; return false;
}
bool larativa_vmm_map_page(uint64_t va, uint64_t pa, uint32_t flags) {
    (void)va; (void)pa; (void)flags; return false;
}
void larativa_serial_write(const char *text) { (void)text; }

int main(void) {
    static uint32_t pixels[320u * 200u];
    larativa_video_mode_t mode = {
        (uint64_t)(uintptr_t)pixels, sizeof(pixels), 320u, 200u, 320u,
        LARATIVA_PIXEL_RGB_RESERVED
    };
    assert(larativa_graphics_init(&mode));
    assert(larativa_graphics_is_ready());
    assert(larativa_graphics_width() == 320u && larativa_graphics_height() == 200u);
    assert(larativa_graphics_rgb_to_pixel(0x00112233u) == 0x00332211u);

    larativa_graphics_clear(0x000000u);
    larativa_graphics_fill_rect(-2, -2, 4, 4, 0xFF0000u);
    assert(pixels[0] == 0x000000FFu);
    assert(pixels[1] == 0x000000FFu);
    assert(pixels[320u] == 0x000000FFu);
    assert(pixels[321u] == 0x000000FFu);
    assert(pixels[2] == 0u && pixels[2u * 320u] == 0u);

    larativa_graphics_clear(0x000000u);
    larativa_graphics_blend_rect(10, 10, 1, 1, 0x0000FFu, 128u);
    assert(pixels[10u * 320u + 10u] == 0x00800000u);
    larativa_graphics_draw_text(20, 20, "LARATIVA M7", 0xFFFFFFu, 1u);
    uint32_t nonzero = 0;
    for (uint32_t i = 0; i < 320u * 200u; ++i) if (pixels[i] != 0u) ++nonzero;
    assert(nonzero > 10u);

    larativa_graphics_clear(0x000000u);
    larativa_graphics_draw_char(40, 40, '/', 0xFFFFFFu, 1u);
    const uint8_t slash_columns[7] = {4u, 4u, 3u, 2u, 1u, 0u, 0u};
    for (uint32_t row = 0; row < 7u; ++row) {
        for (uint32_t col = 0; col < 5u; ++col) {
            uint32_t pixel = pixels[(40u + row) * 320u + 40u + col];
            assert((pixel != 0u) == (col == slash_columns[row]));
        }
    }

    mode.pixel_format = LARATIVA_PIXEL_BGR_RESERVED;
    assert(larativa_graphics_init(&mode));
    assert(larativa_graphics_rgb_to_pixel(0x00112233u) == 0x00112233u);

    mode.pixels_per_scanline = 319u;
    assert(!larativa_graphics_init(&mode));
    mode.pixels_per_scanline = 320u;
    mode.framebuffer_size = 100u;
    assert(!larativa_graphics_init(&mode));
    puts("PASS: graphics mode validation, pixel formats, clipping, alpha blend, and text rasterization");
    return 0;
}
