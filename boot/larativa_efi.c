/*
 * LARATIVA OS - Stage 0 UEFI bring-up application
 * Copyright (c) 2026 LARATIVA OS contributors.
 *
 * This is a freestanding x86_64 UEFI application, not yet a complete OS.
 * It intentionally uses only UEFI console protocols and makes no disk writes.
 */
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

typedef uint64_t EFI_STATUS;
typedef uint32_t UINT32;
typedef uint16_t UINT16;
typedef uint64_t UINT64;
typedef uint16_t CHAR16;
typedef uint8_t UINT8;
typedef uint64_t UINTN;
typedef void *EFI_HANDLE;
typedef struct EFI_SYSTEM_TABLE EFI_SYSTEM_TABLE;

#if defined(__clang__) || defined(__GNUC__)
#  define EFIAPI __attribute__((ms_abi))
#else
#  define EFIAPI
#endif

typedef struct {
    UINT64 Signature;
    UINT32 Revision;
    UINT32 HeaderSize;
    UINT32 CRC32;
    UINT32 Reserved;
} EFI_TABLE_HEADER;

struct EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL;
typedef EFI_STATUS (EFIAPI *EFI_TEXT_RESET)(struct EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *, uint8_t);
typedef EFI_STATUS (EFIAPI *EFI_TEXT_OUTPUT_STRING)(struct EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *, CHAR16 *);
typedef EFI_STATUS (EFIAPI *EFI_TEXT_TEST_STRING)(struct EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *, CHAR16 *);
typedef EFI_STATUS (EFIAPI *EFI_TEXT_QUERY_MODE)(struct EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *, UINTN, UINTN *, UINTN *);
typedef EFI_STATUS (EFIAPI *EFI_TEXT_SET_MODE)(struct EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *, UINTN);
typedef EFI_STATUS (EFIAPI *EFI_TEXT_SET_ATTRIBUTE)(struct EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *, UINTN);
typedef EFI_STATUS (EFIAPI *EFI_TEXT_CLEAR_SCREEN)(struct EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *);
typedef EFI_STATUS (EFIAPI *EFI_TEXT_SET_CURSOR)(struct EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *, UINTN, UINTN);
typedef EFI_STATUS (EFIAPI *EFI_TEXT_ENABLE_CURSOR)(struct EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *, uint8_t);

typedef struct EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL {
    EFI_TEXT_RESET Reset;
    EFI_TEXT_OUTPUT_STRING OutputString;
    EFI_TEXT_TEST_STRING TestString;
    EFI_TEXT_QUERY_MODE QueryMode;
    EFI_TEXT_SET_MODE SetMode;
    EFI_TEXT_SET_ATTRIBUTE SetAttribute;
    EFI_TEXT_CLEAR_SCREEN ClearScreen;
    EFI_TEXT_SET_CURSOR SetCursorPosition;
    EFI_TEXT_ENABLE_CURSOR EnableCursor;
    void *Mode;
} EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL;

typedef struct { UINT32 Data1; UINT16 Data2; UINT16 Data3; UINT8 Data4[8]; } EFI_GUID;
typedef struct { EFI_GUID VendorGuid; void *VendorTable; } EFI_CONFIGURATION_TABLE;
typedef EFI_STATUS (EFIAPI *EFI_GET_MEMORY_MAP)(UINTN *, void *, UINTN *, UINTN *, UINT32 *);
typedef EFI_STATUS (EFIAPI *EFI_ALLOCATE_POOL)(UINT32, UINTN, void **);
typedef EFI_STATUS (EFIAPI *EFI_HANDLE_PROTOCOL)(EFI_HANDLE, EFI_GUID *, void **);
typedef EFI_STATUS (EFIAPI *EFI_EXIT_BOOT_SERVICES)(EFI_HANDLE, UINTN);
typedef EFI_STATUS (EFIAPI *EFI_LOCATE_PROTOCOL)(EFI_GUID *, void *, void **);

typedef struct {
    EFI_TABLE_HEADER Hdr;
    void *ReservedBeforeGetMemoryMap[4];
    EFI_GET_MEMORY_MAP GetMemoryMap;
    EFI_ALLOCATE_POOL AllocatePool;
    void *FunctionsBeforeHandleProtocol[10];
    EFI_HANDLE_PROTOCOL HandleProtocol;
    void *FunctionsBetweenHandleAndExit[9];
    EFI_EXIT_BOOT_SERVICES ExitBootServices;
    void *FunctionsAfterExitBootServices[10];
    EFI_LOCATE_PROTOCOL LocateProtocol;
} EFI_BOOT_SERVICES_PREFIX;


typedef struct {
    UINT32 RedMask;
    UINT32 GreenMask;
    UINT32 BlueMask;
    UINT32 ReservedMask;
} EFI_PIXEL_BITMASK;

typedef struct {
    UINT32 Version;
    UINT32 HorizontalResolution;
    UINT32 VerticalResolution;
    UINT32 PixelFormat;
    EFI_PIXEL_BITMASK PixelInformation;
    UINT32 PixelsPerScanLine;
} EFI_GRAPHICS_OUTPUT_MODE_INFORMATION;

typedef struct {
    UINT32 MaxMode;
    UINT32 Mode;
    EFI_GRAPHICS_OUTPUT_MODE_INFORMATION *Info;
    UINTN SizeOfInfo;
    UINT64 FrameBufferBase;
    UINTN FrameBufferSize;
} EFI_GRAPHICS_OUTPUT_PROTOCOL_MODE;

typedef struct {
    void *QueryMode;
    void *SetMode;
    void *Blt;
    EFI_GRAPHICS_OUTPUT_PROTOCOL_MODE *Mode;
} EFI_GRAPHICS_OUTPUT_PROTOCOL;

#define EFI_GRAPHICS_PIXEL_RGB_RESERVED 0u
#define EFI_GRAPHICS_PIXEL_BGR_RESERVED 1u

typedef struct {
    UINT32 Revision;
    EFI_HANDLE ParentHandle;
    EFI_SYSTEM_TABLE *SystemTable;
    EFI_HANDLE DeviceHandle;
    void *FilePath;
    void *Reserved;
    UINT32 LoadOptionsSize;
    UINT32 Padding;
    void *LoadOptions;
    void *ImageBase;
    UINT64 ImageSize;
    UINT32 ImageCodeType;
    UINT32 ImageDataType;
    void *Unload;
} EFI_LOADED_IMAGE_PROTOCOL;

typedef struct {
    UINT32 Type;
    UINT32 Padding;
    UINT64 PhysicalStart;
    UINT64 VirtualStart;
    UINT64 NumberOfPages;
    UINT64 Attribute;
} EFI_MEMORY_DESCRIPTOR;

#define EFI_SUCCESS ((EFI_STATUS)0)
#define EFI_BUFFER_TOO_SMALL ((EFI_STATUS)0x8000000000000005ULL)
#define EFI_LOADER_DATA 2u
#define EFI_CONVENTIONAL_MEMORY 7u
#define EFI_PAGE_SIZE 4096ULL

struct EFI_SYSTEM_TABLE {
    EFI_TABLE_HEADER Hdr;
    CHAR16 *FirmwareVendor;
    UINT32 FirmwareRevision;
    UINT32 _pad0;
    EFI_HANDLE ConsoleInHandle;
    void *ConIn;
    EFI_HANDLE ConsoleOutHandle;
    EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *ConOut;
    EFI_HANDLE StandardErrorHandle;
    EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *StdErr;
    void *RuntimeServices;
    void *BootServices;
    UINTN NumberOfTableEntries;
    EFI_CONFIGURATION_TABLE *ConfigurationTable;
};

_Static_assert(sizeof(EFI_CONFIGURATION_TABLE) == 24, "UEFI configuration-table ABI mismatch");
_Static_assert(offsetof(EFI_SYSTEM_TABLE, ConfigurationTable) == 112, "UEFI ConfigurationTable offset mismatch");
_Static_assert(offsetof(EFI_SYSTEM_TABLE, BootServices) == 96,
               "UEFI SystemTable BootServices offset must match the firmware ABI");
_Static_assert(offsetof(EFI_BOOT_SERVICES_PREFIX, HandleProtocol) == 152,
               "UEFI HandleProtocol offset must match the boot-services ABI");
_Static_assert(offsetof(EFI_BOOT_SERVICES_PREFIX, ExitBootServices) == 232,
               "UEFI ExitBootServices offset must match the boot-services ABI");
_Static_assert(offsetof(EFI_BOOT_SERVICES_PREFIX, LocateProtocol) == 320,
               "UEFI LocateProtocol offset must match the boot-services ABI");
_Static_assert(offsetof(EFI_LOADED_IMAGE_PROTOCOL, ImageBase) == 64,
               "UEFI LoadedImage ImageBase offset must match the protocol ABI");
_Static_assert(offsetof(EFI_LOADED_IMAGE_PROTOCOL, ImageSize) == 72,
               "UEFI LoadedImage ImageSize offset must match the protocol ABI");

static void print16(EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *out, CHAR16 *s) {
    if (out && out->OutputString && s) (void)out->OutputString(out, s);
}

static void print_ascii(EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *out, const char *s) {
    CHAR16 buffer[160];
    UINTN i = 0;
    while (s[i] && i < 158) { buffer[i] = (CHAR16)(uint8_t)s[i]; ++i; }
    buffer[i] = 0;
    print16(out, buffer);
}

static void print_u32(EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *out, UINT32 value) {
    CHAR16 buffer[12];
    UINTN n = 0;
    if (value == 0) { buffer[n++] = (CHAR16)'0'; }
    else {
        CHAR16 reverse[10];
        UINTN r = 0;
        while (value && r < 10) { reverse[r++] = (CHAR16)('0' + (value % 10)); value /= 10; }
        while (r) buffer[n++] = reverse[--r];
    }
    buffer[n] = 0;
    print16(out, buffer);
}


static bool guid_equal(const EFI_GUID *a, const EFI_GUID *b) {
    if (!a || !b) return false;
    if (a->Data1 != b->Data1 || a->Data2 != b->Data2 || a->Data3 != b->Data3) return false;
    for (UINTN i = 0; i < 8; ++i) if (a->Data4[i] != b->Data4[i]) return false;
    return true;
}

static void *find_acpi_rsdp(EFI_SYSTEM_TABLE *system_table) {
    static const EFI_GUID acpi20_guid = {
        0x8868E871u, 0xE4F1u, 0x11D3u,
        {0xBC, 0x22, 0x00, 0x80, 0xC7, 0x3C, 0x88, 0x81}
    };
    static const EFI_GUID acpi10_guid = {
        0xEB9D2D30u, 0x2D88u, 0x11D3u,
        {0x9A, 0x16, 0x00, 0x90, 0x27, 0x3F, 0xC1, 0x4D}
    };
    void *fallback = NULL;
    if (!system_table || !system_table->ConfigurationTable ||
        system_table->NumberOfTableEntries > 4096u) return NULL;
    for (UINTN i = 0; i < system_table->NumberOfTableEntries; ++i) {
        EFI_CONFIGURATION_TABLE *entry = &system_table->ConfigurationTable[i];
        if (guid_equal(&entry->VendorGuid, &acpi20_guid)) return entry->VendorTable;
        if (guid_equal(&entry->VendorGuid, &acpi10_guid)) fallback = entry->VendorTable;
    }
    return fallback;
}

static bool discover_gop(EFI_BOOT_SERVICES_PREFIX *boot,
                         UINT64 *framebuffer_base, UINT64 *framebuffer_size,
                         UINT32 *width, UINT32 *height, UINT32 *pixels_per_scanline,
                         UINT32 *pixel_format) {
    static EFI_GUID gop_guid = {
        0x9042A9DEu, 0x23DCu, 0x4A38u,
        {0x96, 0xFB, 0x7A, 0xDE, 0xD0, 0x80, 0x51, 0x6A}
    };
    EFI_GRAPHICS_OUTPUT_PROTOCOL *gop = NULL;
    if (!boot || !boot->LocateProtocol ||
        boot->LocateProtocol(&gop_guid, NULL, (void **)&gop) != EFI_SUCCESS ||
        !gop || !gop->Mode || !gop->Mode->Info) return false;

    EFI_GRAPHICS_OUTPUT_MODE_INFORMATION *info = gop->Mode->Info;
    if (info->HorizontalResolution < 320u || info->VerticalResolution < 200u ||
        info->HorizontalResolution > 8192u || info->VerticalResolution > 4320u ||
        info->PixelsPerScanLine < info->HorizontalResolution ||
        (info->PixelFormat != EFI_GRAPHICS_PIXEL_RGB_RESERVED &&
         info->PixelFormat != EFI_GRAPHICS_PIXEL_BGR_RESERVED)) return false;

    UINT64 row_bytes = (UINT64)info->PixelsPerScanLine * 4ULL;
    if (row_bytes == 0 || info->VerticalResolution > UINT64_MAX / row_bytes) return false;
    UINT64 required = row_bytes * info->VerticalResolution;
    if (gop->Mode->FrameBufferBase == 0 || gop->Mode->FrameBufferSize < required ||
        gop->Mode->FrameBufferBase > UINT64_MAX - required) return false;

    *framebuffer_base = gop->Mode->FrameBufferBase;
    *framebuffer_size = gop->Mode->FrameBufferSize;
    *width = info->HorizontalResolution;
    *height = info->VerticalResolution;
    *pixels_per_scanline = info->PixelsPerScanLine;
    *pixel_format = info->PixelFormat;
    return true;
}

static void set_color(EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *out, UINTN color) {
    if (out && out->SetAttribute) (void)out->SetAttribute(out, color);
}

__attribute__((noreturn)) void larativa_kernel_main(
    void *memory_map, UINTN map_size, UINTN descriptor_size, UINT32 descriptor_version,
    void *image_base, UINTN image_size, void *acpi_rsdp,
    UINT64 framebuffer_base, UINT64 framebuffer_size, UINT32 framebuffer_width,
    UINT32 framebuffer_height, UINT32 pixels_per_scanline, UINT32 pixel_format);

EFI_STATUS EFIAPI efi_main(EFI_HANDLE image_handle, EFI_SYSTEM_TABLE *system_table) {
    if (!system_table || !system_table->ConOut) return (EFI_STATUS)0x8000000000000002ULL;

    EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *out = system_table->ConOut;
    void *acpi_rsdp = find_acpi_rsdp(system_table);
    if (out->ClearScreen) (void)out->ClearScreen(out);
    if (out->EnableCursor) (void)out->EnableCursor(out, 0);

    set_color(out, 0x0B); /* cyan */
    print_ascii(out, "LARATIVA OS\r\n");
    set_color(out, 0x08);
    print_ascii(out, "INDEPENDENT SYSTEM  |  STAGE 0: UEFI BRING-UP\r\n");
    print_ascii(out, "================================================\r\n\r\n");

    set_color(out, 0x0A);
    print_ascii(out, "[OK] UEFI firmware entered LARATIVA boot application\r\n");
    print_ascii(out, "[OK] x86_64 EFI executable is running\r\n");
    print_ascii(out, "[OK] UEFI text console is available\r\n");
    if (acpi_rsdp) print_ascii(out, "[OK] ACPI RSDP discovered in UEFI configuration tables\r\n");
    else print_ascii(out, "[WARN] ACPI RSDP not present in UEFI configuration tables\r\n");

    set_color(out, 0x0F);
    print_ascii(out, "\r\nFirmware revision: ");
    print_u32(out, system_table->FirmwareRevision);
    print_ascii(out, "\r\n");

    print_ascii(out, "Firmware vendor: ");
    if (system_table->FirmwareVendor) print16(out, system_table->FirmwareVendor);
    else print_ascii(out, "(not provided)");
    print_ascii(out, "\r\n\r\n");

    EFI_BOOT_SERVICES_PREFIX *boot = (EFI_BOOT_SERVICES_PREFIX *)system_table->BootServices;
    if (!boot || !boot->GetMemoryMap || !boot->AllocatePool || !boot->HandleProtocol ||
        !boot->ExitBootServices) {
        set_color(out, 0x0C);
        print_ascii(out, "[FAIL] Required UEFI boot services are unavailable.\r\n");
        return (EFI_STATUS)0x8000000000000002ULL;
    }

    UINT64 framebuffer_base = 0;
    UINT64 framebuffer_size = 0;
    UINT32 framebuffer_width = 0;
    UINT32 framebuffer_height = 0;
    UINT32 pixels_per_scanline = 0;
    UINT32 pixel_format = 0xFFFFFFFFu;
    if (discover_gop(boot, &framebuffer_base, &framebuffer_size,
                     &framebuffer_width, &framebuffer_height,
                     &pixels_per_scanline, &pixel_format)) {
        set_color(out, 0x0A);
        print_ascii(out, "[OK] UEFI Graphics Output Protocol detected: ");
        print_u32(out, framebuffer_width); print_ascii(out, "x");
        print_u32(out, framebuffer_height); print_ascii(out, "\r\n");
    } else {
        set_color(out, 0x0E);
        print_ascii(out, "[WARN] GOP framebuffer unavailable or unsupported; graphical desktop will be disabled.\r\n");
    }

    /* Capture the loaded EFI image range so the kernel can harden its PE sections. */
    static EFI_GUID loaded_image_guid = {
        0x5B1B31A1u, 0x9562u, 0x11D2u,
        {0x8E, 0x3F, 0x00, 0xA0, 0xC9, 0x69, 0x72, 0x3B}
    };
    EFI_LOADED_IMAGE_PROTOCOL *loaded_image = NULL;
    void *image_base = NULL;
    UINTN image_size = 0;
    EFI_STATUS image_status = boot->HandleProtocol(image_handle, &loaded_image_guid,
                                                    (void **)&loaded_image);
    if (image_status == EFI_SUCCESS && loaded_image && loaded_image->ImageBase &&
        loaded_image->ImageSize != 0) {
        image_base = loaded_image->ImageBase;
        image_size = loaded_image->ImageSize;
        print_ascii(out, "[OK] Loaded-image PE range captured for kernel section protection.\r\n");
    } else {
        set_color(out, 0x0E);
        print_ascii(out, "[WARN] Loaded-image protocol unavailable; PE section hardening will fail closed.\r\n");
    }

    set_color(out, 0x0E);
    print_ascii(out, "[NEXT] Requesting UEFI memory map...\r\n");
    print_ascii(out, "[NEXT] LARATIVA will take control with ExitBootServices.\r\n\r\n");

    /* Ask firmware for the required map size. No memory is allocated yet. */
    UINTN map_size = 0;
    UINTN map_key = 0;
    UINTN descriptor_size = 0;
    UINT32 descriptor_version = 0;
    EFI_STATUS status = boot->GetMemoryMap(&map_size, NULL, &map_key,
                                            &descriptor_size, &descriptor_version);
    if (status != EFI_BUFFER_TOO_SMALL || map_size == 0) {
        set_color(out, 0x0C);
        print_ascii(out, "[FAIL] UEFI could not provide the initial memory-map size.\r\n");
        return status;
    }

    /* Reserve headroom so later map growth does not require another allocation. */
    UINTN allocation_size = map_size + 65536;
    void *memory_map = NULL;
    status = boot->AllocatePool(EFI_LOADER_DATA, allocation_size, &memory_map);
    if (status != EFI_SUCCESS || !memory_map) {
        set_color(out, 0x0C);
        print_ascii(out, "[FAIL] Could not reserve memory-map storage.\r\n");
        return status;
    }

    set_color(out, 0x0A);
    print_ascii(out, "[OK] Memory-map storage reserved.\r\n");
    set_color(out, 0x0E);
    print_ascii(out, "[NEXT] Final firmware handoff...\r\n");

    /*
     * GetMemoryMap must be the last boot-service operation before
     * ExitBootServices. If the map key becomes stale, fetch a new key and retry.
     */
    for (UINTN attempt = 0; attempt < 8; ++attempt) {
        map_size = allocation_size;
        status = boot->GetMemoryMap(&map_size, memory_map, &map_key,
                                    &descriptor_size, &descriptor_version);
        if (status != EFI_SUCCESS) break;

        status = boot->ExitBootServices(image_handle, map_key);
        if (status == EFI_SUCCESS) {
            larativa_kernel_main(memory_map, map_size, descriptor_size, descriptor_version,
                                 image_base, image_size, acpi_rsdp,
                                 framebuffer_base, framebuffer_size, framebuffer_width,
                                 framebuffer_height, pixels_per_scanline, pixel_format);
        }
        /* No console output or allocation here: retry with a fresh map key. */
    }

    /* If firmware services are still active, report a recoverable handoff error. */
    set_color(out, 0x0C);
    print_ascii(out, "[FAIL] ExitBootServices handoff did not complete.\r\n");
    print_ascii(out, "Please reset the test VM; no disk was modified.\r\n");
    return status;
}
