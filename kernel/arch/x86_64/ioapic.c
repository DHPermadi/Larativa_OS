#include "ioapic.h"
#include "apic.h"
#include "cpu.h"
#include "../../include/larativa_kernel.h"
#include "../../mm/memory.h"

#define IOAPIC_REG_SELECT 0x00u
#define IOAPIC_REG_WINDOW 0x10u
#define IOAPIC_REG_VERSION 0x01u
#define IOAPIC_REDIR_BASE 0x10u
#define IOAPIC_REDIR_MASK (1u << 16)
#define IOAPIC_REDIR_POLARITY_LOW (1u << 13)
#define IOAPIC_REDIR_TRIGGER_LEVEL (1u << 15)
#define IOAPIC_VECTOR_MIN 0x50u
#define IOAPIC_VECTOR_MAX 0xDFu
#define IOAPIC_MMIO_FLAGS (LARATIVA_VM_WRITE | LARATIVA_VM_PWT | LARATIVA_VM_PCD)

typedef struct {
    uint8_t id;
    uint64_t physical_base;
    volatile uint32_t *mmio;
    uint32_t gsi_base;
    uint32_t redirection_count;
} ioapic_runtime_t;

static ioapic_runtime_t g_ioapics[LARATIVA_ACPI_MAX_IOAPICS];
static uint32_t g_ioapic_count;
static uint32_t g_gsi_count;
static uint32_t g_bsp_apic_id;
static bool g_ready;

static bool map_ioapic(uint64_t physical, volatile uint32_t **out_mmio) {
    uint64_t page = physical & ~(LARATIVA_PAGE_SIZE - 1ULL);
    uint64_t mapped = 0;
    if (larativa_vmm_translate(page, &mapped, NULL)) {
        if ((mapped & ~(LARATIVA_PAGE_SIZE - 1ULL)) != page ||
            !larativa_vmm_protect_page(page, IOAPIC_MMIO_FLAGS)) return false;
    } else if (!larativa_vmm_map_page(page, page, IOAPIC_MMIO_FLAGS)) {
        return false;
    }
    *out_mmio = (volatile uint32_t *)(uintptr_t)page;
    return true;
}

static uint32_t io_read(ioapic_runtime_t *io, uint8_t reg) {
    io->mmio[IOAPIC_REG_SELECT / 4u] = reg;
    __asm__ __volatile__("mfence" ::: "memory");
    uint32_t value = io->mmio[IOAPIC_REG_WINDOW / 4u];
    __asm__ __volatile__("mfence" ::: "memory");
    return value;
}

static void io_write(ioapic_runtime_t *io, uint8_t reg, uint32_t value) {
    io->mmio[IOAPIC_REG_SELECT / 4u] = reg;
    __asm__ __volatile__("mfence" ::: "memory");
    io->mmio[IOAPIC_REG_WINDOW / 4u] = value;
    __asm__ __volatile__("mfence" ::: "memory");
}

static ioapic_runtime_t *find_ioapic_for_gsi(uint32_t gsi, uint32_t *out_pin) {
    for (uint32_t i = 0; i < g_ioapic_count; ++i) {
        ioapic_runtime_t *io = &g_ioapics[i];
        if (gsi < io->gsi_base || gsi - io->gsi_base >= io->redirection_count) continue;
        if (out_pin) *out_pin = gsi - io->gsi_base;
        return io;
    }
    return NULL;
}

bool larativa_ioapic_init(const larativa_acpi_info_t *acpi) {
    g_ready = false;
    g_ioapic_count = 0;
    g_gsi_count = 0;
    if (!acpi || !acpi->has_madt || acpi->ioapic_count == 0) {
        larativa_serial_write("[IOAPIC] MADT has no I/O APIC descriptors; routing unavailable.\n");
        return false;
    }
    uint32_t a = 0, b = 0, c = 0, d = 0;
    larativa_cpuid(0u, 0, &a, NULL, NULL, NULL);
    bool x2apic_mode = larativa_lapic_uses_x2apic();
    if (a >= 0x0Bu) {
        larativa_cpuid(0x0Bu, 0u, &a, &b, &c, &d);
        g_bsp_apic_id = d;
    } else if (x2apic_mode) {
        /* Do not guess an extended x2APIC ID from CPUID leaf 1's legacy 8-bit field. */
        g_bsp_apic_id = 0x10000u;
    } else {
        larativa_cpuid(1u, 0u, &a, &b, &c, &d);
        g_bsp_apic_id = b >> 24;
    }

    for (uint32_t i = 0; i < acpi->ioapic_count && i < LARATIVA_ACPI_MAX_IOAPICS; ++i) {
        const larativa_acpi_ioapic_t *source = &acpi->ioapics[i];
        ioapic_runtime_t *io = &g_ioapics[g_ioapic_count];
        if (!map_ioapic(source->address, &io->mmio)) continue;
        io->id = source->id;
        io->physical_base = source->address;
        io->gsi_base = source->gsi_base;
        uint32_t version = io_read(io, IOAPIC_REG_VERSION);
        io->redirection_count = ((version >> 16) & 0xFFu) + 1u;
        /* IOREGSEL is 8-bit; the architectural redirection range ends at register 0xFE. */
        if (io->redirection_count == 0 || io->redirection_count > 120u) continue;
        g_gsi_count += io->redirection_count;
        ++g_ioapic_count;
    }

    if (g_ioapic_count == 0) {
        larativa_serial_write("[IOAPIC] No usable I/O APIC MMIO region could be mapped.\n");
        return false;
    }
    g_ready = true;
    larativa_ioapic_mask_all();
    larativa_serial_write("[IOAPIC] I/O APICs mapped; all redirection entries remain masked by default.\n");
    return true;
}

void larativa_ioapic_mask_all(void) {
    if (!g_ready && g_ioapic_count == 0) return;
    uint64_t flags = larativa_irq_save();
    for (uint32_t i = 0; i < g_ioapic_count; ++i) {
        ioapic_runtime_t *io = &g_ioapics[i];
        for (uint32_t pin = 0; pin < io->redirection_count; ++pin) {
            uint8_t low_reg = (uint8_t)(IOAPIC_REDIR_BASE + pin * 2u);
            uint32_t low = io_read(io, low_reg);
            io_write(io, low_reg, low | IOAPIC_REDIR_MASK);
        }
    }
    larativa_irq_restore(flags);
}

bool larativa_ioapic_route_gsi(uint32_t gsi, uint8_t vector,
                               bool active_low, bool level_triggered,
                               bool masked) {
    if (!g_ready || vector < IOAPIC_VECTOR_MIN || vector > IOAPIC_VECTOR_MAX ||
        vector == 0x80u || vector == 0x81u || vector == 0xFFu || g_bsp_apic_id > 0xFFu)
        return false;
    uint32_t pin = 0;
    ioapic_runtime_t *io = find_ioapic_for_gsi(gsi, &pin);
    if (!io) return false;
    uint32_t low = vector;
    if (active_low) low |= IOAPIC_REDIR_POLARITY_LOW;
    if (level_triggered) low |= IOAPIC_REDIR_TRIGGER_LEVEL;
    if (masked) low |= IOAPIC_REDIR_MASK;
    uint8_t low_reg = (uint8_t)(IOAPIC_REDIR_BASE + pin * 2u);

    uint64_t flags = larativa_irq_save();
    /* Program destination first, then the low dword; preserve a masked transition. */
    io_write(io, low_reg, IOAPIC_REDIR_MASK | vector);
    io_write(io, (uint8_t)(low_reg + 1u), (uint32_t)g_bsp_apic_id << 24);
    io_write(io, low_reg, low);
    larativa_irq_restore(flags);
    return true;
}

bool larativa_ioapic_route_isa_irq(uint8_t irq, uint8_t vector, bool masked) {
    if (!g_ready) return false;
#if defined(LARATIVA_TEST_IOAPIC_FAIL_IRQ1)
    if (irq == 1u) {
        larativa_serial_write("[TEST] Injected I/O APIC route failure for ISA IRQ1.\n");
        return false;
    }
#endif
#if defined(LARATIVA_TEST_IOAPIC_FAIL_IRQ12)
    if (irq == 12u) {
        larativa_serial_write("[TEST] Injected I/O APIC route failure for ISA IRQ12.\n");
        return false;
    }
#endif
    uint32_t gsi = irq;
    bool active_low = false;
    bool level = false;
    /* ISA defaults are active-high, edge-triggered; MADT overrides may change either. */
    extern const larativa_acpi_info_t *larativa_acpi_get_info(void);
    const larativa_acpi_info_t *acpi = larativa_acpi_get_info();
    if (acpi && acpi->initialized) {
        for (uint32_t i = 0; i < acpi->iso_count; ++i) {
            const larativa_acpi_iso_t *iso = &acpi->isos[i];
            if (iso->bus != 0u || iso->source_irq != irq) continue;
            gsi = iso->gsi;
            uint16_t polarity = iso->flags & 0x3u;
            uint16_t trigger = (iso->flags >> 2) & 0x3u;
            if (polarity == 2u || trigger == 2u) return false;
            if (polarity == 3u) active_low = true;
            if (trigger == 3u) level = true;
            break;
        }
    }
    return larativa_ioapic_route_gsi(gsi, vector, active_low, level, masked);
}

void larativa_ioapic_dump(void) {
    larativa_serial_write("\n[IOAPIC] Interrupt routing inventory\n");
    larativa_serial_write("  Mapped controllers: "); larativa_serial_write_u64(g_ioapic_count);
    larativa_serial_write("\n  Total redirection entries: "); larativa_serial_write_u64(g_gsi_count);
    larativa_serial_write("\n  BSP APIC ID: "); larativa_serial_write_u64(g_bsp_apic_id);
    larativa_serial_write("\n  Default policy: all masked; explicit route call required.\n");
    for (uint32_t i = 0; i < g_ioapic_count; ++i) {
        ioapic_runtime_t *io = &g_ioapics[i];
        larativa_serial_write("  IOAPIC id="); larativa_serial_write_u64(io->id);
        larativa_serial_write(" gsi="); larativa_serial_write_u64(io->gsi_base);
        larativa_serial_write(".."); larativa_serial_write_u64(io->gsi_base + io->redirection_count - 1u);
        larativa_serial_write(" pins="); larativa_serial_write_u64(io->redirection_count);
        larativa_serial_write("\n");
    }
}

uint32_t larativa_ioapic_count(void) { return g_ioapic_count; }
uint32_t larativa_ioapic_gsi_count(void) { return g_gsi_count; }
