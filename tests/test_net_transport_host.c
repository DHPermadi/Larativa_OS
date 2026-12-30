#include <assert.h>
#include <stdio.h>
#include <stdint.h>
#include "../kernel/net/transport.h"

static void put_be16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)(v >> 8); p[1] = (uint8_t)v; }
static void put_be32(uint8_t *p, uint32_t v) { p[0]=(uint8_t)(v>>24);p[1]=(uint8_t)(v>>16);p[2]=(uint8_t)(v>>8);p[3]=(uint8_t)v; }

static size_t make_dhcp(uint8_t packet[260]) {
    for (size_t i=0;i<260;i++) packet[i]=0;
    packet[0]=2; packet[1]=1; packet[2]=6;
    put_be32(packet+4,0x12345678u);
    packet[28]=0x02; packet[29]=0x11; packet[30]=0x22;
    packet[31]=0x33; packet[32]=0x44; packet[33]=0x55;
    put_be32(packet+236,0x63825363u);
    size_t p=240;
    packet[p++]=53; packet[p++]=1; packet[p++]=2; /* DHCPOFFER */
    packet[p++]=1; packet[p++]=4; packet[p++]=255;packet[p++]=255;packet[p++]=255;packet[p++]=0;
    packet[p++]=3; packet[p++]=4; packet[p++]=192;packet[p++]=168;packet[p++]=1;packet[p++]=1;
    packet[p++]=6; packet[p++]=4; packet[p++]=1;packet[p++]=1;packet[p++]=1;packet[p++]=1;
    packet[p++]=51; packet[p++]=4; packet[p++]=0;packet[p++]=0;packet[p++]=0x0E;packet[p++]=0x10;
    packet[p++]=54; packet[p++]=4; packet[p++]=192;packet[p++]=168;packet[p++]=1;packet[p++]=1;
    packet[p++]=255;
    return p;
}

static size_t make_dns(uint8_t packet[128]) {
    for (size_t i=0;i<128;i++) packet[i]=0;
    put_be16(packet,0x1234); put_be16(packet+2,0x8180);
    put_be16(packet+4,1); put_be16(packet+6,1);
    size_t p=12;
    packet[p++]=3;packet[p++]='w';packet[p++]='w';packet[p++]='w';
    packet[p++]=7;packet[p++]='e';packet[p++]='x';packet[p++]='a';packet[p++]='m';packet[p++]='p';packet[p++]='l';packet[p++]='e';
    packet[p++]=3;packet[p++]='c';packet[p++]='o';packet[p++]='m';packet[p++]=0;
    put_be16(packet+p,1);p+=2;put_be16(packet+p,1);p+=2;
    packet[p++]=0xC0;packet[p++]=0x0C; /* answer owner points to question */
    put_be16(packet+p,1);p+=2;put_be16(packet+p,1);p+=2;
    put_be32(packet+p,300);p+=4;put_be16(packet+p,4);p+=2;
    packet[p++]=93;packet[p++]=184;packet[p++]=216;packet[p++]=34;
    return p;
}

int main(void) {
    uint8_t dhcp[260];
    size_t dhcp_len=make_dhcp(dhcp);
    larativa_dhcp_options_t options;
    const uint8_t expected_mac[6] = {0x02,0x11,0x22,0x33,0x44,0x55};
    assert(larativa_dhcp_parse_options(dhcp,dhcp_len,0x12345678u,expected_mac,&options));
    assert(!larativa_dhcp_parse_options(dhcp,dhcp_len,0x87654321u,expected_mac,&options));
    const uint8_t other_mac[6] = {0x02,0x11,0x22,0x33,0x44,0x56};
    assert(!larativa_dhcp_parse_options(dhcp,dhcp_len,0x12345678u,other_mac,&options));
    assert(options.has_message_type && options.message_type==2);
    assert(options.has_subnet_mask && options.subnet_mask_be==0xFFFFFF00u);
    assert(options.has_router && options.router_be==0xC0A80101u);
    assert(options.has_dns && options.dns_be==0x01010101u);
    assert(options.has_lease && options.lease_seconds==3600u);
    assert(options.has_server_identifier && options.server_identifier_be==0xC0A80101u);
    dhcp[dhcp_len-1]=0; assert(!larativa_dhcp_parse_options(dhcp,dhcp_len,0x12345678u,expected_mac,&options));

    uint8_t dns[128], address[4]; uint32_t ttl=0;
    size_t dns_len=make_dns(dns);
    assert(larativa_dns_parse_a_response(dns,dns_len,0x1234,address,&ttl));
    assert(address[0]==93 && address[1]==184 && address[2]==216 && address[3]==34 && ttl==300);
    assert(!larativa_dns_parse_a_response(dns,dns_len,0x1235,address,&ttl));
    dns[12]=0xC0;dns[13]=0x0C; /* self-referential compression pointer */
    assert(!larativa_dns_parse_a_response(dns,dns_len,0x1234,address,&ttl));

    larativa_tcp_connection_t tcp;
    larativa_tcp_init(&tcp,49152,443,1000);
    assert(larativa_tcp_start_connect(&tcp));
    assert(tcp.state==LARATIVA_TCP_SYN_SENT && tcp.send_next==1001);
    assert(larativa_tcp_on_segment(&tcp,LARATIVA_TCP_SYN|LARATIVA_TCP_ACK,5000,1001));
    assert(tcp.state==LARATIVA_TCP_ESTABLISHED && tcp.receive_next==5001);
    assert(larativa_tcp_close(&tcp));
    assert(tcp.state==LARATIVA_TCP_FIN_WAIT_1 && tcp.send_next==1002);
    assert(larativa_tcp_on_segment(&tcp,LARATIVA_TCP_ACK,5001,1002));
    assert(tcp.state==LARATIVA_TCP_FIN_WAIT_2);
    assert(larativa_tcp_on_segment(&tcp,LARATIVA_TCP_FIN|LARATIVA_TCP_ACK,5001,1002));
    assert(tcp.state==LARATIVA_TCP_TIME_WAIT && tcp.receive_next==5002);

    larativa_tcp_init(&tcp,49152,443,42);
    assert(larativa_tcp_start_connect(&tcp));
    assert(!larativa_tcp_on_segment(&tcp,LARATIVA_TCP_RST,0,0)); /* Bad reset ACK. */
    assert(tcp.state==LARATIVA_TCP_SYN_SENT);
    assert(larativa_tcp_on_segment(&tcp,LARATIVA_TCP_RST|LARATIVA_TCP_ACK,0,43));
    assert(tcp.state==LARATIVA_TCP_CLOSED);

    larativa_tcp_init(&tcp,49152,443,100);
    assert(larativa_tcp_start_connect(&tcp));
    assert(larativa_tcp_on_segment(&tcp,LARATIVA_TCP_SYN|LARATIVA_TCP_ACK,500,101));
    assert(!larativa_tcp_on_segment(&tcp,LARATIVA_TCP_RST,499,0)); /* Out-of-window reset. */
    assert(tcp.state==LARATIVA_TCP_ESTABLISHED);
    assert(larativa_tcp_on_segment(&tcp,LARATIVA_TCP_RST,501,0));
    assert(tcp.state==LARATIVA_TCP_CLOSED);
    puts("PASS: DHCP option bounds, DNS A response/compression safety, TCP handshake/close/RST state transitions");
    return 0;
}
