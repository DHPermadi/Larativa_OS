# Release Process

1. Use the single root `CHANGELOG.md` for all milestone history.
2. Run `bash tools/validate_release_m8_5.sh` before marking M8.5 accepted. The gate clean-builds EFI, runs all static validators and host tests, then requires QEMU + OVMF scheduler/IPC runtime regression.
3. Archive `build/BOOTX64.EFI` SHA-256, `build/qemu_m8_4/serial.log`, `build/qemu_m8_4/qemu.log`, and the exact source commit with each accepted runtime result.
4. Do not claim runtime success from compile, static checks, or host tests alone.
5. M9 interrupt input, M10 user mode, M11 persistent write/recovery storage, M12 USB HID, and M13 network transport remain gated behind their preceding acceptance tests.
6. Keep Wi-Fi radio, HDA/AC'97 DMA, and vendor GPU acceleration deferred until the kernel, input, user isolation, and storage paths are stable.
