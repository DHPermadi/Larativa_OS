#include <assert.h>
#include <stdio.h>
#include "../kernel/gui/input.h"

int main(void) {
    larativa_input_parser_init(320u, 200u);
    larativa_input_set_device_status(true, true);
    assert(!larativa_input_has_pending_events());
    larativa_input_feed_keyboard_scancode(0x1Eu); /* A key, set-1 make. */
    assert(larativa_input_has_pending_events());
    larativa_input_event_t event;
    assert(larativa_input_next_event(&event));
    assert(event.type == LARATIVA_INPUT_KEY_DOWN && event.ascii == 'a');
    assert(!larativa_input_has_pending_events());

    larativa_input_feed_keyboard_scancode(0x2Au); /* Left shift down. */
    larativa_input_feed_keyboard_scancode(0x30u); /* B key. */
    assert(larativa_input_next_event(&event));
    assert(event.type == LARATIVA_INPUT_KEY_DOWN && event.ascii == 'B');
    larativa_input_feed_keyboard_scancode(0xAAu); /* Left shift up. */
    larativa_input_feed_keyboard_scancode(0x3Au); /* Caps lock. */
    larativa_input_feed_keyboard_scancode(0x1Eu);
    assert(larativa_input_next_event(&event));
    assert(event.type == LARATIVA_INPUT_KEY_DOWN && event.ascii == 'A');

    larativa_input_parser_init(320u, 200u);
    larativa_input_feed_mouse_byte(0x09u); /* Sync + left button. */
    larativa_input_feed_mouse_byte(10u);
    larativa_input_feed_mouse_byte(5u);
    assert(larativa_input_next_event(&event));
    assert(event.type == LARATIVA_INPUT_MOUSE_MOVE && event.x == 170 && event.y == 95);
    assert(larativa_input_next_event(&event));
    assert(event.type == LARATIVA_INPUT_MOUSE_BUTTON && event.changed_button == 1u && event.pressed);

    larativa_input_feed_mouse_byte(0x08u);
    larativa_input_feed_mouse_byte(0xF6u); /* -10 */
    larativa_input_feed_mouse_byte(0xFBu); /* -5 */
    assert(larativa_input_next_event(&event));
    assert(event.type == LARATIVA_INPUT_MOUSE_MOVE && event.x == 160 && event.y == 100);
    assert(larativa_input_next_event(&event));
    assert(event.type == LARATIVA_INPUT_MOUSE_BUTTON && event.changed_button == 1u && !event.pressed);

    larativa_input_feed_mouse_byte(0x08u);
    larativa_input_feed_mouse_byte(127u);
    larativa_input_feed_mouse_byte(0u);
    assert(larativa_input_next_event(&event));
    assert(event.x == 287 && event.y == 100);

    larativa_input_stats_t stats;
    larativa_input_get_stats(&stats);
    assert(stats.cursor_x == 287 && stats.cursor_y == 100);

    /* Bounded queue: overflow is counted, not written past the ring. */
    larativa_input_parser_init(320u, 200u);
    for (unsigned i = 0; i < 80u; ++i) larativa_input_feed_keyboard_scancode(0x1Eu);
    larativa_input_get_stats(&stats);
    assert(stats.dropped_events == 16u);
    for (unsigned i = 0; i < 64u; ++i) assert(larativa_input_next_event(&event));
    assert(!larativa_input_next_event(&event));
    assert(stats.keyboard_present == false && stats.mouse_present == false);
    /* USB HID key/mouse events use the same desktop queue as PS/2 input. */
    larativa_input_parser_init(100u, 80u);
    larativa_input_feed_hid_key(0x04u, true, 'a');
    larativa_input_event_t hid_event;
    assert(larativa_input_next_event(&hid_event));
    assert(hid_event.type == LARATIVA_INPUT_KEY_DOWN && hid_event.scancode == 0x04u && hid_event.ascii == 'a');
    /* PS/2 set-1 F3 and USB HID F3 normalize to the same desktop code. */
    larativa_input_feed_keyboard_scancode(0x3Du);
    assert(larativa_input_next_event(&hid_event) && hid_event.scancode == LARATIVA_KEY_F3);
    larativa_input_feed_hid_key(0x3Cu, true, 0u);
    assert(larativa_input_next_event(&hid_event) && hid_event.scancode == LARATIVA_KEY_F3);
    larativa_input_feed_hid_key(0x04u, false, 0u);
    assert(larativa_input_next_event(&hid_event));
    assert(hid_event.type == LARATIVA_INPUT_KEY_UP && hid_event.scancode == 0x04u);
    larativa_input_feed_hid_mouse(5, -3, 1u);
    assert(larativa_input_next_event(&hid_event));
    assert(hid_event.type == LARATIVA_INPUT_MOUSE_MOVE && hid_event.x == 55 && hid_event.y == 37);
    assert(larativa_input_next_event(&hid_event));
    assert(hid_event.type == LARATIVA_INPUT_MOUSE_BUTTON && hid_event.pressed);
    larativa_input_feed_hid_mouse(0, 5, 1u);
    assert(larativa_input_next_event(&hid_event));
    assert(hid_event.type == LARATIVA_INPUT_MOUSE_MOVE && hid_event.y == 42);
    puts("PASS: set-1/USB HID keyboard input, PS/2/USB mouse queue integration, bounds, SPSC pending state and overflow");
    return 0;
}
