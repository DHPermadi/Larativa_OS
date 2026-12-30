#ifndef LARATIVA_USB_HID_BOOT_H
#define LARATIVA_USB_HID_BOOT_H

#include <stdbool.h>
#include <stdint.h>

#define LARATIVA_HID_BOOT_KEY_MAX 6u
#define LARATIVA_HID_KEY_EVENTS_MAX 20u

typedef struct {
    uint8_t usage;
    uint8_t modifiers;
    uint8_t ascii;
    bool pressed;
} larativa_hid_key_event_t;

typedef struct {
    uint8_t previous_modifiers;
    uint8_t previous_keys[LARATIVA_HID_BOOT_KEY_MAX];
    bool caps_lock;
    bool initialized;
} larativa_hid_keyboard_state_t;

typedef struct {
    uint8_t buttons;
    int8_t delta_x;
    int8_t delta_y;
} larativa_hid_mouse_report_t;

void larativa_hid_keyboard_init(larativa_hid_keyboard_state_t *state);
bool larativa_hid_boot_keyboard_decode(larativa_hid_keyboard_state_t *state,
                                      const uint8_t report[8],
                                      larativa_hid_key_event_t events[LARATIVA_HID_KEY_EVENTS_MAX],
                                      uint8_t *out_event_count);
bool larativa_hid_boot_mouse_decode(const uint8_t report[3], larativa_hid_mouse_report_t *out);
uint8_t larativa_hid_usage_to_ascii(uint8_t usage, uint8_t modifiers, bool caps_lock);

#endif
