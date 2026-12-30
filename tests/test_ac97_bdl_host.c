#include <assert.h>
#include <stdio.h>
#include "../kernel/audio/ac97_bdl.h"

int main(void) {
    larativa_ac97_bdl_entry_t entries[LARATIVA_AC97_BDL_MAX];
    size_t count = 0;
    assert(larativa_ac97_bdl_build(entries, LARATIVA_AC97_BDL_MAX,
                                   0x100000u, 16384u, 4096u, &count));
    assert(count == 4u);
    for (size_t i = 0; i < count; ++i) {
        assert(entries[i].buffer_physical == 0x100000u + i * 4096u);
        assert(entries[i].sample_count == 2048u);
        assert(entries[i].control == (i == 3u ? LARATIVA_AC97_BDL_IOC : 0u));
    }
    assert(!larativa_ac97_bdl_build(entries, 3u, 0x100000u, 16384u, 4096u, &count));
    assert(!larativa_ac97_bdl_build(entries, LARATIVA_AC97_BDL_MAX, 0x100000000ULL, 4096u, 4096u, &count));
    assert(!larativa_ac97_bdl_build(entries, LARATIVA_AC97_BDL_MAX, 0x100000u, 3u, 4096u, &count));
    puts("PASS: AC97 BDL layout, 32-bit DMA bounds, sample counts, IOC final descriptor and invalid inputs");
    return 0;
}
