#ifndef LARATIVA_AUDIO_H
#define LARATIVA_AUDIO_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
typedef enum {
    LARATIVA_AUDIO_BACKEND_NONE = 0,
    LARATIVA_AUDIO_BACKEND_PC_SPEAKER = 1,
    LARATIVA_AUDIO_BACKEND_HDA_DETECTED = 2,
    LARATIVA_AUDIO_BACKEND_AC97_DETECTED = 3
} larativa_audio_backend_t;
typedef struct {
    larativa_audio_backend_t backend;
    uint32_t hda_controllers;
    uint32_t ac97_controllers;
    bool mixer_ready;
    bool pcm_playback_ready;
    bool speaker_available;
} larativa_audio_stats_t;
bool larativa_audio_init(void);
void larativa_audio_get_stats(larativa_audio_stats_t *out_stats);
void larativa_audio_beep(uint32_t frequency_hz, uint32_t duration_ms);
void larativa_audio_speaker_stop(void);
void larativa_audio_mix_s16_stereo(const int16_t *a, const int16_t *b,
                                   int16_t *out, size_t frames, uint8_t gain_a, uint8_t gain_b);
#endif
