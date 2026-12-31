#!/usr/bin/env python3
"""Static/source checks for M8 network/audio/GPU/browser foundations; not hardware runtime proof."""
from pathlib import Path
import struct

root = Path(__file__).resolve().parents[1]
read = lambda name: (root / name).read_text()
net_h, net_c = read("kernel/net/net.h"), read("kernel/net/net.c")
wifi_h, wifi_c = read("kernel/net/wifi_core.h"), read("kernel/net/wifi_core.c")
audio_h, audio_c, mixer = read("kernel/audio/audio.h"), read("kernel/audio/audio.c"), read("kernel/audio/mixer.c")
gpu_h, gpu_c = read("kernel/display/gpu.h"), read("kernel/display/gpu.c")
browser_h, browser_c, browser_service = read("kernel/browser/browser.h"), read("kernel/browser/browser.c"), read("kernel/browser/browser_service.c")
desktop, kernel = read("kernel/gui/desktop.c"), read("kernel/kernel.c")
build, build_ps = read("build.sh"), read("build.ps1")

checks = {
    "network core exposes Ethernet/ARP/IPv4/UDP decoders": all(x in net_h for x in ("parse_ethernet", "parse_arp", "parse_ipv4", "parse_udp")),
    "Ethernet parser checks frame bounds and EtherType": all(x in net_c for x in ("length < 14u", "LARATIVA_NET_MAX_FRAME", "read_be16(p + 12u)")),
    "ARP parser validates Ethernet/IPv4 address geometry and operation": all(x in net_c for x in ("read_be16(p) != 1u", "p[4] != 6u", "p[5] != 4u", "operation != 1u")),
    "IPv4 parser validates version, IHL, total length, checksum and fragments": all(x in net_c for x in ("version != 4u", "ihl_words < 5u", "total_length > length", "larativa_net_checksum(p, header_length) != 0u", "fragments are not reassembled")),
    "PCI discovery distinguishes Ethernet, Wi-Fi and known e1000 candidates": all(x in net_c for x in ("d->class_code != 0x02u", "d->subclass == 0x00u", "d->subclass == 0x80u", "0x100Eu")),
    "network explicitly reports NIC DMA backend and link remain disabled": "No NIC DMA backend is enabled in M8" in net_c and "physical_link_active = false" in net_c,
    "Wi-Fi core parses beacon/probe response and bounded SSID information elements": all(x in wifi_c for x in ("subtype != 8u && subtype != 5u", "length < 36u", "offset + ie_length > length", "id == 0u")),
    "audio provides native stereo S16 mixer with saturation": all(x in mixer for x in ("larativa_audio_mix_s16_stereo", "32767", "-32768")),
    "audio detects HDA/AC97 and has legacy PC-speaker tone path": all(x in audio_c for x in ("d->subclass == 0x03u", "d->subclass == 0x01u", "larativa_out8(0x43u", "larativa_audio_speaker_stop")),
    "audio documents PCM hardware stream is not yet enabled": "g_audio.pcm_playback_ready = false" in audio_c and "not enabled" in audio_c,
    "GPU identifies PCI display controllers and names common vendors": all(x in gpu_c for x in ("d->class_code != 0x03u", "0x8086u", "0x10DEu", "0x1002u")),
    "GPU path uses GOP software renderer and does not claim acceleration": all(x in gpu_c for x in ("software_renderer_ready = g_gpu.gop_framebuffer_available", "hardware_acceleration_ready = false", "not implemented in M8")),
    "browser parses HTML subset and common safe entities while skipping script/style text": all(x in browser_c for x in ("larativa_browser_parse_html", "&amp;", "&lt;", "&gt;", "skip_raw = !closing")),
    "browser validates HTTP/HTTPS URLs and port range": all(x in browser_c for x in ("http://", "https://", "port > 65535u", "host_len == 0u")),
    "browser parses HTTP response status and CRLF header boundary": all(x in browser_c for x in ("larativa_browser_parse_http_response", "p[0] == 'H'", "p[i + 2u] ==", "p[i + 3u] ==")),
    "browser service loads built-in page and optional VFS local file": all(x in browser_service for x in ("g_welcome_html", "larativa_vfs_read", "/tmp/home.html")),
    "browser clearly identifies local preview; network fetch not enabled": "live network navigation is not enabled in M8" in browser_service,
    "desktop integrates third browser window, taskbar and the current F3 key enum": all(x in desktop for x in ("WINDOW_BROWSER", "LARATIVA_KEY_F3", "LARATIVA BROWSER", "draw_browser_content", "taskbar_y")),
    "kernel initializes network/audio/browser/GPU subsystems": all(x in kernel for x in ("larativa_net_init", "larativa_audio_init", "larativa_browser_init", "larativa_gpu_init")),
    "both build scripts link every M8 source module": all(x in build for x in ("kernel/net/net.c", "kernel/net/wifi_core.c", "kernel/audio/audio.c", "kernel/audio/mixer.c", "kernel/display/gpu.c", "kernel/browser/browser.c", "kernel/browser/browser_service.c")) and all(x in build_ps for x in ("kernel\\net\\net.c", "kernel\\net\\wifi_core.c", "kernel\\audio\\audio.c", "kernel\\audio\\mixer.c", "kernel\\display\\gpu.c", "kernel\\browser\\browser.c", "kernel\\browser\\browser_service.c")),
    "no Windows or Linux kernel is linked": all(x not in build + build_ps for x in ("ntoskrnl", "vmlinux")),
}
for name, passed in checks.items():
    print(("PASS" if passed else "FAIL") + ": " + name)
assert all(checks.values()), "One or more M8 source checks failed"

binary = root / "build/BOOTX64.EFI"
data = binary.read_bytes()
pe = struct.unpack_from("<I", data, 0x3C)[0]
assert data[pe:pe+4] == b"PE\0\0"
coff = pe + 4
machine = struct.unpack_from("<H", data, coff)[0]
opt = coff + 20
magic = struct.unpack_from("<H", data, opt)[0]
subsystem = struct.unpack_from("<H", data, opt + 68)[0]
assert machine == 0x8664 and magic == 0x20B and subsystem == 10
num_dirs = struct.unpack_from("<I", data, opt + 108)[0]
if num_dirs > 1:
    imports_rva, imports_size = struct.unpack_from("<II", data, opt + 108 + 4 + 8)
    assert imports_rva == 0 and imports_size == 0
print(f"PASS: EFI AMD64 PE32+ EFI application with no external imports ({len(data):,} bytes)")
print("NOTE: NIC, Wi-Fi, HDA/AC97, GPU acceleration, and live TCP/TLS browsing still need specific drivers and UEFI hardware/VM runtime testing.")
