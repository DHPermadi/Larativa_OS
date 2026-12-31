# Build status — LARATIVA OS 0.10.5

Both build configurations completed with Clang 17.0.0 / LLD 17.0.0, target `x86_64-pc-win32-coff`, `/Brepro` enabled.

- Default EFI SHA-256: `33230e2d1a533dc0f046b5472c73082ff6e49a1af1900fd771dff53b656117e5`
- Task 2 LaraFS/VFS ELF reboot-test EFI SHA-256: `246cdf3dfc79a88498e62d7657ef127407dce74e845720dd6c197d658b199196`
- Task 2 special build options: `elf-loader-smoke: 1`, `larafs-elf-reboot-test: 1`.
- Default configuration was rebuilt afterward; `build/TOOLCHAIN.txt` confirms both test flags are disabled in the default image.

EFI compilation proves PE/COFF link success only. It does not replace the missing QEMU+OVMF two-boot runtime gate.
