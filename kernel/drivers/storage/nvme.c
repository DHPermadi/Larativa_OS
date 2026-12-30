#include "nvme.h"
#include "nvme_queue_contract.h"
#include "../../bus/pci/pci.h"
#include "../../include/larativa_kernel.h"
#include "../../firmware/acpi.h"
#include "../../arch/x86_64/apic.h"
#include "../../arch/x86_64/cpu.h"
#include "../../mm/memory.h"

#define NVME_CLASS 0x01u
#define NVME_SUBCLASS 0x08u
#define NVME_PROGIF 0x02u
#define NVME_REG_CAP 0x0000u
#define NVME_REG_VS 0x0008u
#define NVME_REG_CC 0x0014u
#define NVME_REG_CSTS 0x001Cu
#define NVME_REG_AQA 0x0024u
#define NVME_REG_ASQ 0x0028u
#define NVME_REG_ACQ 0x0030u
#define NVME_DOORBELL_BASE 0x1000u
#define NVME_CC_ENABLE (1u << 0)
#define NVME_CSTS_READY (1u << 0)
#define NVME_ADMIN_QID 0u
#define NVME_IO_QID 1u
#define NVME_QUEUE_DEPTH 32u
#define NVME_DEFAULT_CAP_TO_UNITS 1u
#define NVME_COMMAND_TIMEOUT_US 30000000ULL
#define NVME_WAIT_READY_MAX_POLLS 100000000ULL
#define NVME_COMPLETION_MAX_POLLS 500000000ULL
#define NVME_OPC_IDENTIFY 0x06u
#define NVME_OPC_CREATE_IO_CQ 0x05u
#define NVME_OPC_CREATE_IO_SQ 0x01u
#define NVME_OPC_WRITE 0x01u
#define NVME_OPC_READ 0x02u
#define NVME_OPC_FLUSH 0x00u
#define NVME_CNS_NAMESPACE 0u
#define NVME_CNS_CONTROLLER 1u
#define NVME_CNS_ACTIVE_NAMESPACE_LIST 2u
#define NVME_CAP_CSS_NVM (1ULL << 37)
#define NVME_LBAF_OFFSET 128u
#define NVME_MAX_MMIO_MAP 0x100000u

typedef struct __attribute__((packed, aligned(16))) {
    uint32_t cdw[16];
} nvme_command_t;

typedef struct __attribute__((packed)) {
    uint32_t result;
    uint32_t reserved;
    uint16_t sq_head;
    uint16_t sq_id;
    uint16_t command_id;
    uint16_t status;
} nvme_completion_t;

typedef struct {
    volatile nvme_command_t *submission;
    volatile nvme_completion_t *completion;
    uint64_t submission_phys;
    uint64_t completion_phys;
    uint16_t depth;
    uint16_t sq_tail;
    uint16_t cq_head;
    uint16_t next_command_id;
    uint8_t phase;
    uint8_t queue_id;
    bool poisoned;
} nvme_queue_t;

static larativa_nvme_info_t g_info;
static volatile uint8_t *g_regs;
static uint32_t g_doorbell_stride;
static uint32_t g_doorbell_map_size;
static nvme_queue_t g_admin_queue;
static nvme_queue_t g_io_queue;
static bool g_ready;
static bool g_io_command_busy;
static uint64_t g_admin_sq_phys;
static uint64_t g_admin_cq_phys;
static uint64_t g_io_sq_phys;
static uint64_t g_io_cq_phys;
static uint64_t g_io_transfer_phys;
static uint8_t *g_io_transfer_buffer;
static const larativa_pci_device_t *g_nvme_pci_device;
static uint64_t g_controller_ready_timeout_us = 500000ULL;
static bool g_quarantined;
#if defined(LARATIVA_NVME_TEST_INJECT_TIMEOUT) || defined(LARATIVA_NVME_TEST_INJECT_BAD_CID)
static bool g_nvme_fault_injection_fired;
#endif

static void zero_memory(void *pointer, uint64_t size) {
    volatile uint8_t *bytes = (volatile uint8_t *)pointer;
    for (uint64_t i = 0; i < size; ++i) bytes[i] = 0;
}

static void copy_memory(void *destination, const void *source, uint64_t size) {
    uint8_t *out = (uint8_t *)destination;
    const uint8_t *in = (const uint8_t *)source;
    for (uint64_t i = 0; i < size; ++i) out[i] = in[i];
}

static bool map_mmio(uint64_t physical, uint64_t size) {
    uint64_t first = physical & ~(LARATIVA_PAGE_SIZE - 1ULL);
    uint64_t end = (physical + size + LARATIVA_PAGE_SIZE - 1ULL) & ~(LARATIVA_PAGE_SIZE - 1ULL);
    if (end < first || end - first > NVME_MAX_MMIO_MAP) return false;
    for (uint64_t page = first; page < end; page += LARATIVA_PAGE_SIZE) {
        uint64_t mapped = 0;
        uint32_t flags = LARATIVA_VM_WRITE | LARATIVA_VM_PWT | LARATIVA_VM_PCD;
        if (larativa_vmm_translate(page, &mapped, NULL)) {
            if ((mapped & ~(LARATIVA_PAGE_SIZE - 1ULL)) != page ||
                !larativa_vmm_protect_page(page, flags)) return false;
        } else if (!larativa_vmm_map_page(page, page, flags)) {
            return false;
        }
    }
    return true;
}

static uint32_t reg_read32(uint32_t offset) {
    __asm__ __volatile__("mfence" ::: "memory");
    uint32_t value = *(volatile uint32_t *)(g_regs + offset);
    __asm__ __volatile__("mfence" ::: "memory");
    return value;
}

static uint64_t reg_read64(uint32_t offset) {
    __asm__ __volatile__("mfence" ::: "memory");
    uint64_t value = *(volatile uint64_t *)(g_regs + offset);
    __asm__ __volatile__("mfence" ::: "memory");
    return value;
}

static void reg_write32(uint32_t offset, uint32_t value) {
    *(volatile uint32_t *)(g_regs + offset) = value;
    __asm__ __volatile__("mfence" ::: "memory");
}

static void reg_write64(uint32_t offset, uint64_t value) {
    *(volatile uint64_t *)(g_regs + offset) = value;
    __asm__ __volatile__("mfence" ::: "memory");
}

static volatile uint32_t *doorbell(uint16_t qid, bool completion) {
    uint32_t index = ((uint32_t)qid * 2u) + (completion ? 1u : 0u);
    uint64_t offset = NVME_DOORBELL_BASE + ((uint64_t)index * 4ULL << g_doorbell_stride);
    if (offset + 4u > g_doorbell_map_size) return NULL;
    return (volatile uint32_t *)(g_regs + offset);
}

static bool wait_ready(bool ready) {
    uint64_t start = 0, now = 0;
    if (!larativa_clock_is_validated() || !larativa_clock_now_us(&start)) return false;
    for (uint64_t polls = 0; !larativa_nvme_poll_limit_reached(polls, NVME_WAIT_READY_MAX_POLLS); ++polls) {
        bool current = (reg_read32(NVME_REG_CSTS) & NVME_CSTS_READY) != 0;
        if (current == ready) return true;
        if (!larativa_clock_now_us(&now) || larativa_nvme_deadline_expired(start, now, g_controller_ready_timeout_us))
            return false;
        larativa_pause();
    }
    larativa_serial_write("[NVMe-FAULT] Controller-ready wait hit the independent poll limit; clock may be stalled.\n");
    return false;
}

/*
 * A timed-out command may still own its PRP buffer and queue slot. Poison the
 * queue permanently, disable the controller, then revoke PCI bus mastering.
 * All queue and identify pages are persistent allocations; the I/O data PRP
 * is a private persistent bounce page and is never reused after quarantine.
 */
static void quarantine_controller(nvme_queue_t *queue, const char *reason) {
    if (queue) queue->poisoned = true;
    g_ready = false;
    g_info.controller_ready = false;
    g_info.namespace_ready = false;
    larativa_serial_write("[NVMe-FAULT] Controller quarantined: ");
    larativa_serial_write(reason ? reason : "unspecified command failure");
    larativa_serial_write(". No further queue submissions are permitted.\n");

    /* Revoke PCI bus mastering first: a stalled controller must not keep DMAing. */
    bool bus_master_revoked = false;
    if (g_nvme_pci_device) {
        uint16_t command = larativa_pci_read_config16(g_nvme_pci_device, 0x04u);
        if (command != 0xFFFFu && larativa_pci_write_config16(g_nvme_pci_device, 0x04u,
                (uint16_t)(command & ~(1u << 2)))) {
            uint16_t verify = larativa_pci_read_config16(g_nvme_pci_device, 0x04u);
            bus_master_revoked = verify != 0xFFFFu && (verify & (1u << 2)) == 0;
        }
    }
    bool reset_complete = false;
    if (g_regs) {
        uint32_t cc = reg_read32(NVME_REG_CC);
        if (cc & NVME_CC_ENABLE) reg_write32(NVME_REG_CC, cc & ~NVME_CC_ENABLE);
        reset_complete = wait_ready(false);
    }
    g_quarantined = true;
    larativa_serial_write("[NVMe] PCI bus-master revoked: ");
    larativa_serial_write(bus_master_revoked ? "yes\n" : "not verified\n");
    larativa_serial_write(reset_complete
        ? "[NVMe] Controller disabled; DMA buffers retained for safe quarantine.\n"
        : "[NVMe] Controller reset was not confirmed; DMA buffers remain pinned.\n");
}

static bool queue_alloc(nvme_queue_t *queue, uint8_t qid, uint64_t sq_phys,
                        uint64_t cq_phys, uint16_t depth) {
    if (!queue || !sq_phys || !cq_phys || depth < 2u || depth > NVME_QUEUE_DEPTH) return false;
    queue->submission_phys = sq_phys;
    queue->completion_phys = cq_phys;
    queue->submission = (volatile nvme_command_t *)(uintptr_t)sq_phys;
    queue->completion = (volatile nvme_completion_t *)(uintptr_t)cq_phys;
    queue->depth = depth;
    queue->sq_tail = 0;
    queue->cq_head = 0;
    queue->next_command_id = 0;
    queue->phase = 1;
    queue->queue_id = qid;
    queue->poisoned = false;
    zero_memory((void *)(uintptr_t)sq_phys, LARATIVA_PAGE_SIZE);
    zero_memory((void *)(uintptr_t)cq_phys, LARATIVA_PAGE_SIZE);
    return true;
}

static bool queue_submit(nvme_queue_t *queue, const nvme_command_t *command,
                         nvme_completion_t *out_completion) {
    if (!larativa_clock_is_validated() || !queue || !command || queue->poisoned || !queue->submission ||
        !queue->completion || queue->depth < 2u || queue->sq_tail >= queue->depth ||
        queue->cq_head >= queue->depth) return false;

    volatile uint32_t *sq_db = doorbell(queue->queue_id, false);
    volatile uint32_t *cq_db = doorbell(queue->queue_id, true);
    if (!sq_db || !cq_db) return false;

    uint16_t command_id = larativa_nvme_next_command_id(queue->next_command_id);
    queue->next_command_id = command_id;

    volatile nvme_command_t *sq = &queue->submission[queue->sq_tail];
    uint32_t first_dword = command->cdw[0];
    sq->cdw[0] = (first_dword & 0x0000FFFFu) | ((uint32_t)command_id << 16);
    for (uint32_t i = 1; i < 16u; ++i) sq->cdw[i] = command->cdw[i];
    __asm__ __volatile__("mfence" ::: "memory");
    queue->sq_tail = (uint16_t)((queue->sq_tail + 1u) % queue->depth);
    *sq_db = queue->sq_tail;
    __asm__ __volatile__("mfence" ::: "memory");

#if defined(LARATIVA_NVME_TEST_INJECT_TIMEOUT)
    if (queue == &g_io_queue && !g_nvme_fault_injection_fired) {
        g_nvme_fault_injection_fired = true;
        quarantine_controller(queue, "test-injected completion timeout after SQ doorbell");
        return false; /* Outstanding command buffer/queue stay pinned. */
    }
#endif

    volatile nvme_completion_t *completion = &queue->completion[queue->cq_head];
    uint64_t start_us = 0, now_us = 0;
    bool complete = false;
    if (!larativa_clock_now_us(&start_us)) {
        quarantine_controller(queue, "monotonic clock unavailable after command submission");
        return false;
    }
    for (uint64_t polls = 0; !larativa_nvme_poll_limit_reached(polls, NVME_COMPLETION_MAX_POLLS); ++polls) {
        uint16_t status = completion->status;
        if ((status & 1u) == queue->phase) { complete = true; break; }
        if (!larativa_clock_now_us(&now_us) || larativa_nvme_deadline_expired(start_us, now_us, NVME_COMMAND_TIMEOUT_US))
            break;
        larativa_pause();
    }
    if (!complete) {
        quarantine_controller(queue, "30-second command deadline or independent poll limit expired; possible in-flight DMA");
        return false;
    }
    __asm__ __volatile__("mfence" ::: "memory");
    nvme_completion_t copied;
    copied.result = completion->result;
    copied.reserved = completion->reserved;
    copied.sq_head = completion->sq_head;
    copied.sq_id = completion->sq_id;
    copied.command_id = completion->command_id;
    copied.status = completion->status;

#if defined(LARATIVA_NVME_TEST_INJECT_BAD_CID)
    if (queue == &g_io_queue && !g_nvme_fault_injection_fired) {
        g_nvme_fault_injection_fired = true;
        copied.command_id = larativa_nvme_next_command_id(command_id);
    }
#endif

    if (!larativa_nvme_completion_matches(command_id, queue->queue_id, queue->depth,
                                          copied.command_id, copied.sq_id, copied.sq_head)) {
        quarantine_controller(queue, "completion CID/SQID/SQ-head mismatch");
        return false;
    }

    queue->cq_head = (uint16_t)((queue->cq_head + 1u) % queue->depth);
    if (queue->cq_head == 0) queue->phase ^= 1u;
    *cq_db = queue->cq_head;
    __asm__ __volatile__("mfence" ::: "memory");
    if (out_completion) *out_completion = copied;
    return ((copied.status >> 1) & 0x7FFu) == 0u;
}

static void command_set_prp1(nvme_command_t *command, uint64_t physical) {
    ((uint64_t *)(void *)command)[3] = physical;
}

static bool admin_identify(uint32_t namespace_id, uint8_t cns, uint64_t data_phys,
                           nvme_completion_t *completion) {
    nvme_command_t command = {0};
    command.cdw[0] = NVME_OPC_IDENTIFY;
    command.cdw[1] = namespace_id;
    command_set_prp1(&command, data_phys);
    command.cdw[10] = cns;
    return queue_submit(&g_admin_queue, &command, completion);
}

static void copy_trimmed(char *destination, uint32_t destination_size,
                         const char *source, uint32_t source_size) {
    uint32_t length = source_size < destination_size - 1u ? source_size : destination_size - 1u;
    while (length > 0u && (source[length - 1u] == ' ' || source[length - 1u] == '\0')) --length;
    for (uint32_t i = 0; i < length; ++i) destination[i] = source[i];
    destination[length] = '\0';
}

static bool create_io_queues(uint16_t depth) {
    nvme_command_t command = {0};
    nvme_completion_t completion;
    command.cdw[0] = NVME_OPC_CREATE_IO_CQ;
    command_set_prp1(&command, g_io_cq_phys);
    command.cdw[10] = ((uint32_t)(depth - 1u) << 16) | NVME_IO_QID;
    command.cdw[11] = 1u; /* Physically contiguous, interrupts disabled (polling). */
    if (!queue_submit(&g_admin_queue, &command, &completion)) return false;

    zero_memory(&command, sizeof(command));
    command.cdw[0] = NVME_OPC_CREATE_IO_SQ;
    command_set_prp1(&command, g_io_sq_phys);
    command.cdw[10] = ((uint32_t)(depth - 1u) << 16) | NVME_IO_QID;
    command.cdw[11] = (1u << 16) | 1u; /* CQID=1, physically contiguous. */
    return queue_submit(&g_admin_queue, &command, &completion);
}

bool larativa_nvme_init(void) {
    zero_memory(&g_info, sizeof(g_info));
    if (!larativa_clock_is_validated()) {
        larativa_serial_write("[NVMe] Disabled: monotonic clock did not pass the 15-second LAPIC accuracy gate.\n");
        return false;
    }
    g_ready = false;
    g_nvme_pci_device = NULL;
    g_io_transfer_phys = 0;
    g_io_transfer_buffer = NULL;
    g_io_command_busy = false;
    g_quarantined = false;
#if defined(LARATIVA_NVME_TEST_INJECT_TIMEOUT) || defined(LARATIVA_NVME_TEST_INJECT_BAD_CID)
    g_nvme_fault_injection_fired = false;
#endif
    if (!larativa_clock_is_ready()) {
        larativa_serial_write("[NVMe] Disabled: calibrated monotonic deadline clock is unavailable.\n");
        return false;
    }
    const larativa_pci_device_t *device =
        larativa_pci_find_class(NVME_CLASS, NVME_SUBCLASS, NVME_PROGIF);
    if (!device) {
        larativa_serial_write("[NVMe] No NVMe controller discovered; storage support remains unavailable.\n");
        return true; /* Optional device, not a kernel boot failure. */
    }
    g_info.present = true;
    g_nvme_pci_device = device;
    g_info.vendor_id = device->vendor_id;
    g_info.device_id = device->device_id;
    g_info.read_only = true; /* Explicit opt-in required even after the write path exists. */
    g_io_command_busy = false;
    const larativa_acpi_info_t *firmware = larativa_acpi_get_info();
    if (firmware && firmware->has_iommu_table) {
        larativa_serial_write("[NVMe] ACPI DMAR/IVRS table present; IOMMU mapping is not implemented.\n");
        larativa_serial_write("[NVMe] Refusing bus-master DMA until the IOMMU driver is available.\n");
        return false;
    }

    uint32_t bar0_raw = larativa_pci_read_config32(device, 0x10u);
    if (bar0_raw == 0xFFFFFFFFu || (bar0_raw & 1u) || (((bar0_raw >> 1) & 3u) != 2u)) {
        larativa_serial_write("[NVMe] Controller BAR0 is not a valid 64-bit memory BAR.\n");
        return false;
    }
    uint64_t bar0 = device->bars[0];
    if (bar0 == 0 || !map_mmio(bar0, NVME_DOORBELL_BASE + 0x1000u)) {
        larativa_serial_write("[NVMe] Could not map controller MMIO registers.\n");
        return false;
    }
    uint16_t command_register = larativa_pci_read_config16(device, 0x04u);
    if (!larativa_pci_write_config16(device, 0x04u,
                                      (uint16_t)(command_register | (1u << 1) | (1u << 2)))) {
        larativa_serial_write("[NVMe] Could not enable PCI memory-space and bus-master bits.\n");
        return false;
    }

    g_regs = (volatile uint8_t *)(uintptr_t)bar0;
    uint64_t capability = reg_read64(NVME_REG_CAP);
    uint32_t version = reg_read32(NVME_REG_VS);
    g_info.version = version;
    uint32_t mqes = (uint32_t)(capability & 0xFFFFu) + 1u;
    uint32_t dstrd = (uint32_t)((capability >> 32) & 0xFu);
    uint32_t mps_min = (uint32_t)((capability >> 48) & 0xFu);
    uint32_t mps_max = (uint32_t)((capability >> 52) & 0xFu);
    uint32_t timeout_units = (uint32_t)((capability >> 24) & 0xFFu);
    /* NVMe CAP.TO is the controller-ready transition deadline in 500 ms units. */
    g_controller_ready_timeout_us = larativa_nvme_cap_to_timeout_us((uint8_t)timeout_units);
    if (mqes < 2u || mps_min > mps_max || mps_min > 0u ||
        (capability & NVME_CAP_CSS_NVM) == 0) {
        larativa_serial_write("[NVMe] Unsupported CAP queue depth, NVM command set or minimum page size.\n");
        return false;
    }
    g_doorbell_stride = dstrd;
    uint64_t doorbell_end = NVME_DOORBELL_BASE +
        ((uint64_t)(2u * NVME_IO_QID + 1u) * 4u << dstrd) + 4u;
    if (doorbell_end > NVME_MAX_MMIO_MAP || !map_mmio(bar0, doorbell_end)) {
        larativa_serial_write("[NVMe] Doorbell register aperture exceeds supported MMIO window.\n");
        return false;
    }
    g_doorbell_map_size = (uint32_t)((doorbell_end + LARATIVA_PAGE_SIZE - 1u) & ~(LARATIVA_PAGE_SIZE - 1u));

    uint32_t cc = reg_read32(NVME_REG_CC);
    if (cc & NVME_CC_ENABLE) {
        reg_write32(NVME_REG_CC, cc & ~NVME_CC_ENABLE);
        if (!wait_ready(false)) {
            larativa_serial_write("[NVMe] Controller did not become not-ready after disable.\n");
            return false;
        }
    }

    uint16_t depth = (uint16_t)(mqes < NVME_QUEUE_DEPTH ? mqes : NVME_QUEUE_DEPTH);
    if (depth < 16u) depth = (uint16_t)mqes;
    g_info.queue_depth = depth;
    g_admin_sq_phys = larativa_phys_alloc_pages(1, 1, "nvme-admin-sq", true);
    g_admin_cq_phys = larativa_phys_alloc_pages(1, 1, "nvme-admin-cq", true);
    if (!g_admin_sq_phys || !g_admin_cq_phys ||
        !queue_alloc(&g_admin_queue, NVME_ADMIN_QID, g_admin_sq_phys, g_admin_cq_phys, depth)) {
        larativa_serial_write("[NVMe] Admin queue memory allocation failed.\n");
        return false;
    }

    uint32_t aqa = ((uint32_t)(depth - 1u) << 16) | (uint32_t)(depth - 1u);
    reg_write32(NVME_REG_AQA, aqa);
    reg_write64(NVME_REG_ASQ, g_admin_sq_phys);
    reg_write64(NVME_REG_ACQ, g_admin_cq_phys);
    /* IOSQES=6 (64-byte command), IOCQES=4 (16-byte completion), MPS=0. */
    reg_write32(NVME_REG_CC, NVME_CC_ENABLE | (6u << 16) | (4u << 20));
    /* Use CAP.TO for the CC.EN -> CSTS.RDY transition deadline. */
    if (!wait_ready(true)) {
        larativa_serial_write("[NVMe] Controller did not enter ready state.\n");
        return false;
    }
    g_info.controller_ready = true;

    uint64_t identify_controller_phys = larativa_phys_alloc_pages(1, 1, "nvme-identify-controller", true);
    uint64_t ns_list_phys = larativa_phys_alloc_pages(1, 1, "nvme-identify-ns-list", true);
    uint64_t identify_ns_phys = larativa_phys_alloc_pages(1, 1, "nvme-identify-namespace", true);
    if (!identify_controller_phys || !ns_list_phys || !identify_ns_phys) {
        larativa_serial_write("[NVMe] Identify buffer allocation failed.\n");
        return false;
    }
    nvme_completion_t completion;
    zero_memory((void *)(uintptr_t)identify_controller_phys, LARATIVA_PAGE_SIZE);
    if (!admin_identify(0, NVME_CNS_CONTROLLER, identify_controller_phys, &completion)) {
        larativa_serial_write("[NVMe] Identify Controller command failed.\n");
        return false;
    }
    const uint8_t *controller_data = (const uint8_t *)(uintptr_t)identify_controller_phys;
    copy_trimmed(g_info.model, sizeof(g_info.model), (const char *)(controller_data + 24u), 40u);

    zero_memory((void *)(uintptr_t)ns_list_phys, LARATIVA_PAGE_SIZE);
    if (!admin_identify(0, NVME_CNS_ACTIVE_NAMESPACE_LIST, ns_list_phys, &completion)) {
        larativa_serial_write("[NVMe] Identify Active Namespace List failed.\n");
        return false;
    }
    uint32_t namespace_id = *(const uint32_t *)(uintptr_t)ns_list_phys;
    if (namespace_id == 0u) {
        larativa_serial_write("[NVMe] Controller has no active namespace.\n");
        return false;
    }
    zero_memory((void *)(uintptr_t)identify_ns_phys, LARATIVA_PAGE_SIZE);
    if (!admin_identify(namespace_id, NVME_CNS_NAMESPACE, identify_ns_phys, &completion)) {
        larativa_serial_write("[NVMe] Identify Namespace command failed.\n");
        return false;
    }
    const uint8_t *namespace_data = (const uint8_t *)(uintptr_t)identify_ns_phys;
    uint64_t namespace_blocks = *(const uint64_t *)(const void *)(namespace_data + 0u);
    uint8_t flbas = namespace_data[26u];
    uint8_t format_index = (uint8_t)(flbas & 0x0Fu);
    uint8_t format_count = namespace_data[25u] & 0x0Fu;
    if (format_index > format_count || format_index >= 16u) {
        larativa_serial_write("[NVMe] Namespace selected LBA format is invalid.\n");
        return false;
    }
    const uint8_t *lbaf = namespace_data + NVME_LBAF_OFFSET + ((uint32_t)format_index * 4u);
    uint8_t lbads = lbaf[2u];
    uint32_t block_size = lbads < 13u ? (1u << lbads) : 0u;
    if (namespace_blocks == 0 || block_size < 512u || block_size > LARATIVA_PAGE_SIZE) {
        larativa_serial_write("[NVMe] Namespace LBA size/capacity is not supported by this read-only stage.\n");
        return false;
    }
    g_info.namespace_id = namespace_id;
    g_info.namespace_blocks = namespace_blocks;
    g_info.logical_block_size = block_size;

    g_io_sq_phys = larativa_phys_alloc_pages(1, 1, "nvme-io-sq", true);
    g_io_cq_phys = larativa_phys_alloc_pages(1, 1, "nvme-io-cq", true);
    g_io_transfer_phys = larativa_phys_alloc_pages(1, 1, "nvme-io-transfer-retained", true);
    g_io_transfer_buffer = (uint8_t *)(uintptr_t)g_io_transfer_phys;
    if (!g_io_sq_phys || !g_io_cq_phys || !g_io_transfer_phys ||
        !queue_alloc(&g_io_queue, NVME_IO_QID, g_io_sq_phys, g_io_cq_phys, depth) ||
        !create_io_queues(depth)) {
        larativa_serial_write("[NVMe] I/O queue creation failed.\n");
        return false;
    }

    g_info.namespace_ready = true;
    g_ready = true;
    larativa_serial_write("[NVMe] Controller initialized in polling mode; namespace ready (write-protected by default).\n");
    larativa_serial_write("[NVMe] Model: "); larativa_serial_write(g_info.model);
    larativa_serial_write("; namespace blocks: "); larativa_serial_write_u64(g_info.namespace_blocks);
    larativa_serial_write("; logical block size: "); larativa_serial_write_u64(g_info.logical_block_size);
    larativa_serial_write(" bytes; CAP.TO units: "); larativa_serial_write_u64(timeout_units);
    larativa_serial_write("; effective ready deadline us: ");
    larativa_serial_write_u64(g_controller_ready_timeout_us);
    larativa_serial_write("\n");
    return true;
}

static bool nvme_io_submit(nvme_command_t *command) {
    if (!g_ready || !command || g_io_command_busy) return false;
    g_io_command_busy = true;
    nvme_completion_t completion;
    bool result = queue_submit(&g_io_queue, command, &completion);
    g_io_command_busy = false;
    return result;
}

#if defined(LARATIVA_NVME_TEST_INJECT_TIMEOUT) || defined(LARATIVA_NVME_TEST_INJECT_BAD_CID)
bool larativa_nvme_fault_injection_test(void) {
    if (!g_ready || !g_io_transfer_buffer || !g_io_transfer_phys || !g_nvme_pci_device) {
        larativa_serial_write("[FAIL] H1 NVMe fault injection prerequisites unavailable.\n");
        return false;
    }
    nvme_command_t command = {0};
    command.cdw[0] = NVME_OPC_READ;
    command.cdw[1] = g_info.namespace_id;
    command_set_prp1(&command, g_io_transfer_phys);
    command.cdw[10] = 0u;
    command.cdw[11] = 0u;
    command.cdw[12] = 0u; /* One logical block. */
    bool result = nvme_io_submit(&command);
    (void)result;
    uint16_t pci_command = larativa_pci_read_config16(g_nvme_pci_device, 0x04u);
    bool master_disabled = pci_command != 0xFFFFu && (pci_command & (1u << 2)) == 0u;
    bool passed = !g_ready && g_quarantined && g_io_queue.poisoned && master_disabled;
    if (passed) {
#if defined(LARATIVA_NVME_TEST_INJECT_TIMEOUT)
        larativa_serial_write("[PASS] H1 injected timeout quarantined NVMe queue and revoked bus mastering.\n");
#else
        larativa_serial_write("[PASS] H1 injected bad completion CID quarantined NVMe queue and revoked bus mastering.\n");
#endif
    } else {
        larativa_serial_write("[FAIL] H1 fault injection did not fully quarantine the NVMe controller.\n");
    }
    return passed;
}
#endif

static bool validate_dma_page(const void *page_aligned_buffer) {
    if (!page_aligned_buffer ||
        ((uintptr_t)page_aligned_buffer & (LARATIVA_PAGE_SIZE - 1ULL)) != 0) return false;
    uint64_t physical = 0;
    uint64_t page_flags = 0;
    if (!larativa_vmm_translate((uint64_t)(uintptr_t)page_aligned_buffer, &physical, &page_flags) ||
        (physical & (LARATIVA_PAGE_SIZE - 1ULL)) != 0 || !(page_flags & (1ULL << 1))) return false;
    /* NX is a CPU instruction-fetch permission, not a DMA access permission. */
    return true;
}

bool larativa_nvme_read_one(uint64_t lba, void *page_aligned_buffer) {
    if (!g_ready || !g_io_transfer_buffer || !page_aligned_buffer ||
        ((uintptr_t)page_aligned_buffer & (LARATIVA_PAGE_SIZE - 1ULL)) != 0 ||
        lba >= g_info.namespace_blocks || !validate_dma_page(g_io_transfer_buffer))
        return false;
    nvme_command_t command = {0};
    command.cdw[0] = NVME_OPC_READ;
    command.cdw[1] = g_info.namespace_id;
    command_set_prp1(&command, g_io_transfer_phys);
    command.cdw[10] = (uint32_t)lba;
    command.cdw[11] = (uint32_t)(lba >> 32);
    command.cdw[12] = 0u; /* NLB=0 means one logical block. */
    if (!nvme_io_submit(&command)) return false;
    copy_memory(page_aligned_buffer, g_io_transfer_buffer, g_info.logical_block_size);
    return true;
}

bool larativa_nvme_write_one(uint64_t lba, const void *page_aligned_buffer) {
    if (!g_ready || g_info.read_only || !g_io_transfer_buffer || !page_aligned_buffer ||
        ((uintptr_t)page_aligned_buffer & (LARATIVA_PAGE_SIZE - 1ULL)) != 0 ||
        lba >= g_info.namespace_blocks || !validate_dma_page(g_io_transfer_buffer)) return false;
    /* Only the private, persistent transfer page is exposed to controller DMA. */
    copy_memory(g_io_transfer_buffer, page_aligned_buffer, g_info.logical_block_size);
    nvme_command_t command = {0};
    command.cdw[0] = NVME_OPC_WRITE;
    command.cdw[1] = g_info.namespace_id;
    command_set_prp1(&command, g_io_transfer_phys);
    command.cdw[10] = (uint32_t)lba;
    command.cdw[11] = (uint32_t)(lba >> 32);
    command.cdw[12] = (1u << 30); /* FUA: request durable media completion for this command. */
    return nvme_io_submit(&command);
}

bool larativa_nvme_flush(void) {
    if (!g_ready || g_info.read_only) return false;
    nvme_command_t command = {0};
    command.cdw[0] = NVME_OPC_FLUSH;
    command.cdw[1] = g_info.namespace_id;
    return nvme_io_submit(&command);
}

bool larativa_nvme_set_write_enabled(bool enabled) {
    if (!g_ready) return false;
    g_info.read_only = !enabled;
    larativa_serial_write(enabled
        ? "[NVMe] WARNING: namespace writes explicitly enabled by kernel policy.\n"
        : "[NVMe] Namespace write protection re-enabled.\n");
    return true;
}

const larativa_nvme_info_t *larativa_nvme_get_info(void) { return &g_info; }

void larativa_nvme_dump_info(void) {
    larativa_serial_write("\n[NVMe] Storage controller diagnostics\n");
    larativa_serial_write("  Present: "); larativa_serial_write(g_info.present ? "yes" : "no");
    larativa_serial_write("\n  Controller ready: "); larativa_serial_write(g_info.controller_ready ? "yes" : "no");
    larativa_serial_write("\n  Namespace ready: "); larativa_serial_write(g_info.namespace_ready ? "yes" : "no");
    larativa_serial_write("\n  Read-only API: "); larativa_serial_write(g_info.read_only ? "enabled\n" : "disabled\n");
    if (g_info.present) {
        larativa_serial_write("  PCI ID: "); larativa_serial_write_hex64(((uint64_t)g_info.vendor_id << 16) | g_info.device_id);
        larativa_serial_write("\n  NVMe version: "); larativa_serial_write_u64(g_info.version);
        larativa_serial_write("\n  Namespace ID: "); larativa_serial_write_u64(g_info.namespace_id);
        larativa_serial_write("\n  Capacity in blocks: "); larativa_serial_write_u64(g_info.namespace_blocks);
        larativa_serial_write("\n  Logical block bytes: "); larativa_serial_write_u64(g_info.logical_block_size);
        larativa_serial_write("\n  Model: "); larativa_serial_write(g_info.model);
        larativa_serial_write("\n");
    }
}
