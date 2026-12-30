#ifndef LARATIVA_GUI_INPUT_H
#define LARATIVA_GUI_INPUT_H

#include <stdbool.h>
#include <stdint.h>

/* Canonical desktop shortcut codes shared by PS/2 set-1 and USB HID. */
enum {
    LARATIVA_KEY_F1 = 0x80u,
    LARATIVA_KEY_F2 = 0x81u,
    LARATIVA_KEY_F3 = 0x82u,
    LARATIVA_KEY_TAB = 0x83u,
    LARATIVA_KEY_ESCAPE = 0x84u
};

typedef enum {
    LARATIVA_INPUT_NONE = 0,
    LARATIVA_INPUT_KEY_DOWN,
    LARATIVA_INPUT_KEY_UP,
    LARATIVA_INPUT_MOUSE_MOVE,
    LARATIVA_INPUT_MOUSE_BUTTON
} larativa_input_event_type_t;

typedef struct {
    larativa_input_event_type_t type;
    uint8_t scancode;
    uint8_t ascii;
    uint8_t buttons;
    uint8_t changed_button;
    bool pressed;
    int32_t x;
    int32_t y;
} larativa_input_event_t;

typedef struct {
    bool keyboard_present;
    bool mouse_present;
    uint32_t dropped_events;
    int32_t cursor_x;
    int32_t cursor_y;
    uint8_t mouse_buttons;
} larativa_input_stats_t;

void larativa_input_parser_init(uint32_t screen_width, uint32_t screen_height);
void larativa_input_set_device_status(bool keyboard_present, bool mouse_present);
void larativa_input_feed_keyboard_scancode(uint8_t scancode);
void larativa_input_feed_mouse_byte(uint8_t value);
/* USB HID class drivers feed decoded reports into the same desktop event queue. */
void larativa_input_feed_hid_key(uint8_t usage, bool pressed, uint8_t ascii);
void larativa_input_feed_hid_mouse(int8_t delta_x, int8_t delta_y, uint8_t buttons);
bool larativa_input_next_event(larativa_input_event_t *out_event);
bool larativa_input_has_pending_events(void);
void larativa_input_set_cursor(int32_t x, int32_t y);
void larativa_input_get_stats(larativa_input_stats_t *out_stats);

bool larativa_ps2_init(void);
void larativa_ps2_poll(void);
/* Called only from the matching I/O APIC interrupt vector. */
void larativa_ps2_handle_irq(uint8_t vector);
bool larativa_ps2_irq_mode_active(void);
/* True only when every detected PS/2 device is interrupt-driven. */
bool larativa_ps2_can_block_desktop(void);

#endif
