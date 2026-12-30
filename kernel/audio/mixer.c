#include "audio.h"

static int16_t saturate_s16(int32_t value) {
    if (value > 32767) return 32767;
    if (value < -32768) return -32768;
    return (int16_t)value;
}

void larativa_audio_mix_s16_stereo(const int16_t *a, const int16_t *b,
                                   int16_t *out, size_t frames, uint8_t gain_a, uint8_t gain_b) {
    if (!out) return;
    for (size_t i = 0; i < frames * 2u; ++i) {
        int32_t av = a ? ((int32_t)a[i] * gain_a) / 255 : 0;
        int32_t bv = b ? ((int32_t)b[i] * gain_b) / 255 : 0;
        out[i] = saturate_s16(av + bv);
    }
}
