#!/usr/bin/env python3
"""Static contracts for USB HID/xHCI and transport protocol groundwork."""
from pathlib import Path
root = Path(__file__).resolve().parents[1]
read = lambda p: (root / p).read_text()
hid = read("kernel/drivers/usb/hid_boot.c")
xhci = read("kernel/drivers/usb/xhci_ring.c")
xhci_h = read("kernel/drivers/usb/xhci_ring.h")
net = read("kernel/net/transport.c")
net_core = read("kernel/net/net.c")
net_header = read("kernel/net/net.h")
net_h = read("kernel/net/transport.h")
tests = read("tests/test_usb_host.c")
net_tests = read("tests/test_net_transport_host.c")
input_core = read("kernel/gui/input.c")
input_api = read("kernel/gui/input.h")
checks = {
    "HID boot keyboard parses 6-key reports and modifier transitions": all(x in hid for x in ("report[i + 2u]", "previous_modifiers", "HID_MOD_SHIFT")),
    "HID rollover is rejected without corrupting prior state": "report[i] == 0x01u" in hid and "return false" in hid,
    "HID boot mouse reports signed deltas and buttons": all(x in hid for x in ("(int8_t)report[1]", "(int8_t)report[2]", "report[0] & 0x07u")),
    "xHCI TRBs are 16 bytes and ring array is one page": "sizeof(larativa_xhci_trb_t) == 16u" in xhci_h and "== 4096u" in xhci_h,
    "xHCI producer ring implements Link TRB and cycle toggle": all(x in xhci for x in ("XHCI_TRB_TYPE_LINK", "XHCI_TRB_TOGGLE_CYCLE", "producer_cycle ^= 1u")),
    "xHCI ring tracks occupancy and rejects full-ring overwrite": all(x in xhci for x in ("ring->used_count >= LARATIVA_XHCI_LINK_TRB_INDEX", "larativa_xhci_ring_reclaim", "completed_trbs > ring->used_count")) and all(x in xhci_h for x in ("used_count", "dequeue_index", "larativa_xhci_ring_reclaim")),
    "DHCP parser validates BOOTREPLY, xid, chaddr, cookie and TLV bounds": all(x in net for x in ("packet[0] != 2u", "expected_xid", "expected_chaddr", "LARATIVA_DHCP_MAGIC_COOKIE", "option_length > length - cursor")),
    "DNS parser validates response ID, compression pointers and A records": all(x in net for x in ("expected_id", "0xC0u", "pointer >= length", "type == 1u", "rdlength == 4u")),
    "TCP core validates RST sequence or SYN-SENT acknowledgement": "sequence != connection->receive_next" in net and "acknowledgement != connection->send_next" in net and "if (flags & LARATIVA_TCP_RST)" in net,
    "TCP core models handshake, FIN and RST transitions": all(x in net for x in ("LARATIVA_TCP_SYN_SENT", "LARATIVA_TCP_FIN_WAIT_2", "LARATIVA_TCP_CLOSE_WAIT", "LARATIVA_TCP_CLOSING", "LARATIVA_TCP_RST")),
    "USB and network transport host tests exist": all(x in tests for x in ("rollover", "ring", "cycle")) and all(x in net_tests for x in ("make_dhcp", "make_dns", "LARATIVA_TCP_SYN")),
    "network service reports parsers ready but packet I/O/TLS disabled": all(x in net_header for x in ("packet_io_ready", "tls_ready")) and all(x in net_core for x in ("g_stats.packet_io_ready = false", "g_stats.tls_ready = false", "No NIC DMA backend")),
    "USB HID decoded events feed common desktop input queue": all(x in input_api for x in ("larativa_input_feed_hid_key", "larativa_input_feed_hid_mouse", "LARATIVA_INPUT_KEY_UP")) and all(x in input_core for x in ("larativa_input_feed_hid_key", "larativa_input_feed_hid_mouse")),
    "PS/2 and HID desktop function keys normalize to common codes": all(x in input_api for x in ("LARATIVA_KEY_F1", "LARATIVA_KEY_F2", "LARATIVA_KEY_F3")) and all(x in input_core for x in ("case 0x3Au: event.scancode = LARATIVA_KEY_F1", "case 0x3Cu: event.scancode = LARATIVA_KEY_F3")),
    "Desktop HID positive Y follows downward screen coordinates": "g_cursor_y += delta_y" in input_core,
}
for name, ok in checks.items(): print(("PASS" if ok else "FAIL") + ": " + name)
assert all(checks.values()), "M12/M13 source contract failed"
print("NOTE: Parser and ring primitives are tested on host. xHCI controller enumeration, NIC DMA/link, TCP packet I/O and TLS have not been runtime-tested or fully implemented.")
