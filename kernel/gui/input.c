#include "input.h"

#define EVENT_CAPACITY 64u

static larativa_input_event_t g_events[EVENT_CAPACITY];
/* Single-core IRQ producer / desktop consumer queue. Interrupt gates are non-nesting. */
static volatile uint32_t g_event_head;
static volatile uint32_t g_event_tail;
static uint32_t g_dropped;
static uint32_t g_screen_width;
static uint32_t g_screen_height;
static int32_t g_cursor_x;
static int32_t g_cursor_y;
static uint8_t g_mouse_buttons;
static uint8_t g_mouse_packet[3];
static uint8_t g_mouse_packet_index;
static bool g_keyboard_present;
static bool g_mouse_present;
static bool g_extended_scancode;
static bool g_left_shift;
static bool g_right_shift;
static bool g_caps_lock;

static const uint8_t g_ascii_unshifted[0x40] = {
    0, 27, '1','2','3','4','5','6','7','8','9','0','-','=', '\b','\t',
    'q','w','e','r','t','y','u','i','o','p','[',']','\n',0,
    'a','s','d','f','g','h','j','k','l',';', '\'', '`',0,'\\',
    'z','x','c','v','b','n','m',',','.','/',0,'*',0,' '
};
static const uint8_t g_ascii_shifted[0x40] = {
    0, 27, '!','@','#','$','%','^','&','*','(',')','_','+','\b','\t',
    'Q','W','E','R','T','Y','U','I','O','P','{','}','\n',0,
    'A','S','D','F','G','H','J','K','L',':','"','~',0,'|',
    'Z','X','C','V','B','N','M','<','>','?',0,'*',0,' '
};

static void enqueue(const larativa_input_event_t *event) {
    if (!event) return;
    uint32_t tail = g_event_tail;
    uint32_t head = g_event_head;
    if ((uint32_t)(tail - head) >= EVENT_CAPACITY) {
        ++g_dropped;
        return;
    }
    g_events[tail % EVENT_CAPACITY] = *event;
    __asm__ __volatile__("" ::: "memory");
    g_event_tail = tail + 1u;
}

void larativa_input_parser_init(uint32_t screen_width, uint32_t screen_height) {
    g_event_head = 0;
    g_event_tail = 0;
    g_dropped = 0;
    g_screen_width = screen_width ? screen_width : 1u;
    g_screen_height = screen_height ? screen_height : 1u;
    g_cursor_x = (int32_t)(g_screen_width / 2u);
    g_cursor_y = (int32_t)(g_screen_height / 2u);
    g_mouse_buttons = 0;
    g_mouse_packet_index = 0;
    g_keyboard_present = false;
    g_mouse_present = false;
    g_extended_scancode = false;
    g_left_shift = false;
    g_right_shift = false;
    g_caps_lock = false;
}

void larativa_input_set_device_status(bool keyboard_present, bool mouse_present) {
    g_keyboard_present = keyboard_present;
    g_mouse_present = mouse_present;
}

void larativa_input_feed_keyboard_scancode(uint8_t scancode) {
    if (scancode == 0xE0u || scancode == 0xE1u) {
        g_extended_scancode = true;
        return;
    }
    bool released = (scancode & 0x80u) != 0;
    uint8_t code = (uint8_t)(scancode & 0x7Fu);
    if (!g_extended_scancode && code == 0x2Au) { g_left_shift = !released; return; }
    if (!g_extended_scancode && code == 0x36u) { g_right_shift = !released; return; }
    if (!g_extended_scancode && code == 0x3Au && !released) { g_caps_lock = !g_caps_lock; return; }
    bool extended = g_extended_scancode;
    g_extended_scancode = false;
    if (released) return;

    uint8_t ascii = 0;
    if (!extended && code < 0x40u) {
        bool shifted = g_left_shift || g_right_shift;
        ascii = shifted ? g_ascii_shifted[code] : g_ascii_unshifted[code];
        if (g_caps_lock && ascii >= 'a' && ascii <= 'z') ascii = (uint8_t)(ascii - 'a' + 'A');
        else if (g_caps_lock && ascii >= 'A' && ascii <= 'Z')
            ascii = (uint8_t)(ascii - 'A' + 'a');
    }
    larativa_input_event_t event = {0};
    event.type = LARATIVA_INPUT_KEY_DOWN;
    if (!extended && code == 0x3Bu) event.scancode = LARATIVA_KEY_F1;
    else if (!extended && code == 0x3Cu) event.scancode = LARATIVA_KEY_F2;
    else if (!extended && code == 0x3Du) event.scancode = LARATIVA_KEY_F3;
    else if (!extended && code == 0x0Fu) event.scancode = LARATIVA_KEY_TAB;
    else if (!extended && code == 0x01u) event.scancode = LARATIVA_KEY_ESCAPE;
    else event.scancode = extended ? (uint8_t)(code | 0x80u) : code;
    event.ascii = ascii;
    enqueue(&event);
}

void larativa_input_feed_mouse_byte(uint8_t value) {
    if (g_mouse_packet_index == 0u && !(value & 0x08u)) return;
    g_mouse_packet[g_mouse_packet_index++] = value;
    if (g_mouse_packet_index < 3u) return;
    g_mouse_packet_index = 0;

    uint8_t flags = g_mouse_packet[0];
    if (flags & 0xC0u) return; /* Ignore overflowed movement packet. */
    int32_t dx = (int8_t)g_mouse_packet[1];
    int32_t dy = (int8_t)g_mouse_packet[2];
    g_cursor_x += dx;
    g_cursor_y -= dy;
    if (g_cursor_x < 0) g_cursor_x = 0;
    if (g_cursor_y < 0) g_cursor_y = 0;
    if ((uint32_t)g_cursor_x >= g_screen_width) g_cursor_x = (int32_t)g_screen_width - 1;
    if ((uint32_t)g_cursor_y >= g_screen_height) g_cursor_y = (int32_t)g_screen_height - 1;

    uint8_t new_buttons = (uint8_t)(flags & 0x07u);
    larativa_input_event_t move = {0};
    move.type = LARATIVA_INPUT_MOUSE_MOVE;
    move.x = g_cursor_x; move.y = g_cursor_y; move.buttons = new_buttons;
    enqueue(&move);

    uint8_t changed = (uint8_t)(new_buttons ^ g_mouse_buttons);
    for (uint8_t bit = 0; bit < 3u; ++bit) {
        if (changed & (1u << bit)) {
            larativa_input_event_t button = {0};
            button.type = LARATIVA_INPUT_MOUSE_BUTTON;
            button.x = g_cursor_x; button.y = g_cursor_y;
            button.buttons = new_buttons;
            button.changed_button = (uint8_t)(bit + 1u);
            button.pressed = (new_buttons & (1u << bit)) != 0;
            enqueue(&button);
        }
    }
    g_mouse_buttons = new_buttons;
}

void larativa_input_feed_hid_key(uint8_t usage, bool pressed, uint8_t ascii) {
    if (usage == 0u) return;
    larativa_input_event_t event = {0};
    event.type = pressed ? LARATIVA_INPUT_KEY_DOWN : LARATIVA_INPUT_KEY_UP;
    switch (usage) {
        case 0x3Au: event.scancode = LARATIVA_KEY_F1; break; /* HID F1 */
        case 0x3Bu: event.scancode = LARATIVA_KEY_F2; break; /* HID F2 */
        case 0x3Cu: event.scancode = LARATIVA_KEY_F3; break; /* HID F3 */
        case 0x2Bu: event.scancode = LARATIVA_KEY_TAB; break;
        case 0x29u: event.scancode = LARATIVA_KEY_ESCAPE; break;
        default: event.scancode = usage; break;
    }
    event.ascii = pressed ? ascii : 0u;
    enqueue(&event);
}

void larativa_input_feed_hid_mouse(int8_t delta_x, int8_t delta_y, uint8_t buttons) {
    g_cursor_x += delta_x;
    /* HID positive Y is down in the boot mouse coordinate convention. */
    g_cursor_y += delta_y;
    if (g_cursor_x < 0) g_cursor_x = 0;
    if (g_cursor_y < 0) g_cursor_y = 0;
    if ((uint32_t)g_cursor_x >= g_screen_width) g_cursor_x = (int32_t)g_screen_width - 1;
    if ((uint32_t)g_cursor_y >= g_screen_height) g_cursor_y = (int32_t)g_screen_height - 1;

    uint8_t new_buttons = (uint8_t)(buttons & 0x07u);
    larativa_input_event_t move = {0};
    move.type = LARATIVA_INPUT_MOUSE_MOVE;
    move.x = g_cursor_x;
    move.y = g_cursor_y;
    move.buttons = new_buttons;
    if (delta_x != 0 || delta_y != 0 || new_buttons != g_mouse_buttons) enqueue(&move);

    uint8_t changed = (uint8_t)(new_buttons ^ g_mouse_buttons);
    for (uint8_t bit = 0; bit < 3u; ++bit) {
        if (changed & (1u << bit)) {
            larativa_input_event_t button = {0};
            button.type = LARATIVA_INPUT_MOUSE_BUTTON;
            button.x = g_cursor_x;
            button.y = g_cursor_y;
            button.buttons = new_buttons;
            button.changed_button = (uint8_t)(bit + 1u);
            button.pressed = (new_buttons & (1u << bit)) != 0;
            enqueue(&button);
        }
    }
    g_mouse_buttons = new_buttons;
}

bool larativa_input_next_event(larativa_input_event_t *out_event) {
    if (!out_event) return false;
    uint32_t head = g_event_head;
    if (head == g_event_tail) return false;
    __asm__ __volatile__("" ::: "memory");
    *out_event = g_events[head % EVENT_CAPACITY];
    __asm__ __volatile__("" ::: "memory");
    g_event_head = head + 1u;
    return true;
}

bool larativa_input_has_pending_events(void) {
    return g_event_head != g_event_tail;
}

void larativa_input_set_cursor(int32_t x, int32_t y) {
    if (x < 0) x = 0; if (y < 0) y = 0;
    if ((uint32_t)x >= g_screen_width) x = (int32_t)g_screen_width - 1;
    if ((uint32_t)y >= g_screen_height) y = (int32_t)g_screen_height - 1;
    g_cursor_x = x; g_cursor_y = y;
}

void larativa_input_get_stats(larativa_input_stats_t *out_stats) {
    if (!out_stats) return;
    out_stats->keyboard_present = g_keyboard_present;
    out_stats->mouse_present = g_mouse_present;
    out_stats->dropped_events = g_dropped;
    out_stats->cursor_x = g_cursor_x;
    out_stats->cursor_y = g_cursor_y;
    out_stats->mouse_buttons = g_mouse_buttons;
}
