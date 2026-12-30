#include "ac97_bdl.h"

bool larativa_ac97_bdl_build(larativa_ac97_bdl_entry_t *entries, size_t capacity,
                             uint64_t buffer_physical, uint64_t buffer_bytes,
                             uint32_t bytes_per_entry, size_t *out_count) {
    if (!entries || !out_count || capacity == 0 || capacity > LARATIVA_AC97_BDL_MAX ||
        buffer_physical == 0 || buffer_physical > 0xFFFFFFFFULL || (buffer_physical & 1u) ||
        buffer_bytes == 0 || bytes_per_entry < 2u || (bytes_per_entry & 1u) ||
        buffer_bytes - 1u > 0xFFFFFFFFULL - buffer_physical) return false;
    size_t needed = (size_t)(((buffer_bytes - 1u) / bytes_per_entry) + 1u);
    if (needed == 0 || needed > capacity || needed > LARATIVA_AC97_BDL_MAX) return false;
    uint64_t offset = 0;
    for (size_t i = 0; i < needed; ++i) {
        uint64_t chunk = buffer_bytes - offset;
        if (chunk > bytes_per_entry) chunk = bytes_per_entry;
        if ((chunk & 1u) || chunk / 2u > 0xFFFFu || buffer_physical + offset > 0xFFFFFFFFULL)
            return false;
        entries[i].buffer_physical = (uint32_t)(buffer_physical + offset);
        entries[i].sample_count = (uint16_t)(chunk / 2u);
        entries[i].control = (i + 1u == needed) ? LARATIVA_AC97_BDL_IOC : 0u;
        offset += chunk;
    }
    *out_count = needed;
    return offset == buffer_bytes;
}
