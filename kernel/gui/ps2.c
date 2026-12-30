#include "input.h"
#include "../arch/x86_64/cpu.h"
#include "../include/larativa_kernel.h"
#include "../arch/x86_64/ioapic.h"
#include "../sched/scheduler.h"
#include "desktop.h"

#define PS2_DATA 0x60u
#define PS2_STATUS_COMMAND 0x64u
#define PS2_STATUS_OUTPUT 0x01u
#define PS2_STATUS_INPUT 0x02u
#define PS2_STATUS_AUX 0x20u
#define PS2_WAIT_LIMIT 200000u
#define PS2_IRQ_DRAIN_LIMIT 16u

static bool g_keyboard_irq_enabled;
static bool g_mouse_irq_enabled;
static bool g_keyboard_present;
static bool g_mouse_present;

static bool wait_input_clear(void) {
    for (uint32_t i = 0; i < PS2_WAIT_LIMIT; ++i) {
        if (!(larativa_in8(PS2_STATUS_COMMAND) & PS2_STATUS_INPUT)) return true;
        larativa_pause();
    }
    return false;
}

static bool wait_output_full(uint8_t *value, bool *is_aux) {
    if (!value) return false;
    for (uint32_t i = 0; i < PS2_WAIT_LIMIT; ++i) {
        uint8_t status = larativa_in8(PS2_STATUS_COMMAND);
        if (status & PS2_STATUS_OUTPUT) {
            *value = larativa_in8(PS2_DATA);
            if (is_aux) *is_aux = (status & PS2_STATUS_AUX) != 0;
            return true;
        }
        larativa_pause();
    }
    return false;
}

static void flush_output(void) {
    for (uint32_t i = 0; i < 64u; ++i) {
        if (!(larativa_in8(PS2_STATUS_COMMAND) & PS2_STATUS_OUTPUT)) break;
        (void)larativa_in8(PS2_DATA);
    }
}

static bool controller_command(uint8_t command) {
    if (!wait_input_clear()) return false;
    larativa_out8(PS2_STATUS_COMMAND, command);
    return true;
}

static bool controller_write_config(uint8_t config) {
    if (!controller_command(0x60u) || !wait_input_clear()) return false;
    larativa_out8(PS2_DATA, config);
    return true;
}

static bool keyboard_command(uint8_t command) {
    if (!wait_input_clear()) return false;
    larativa_out8(PS2_DATA, command);
    uint8_t response = 0; bool aux = false;
    if (!wait_output_full(&response, &aux) || aux) return false;
    return response == 0xFAu;
}

static bool mouse_command(uint8_t command) {
    if (!controller_command(0xD4u) || !wait_input_clear()) return false;
    larativa_out8(PS2_DATA, command);
    uint8_t response = 0; bool aux = false;
    if (!wait_output_full(&response, &aux) || !aux) return false;
    return response == 0xFAu;
}

bool larativa_ps2_init(void) {
    uint64_t saved_irq_flags = larativa_irq_save();
    bool keyboard_ready = false;
    bool mouse_ready = false;
    bool keyboard_irq = false;
    bool mouse_irq = false;
    g_keyboard_irq_enabled = false;
    g_mouse_irq_enabled = false;

    (void)controller_command(0xADu); /* Disable keyboard port during setup. */
    (void)controller_command(0xA7u); /* Disable auxiliary port during setup. */
    flush_output();

    uint8_t config = 0;
    bool config_valid = false;
    if (controller_command(0x20u)) {
        bool aux = false;
        if (wait_output_full(&config, &aux) && !aux) {
            config_valid = true;
            config &= (uint8_t)~0x03u; /* Keep device IRQs disabled until APIC routes exist. */
            config |= 0x40u;           /* Controller translates keyboard set 2 to set 1. */
            config &= (uint8_t)~0x30u; /* Enable both device clocks. */
            (void)controller_write_config(config);
        }
    }

    if (controller_command(0xAEu)) keyboard_ready = keyboard_command(0xF4u);
    if (controller_command(0xA8u)) mouse_ready = mouse_command(0xF4u);
    flush_output();

    if (keyboard_ready)
        keyboard_irq = larativa_ioapic_route_isa_irq(1u, LARATIVA_IOAPIC_VECTOR_KEYBOARD, false);
    if (mouse_ready)
        mouse_irq = larativa_ioapic_route_isa_irq(12u, LARATIVA_IOAPIC_VECTOR_MOUSE, false);

    if (config_valid) {
        uint8_t irq_config = config;
        if (keyboard_irq) irq_config |= 0x01u;
        if (mouse_irq) irq_config |= 0x02u;
        if (!controller_write_config(irq_config)) {
            if (keyboard_irq) (void)larativa_ioapic_route_isa_irq(1u, LARATIVA_IOAPIC_VECTOR_KEYBOARD, true);
            if (mouse_irq) (void)larativa_ioapic_route_isa_irq(12u, LARATIVA_IOAPIC_VECTOR_MOUSE, true);
            keyboard_irq = false;
            mouse_irq = false;
        }
    } else {
        keyboard_irq = false;
        mouse_irq = false;
    }

    /* Drain bytes that may have arrived while IRQs were being enabled. Keep
       CPU interrupts disabled until device flags match the programmed routes. */
    if (keyboard_irq || mouse_irq) flush_output();
    g_keyboard_irq_enabled = keyboard_irq;
    g_mouse_irq_enabled = mouse_irq;
    g_keyboard_present = keyboard_ready;
    g_mouse_present = mouse_ready;
    larativa_input_set_device_status(keyboard_ready, mouse_ready);

    larativa_serial_write("[INPUT] PS/2 keyboard=");
    larativa_serial_write(keyboard_ready ? "ready" : "unavailable");
    larativa_serial_write(keyboard_irq ? " (I/O APIC IRQ1)" : " (polling fallback)");
    larativa_serial_write("; mouse=");
    larativa_serial_write(mouse_ready ? "ready" : "unavailable");
    larativa_serial_write(mouse_irq ? " (I/O APIC IRQ12)\n" : " (polling fallback)\n");
    larativa_irq_restore(saved_irq_flags);
    return keyboard_ready || mouse_ready;
}

bool larativa_ps2_irq_mode_active(void) {
    return g_keyboard_irq_enabled || g_mouse_irq_enabled;
}

bool larativa_ps2_can_block_desktop(void) {
    return (!g_keyboard_present || g_keyboard_irq_enabled) &&
           (!g_mouse_present || g_mouse_irq_enabled);
}

void larativa_ps2_handle_irq(uint8_t vector) {
    bool expected_aux = vector == LARATIVA_IOAPIC_VECTOR_MOUSE;
    if (vector != LARATIVA_IOAPIC_VECTOR_KEYBOARD && !expected_aux) return;
    bool delivered = false;
    for (uint32_t count = 0; count < PS2_IRQ_DRAIN_LIMIT; ++count) {
        uint8_t status = larativa_in8(PS2_STATUS_COMMAND);
        if (!(status & PS2_STATUS_OUTPUT)) break;
        bool aux = (status & PS2_STATUS_AUX) != 0;
        uint8_t value = larativa_in8(PS2_DATA);
        if (aux && g_mouse_irq_enabled) {
            larativa_input_feed_mouse_byte(value);
            delivered = true;
        } else if (!aux && g_keyboard_irq_enabled) {
            larativa_input_feed_keyboard_scancode(value);
            delivered = true;
        }
    }
    if (delivered) (void)larativa_scheduler_wake_task(larativa_desktop_task_id());
}

void larativa_ps2_poll(void) {
    /* Serialize fallback polling against IRQ producers on the single-core kernel. */
    uint64_t irq_flags = larativa_irq_save();
    for (uint32_t count = 0; count < 64u; ++count) {
        uint8_t status = larativa_in8(PS2_STATUS_COMMAND);
        if (!(status & PS2_STATUS_OUTPUT)) break;
        bool aux = (status & PS2_STATUS_AUX) != 0;
        if ((aux && g_mouse_irq_enabled) || (!aux && g_keyboard_irq_enabled)) break;
        uint8_t value = larativa_in8(PS2_DATA);
        if (aux) larativa_input_feed_mouse_byte(value);
        else larativa_input_feed_keyboard_scancode(value);
    }
    larativa_irq_restore(irq_flags);
}
