#include "transport.h"

static uint16_t read_be16(const uint8_t *p) {
    return (uint16_t)(((uint16_t)p[0] << 8) | p[1]);
}

static uint32_t read_be32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8) | p[3];
}

static bool seq_before(uint32_t a, uint32_t b) { return (int32_t)(a - b) < 0; }
static bool seq_after(uint32_t a, uint32_t b) { return (int32_t)(a - b) > 0; }

static void copy_bytes(uint8_t *dst, const uint8_t *src, size_t count) {
    for (size_t i = 0; i < count; ++i) dst[i] = src[i];
}

static bool decode_dns_name(const uint8_t *packet, size_t length, size_t offset,
                            char output[256], size_t *consumed_out) {
    if (!packet || !output || !consumed_out || offset >= length) return false;
    size_t cursor = offset, consumed = 0, out = 0;
    bool jumped = false;
    for (uint32_t hops = 0; hops < 32u; ++hops) {
        if (cursor >= length) return false;
        uint8_t label = packet[cursor];
        if ((label & 0xC0u) == 0xC0u) {
            if (cursor + 1u >= length) return false;
            size_t pointer = (size_t)(((label & 0x3Fu) << 8) | packet[cursor + 1u]);
            if (pointer >= length || pointer == cursor) return false;
            if (!jumped) consumed += 2u;
            cursor = pointer;
            jumped = true;
            continue;
        }
        if ((label & 0xC0u) != 0u || label > 63u) return false;
        ++cursor;
        if (!jumped) ++consumed;
        if (label == 0u) {
            if (out == 0u) output[out++] = '.';
            output[out] = '\0';
            *consumed_out = consumed;
            return true;
        }
        if (cursor + label > length || out + label + 1u >= 256u) return false;
        for (uint32_t i = 0; i < label; ++i) {
            uint8_t ch = packet[cursor++];
            if (ch >= 'A' && ch <= 'Z') ch = (uint8_t)(ch - 'A' + 'a');
            output[out++] = (char)ch;
        }
        if (!jumped) consumed += label;
        output[out++] = '.';
    }
    return false;
}

static bool names_equal(const char *a, const char *b) {
    if (!a || !b) return false;
    while (*a && *b) {
        if (*a != *b) return false;
        ++a; ++b;
    }
    return *a == *b;
}

bool larativa_dhcp_parse_options(const void *packet_data, size_t length,
                                 uint32_t expected_xid, const uint8_t expected_chaddr[6],
                                 larativa_dhcp_options_t *out) {
    if (!packet_data || !expected_chaddr || !out || length < 240u) return false;
    const uint8_t *packet = (const uint8_t *)packet_data;
    /* BOOTREPLY, Ethernet hardware, six-byte hardware address, magic cookie. */
    if (packet[0] != 2u || packet[1] != 1u || packet[2] != 6u ||
        read_be32(packet + 4u) != expected_xid ||
        read_be32(packet + 236u) != LARATIVA_DHCP_MAGIC_COOKIE) return false;
    for (uint32_t i = 0; i < 6u; ++i) if (packet[28u + i] != expected_chaddr[i]) return false;
    *out = (larativa_dhcp_options_t){0};
    size_t cursor = 240u;
    bool ended = false;
    while (cursor < length) {
        uint8_t code = packet[cursor++];
        if (code == 0u) continue; /* Pad. */
        if (code == 255u) { ended = true; break; }
        if (cursor >= length) return false;
        uint8_t option_length = packet[cursor++];
        if ((size_t)option_length > length - cursor) return false;
        const uint8_t *value = packet + cursor;
        switch (code) {
            case 1u:
                if (option_length != 4u) return false;
                out->subnet_mask_be = read_be32(value); out->has_subnet_mask = true; break;
            case 3u:
                if (option_length < 4u || (option_length & 3u)) return false;
                out->router_be = read_be32(value); out->has_router = true; break;
            case 6u:
                if (option_length < 4u || (option_length & 3u)) return false;
                out->dns_be = read_be32(value); out->has_dns = true; break;
            case 51u:
                if (option_length != 4u) return false;
                out->lease_seconds = read_be32(value); out->has_lease = true; break;
            case 53u:
                if (option_length != 1u || value[0] < 1u || value[0] > 8u) return false;
                out->message_type = value[0]; out->has_message_type = true; break;
            case 54u:
                if (option_length != 4u) return false;
                out->server_identifier_be = read_be32(value); out->has_server_identifier = true; break;
            default: break; /* Unknown options are safely skipped. */
        }
        cursor += option_length;
    }
    return ended && out->has_message_type;
}

bool larativa_dns_parse_a_response(const void *packet_data, size_t length, uint16_t expected_id,
                                   uint8_t out_ipv4[4], uint32_t *out_ttl) {
    if (!packet_data || !out_ipv4 || length < 12u) return false;
    const uint8_t *packet = (const uint8_t *)packet_data;
    if (read_be16(packet) != expected_id) return false;
    uint16_t flags = read_be16(packet + 2u);
    if (!(flags & 0x8000u) || (flags & 0x7800u) || (flags & 0x0200u) || (flags & 0x000Fu)) return false;
    uint16_t questions = read_be16(packet + 4u), answers = read_be16(packet + 6u);
    if (questions != 1u || answers == 0u) return false;
    char question_name[256];
    size_t consumed = 0;
    if (!decode_dns_name(packet, length, 12u, question_name, &consumed)) return false;
    size_t cursor = 12u + consumed;
    if (cursor + 4u > length || read_be16(packet + cursor) != 1u ||
        read_be16(packet + cursor + 2u) != 1u) return false;
    cursor += 4u;
    for (uint16_t i = 0; i < answers; ++i) {
        char answer_name[256];
        size_t owner_consumed = 0;
        if (!decode_dns_name(packet, length, cursor, answer_name, &owner_consumed)) return false;
        cursor += owner_consumed;
        if (cursor + 10u > length) return false;
        uint16_t type = read_be16(packet + cursor);
        uint16_t class_code = read_be16(packet + cursor + 2u);
        uint32_t ttl = read_be32(packet + cursor + 4u);
        uint16_t rdlength = read_be16(packet + cursor + 8u);
        cursor += 10u;
        if ((size_t)rdlength > length - cursor) return false;
        if (type == 1u && class_code == 1u && rdlength == 4u && names_equal(answer_name, question_name)) {
            copy_bytes(out_ipv4, packet + cursor, 4u);
            if (out_ttl) *out_ttl = ttl;
            return true;
        }
        cursor += rdlength;
    }
    return false;
}

void larativa_tcp_init(larativa_tcp_connection_t *connection, uint16_t local_port,
                       uint16_t remote_port, uint32_t initial_sequence) {
    if (!connection) return;
    *connection = (larativa_tcp_connection_t){0};
    connection->state = LARATIVA_TCP_CLOSED;
    connection->local_port = local_port;
    connection->remote_port = remote_port;
    connection->send_unacknowledged = initial_sequence;
    connection->send_next = initial_sequence;
}

bool larativa_tcp_start_connect(larativa_tcp_connection_t *connection) {
    if (!connection || connection->state != LARATIVA_TCP_CLOSED) return false;
    connection->state = LARATIVA_TCP_SYN_SENT;
    ++connection->send_next; /* SYN consumes one sequence number. */
    return true;
}

bool larativa_tcp_close(larativa_tcp_connection_t *connection) {
    if (!connection) return false;
    if (connection->state == LARATIVA_TCP_ESTABLISHED) {
        connection->state = LARATIVA_TCP_FIN_WAIT_1;
        ++connection->send_next;
        return true;
    }
    if (connection->state == LARATIVA_TCP_CLOSE_WAIT) {
        connection->state = LARATIVA_TCP_LAST_ACK;
        ++connection->send_next;
        return true;
    }
    return false;
}

bool larativa_tcp_on_segment(larativa_tcp_connection_t *connection, uint8_t flags,
                             uint32_t sequence, uint32_t acknowledgement) {
    if (!connection || connection->state == LARATIVA_TCP_CLOSED) return false;
    if (flags & LARATIVA_TCP_RST) {
        /* Minimal synchronized-state RST policy: exact RCV.NXT in established/closing
           states, or a matching ACK for SYN-SENT. No receive-window model exists yet. */
        if (connection->state == LARATIVA_TCP_SYN_SENT) {
            if (!(flags & LARATIVA_TCP_ACK) || acknowledgement != connection->send_next) return false;
        } else if (sequence != connection->receive_next) {
            return false;
        }
        connection->state = LARATIVA_TCP_CLOSED;
        return true;
    }
    if (connection->state == LARATIVA_TCP_SYN_SENT) {
        if ((flags & (LARATIVA_TCP_SYN | LARATIVA_TCP_ACK)) !=
            (LARATIVA_TCP_SYN | LARATIVA_TCP_ACK) || acknowledgement != connection->send_next) return false;
        connection->send_unacknowledged = acknowledgement;
        connection->receive_next = sequence + 1u;
        connection->state = LARATIVA_TCP_ESTABLISHED;
        return true;
    }
    if (flags & LARATIVA_TCP_ACK) {
        if (seq_before(acknowledgement, connection->send_unacknowledged) ||
            seq_after(acknowledgement, connection->send_next)) return false;
        connection->send_unacknowledged = acknowledgement;
    }
    if (flags & LARATIVA_TCP_FIN) {
        if (sequence != connection->receive_next) return false;
        ++connection->receive_next;
        if (connection->state == LARATIVA_TCP_ESTABLISHED) connection->state = LARATIVA_TCP_CLOSE_WAIT;
        else if (connection->state == LARATIVA_TCP_FIN_WAIT_1) connection->state = LARATIVA_TCP_CLOSING;
        else if (connection->state == LARATIVA_TCP_FIN_WAIT_2) connection->state = LARATIVA_TCP_TIME_WAIT;
    }
    if (connection->state == LARATIVA_TCP_FIN_WAIT_1 && connection->send_unacknowledged == connection->send_next)
        connection->state = LARATIVA_TCP_FIN_WAIT_2;
    if (connection->state == LARATIVA_TCP_CLOSING && connection->send_unacknowledged == connection->send_next)
        connection->state = LARATIVA_TCP_TIME_WAIT;
    if (connection->state == LARATIVA_TCP_LAST_ACK && connection->send_unacknowledged == connection->send_next)
        connection->state = LARATIVA_TCP_CLOSED;
    return true;
}
