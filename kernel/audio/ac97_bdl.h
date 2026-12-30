#ifndef LARATIVA_AC97_BDL_H
#define LARATIVA_AC97_BDL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define LARATIVA_AC97_BDL_MAX 32u
#define LARATIVA_AC97_BDL_IOC (1u << 15)

typedef struct __attribute__((packed)) {
    uint32_t buffer_physical;
    uint16_t sample_count;
    uint16_t control;
} larativa_ac97_bdl_entry_t;

_Static_assert(sizeof(larativa_ac97_bdl_entry_t) == 8u, "AC97 BDL entry must be 8 bytes");

bool larativa_ac97_bdl_build(larativa_ac97_bdl_entry_t *entries, size_t capacity,
                             uint64_t buffer_physical, uint64_t buffer_bytes,
                             uint32_t bytes_per_entry, size_t *out_count);

#endif
