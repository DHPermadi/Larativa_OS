#include <assert.h>
#include <stdio.h>
#include "../kernel/drivers/usb/hid_boot.h"
#include "../kernel/drivers/usb/xhci_ring.h"

int main(void) {
    larativa_hid_keyboard_state_t keyboard;
    larativa_hid_key_event_t events[LARATIVA_HID_KEY_EVENTS_MAX];
    uint8_t count = 0;
    larativa_hid_keyboard_init(&keyboard);

    const uint8_t report_a[8] = {0, 0, 0x04, 0, 0, 0, 0, 0};
    assert(larativa_hid_boot_keyboard_decode(&keyboard, report_a, events, &count));
    assert(count == 1 && events[0].pressed && events[0].usage == 0x04 && events[0].ascii == 'a');

    const uint8_t report_shift_b[8] = {0x02, 0, 0x05, 0, 0, 0, 0, 0};
    assert(larativa_hid_boot_keyboard_decode(&keyboard, report_shift_b, events, &count));
    assert(count == 3); /* shift down, A up, B down */
    assert(events[0].usage == 0xE1 && events[0].pressed);
    assert(events[2].ascii == 'B' && events[2].pressed);

    const uint8_t rollover[8] = {0, 0, 1, 0, 0, 0, 0, 0};
    assert(!larativa_hid_boot_keyboard_decode(&keyboard, rollover, events, &count));
    assert(keyboard.previous_keys[0] == 0x05); /* rollover does not corrupt state */

    const uint8_t report_release[8] = {0, 0, 0, 0, 0, 0, 0, 0};
    assert(larativa_hid_boot_keyboard_decode(&keyboard, report_release, events, &count));
    assert(count == 2); /* shift up and B up */

    const uint8_t mouse[3] = {0x05, 0xF6, 0x07};
    larativa_hid_mouse_report_t mouse_out;
    assert(larativa_hid_boot_mouse_decode(mouse, &mouse_out));
    assert(mouse_out.buttons == 5 && mouse_out.delta_x == -10 && mouse_out.delta_y == 7);

    larativa_xhci_ring_t ring;
    assert(!larativa_xhci_ring_init(&ring, 0));
    assert(!larativa_xhci_ring_init(&ring, 0x1003));
    assert(larativa_xhci_ring_init(&ring, 0x4000));
    larativa_xhci_trb_t trb = { .parameter = 0x12345000, .status = 8, .control = (1u << 10) };
    uint16_t index = 0;
    uint8_t cycle = 0;
    for (uint16_t i = 0; i < 255u; ++i) {
        assert(larativa_xhci_ring_push(&ring, &trb, &index, &cycle));
        assert(index == i && cycle == 1u);
    }
    assert(ring.enqueue_index == 0 && ring.producer_cycle == 0);
    assert(ring.used_count == 255u);
    assert(ring.entries[255].parameter == 0x4000);
    assert((ring.entries[255].control & (1u << 1)) != 0); /* Toggle Cycle */
    assert(!larativa_xhci_ring_push(&ring, &trb, &index, &cycle)); /* Full: never overwrite. */
    assert(!larativa_xhci_ring_reclaim(&ring, 256u));
    assert(larativa_xhci_ring_reclaim(&ring, 1u));
    assert(ring.dequeue_index == 1u && ring.used_count == 254u);
    assert(larativa_xhci_ring_push(&ring, &trb, &index, &cycle));
    assert(index == 0 && cycle == 0 && ring.used_count == 255u);
    assert(!larativa_xhci_ring_push(&ring, &trb, &index, &cycle));
    assert(larativa_xhci_ring_reclaim(&ring, 255u));
    assert(ring.used_count == 0u && ring.dequeue_index == 1u && ring.consumer_cycle == 0u);

    puts("PASS: USB HID boot reports, modifier transitions, rollover protection, signed mouse deltas, xHCI TRB ring wrap and cycle toggle");
    return 0;
}
