#include <assert.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../kernel/process/elf_vfs.h"
#include "../kernel/process/elf64.h"
#include "../kernel/fs/vfs.h"
#include "../kernel/fs/fs_types.h"
#include "../kernel/mm/memory.h"

#define TEST_FILE_SIZE 0x3000u
#define TEST_PHDR_OFFSET 64u
#define TEST_PHDR_SIZE 56u
#define TEST_PAGE_SIZE 4096u

static uint8_t file_data[TEST_FILE_SIZE];
static bool file_exists;
static bool file_is_directory;
static bool force_read_error;
static bool change_inode_after_read;
static bool fail_allocation;
static uint64_t reported_size;
static uint64_t available_size;
static uint64_t inode_id;
static void *active_buffer;
static uint64_t active_pages;
static uint32_t alloc_calls;
static uint32_t free_calls;
static uint32_t spawn_calls;
static bool buffer_live_at_spawn;

static void put16(uint8_t *p, uint16_t v) { p[0]=(uint8_t)v; p[1]=(uint8_t)(v>>8); }
static void put32(uint8_t *p, uint32_t v) { for (unsigned i=0;i<4;i++) p[i]=(uint8_t)(v>>(8u*i)); }
static void put64(uint8_t *p, uint64_t v) { for (unsigned i=0;i<8;i++) p[i]=(uint8_t)(v>>(8u*i)); }

static void set_phdr(uint8_t *p, uint32_t flags, uint64_t offset, uint64_t vaddr,
                     uint64_t filesz, uint64_t memsz) {
    memset(p, 0, TEST_PHDR_SIZE);
    put32(p, 1u); put32(p+4, flags); put64(p+8, offset);
    put64(p+16, vaddr); put64(p+24, vaddr);
    put64(p+32, filesz); put64(p+40, memsz); put64(p+48, TEST_PAGE_SIZE);
}

static void make_valid_elf(void) {
    memset(file_data, 0, sizeof(file_data));
    file_data[0]=0x7F; file_data[1]='E'; file_data[2]='L'; file_data[3]='F';
    file_data[4]=2; file_data[5]=1; file_data[6]=1;
    put16(file_data+16, 3); put16(file_data+18, 62); put32(file_data+20, 1);
    put64(file_data+24, 0x1000); put64(file_data+32, TEST_PHDR_OFFSET);
    put16(file_data+52, 64); put16(file_data+54, TEST_PHDR_SIZE); put16(file_data+56, 2);
    set_phdr(file_data+TEST_PHDR_OFFSET, 5, 0x1000, 0x1000, 16, 4096);
    set_phdr(file_data+TEST_PHDR_OFFSET+TEST_PHDR_SIZE, 6, 0x2000, 0x3000, 8, 8192);
    for (unsigned i=0;i<16;i++) file_data[0x1000+i]=(uint8_t)(0x90u+i);
    for (unsigned i=0;i<8;i++) file_data[0x2000+i]=(uint8_t)(0xA0u+i);
}

static void reset_case(void) {
    make_valid_elf();
    file_exists = true;
    file_is_directory = false;
    force_read_error = false;
    change_inode_after_read = false;
    fail_allocation = false;
    reported_size = sizeof(file_data);
    available_size = sizeof(file_data);
    inode_id = 7;
    active_buffer = NULL;
    active_pages = 0;
    alloc_calls = free_calls = spawn_calls = 0;
    buffer_live_at_spawn = false;
}

bool larativa_vfs_stat(const char *path, larativa_fs_dirent_t *out) {
    if (!path || strcmp(path, "/BIN/TEST.ELF") != 0 || !file_exists || !out) return false;
    memset(out, 0, sizeof(*out));
    out->inode = inode_id;
    out->size = reported_size;
    out->type = file_is_directory ? LARATIVA_FS_NODE_DIRECTORY : LARATIVA_FS_NODE_FILE;
    return true;
}

bool larativa_vfs_read(const char *path, uint64_t offset, void *buffer,
                       uint64_t length, uint64_t *out_read) {
    if (out_read) *out_read = 0;
    if (!path || strcmp(path, "/BIN/TEST.ELF") != 0 || force_read_error || !buffer) return false;
    if (offset >= available_size) return true;
    uint64_t amount = available_size - offset;
    if (amount > length) amount = length;
    memcpy(buffer, file_data + offset, (size_t)amount);
    if (out_read) *out_read = amount;
    if (change_inode_after_read) ++inode_id;
    return true;
}

uint64_t larativa_phys_alloc_pages(uint64_t page_count, uint64_t alignment_pages,
                                   const char *tag, bool persistent) {
    (void)tag; (void)persistent;
    ++alloc_calls;
    if (fail_allocation || page_count == 0 || alignment_pages != 1 || active_buffer) return 0;
    size_t bytes = (size_t)(page_count * TEST_PAGE_SIZE);
    active_buffer = aligned_alloc(TEST_PAGE_SIZE, bytes);
    if (!active_buffer) return 0;
    active_pages = page_count;
    memset(active_buffer, 0xA5, bytes);
    return (uint64_t)(uintptr_t)active_buffer;
}

bool larativa_phys_free_pages(uint64_t physical_base, uint64_t page_count) {
    if (!active_buffer || physical_base != (uint64_t)(uintptr_t)active_buffer || page_count != active_pages)
        return false;
    free(active_buffer);
    active_buffer = NULL;
    active_pages = 0;
    ++free_calls;
    return true;
}

uint32_t larativa_process_spawn_elf(const void *image, uint64_t image_size, const char *name) {
    (void)name;
    ++spawn_calls;
    buffer_live_at_spawn = active_buffer != NULL && image == active_buffer;
    larativa_elf64_plan_t plan;
    if (!image || !larativa_elf64_parse_static((const uint8_t *)image, image_size,
                                               LARATIVA_ELF64_DEFAULT_USER_SPAN, &plan))
        return UINT32_MAX;
    return 42u;
}

void larativa_serial_write(const char *message) { (void)message; }

static void assert_released(void) {
    assert(active_buffer == NULL);
    assert(active_pages == 0u);
}

int main(void) {
    reset_case();
    assert(larativa_process_spawn_elf_from_vfs("/BIN/TEST.ELF", "host-test") == 42u);
    assert(spawn_calls == 1u && buffer_live_at_spawn);
    assert(alloc_calls == 1u && free_calls == 1u);
    assert_released();
    puts("PASS: valid ELF is fully buffered before parse/spawn and transient pages are released");

    reset_case();
    file_exists = false;
    assert(larativa_process_spawn_elf_from_vfs("/BIN/TEST.ELF", "missing") == UINT32_MAX);
    assert(alloc_calls == 0u && spawn_calls == 0u); assert_released();
    puts("PASS: missing VFS file rejected before allocation");

    reset_case();
    reported_size = 0u;
    assert(larativa_process_spawn_elf_from_vfs("/BIN/TEST.ELF", "empty") == UINT32_MAX);
    assert(alloc_calls == 0u && spawn_calls == 0u); assert_released();
    puts("PASS: empty VFS file rejected before allocation");

    reset_case();
    available_size = sizeof(file_data) / 2u;
    assert(larativa_process_spawn_elf_from_vfs("/BIN/TEST.ELF", "truncated") == UINT32_MAX);
    assert(spawn_calls == 0u && alloc_calls == 1u && free_calls == 1u); assert_released();
    puts("PASS: short/truncated read rejected without parsing and buffer released");

    reset_case();
    reported_size = LARATIVA_ELF_VFS_MAX_FILE_SIZE + 1u;
    assert(larativa_process_spawn_elf_from_vfs("/BIN/TEST.ELF", "oversized") == UINT32_MAX);
    assert(alloc_calls == 0u && spawn_calls == 0u); assert_released();
    puts("PASS: over-1-MiB file rejected before allocation");

    reset_case();
    file_data[0] = 0;
    assert(larativa_process_spawn_elf_from_vfs("/BIN/TEST.ELF", "not-elf") == UINT32_MAX);
    assert(spawn_calls == 1u && alloc_calls == 1u && free_calls == 1u); assert_released();
    puts("PASS: non-ELF file reaches parser only after complete read, is rejected, and buffer released");

    reset_case();
    file_is_directory = true;
    assert(larativa_process_spawn_elf_from_vfs("/BIN/TEST.ELF", "directory") == UINT32_MAX);
    assert(alloc_calls == 0u && spawn_calls == 0u); assert_released();
    puts("PASS: directory path rejected before allocation");

    reset_case();
    force_read_error = true;
    assert(larativa_process_spawn_elf_from_vfs("/BIN/TEST.ELF", "io-error") == UINT32_MAX);
    assert(spawn_calls == 0u && alloc_calls == 1u && free_calls == 1u); assert_released();
    puts("PASS: VFS I/O failure releases temporary pages");

    reset_case();
    change_inode_after_read = true;
    assert(larativa_process_spawn_elf_from_vfs("/BIN/TEST.ELF", "identity-change") == UINT32_MAX);
    assert(spawn_calls == 0u && alloc_calls == 1u && free_calls == 1u); assert_released();
    puts("PASS: inode replacement between stat/read is rejected and buffer released");

    reset_case();
    fail_allocation = true;
    assert(larativa_process_spawn_elf_from_vfs("/BIN/TEST.ELF", "alloc-fail") == UINT32_MAX);
    assert(alloc_calls == 1u && free_calls == 0u && spawn_calls == 0u); assert_released();
    puts("PASS: buffer allocation failure fails closed without a spawn");

    reset_case();
    assert(larativa_process_spawn_elf_from_vfs("relative/path", "bad-path") == UINT32_MAX);
    assert(alloc_calls == 0u && spawn_calls == 0u); assert_released();
    puts("PASS: non-absolute path rejected before filesystem access");
    return 0;
}
