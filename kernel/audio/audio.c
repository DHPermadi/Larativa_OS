#include "audio.h"
#include "../bus/pci/pci.h"
#include "../arch/x86_64/cpu.h"
#include "../include/larativa_kernel.h"

#define PIT_INPUT_HZ 1193182u
static larativa_audio_stats_t g_audio;

bool larativa_audio_init(void) {
    g_audio = (larativa_audio_stats_t){0};
    for (uint32_t i = 0; i < larativa_pci_device_count(); ++i) {
        const larativa_pci_device_t *d = larativa_pci_get_device(i);
        if (!d || d->class_code != 0x04u) continue;
        if (d->subclass == 0x03u) ++g_audio.hda_controllers;
        else if (d->subclass == 0x01u) ++g_audio.ac97_controllers;
    }
    g_audio.mixer_ready = true;
    g_audio.speaker_available = true; /* Legacy PIT channel 2/PC speaker path; hardware presence cannot be probed safely. */
    if (g_audio.hda_controllers) g_audio.backend = LARATIVA_AUDIO_BACKEND_HDA_DETECTED;
    else if (g_audio.ac97_controllers) g_audio.backend = LARATIVA_AUDIO_BACKEND_AC97_DETECTED;
    else g_audio.backend = LARATIVA_AUDIO_BACKEND_PC_SPEAKER;
    /* No HDA/AC97 bus-mastering stream is enabled until DMA buffers and codec setup are implemented. */
    g_audio.pcm_playback_ready = false;
    larativa_serial_write("[AUDIO] Native PCM mixer initialized (stereo S16 software mixer).\n");
    larativa_serial_write("[AUDIO] HDA controllers: "); larativa_serial_write_u64(g_audio.hda_controllers);
    larativa_serial_write("; AC97 controllers: "); larativa_serial_write_u64(g_audio.ac97_controllers);
    larativa_serial_write(".\n");
    larativa_serial_write("[AUDIO] Hardware PCM streaming is not enabled; legacy PC-speaker tone API is available.\n");
    return true;
}

void larativa_audio_get_stats(larativa_audio_stats_t *out_stats) {
    if (out_stats) *out_stats = g_audio;
}

void larativa_audio_beep(uint32_t frequency_hz, uint32_t duration_ms) {
    if (!g_audio.speaker_available || frequency_hz < 20u || frequency_hz > 20000u || duration_ms == 0u) return;
    uint32_t divisor = PIT_INPUT_HZ / frequency_hz;
    if (divisor == 0u || divisor > 65535u) return;
    larativa_out8(0x43u, 0xB6u);
    larativa_out8(0x42u, (uint8_t)(divisor & 0xFFu));
    larativa_out8(0x42u, (uint8_t)(divisor >> 8));
    uint8_t gate = larativa_in8(0x61u);
    larativa_out8(0x61u, (uint8_t)(gate | 0x03u));
    /* Bounded busy wait only for an explicitly requested short alert. */
    uint64_t loops = (uint64_t)duration_ms * 12000ULL;
    if (loops > 12000000ULL) loops = 12000000ULL;
    for (volatile uint64_t i = 0; i < loops; ++i) __asm__ __volatile__("pause");
    larativa_audio_speaker_stop();
}

void larativa_audio_speaker_stop(void) {
    uint8_t gate = larativa_in8(0x61u);
    larativa_out8(0x61u, (uint8_t)(gate & (uint8_t)~0x03u));
}
