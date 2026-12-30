# M8 — Network, Audio, GPU & Browser Foundations

## Purpose

M8 adds reusable software foundations and hardware discovery while deliberately leaving DMA-backed hardware paths disabled until memory mapping and device isolation are validated in a UEFI VM.

## Network

Files: `kernel/net/net.c`, `net.h`, `wifi_core.c`, `wifi_core.h`.

- Ethernet II frame decoder with length cap and EtherType extraction.
- ARP parser limited to Ethernet/IPv4 address geometry and request/reply operations.
- IPv4 parser validates version, IHL, total length, header checksum and rejects fragments (reassembly is not available).
- UDP parser validates the UDP length against its IPv4 payload.
- PCI scan categorizes Ethernet and Wi-Fi controller classes and reports common Intel e1000 device candidates.
- Wi-Fi parser validates beacon/probe-response management frames and bounded information elements, including SSID.

Not implemented: NIC RX/TX DMA rings, PHY/link negotiation, packet queue, DHCP, DNS resolver, TCP, TLS, 802.11 radio firmware, scan/association, WPA2/WPA3. Network state is intentionally reported offline.

## Audio

Files: `kernel/audio/audio.c`, `audio.h`, `mixer.c`.

- Stereo signed-16-bit software mixing with two gains and saturating output.
- PCI discovery for HDA and AC'97 controller classes.
- Bounded PIT channel-2/legacy PC-speaker tone API for simple alerts.

Not implemented: HDA/AC'97 codec verb setup, DMA buffers/rings, PCM stream start/stop, hardware sample clock, capture, mixer controls, or interrupt-driven audio. `pcm_playback_ready` stays false. The PC-speaker tone API is not a replacement for full sound playback.

## GPU/display

File: `kernel/display/gpu.c`.

- PCI display-controller inventory and vendor identification.
- Existing UEFI GOP software framebuffer path is reported as the rendering backend.
- Hardware acceleration is explicitly false.

Not implemented: vendor GPU drivers, command submission, VRAM management, modesetting after boot, hardware 2D/3D, shaders, compositing acceleration, or vsync. Do not describe M8 as GPU-accelerated.

## Browser

Files: `kernel/browser/browser.c`, `browser_service.c`, `browser.h`.

- Small bounded HTML text parser for title, headings, paragraphs, line breaks, lists, text, basic entities and link href extraction.
- HTTP/HTTPS URL parser with host/path/port validation.
- HTTP response status/header-boundary parser for future transport integration.
- Built-in welcome page and optional local VFS `/tmp/home.html` load.
- Desktop browser window opened by F3 or taskbar WEB.

Not implemented: TCP sockets, DNS, TLS/certificate validation, HTTP request/redirect/cache engine, JavaScript, CSS cascade, layout/reflow, image decoding, forms, cookies, downloads or extensions. URL and HTTP parsers are not connected to a network transport.

## Tests

`tests/run_m8_host_tests.sh` covers:

- Ethernet/ARP/IPv4/UDP parsing, IPv4 checksum and malformed bounds.
- 802.11 beacon/probe-response parsing and IE bounds.
- Stereo S16 gain and saturation.
- HTML subset, links, URL validation and HTTP response boundaries.

`tools/check_m8_platform.py` checks source integration, build scripts and EFI binary structure. `tools/analyze_m8.sh` runs Clang Static Analyzer on M8 files.

## Runtime gate

No QEMU/OVMF or physical hardware run was performed for this package. Before any NIC/audio DMA backend is enabled, implement and validate an explicit DMA-safe physical/virtual mapping policy, IOMMU configuration, device reset/timeout handling, and interrupt routing. GPU vendor support requires a separate per-vendor driver program.
