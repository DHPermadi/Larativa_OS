#include "wifi_core.h"

static uint16_t le16(const uint8_t *p) { return (uint16_t)(p[0] | ((uint16_t)p[1] << 8)); }
static void cp(uint8_t *d, const uint8_t *s, size_t n) { for (size_t i = 0; i < n; ++i) d[i] = s[i]; }

bool larativa_wifi_parse_management(const void *frame, size_t length, larativa_wifi_mgmt_view_t *out_view) {
    if (!frame || !out_view || length < 24u) return false;
    const uint8_t *p = (const uint8_t *)frame;
    uint16_t fc = le16(p);
    uint8_t type = (uint8_t)((fc >> 2) & 3u);
    uint8_t subtype = (uint8_t)((fc >> 4) & 15u);
    if (type != 0u || (subtype != 8u && subtype != 5u)) return false; /* beacon/probe response */
    if (length < 36u) return false;
    out_view->frame_type = type;
    out_view->subtype = subtype;
    cp(out_view->bssid, p + 16u, 6u);
    out_view->beacon_interval = le16(p + 32u);
    out_view->capabilities = le16(p + 34u);
    out_view->ssid_length = 0;
    out_view->ssid[0] = 0;
    size_t offset = 36u;
    while (offset + 2u <= length) {
        uint8_t id = p[offset];
        uint8_t ie_length = p[offset + 1u];
        offset += 2u;
        if (offset + ie_length > length) return false;
        if (id == 0u) {
            uint8_t n = ie_length > 32u ? 32u : ie_length;
            cp(out_view->ssid, p + offset, n);
            out_view->ssid[n] = 0;
            out_view->ssid_length = n;
        }
        offset += ie_length;
    }
    return offset == length;
}
