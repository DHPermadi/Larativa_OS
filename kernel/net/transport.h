#ifndef LARATIVA_NET_TRANSPORT_H
#define LARATIVA_NET_TRANSPORT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define LARATIVA_DHCP_MAGIC_COOKIE 0x63825363u

typedef struct {
    bool has_message_type;
    bool has_subnet_mask;
    bool has_router;
    bool has_dns;
    bool has_lease;
    bool has_server_identifier;
    uint8_t message_type;
    uint32_t subnet_mask_be;
    uint32_t router_be;
    uint32_t dns_be;
    uint32_t lease_seconds;
    uint32_t server_identifier_be;
} larativa_dhcp_options_t;

/* Accept only a reply matching the outstanding BOOTP transaction and client hardware address. */
bool larativa_dhcp_parse_options(const void *packet, size_t length, uint32_t expected_xid,
                                 const uint8_t expected_chaddr[6], larativa_dhcp_options_t *out);
bool larativa_dns_parse_a_response(const void *packet, size_t length, uint16_t expected_id,
                                   uint8_t out_ipv4[4], uint32_t *out_ttl);

typedef enum {
    LARATIVA_TCP_CLOSED = 0,
    LARATIVA_TCP_SYN_SENT,
    LARATIVA_TCP_ESTABLISHED,
    LARATIVA_TCP_FIN_WAIT_1,
    LARATIVA_TCP_FIN_WAIT_2,
    LARATIVA_TCP_CLOSING,
    LARATIVA_TCP_CLOSE_WAIT,
    LARATIVA_TCP_LAST_ACK,
    LARATIVA_TCP_TIME_WAIT
} larativa_tcp_state_t;

enum {
    LARATIVA_TCP_FIN = 0x01u,
    LARATIVA_TCP_SYN = 0x02u,
    LARATIVA_TCP_RST = 0x04u,
    LARATIVA_TCP_PSH = 0x08u,
    LARATIVA_TCP_ACK = 0x10u
};

typedef struct {
    larativa_tcp_state_t state;
    uint16_t local_port;
    uint16_t remote_port;
    uint32_t send_unacknowledged;
    uint32_t send_next;
    uint32_t receive_next;
} larativa_tcp_connection_t;

void larativa_tcp_init(larativa_tcp_connection_t *connection, uint16_t local_port,
                       uint16_t remote_port, uint32_t initial_sequence);
bool larativa_tcp_start_connect(larativa_tcp_connection_t *connection);
bool larativa_tcp_close(larativa_tcp_connection_t *connection);
bool larativa_tcp_on_segment(larativa_tcp_connection_t *connection, uint8_t flags,
                             uint32_t sequence, uint32_t acknowledgement);

#endif
