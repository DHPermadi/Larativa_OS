#include "desktop.h"
#include "input.h"
#include "../sched/scheduler.h"
#include "../arch/x86_64/cpu.h"
#include "../include/larativa_kernel.h"
#include "../mm/memory.h"
#include "../fs/vfs.h"
#include "../fs/fs_types.h"
#include "../sched/scheduler.h"
#include "../arch/x86_64/cpu.h"
#include "../arch/x86_64/cpu.h"
#include "../browser/browser.h"
#include "../services/service.h"

#define COLOR_BG_TOP       0x10182Au
#define COLOR_BG_BOTTOM    0x182B45u
#define COLOR_PANEL        0x152238u
#define COLOR_PANEL_DARK   0x101A2Bu
#define COLOR_PANEL_EDGE   0x334761u
#define COLOR_TITLE        0x233750u
#define COLOR_ACCENT       0x58D6C4u
#define COLOR_ACCENT_BLUE  0x6EA8FEu
#define COLOR_TEXT         0xE8F0FAu
#define COLOR_MUTED        0x9AAEC4u
#define COLOR_GOOD         0x61D6A6u
#define COLOR_WARNING      0xF2C879u
#define COLOR_CLOSE        0xE87979u
#define WINDOW_COUNT 3u
#define WINDOW_SYSTEM 0u
#define WINDOW_FILES 1u
#define WINDOW_BROWSER 2u

typedef struct {
    int32_t x, y, width, height;
    const char *title;
    bool visible;
    uint8_t kind;
} desktop_window_t;

static desktop_window_t g_windows[WINDOW_COUNT];
static uint8_t g_z_order[WINDOW_COUNT] = {WINDOW_SYSTEM, WINDOW_FILES, WINDOW_BROWSER};
static int32_t g_screen_width;
static int32_t g_screen_height;
static int32_t g_cursor_x;
static int32_t g_cursor_y;
static int32_t g_drag_offset_x;
static int32_t g_drag_offset_y;
static int32_t g_drag_window = -1;
static int32_t g_focused_window = WINDOW_FILES;
static bool g_dirty;
static bool g_desktop_ready;
static uint32_t g_desktop_task_id = UINT32_MAX;

static int32_t min_i32(int32_t a, int32_t b) { return a < b ? a : b; }
static int32_t max_i32(int32_t a, int32_t b) { return a > b ? a : b; }

static void draw_u64(int32_t x, int32_t y, uint64_t value, uint32_t color) {
    char buffer[24];
    uint32_t length = 0;
    do { buffer[length++] = (char)('0' + (value % 10ULL)); value /= 10ULL; } while (value && length < 23u);
    for (uint32_t i = 0; i < length / 2u; ++i) {
        char tmp = buffer[i]; buffer[i] = buffer[length - i - 1u]; buffer[length - i - 1u] = tmp;
    }
    buffer[length] = '\0';
    larativa_graphics_draw_text(x, y, buffer, color, 1u);
}

static void draw_status_dot(int32_t x, int32_t y, uint32_t color) {
    larativa_graphics_fill_rect(x, y, 7, 7, color);
    larativa_graphics_fill_rect(x + 2, y - 2, 3, 11, color);
}

static void bring_to_front(uint8_t index) {
    if (index >= WINDOW_COUNT) return;
    for (uint32_t i = 0; i < WINDOW_COUNT; ++i) {
        if (g_z_order[i] == index) {
            for (uint32_t j = i; j + 1u < WINDOW_COUNT; ++j) g_z_order[j] = g_z_order[j + 1u];
            g_z_order[WINDOW_COUNT - 1u] = index;
            break;
        }
    }
    g_focused_window = index;
    g_dirty = true;
}

static void layout_windows(void) {
    int32_t usable_height = max_i32(120, g_screen_height - 118);
    int32_t window_height = min_i32(258, usable_height);
    int32_t margin = 24;
    if (g_screen_width >= 760) {
        int32_t width = (g_screen_width - 3 * margin) / 2;
        g_windows[WINDOW_SYSTEM].x = margin;
        g_windows[WINDOW_SYSTEM].y = 66;
        g_windows[WINDOW_SYSTEM].width = width;
        g_windows[WINDOW_SYSTEM].height = window_height;
        g_windows[WINDOW_FILES].x = 2 * margin + width;
        g_windows[WINDOW_FILES].y = 88;
        g_windows[WINDOW_FILES].width = width;
        g_windows[WINDOW_FILES].height = window_height;
        g_windows[WINDOW_BROWSER].x = margin;
        g_windows[WINDOW_BROWSER].y = 54;
        g_windows[WINDOW_BROWSER].width = g_screen_width - 2 * margin;
        g_windows[WINDOW_BROWSER].height = max_i32(220, g_screen_height - 142);
    } else {
        int32_t width = max_i32(260, g_screen_width - 2 * margin);
        if (width > g_screen_width - 16) width = g_screen_width - 16;
        g_windows[WINDOW_SYSTEM].x = 8;
        g_windows[WINDOW_SYSTEM].y = 58;
        g_windows[WINDOW_SYSTEM].width = width;
        g_windows[WINDOW_SYSTEM].height = min_i32(190, window_height);
        g_windows[WINDOW_FILES].x = 8;
        g_windows[WINDOW_FILES].y = max_i32(175, g_screen_height / 2 - 15);
        g_windows[WINDOW_FILES].width = width;
        g_windows[WINDOW_FILES].height = min_i32(190, window_height);
        g_windows[WINDOW_BROWSER].x = 8;
        g_windows[WINDOW_BROWSER].y = 70;
        g_windows[WINDOW_BROWSER].width = width;
        g_windows[WINDOW_BROWSER].height = max_i32(180, g_screen_height - 132);
    }
}

static void draw_background(void) {
    for (int32_t y = 0; y < g_screen_height; ++y) {
        uint32_t t = (uint32_t)y * 255u / (uint32_t)max_i32(1, g_screen_height - 1);
        uint32_t tr = (COLOR_BG_TOP >> 16) & 0xFFu, tg = (COLOR_BG_TOP >> 8) & 0xFFu, tb = COLOR_BG_TOP & 0xFFu;
        uint32_t br = (COLOR_BG_BOTTOM >> 16) & 0xFFu, bg = (COLOR_BG_BOTTOM >> 8) & 0xFFu, bb = COLOR_BG_BOTTOM & 0xFFu;
        uint32_t r = (tr * (255u - t) + br * t) / 255u;
        uint32_t g = (tg * (255u - t) + bg * t) / 255u;
        uint32_t b = (tb * (255u - t) + bb * t) / 255u;
        larativa_graphics_hline(0, y, g_screen_width, (r << 16) | (g << 8) | b);
    }
    larativa_graphics_blend_rect(g_screen_width - 250, 60, 220, 220, 0x2B6B82u, 24u);
    larativa_graphics_blend_rect(30, g_screen_height - 240, 300, 170, 0x254A78u, 28u);
}

static const char *service_state_text(larativa_service_state_t state) {
    switch (state) {
        case LARATIVA_SERVICE_RUNNING: return "RUNNING";
        case LARATIVA_SERVICE_DEGRADED: return "DEGRADED";
        case LARATIVA_SERVICE_FAILED: return "FAILED";
        case LARATIVA_SERVICE_BLOCKED: return "BLOCKED";
        case LARATIVA_SERVICE_STARTING: return "STARTING";
        case LARATIVA_SERVICE_STOPPED: return "STOPPED";
        default: return "UNKNOWN";
    }
}

static uint32_t service_state_color(larativa_service_state_t state) {
    if (state == LARATIVA_SERVICE_RUNNING) return COLOR_GOOD;
    if (state == LARATIVA_SERVICE_DEGRADED || state == LARATIVA_SERVICE_STARTING ||
        state == LARATIVA_SERVICE_STOPPED) return COLOR_WARNING;
    return COLOR_CLOSE;
}

static bool services_degraded(void) {
    uint32_t count = larativa_services_count();
    if (count == 0u) return true;
    for (uint32_t i = 0; i < count; ++i) {
        if (larativa_service_state(i) != LARATIVA_SERVICE_RUNNING) return true;
    }
    return false;
}

static void draw_service_status_line(int32_t x, int32_t y, const char *label,
                                     larativa_service_id_t service_id) {
    larativa_service_state_t state = larativa_service_state((uint32_t)service_id);
    larativa_graphics_draw_text(x, y, label, COLOR_MUTED, 1u);
    larativa_graphics_draw_text(x + 88, y, service_state_text(state),
                                service_state_color(state), 1u);
}

static void draw_top_bar(void) {
    larativa_graphics_blend_rect(0, 0, g_screen_width, 42, COLOR_PANEL_DARK, 238u);
    larativa_graphics_fill_rect(18, 12, 18, 18, COLOR_ACCENT);
    larativa_graphics_fill_rect(22, 16, 10, 10, COLOR_PANEL_DARK);
    larativa_graphics_draw_text(46, 16, "LARATIVA OS", COLOR_TEXT, 1u);
    if (g_screen_width >= 640)
        larativa_graphics_draw_text(150, 16, "NATIVE DESKTOP M8", COLOR_MUTED, 1u);
    if (larativa_services_count() == 0u) {
        larativa_graphics_draw_text(g_screen_width - (g_screen_width >= 640 ? 136 : 48),
                                   16, g_screen_width >= 640 ? "STATUS UNKNOWN" : "UNKNOWN",
                                   COLOR_WARNING, 1u);
    } else if (services_degraded()) {
        larativa_graphics_draw_text(g_screen_width - (g_screen_width >= 640 ? 136 : 54),
                                   16, g_screen_width >= 640 ? "SYSTEM DEGRADED" : "DEGRADED",
                                   COLOR_WARNING, 1u);
    } else {
        larativa_graphics_draw_text(g_screen_width - (g_screen_width >= 640 ? 126 : 36),
                                   16, g_screen_width >= 640 ? "SYSTEM READY" : "READY",
                                   COLOR_GOOD, 1u);
    }
}

static void draw_taskbar(void) {
    int32_t y = g_screen_height - 48;
    larativa_graphics_blend_rect(0, y, g_screen_width, 48, COLOR_PANEL_DARK, 245u);
    larativa_graphics_hline(0, y, g_screen_width, COLOR_PANEL_EDGE);
    larativa_graphics_fill_rect(14, y + 9, 30, 30, COLOR_ACCENT);
    larativa_graphics_draw_text(24, y + 20, "L", COLOR_PANEL_DARK, 1u);
    larativa_graphics_fill_rect(56, y + 10, 84, 28, g_focused_window == WINDOW_SYSTEM ? 0x2A4662u : COLOR_PANEL);
    larativa_graphics_draw_text(65, y + 21, "SYSTEM", COLOR_TEXT, 1u);
    larativa_graphics_fill_rect(148, y + 10, 82, 28, g_focused_window == WINDOW_FILES ? 0x2A4662u : COLOR_PANEL);
    larativa_graphics_draw_text(159, y + 21, "FILES", COLOR_TEXT, 1u);
    larativa_graphics_fill_rect(238, y + 10, 82, 28, g_focused_window == WINDOW_BROWSER ? 0x2A4662u : COLOR_PANEL);
    larativa_graphics_draw_text(248, y + 21, "WEB", COLOR_TEXT, 1u);
    larativa_graphics_draw_text(g_screen_width - 144, y + 21, "M8 DESKTOP", COLOR_MUTED, 1u);
}

static void draw_window_frame(const desktop_window_t *window, bool focused) {
    if (!window || !window->visible) return;
    larativa_graphics_blend_rect(window->x + 5, window->y + 7, window->width, window->height, 0x000000u, 95u);
    larativa_graphics_fill_rect(window->x, window->y, window->width, window->height, COLOR_PANEL);
    larativa_graphics_fill_rect(window->x, window->y, window->width, 31, focused ? COLOR_TITLE : COLOR_PANEL_DARK);
    larativa_graphics_fill_rect(window->x, window->y, window->width, 1, focused ? COLOR_ACCENT : COLOR_PANEL_EDGE);
    larativa_graphics_draw_text(window->x + 14, window->y + 12, window->title, COLOR_TEXT, 1u);
    larativa_graphics_fill_rect(window->x + window->width - 22, window->y + 10, 10, 10, COLOR_CLOSE);
    larativa_graphics_fill_rect(window->x + 3, window->y + 31, window->width - 6, window->height - 34, COLOR_PANEL_DARK);
    larativa_graphics_hline(window->x, window->y + window->height - 1, window->width, COLOR_PANEL_EDGE);
    larativa_graphics_vline(window->x, window->y, window->height, COLOR_PANEL_EDGE);
    larativa_graphics_vline(window->x + window->width - 1, window->y, window->height, COLOR_PANEL_EDGE);
}

static void draw_system_content(const desktop_window_t *window) {
    int32_t x = window->x + 18;
    int32_t y = window->y + 48;
    larativa_input_stats_t input;
    larativa_memory_stats_t memory;
    larativa_input_get_stats(&input);
    larativa_phys_get_stats(&memory);
    larativa_graphics_draw_text(x, y, "KERNEL STATUS", COLOR_ACCENT, 1u); y += 20;
    draw_status_dot(x, y + 2, COLOR_GOOD);
    larativa_graphics_draw_text(x + 16, y, "KERNEL CORE ONLINE", COLOR_TEXT, 1u); y += 22;
    larativa_graphics_draw_text(x, y, "DISPLAY", COLOR_MUTED, 1u);
    draw_u64(x + 88, y, (uint64_t)g_screen_width, COLOR_TEXT);
    larativa_graphics_draw_text(x + 118, y, "X", COLOR_MUTED, 1u);
    draw_u64(x + 132, y, (uint64_t)g_screen_height, COLOR_TEXT); y += 14;
    larativa_graphics_draw_text(x, y, "KEYBOARD", COLOR_MUTED, 1u);
    larativa_graphics_draw_text(x + 88, y, input.keyboard_present ? "ONLINE" : "OFFLINE",
                                input.keyboard_present ? COLOR_GOOD : COLOR_WARNING, 1u); y += 14;
    larativa_graphics_draw_text(x, y, "MOUSE", COLOR_MUTED, 1u);
    larativa_graphics_draw_text(x + 88, y, input.mouse_present ? "ONLINE" : "OFFLINE",
                                input.mouse_present ? COLOR_GOOD : COLOR_WARNING, 1u); y += 14;
    larativa_graphics_draw_text(x, y, "FREE RAM", COLOR_MUTED, 1u);
    draw_u64(x + 88, y, memory.free_bytes / (1024ULL * 1024ULL), COLOR_TEXT);
    larativa_graphics_draw_text(x + 118, y, "MB", COLOR_MUTED, 1u); y += 14;
    draw_service_status_line(x, y, "STORAGE", LARATIVA_SERVICE_ID_STORAGE); y += 14;
    draw_service_status_line(x, y, "LARAFS", LARATIVA_SERVICE_ID_LARAFS); y += 14;
    draw_service_status_line(x, y, "VFS", LARATIVA_SERVICE_ID_VFS);
}

static void draw_files_content(const desktop_window_t *window) {
    larativa_fs_dirent_t entries[8];
    uint32_t count = 0;
    int32_t x = window->x + 18;
    int32_t y = window->y + 48;
    bool listed = larativa_vfs_list("/tmp", entries, 8u, &count);
    larativa_graphics_draw_text(x, y, "LOCATION  /TMP", COLOR_ACCENT, 1u); y += 20;
    larativa_graphics_hline(x, y, window->width - 36, COLOR_PANEL_EDGE); y += 12;
    if (!listed) {
        larativa_graphics_draw_text(x, y, "TEMP STORAGE NOT READY", COLOR_WARNING, 1u);
        return;
    }
    if (count == 0u) {
        larativa_graphics_draw_text(x, y, "NO FILES IN TEMP STORAGE", COLOR_MUTED, 1u);
        larativa_graphics_draw_text(x, y + 20, "CREATE FILES VIA NATIVE API", COLOR_MUTED, 1u);
        return;
    }
    uint32_t visible = count < 6u ? count : 6u;
    for (uint32_t i = 0; i < visible; ++i) {
        larativa_graphics_draw_text(x, y, entries[i].type == LARATIVA_FS_NODE_DIRECTORY ? "[DIR]" : "[FILE]",
                                    entries[i].type == LARATIVA_FS_NODE_DIRECTORY ? COLOR_ACCENT_BLUE : COLOR_MUTED, 1u);
        larativa_graphics_draw_text(x + 44, y, entries[i].name, COLOR_TEXT, 1u);
        draw_u64(window->x + window->width - 54, y, entries[i].size, COLOR_MUTED);
        y += 18;
    }
}

static void draw_browser_content(const desktop_window_t *window) {
    if (!window) return;
    int32_t x = window->x + 16;
    int32_t y = window->y + 43;
    larativa_browser_page_t const *page = larativa_browser_get_page();
    larativa_graphics_fill_rect(x, y, window->width - 32, 24, 0x25364Du);
    larativa_graphics_draw_text(x + 8, y + 9, page && page->current_url[0] ? page->current_url : "larativa://welcome",
                                COLOR_TEXT, 1u);
    y += 35;
    larativa_graphics_draw_text(x + 2, y, page && page->title[0] ? page->title : "LARATIVA BROWSER",
                                COLOR_ACCENT, 1u);
    y += 21;
    if (page && page->parsed) {
        uint32_t visible = page->line_count < 9u ? page->line_count : 9u;
        for (uint32_t i = 0; i < visible && y + 12 < window->y + window->height - 24; ++i) {
            if (page->lines[i][0]) larativa_graphics_draw_text(x + 2, y, page->lines[i], COLOR_TEXT, 1u);
            y += 18;
        }
    } else {
        larativa_graphics_draw_text(x + 2, y, "NO DOCUMENT LOADED", COLOR_WARNING, 1u);
    }
    larativa_graphics_draw_text(x + 2, window->y + window->height - 20,
                                "LOCAL HTML PREVIEW - LIVE NETWORK NOT ENABLED IN M8", COLOR_MUTED, 1u);
}

static void draw_cursor(void) {
    for (int32_t row = 0; row < 15; ++row) {
        int32_t width = row / 2 + 1;
        larativa_graphics_hline(g_cursor_x, g_cursor_y + row, width, 0x07111Bu);
    }
    for (int32_t row = 1; row < 12; ++row) {
        int32_t width = row / 2;
        if (width > 0) larativa_graphics_hline(g_cursor_x + 1, g_cursor_y + row, width, 0xF5FAFFu);
    }
    larativa_graphics_vline(g_cursor_x, g_cursor_y, 14, 0x07111Bu);
}

void larativa_desktop_draw(void) {
    if (!g_desktop_ready) return;
    draw_background();
    draw_top_bar();
    for (uint32_t i = 0; i < WINDOW_COUNT; ++i) {
        uint8_t id = g_z_order[i];
        if (id >= WINDOW_COUNT || !g_windows[id].visible) continue;
        bool focused = (id == (uint8_t)g_focused_window);
        draw_window_frame(&g_windows[id], focused);
        if (id == WINDOW_SYSTEM) draw_system_content(&g_windows[id]);
        else if (id == WINDOW_FILES) draw_files_content(&g_windows[id]);
        else if (id == WINDOW_BROWSER) draw_browser_content(&g_windows[id]);
    }
    draw_taskbar();
    draw_cursor();
    g_dirty = false;
}

static bool point_in_window(const desktop_window_t *window, int32_t x, int32_t y) {
    return window && window->visible && x >= window->x && y >= window->y &&
           x < window->x + window->width && y < window->y + window->height;
}

static int32_t window_at(int32_t x, int32_t y) {
    for (int32_t i = (int32_t)WINDOW_COUNT - 1; i >= 0; --i) {
        uint8_t id = g_z_order[i];
        if (id < WINDOW_COUNT && point_in_window(&g_windows[id], x, y)) return id;
    }
    return -1;
}

static void handle_key(const larativa_input_event_t *event) {
    if (!event) return;
    if (event->scancode == LARATIVA_KEY_F1) { g_windows[WINDOW_SYSTEM].visible = true; bring_to_front(WINDOW_SYSTEM); }
    else if (event->scancode == LARATIVA_KEY_F2) { g_windows[WINDOW_FILES].visible = true; bring_to_front(WINDOW_FILES); }
    else if (event->scancode == LARATIVA_KEY_F3) {
        g_windows[WINDOW_BROWSER].visible = true;
        bring_to_front(WINDOW_BROWSER);
#ifdef LARATIVA_TEST_H2_IRQ_FALLBACK
        larativa_serial_write("[PASS] H2 desktop received F3 through PS/2 polling fallback.\n");
#endif
    }
    else if (event->scancode == LARATIVA_KEY_TAB) {
        uint8_t next = g_focused_window < 0 ? WINDOW_SYSTEM : (uint8_t)((g_focused_window + 1) % WINDOW_COUNT);
        g_windows[next].visible = true; bring_to_front(next);
    } else if (event->scancode == LARATIVA_KEY_ESCAPE) {
        if (g_focused_window >= 0 && g_focused_window < (int32_t)WINDOW_COUNT)
            g_windows[g_focused_window].visible = false;
        g_dirty = true;
    }
}

static void handle_mouse_button(const larativa_input_event_t *event) {
    if (!event || event->changed_button != 1u || !event->pressed) {
        if (event && event->changed_button == 1u && !event->pressed) g_drag_window = -1;
        return;
    }
    int32_t taskbar_y = g_screen_height - 48;
    if (event->y >= taskbar_y) {
        if (event->x >= 56 && event->x < 140) {
            g_windows[WINDOW_SYSTEM].visible = true; bring_to_front(WINDOW_SYSTEM);
        } else if (event->x >= 148 && event->x < 230) {
            g_windows[WINDOW_FILES].visible = true; bring_to_front(WINDOW_FILES);
        } else if (event->x >= 238 && event->x < 322) {
            g_windows[WINDOW_BROWSER].visible = true; bring_to_front(WINDOW_BROWSER);
        } else if (event->x < 48) {
            g_windows[WINDOW_SYSTEM].visible = true; bring_to_front(WINDOW_SYSTEM);
        }
        return;
    }
    int32_t id = window_at(event->x, event->y);
    if (id < 0) { g_focused_window = -1; g_drag_window = -1; g_dirty = true; return; }
    bring_to_front((uint8_t)id);
    desktop_window_t *window = &g_windows[id];
    if (event->y < window->y + 31) {
        if (event->x >= window->x + window->width - 28) {
            window->visible = false;
            g_drag_window = -1;
            g_dirty = true;
        } else {
            g_drag_window = id;
            g_drag_offset_x = event->x - window->x;
            g_drag_offset_y = event->y - window->y;
        }
    }
}

void larativa_desktop_poll_once(void) {
    if (!g_desktop_ready) return;
    larativa_ps2_poll();
    larativa_input_event_t event;
    while (larativa_input_next_event(&event)) {
        if (event.type == LARATIVA_INPUT_KEY_DOWN) handle_key(&event);
        else if (event.type == LARATIVA_INPUT_MOUSE_BUTTON) handle_mouse_button(&event);
        else if (event.type == LARATIVA_INPUT_MOUSE_MOVE) {
            g_cursor_x = event.x; g_cursor_y = event.y;
            if (g_drag_window >= 0 && g_drag_window < (int32_t)WINDOW_COUNT) {
                desktop_window_t *window = &g_windows[g_drag_window];
                window->x = event.x - g_drag_offset_x;
                window->y = event.y - g_drag_offset_y;
                if (window->x < 0) window->x = 0;
                if (window->y < 42) window->y = 42;
                if (window->x + window->width > g_screen_width) window->x = g_screen_width - window->width;
                if (window->y + window->height > g_screen_height - 48)
                    window->y = g_screen_height - 48 - window->height;
            }
            g_dirty = true;
        }
    }
    if (g_dirty) larativa_desktop_draw();
}

bool larativa_desktop_init(const larativa_video_mode_t *mode) {
    g_desktop_ready = false;
    if (!larativa_graphics_init(mode) || !larativa_graphics_map_framebuffer()) return false;
    g_screen_width = (int32_t)larativa_graphics_width();
    g_screen_height = (int32_t)larativa_graphics_height();
    larativa_input_parser_init((uint32_t)g_screen_width, (uint32_t)g_screen_height);
    g_cursor_x = g_screen_width / 2; g_cursor_y = g_screen_height / 2;
    (void)larativa_ps2_init();
    larativa_input_stats_t stats;
    larativa_input_get_stats(&stats);
    g_windows[WINDOW_SYSTEM].title = "SYSTEM OVERVIEW";
    g_windows[WINDOW_SYSTEM].visible = true;
    g_windows[WINDOW_SYSTEM].kind = WINDOW_SYSTEM;
    g_windows[WINDOW_FILES].title = "FILE BROWSER";
    g_windows[WINDOW_FILES].visible = true;
    g_windows[WINDOW_FILES].kind = WINDOW_FILES;
    g_windows[WINDOW_BROWSER].title = "LARATIVA BROWSER";
    g_windows[WINDOW_BROWSER].visible = false;
    g_windows[WINDOW_BROWSER].kind = WINDOW_BROWSER;
    layout_windows();
    g_focused_window = WINDOW_FILES;
    g_dirty = true;
    g_desktop_ready = true;
    larativa_desktop_draw();
    larativa_serial_write("[GUI] GOP framebuffer mapped; native desktop compositor initialized.\n");
    larativa_serial_write("[GUI] Window manager: system, files and local browser windows; F1/F2/F3, Tab, Esc.\n");
    larativa_serial_write("[GUI] Input backend: interrupt-driven PS/2 via I/O APIC where routed; polling fallback otherwise. USB HID is a later milestone.\n");
    return true;
}

void larativa_desktop_set_task_id(uint32_t task_id) { g_desktop_task_id = task_id; }
uint32_t larativa_desktop_task_id(void) { return g_desktop_task_id; }

void LARATIVA_MS_ABI larativa_desktop_task(void *argument) {
    (void)argument;
    for (;;) {
        larativa_desktop_poll_once();
        /* Close the check/block race: no input IRQ can land between this test and blocking. */
        larativa_cli();
        if (!larativa_input_has_pending_events()) {
            if (larativa_ps2_can_block_desktop()) {
                larativa_scheduler_block_current();
            } else {
                /* A detected device still uses polling fallback; timer wakeups
                   keep the desktop responsive when its APIC route is unavailable. */
                larativa_sti();
                larativa_hlt();
            }
        } else {
            larativa_sti();
        }
    }
}
