#ifndef LARATIVA_WIFI_CORE_H
#define LARATIVA_WIFI_CORE_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
typedef struct {
    uint8_t frame_type;
    uint8_t subtype;
    uint8_t bssid[6];
    uint8_t ssid[33];
    uint8_t ssid_length;
    uint16_t beacon_interval;
    uint16_t capabilities;
} larativa_wifi_mgmt_view_t;
bool larativa_wifi_parse_management(const void *frame, size_t length, larativa_wifi_mgmt_view_t *out_view);
#endif
