#include "hid_boot.h"

#define HID_MOD_LCTRL 0x01u
#define HID_MOD_LSHIFT 0x02u
#define HID_MOD_RCTRL 0x04u
#define HID_MOD_RSHIFT 0x20u
#define HID_MOD_SHIFT (HID_MOD_LSHIFT | HID_MOD_RSHIFT)

static bool contains_usage(const uint8_t keys[6], uint8_t usage) {
    if (!usage) return false;
    for (uint32_t i = 0; i < 6u; ++i) if (keys[i] == usage) return true;
    return false;
}

static void append_event(larativa_hid_key_event_t *events, uint8_t *count,
                         uint8_t usage, uint8_t modifiers, bool pressed, bool caps) {
    if (*count >= LARATIVA_HID_KEY_EVENTS_MAX) return;
    events[*count].usage = usage;
    events[*count].modifiers = modifiers;
    events[*count].pressed = pressed;
    events[*count].ascii = pressed ? larativa_hid_usage_to_ascii(usage, modifiers, caps) : 0;
    ++(*count);
}

void larativa_hid_keyboard_init(larativa_hid_keyboard_state_t *state) {
    if (!state) return;
    *state = (larativa_hid_keyboard_state_t){0};
}

uint8_t larativa_hid_usage_to_ascii(uint8_t usage, uint8_t modifiers, bool caps_lock) {
    bool shift = (modifiers & HID_MOD_SHIFT) != 0;
    if (usage >= 0x04u && usage <= 0x1Du) {
        uint8_t ch = (uint8_t)('a' + (usage - 0x04u));
        if (shift != caps_lock) ch = (uint8_t)(ch - 'a' + 'A');
        return ch;
    }
    if (usage >= 0x1Eu && usage <= 0x27u) {
        static const char plain[] = "1234567890";
        static const char shifted[] = "!@#$%^&*()";
        return (uint8_t)(shift ? shifted[usage - 0x1Eu] : plain[usage - 0x1Eu]);
    }
    switch (usage) {
        case 0x28u: return '\n';
        case 0x29u: return 0x1Bu;
        case 0x2Au: return '\b';
        case 0x2Bu: return '\t';
        case 0x2Cu: return ' ';
        case 0x2Du: return shift ? '_' : '-';
        case 0x2Eu: return shift ? '+' : '=';
        case 0x2Fu: return shift ? '{' : '[';
        case 0x30u: return shift ? '}' : ']';
        case 0x31u: return shift ? '|' : '\\';
        case 0x33u: return shift ? ':' : ';';
        case 0x34u: return shift ? '"' : '\'';
        case 0x35u: return shift ? '~' : '`';
        case 0x36u: return shift ? '<' : ',';
        case 0x37u: return shift ? '>' : '.';
        case 0x38u: return shift ? '?' : '/';
        default: return 0;
    }
}

bool larativa_hid_boot_keyboard_decode(larativa_hid_keyboard_state_t *state,
                                      const uint8_t report[8],
                                      larativa_hid_key_event_t events[ LARATIVA_HID_KEY_EVENTS_MAX ],
                                      uint8_t *out_event_count) {
    if (!state || !report || !events || !out_event_count) return false;
    *out_event_count = 0;
    /* HID ErrorRollOver means the host cannot identify all keys: retain prior state. */
    for (uint32_t i = 2u; i < 8u; ++i) if (report[i] == 0x01u) return false;

    uint8_t modifiers = report[0];
    uint8_t current[6] = {0};
    for (uint32_t i = 0; i < 6u; ++i) {
        uint8_t usage = report[i + 2u];
        if (usage && !contains_usage(current, usage)) current[i] = usage;
    }

    /* Modifier usages E0..E7 are emitted as ordinary key transitions. */
    for (uint32_t bit = 0; bit < 8u; ++bit) {
        bool was_down = (state->previous_modifiers & (1u << bit)) != 0;
        bool is_down = (modifiers & (1u << bit)) != 0;
        if (was_down != is_down)
            append_event(events, out_event_count, (uint8_t)(0xE0u + bit), modifiers,
                         is_down, state->caps_lock);
    }

    if (!contains_usage(state->previous_keys, 0x39u) && contains_usage(current, 0x39u))
        state->caps_lock = !state->caps_lock;

    for (uint32_t i = 0; i < 6u; ++i) {
        uint8_t old_usage = state->previous_keys[i];
        if (old_usage && !contains_usage(current, old_usage))
            append_event(events, out_event_count, old_usage, modifiers, false, state->caps_lock);
    }
    for (uint32_t i = 0; i < 6u; ++i) {
        uint8_t new_usage = current[i];
        if (new_usage && !contains_usage(state->previous_keys, new_usage))
            append_event(events, out_event_count, new_usage, modifiers, true, state->caps_lock);
    }

    state->previous_modifiers = modifiers;
    for (uint32_t i = 0; i < 6u; ++i) state->previous_keys[i] = current[i];
    state->initialized = true;
    return true;
}

bool larativa_hid_boot_mouse_decode(const uint8_t report[3], larativa_hid_mouse_report_t *out) {
    if (!report || !out) return false;
    out->buttons = report[0] & 0x07u;
    out->delta_x = (int8_t)report[1];
    out->delta_y = (int8_t)report[2];
    return true;
}
