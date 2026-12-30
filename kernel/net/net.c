#include "net.h"
#include "transport.h"
#include "../bus/pci/pci.h"
#include "../include/larativa_kernel.h"

static larativa_net_stats_t g_stats;

static uint16_t read_be16(const uint8_t *p) {
    return (uint16_t)(((uint16_t)p[0] << 8) | p[1]);
}

static void copy_bytes(uint8_t *dst, const uint8_t *src, size_t n) {
    for (size_t i = 0; i < n; ++i) dst[i] = src[i];
}

uint16_t larativa_net_checksum(const void *data, size_t length) {
    if (!data) return 0xFFFFu;
    const uint8_t *bytes = (const uint8_t *)data;
    uint32_t sum = 0;
    size_t i = 0;
    while (i + 1u < length) {
        sum += ((uint32_t)bytes[i] << 8) | bytes[i + 1u];
        i += 2u;
    }
    if (i < length) sum += (uint32_t)bytes[i] << 8;
    while (sum >> 16) sum = (sum & 0xFFFFu) + (sum >> 16);
    return (uint16_t)~sum;
}

bool larativa_net_parse_ethernet(const void *frame, size_t length, larativa_ethernet_view_t *out_view) {
    if (!frame || !out_view || length < 14u || length > LARATIVA_NET_MAX_FRAME) return false;
    const uint8_t *p = (const uint8_t *)frame;
    copy_bytes(out_view->destination, p, 6u);
    copy_bytes(out_view->source, p + 6u, 6u);
    out_view->ether_type = read_be16(p + 12u);
    out_view->payload = p + 14u;
    out_view->payload_length = (uint16_t)(length - 14u);
    return true;
}

bool larativa_net_parse_arp(const void *payload, size_t length, uint16_t *out_operation,
                            uint8_t out_sender_mac[6], uint8_t out_sender_ipv4[4],
                            uint8_t out_target_ipv4[4]) {
    if (!payload || length < 28u) return false;
    const uint8_t *p = (const uint8_t *)payload;
    if (read_be16(p) != 1u || read_be16(p + 2u) != LARATIVA_ETHERTYPE_IPV4 ||
        p[4] != 6u || p[5] != 4u) return false;
    uint16_t operation = read_be16(p + 6u);
    if (operation != 1u && operation != 2u) return false;
    if (out_operation) *out_operation = operation;
    if (out_sender_mac) copy_bytes(out_sender_mac, p + 8u, 6u);
    if (out_sender_ipv4) copy_bytes(out_sender_ipv4, p + 14u, 4u);
    if (out_target_ipv4) copy_bytes(out_target_ipv4, p + 24u, 4u);
    return true;
}

bool larativa_net_parse_ipv4(const void *packet, size_t length, larativa_ipv4_view_t *out_view) {
    if (!packet || !out_view || length < 20u) return false;
    const uint8_t *p = (const uint8_t *)packet;
    uint8_t version = (uint8_t)(p[0] >> 4);
    uint8_t ihl_words = (uint8_t)(p[0] & 0x0Fu);
    if (version != 4u || ihl_words < 5u) return false;
    uint16_t header_length = (uint16_t)ihl_words * 4u;
    uint16_t total_length = read_be16(p + 2u);
    if (header_length > length || total_length < header_length || total_length > length) return false;
    if (larativa_net_checksum(p, header_length) != 0u) return false;
    if ((read_be16(p + 6u) & 0x3FFFu) != 0u) return false; /* fragments are not reassembled in M8 */
    copy_bytes(out_view->source, p + 12u, 4u);
    copy_bytes(out_view->destination, p + 16u, 4u);
    out_view->protocol = p[9];
    out_view->ttl = p[8];
    out_view->payload = p + header_length;
    out_view->payload_length = (uint16_t)(total_length - header_length);
    out_view->header_length = header_length;
    return true;
}

bool larativa_net_parse_udp(const larativa_ipv4_view_t *ip, larativa_udp_view_t *out_view) {
    if (!ip || !out_view || ip->protocol != LARATIVA_IPPROTO_UDP || ip->payload_length < 8u) return false;
    const uint8_t *p = ip->payload;
    uint16_t udp_length = read_be16(p + 4u);
    if (udp_length < 8u || udp_length > ip->payload_length) return false;
    out_view->source_port = read_be16(p);
    out_view->destination_port = read_be16(p + 2u);
    out_view->payload = p + 8u;
    out_view->payload_length = (uint16_t)(udp_length - 8u);
    return true;
}

static bool is_e1000_candidate(uint16_t vendor, uint16_t device) {
    if (vendor != 0x8086u) return false;
    switch (device) {
        case 0x100Eu: /* 82540EM, common QEMU e1000 */
        case 0x100Fu:
        case 0x1004u:
        case 0x10D3u:
        case 0x153Au:
        case 0x15B7u:
            return true;
        default:
            return false;
    }
}

bool larativa_net_init(void) {
    g_stats = (larativa_net_stats_t){0};
    for (uint32_t i = 0; i < larativa_pci_device_count(); ++i) {
        const larativa_pci_device_t *d = larativa_pci_get_device(i);
        if (!d || d->class_code != 0x02u) continue;
        if (d->subclass == 0x00u) {
            ++g_stats.ethernet_controllers;
            if (is_e1000_candidate(d->vendor_id, d->device_id)) ++g_stats.e1000_candidates;
        } else if (d->subclass == 0x80u) {
            ++g_stats.wifi_controllers;
        }
    }
    g_stats.protocol_core_ready = true;
    g_stats.dhcp_parser_ready = true;
    g_stats.dns_parser_ready = true;
    g_stats.tcp_state_core_ready = true;
    g_stats.tls_ready = false;
    g_stats.packet_io_ready = false;
    g_stats.state = (g_stats.ethernet_controllers || g_stats.wifi_controllers)
        ? LARATIVA_NET_DISCOVERED : LARATIVA_NET_READY_NO_DRIVER;
    g_stats.physical_link_active = false;
    larativa_serial_write("[NET] Ethernet/IPv4/ARP/UDP parsers initialized.\n");
    larativa_serial_write("[NET] DHCP/DNS parser and TCP connection-state core available; TLS is not enabled.\n");
    larativa_serial_write("[NET] PCI Ethernet controllers: "); larativa_serial_write_u64(g_stats.ethernet_controllers);
    larativa_serial_write("; e1000 candidates: "); larativa_serial_write_u64(g_stats.e1000_candidates);
    larativa_serial_write("; Wi-Fi controllers: "); larativa_serial_write_u64(g_stats.wifi_controllers); larativa_serial_write(".\n");
    larativa_serial_write("[NET] No NIC DMA backend is enabled in M8; link/network access remains offline.\n");
    return true;
}

void larativa_net_get_stats(larativa_net_stats_t *out_stats) {
    if (out_stats) *out_stats = g_stats;
}
