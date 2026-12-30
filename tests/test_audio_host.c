#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include "../kernel/audio/audio.h"
int main(void) {
    const int16_t a[6] = {1000, -1000, 20000, -20000, 32767, -32768};
    const int16_t b[6] = {1000, -1000, 20000, -20000, 32767, -32768};
    int16_t out[6] = {0};
    larativa_audio_mix_s16_stereo(a, b, out, 3, 255, 255);
    assert(out[0] == 2000 && out[1] == -2000);
    assert(out[2] == 32767 && out[3] == -32768);
    assert(out[4] == 32767 && out[5] == -32768);
    larativa_audio_mix_s16_stereo(a, NULL, out, 3, 128, 255);
    assert(out[0] == 501 && out[1] == -501);
    puts("PASS: stereo S16 mixer gain, null stream and saturation");
    return 0;
}
