#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include "../kernel/net/net.h"
#include "../kernel/bus/pci/pci.h"

uint32_t larativa_pci_device_count(void) { return 0; }
const larativa_pci_device_t *larativa_pci_get_device(uint32_t index) { (void)index; return 0; }
void larativa_serial_write(const char *text) { (void)text; }
void larativa_serial_write_u64(uint64_t value) { (void)value; }

static void be16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)(v >> 8); p[1] = (uint8_t)v; }
static uint16_t checksum(const uint8_t *p, unsigned n) {
    uint32_t sum = 0; unsigned i = 0;
    while (i + 1u < n) { sum += ((uint32_t)p[i] << 8) | p[i + 1u]; i += 2u; }
    if (i < n) sum += (uint32_t)p[i] << 8;
    while (sum >> 16) sum = (sum & 0xFFFFu) + (sum >> 16);
    return (uint16_t)~sum;
}
int main(void) {
    uint8_t frame[14 + 20 + 8 + 4] = {0};
    frame[0] = 0xFF; frame[6] = 0x02; frame[12] = 0x08; frame[13] = 0x00;
    uint8_t *ip = frame + 14;
    ip[0] = 0x45; be16(ip + 2, 32); ip[8] = 64; ip[9] = 17;
    ip[12] = 192; ip[13] = 168; ip[14] = 1; ip[15] = 10;
    ip[16] = 192; ip[17] = 168; ip[18] = 1; ip[19] = 1;
    be16(ip + 10, checksum(ip, 20));
    uint8_t *udp = ip + 20; be16(udp, 1234); be16(udp + 2, 53); be16(udp + 4, 12);
    udp[8] = 'd'; udp[9] = 'h'; udp[10] = 'p'; udp[11] = '!';
    larativa_ethernet_view_t eth;
    assert(larativa_net_parse_ethernet(frame, sizeof(frame), &eth));
    assert(eth.ether_type == LARATIVA_ETHERTYPE_IPV4 && eth.payload_length == 32);
    larativa_ipv4_view_t parsed_ip;
    assert(larativa_net_parse_ipv4(eth.payload, eth.payload_length, &parsed_ip));
    assert(parsed_ip.protocol == LARATIVA_IPPROTO_UDP && parsed_ip.ttl == 64);
    larativa_udp_view_t parsed_udp;
    assert(larativa_net_parse_udp(&parsed_ip, &parsed_udp));
    assert(parsed_udp.source_port == 1234 && parsed_udp.destination_port == 53);
    assert(parsed_udp.payload_length == 4 && parsed_udp.payload[0] == 'd');
    ip[10] ^= 1u;
    assert(!larativa_net_parse_ipv4(eth.payload, eth.payload_length, &parsed_ip));
    assert(!larativa_net_parse_ethernet(frame, 13, &eth));
    uint8_t arp[28] = {0}; be16(arp, 1); be16(arp + 2, 0x0800); arp[4] = 6; arp[5] = 4; be16(arp + 6, 1);
    arp[8] = 0x02; arp[14] = 192; arp[15] = 168; arp[16] = 1; arp[17] = 9;
    arp[24] = 192; arp[25] = 168; arp[26] = 1; arp[27] = 1;
    uint16_t op = 0; uint8_t mac[6], sip[4], tip[4];
    assert(larativa_net_parse_arp(arp, sizeof(arp), &op, mac, sip, tip));
    assert(op == 1 && mac[0] == 2 && sip[3] == 9 && tip[3] == 1);
    arp[4] = 5; assert(!larativa_net_parse_arp(arp, sizeof(arp), NULL, NULL, NULL, NULL));
    puts("PASS: Ethernet/ARP/IPv4/UDP parser bounds, checksums and malformed packets");
    return 0;
}
