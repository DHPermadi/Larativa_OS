#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include "../kernel/net/wifi_core.h"
int main(void) {
    uint8_t frame[24 + 12 + 2 + 4] = {0};
    frame[0] = 0x80; /* beacon, management frame */
    for (unsigned i = 0; i < 6; ++i) frame[16 + i] = (uint8_t)(i + 1);
    frame[32] = 0x64; frame[33] = 0x00;
    frame[36] = 0; frame[37] = 4; frame[38] = 'D'; frame[39] = 'H'; frame[40] = 'P'; frame[41] = 'N';
    larativa_wifi_mgmt_view_t view;
    assert(larativa_wifi_parse_management(frame, sizeof(frame), &view));
    assert(view.subtype == 8 && view.ssid_length == 4 && view.ssid[0] == 'D' && view.ssid[3] == 'N');
    frame[37] = 30; assert(!larativa_wifi_parse_management(frame, sizeof(frame), &view));
    frame[0] = 0x08; assert(!larativa_wifi_parse_management(frame, sizeof(frame), &view));
    puts("PASS: 802.11 beacon/probe-response parser and information-element bounds");
    return 0;
}
