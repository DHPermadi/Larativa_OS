#ifndef LARATIVA_NET_H
#define LARATIVA_NET_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define LARATIVA_ETH_ADDR_LEN 6u
#define LARATIVA_NET_MAX_FRAME 1518u
#define LARATIVA_ETHERTYPE_IPV4 0x0800u
#define LARATIVA_ETHERTYPE_ARP  0x0806u
#define LARATIVA_IPPROTO_UDP 17u

typedef enum {
    LARATIVA_NET_DOWN = 0,
    LARATIVA_NET_DISCOVERED = 1,
    LARATIVA_NET_READY_NO_DRIVER = 2
} larativa_net_state_t;

typedef struct {
    uint16_t ether_type;
    uint8_t destination[6];
    uint8_t source[6];
    const uint8_t *payload;
    uint16_t payload_length;
} larativa_ethernet_view_t;

typedef struct {
    uint8_t source[4];
    uint8_t destination[4];
    uint8_t protocol;
    uint8_t ttl;
    const uint8_t *payload;
    uint16_t payload_length;
    uint16_t header_length;
} larativa_ipv4_view_t;

typedef struct {
    uint16_t source_port;
    uint16_t destination_port;
    const uint8_t *payload;
    uint16_t payload_length;
} larativa_udp_view_t;

typedef struct {
    larativa_net_state_t state;
    uint32_t ethernet_controllers;
    uint32_t wifi_controllers;
    uint32_t e1000_candidates;
    uint32_t frames_validated;
    uint32_t frames_rejected;
    bool protocol_core_ready;
    bool dhcp_parser_ready;
    bool dns_parser_ready;
    bool tcp_state_core_ready;
    bool tls_ready;
    bool packet_io_ready;
    bool physical_link_active;
} larativa_net_stats_t;

bool larativa_net_init(void);
void larativa_net_get_stats(larativa_net_stats_t *out_stats);
uint16_t larativa_net_checksum(const void *data, size_t length);
bool larativa_net_parse_ethernet(const void *frame, size_t length, larativa_ethernet_view_t *out_view);
bool larativa_net_parse_arp(const void *payload, size_t length, uint16_t *out_operation,
                            uint8_t out_sender_mac[6], uint8_t out_sender_ipv4[4],
                            uint8_t out_target_ipv4[4]);
bool larativa_net_parse_ipv4(const void *packet, size_t length, larativa_ipv4_view_t *out_view);
bool larativa_net_parse_udp(const larativa_ipv4_view_t *ip, larativa_udp_view_t *out_view);

#endif
