#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "../kernel/fs/larafs.h"
#include "../kernel/storage/block.h"

#define TEST_BLOCK_SIZE 4096u
#define TEST_BLOCKS 16u
#define TEST_DISK_BYTES (2u * 1024u * 1024u)
#define TEST_MAGIC "LARAFS1"
#define TEST_FILE_DATA "LARATIVA M11 persistent filesystem test\n"

typedef struct __attribute__((packed)) {
    char magic[8]; uint32_t version, header_size, block_size, flags;
    uint64_t volume_blocks, inode_table_block; uint32_t inode_count, inode_record_size;
    uint64_t data_start_block, root_inode; uint8_t volume_id[16]; char label[32];
    uint32_t checksum; uint8_t reserved[12];
} test_superblock_t;

typedef struct __attribute__((packed)) {
    uint64_t inode, parent_inode, size_bytes, extent_start_block, extent_block_count;
    uint32_t flags, mode; char name[64]; uint32_t checksum; uint8_t reserved[12];
} test_inode_t;

_Static_assert(sizeof(test_superblock_t) == 128, "superblock layout");
_Static_assert(sizeof(test_inode_t) == 128, "inode layout");

static uint8_t disk[TEST_DISK_BYTES];
static larativa_block_device_info_t device = {true, true, 512u, TEST_BLOCKS * 8u, "host-test"};

static uint32_t crc32_test(const void *data, uint32_t size) {
    const uint8_t *p = data; uint32_t crc = 0xFFFFFFFFu;
    for (uint32_t i = 0; i < size; ++i) {
        crc ^= p[i];
        for (uint32_t b = 0; b < 8; ++b) crc = (crc >> 1) ^ (0xEDB88320u & (uint32_t)-(int32_t)(crc & 1u));
    }
    return ~crc;
}

bool larativa_block_is_available(void) { return true; }
const larativa_block_device_info_t *larativa_block_get_info(void) { return &device; }
bool larativa_block_read_bytes(uint64_t offset, void *out, uint64_t length) {
    if (offset > sizeof(disk) || length > sizeof(disk) - offset) return false;
    memcpy(out, disk + offset, (size_t)length); return true;
}
bool larativa_block_write_bytes(uint64_t offset, const void *in, uint64_t length) {
    if (device.read_only || offset > sizeof(disk) || length > sizeof(disk) - offset) return false;
    memcpy(disk + offset, in, (size_t)length); return true;
}
void larativa_serial_write(const char *s) { (void)s; }
void larativa_serial_write_u64(uint64_t value) { (void)value; }

static void build_valid_disk(void) {
    memset(disk, 0, sizeof(disk));
    test_superblock_t sb = {0};
    memcpy(sb.magic, TEST_MAGIC, 7); sb.version = 1; sb.header_size = sizeof(sb);
    sb.block_size = TEST_BLOCK_SIZE; sb.volume_blocks = TEST_BLOCKS;
    sb.inode_table_block = 2; sb.inode_count = 2; sb.inode_record_size = sizeof(test_inode_t);
    sb.data_start_block = 4; sb.root_inode = 1; memcpy(sb.label, "HOSTTEST", 8);
    sb.checksum = 0; sb.checksum = crc32_test(&sb, sizeof(sb));
    memcpy(disk + TEST_BLOCK_SIZE, &sb, sizeof(sb));

    test_inode_t root = {0};
    root.inode = 1; root.parent_inode = 1; root.flags = 1; strcpy(root.name, "/");
    root.checksum = crc32_test(&root, sizeof(root));
    test_inode_t file = {0};
    root.checksum = 0; root.checksum = crc32_test(&root, sizeof(root));
    file.inode = 2; file.parent_inode = 1; file.size_bytes = sizeof(TEST_FILE_DATA) - 1u;
    file.extent_start_block = 4; file.extent_block_count = 1; file.flags = 2;
    strcpy(file.name, "hello.txt"); file.checksum = crc32_test(&file, sizeof(file));
    memcpy(disk + 2u * TEST_BLOCK_SIZE, &root, sizeof(root));
    memcpy(disk + 2u * TEST_BLOCK_SIZE + sizeof(root), &file, sizeof(file));
    memcpy(disk + 4u * TEST_BLOCK_SIZE, TEST_FILE_DATA, sizeof(TEST_FILE_DATA) - 1u);
}

static bool load_image(const char *path) {
    FILE *image = fopen(path, "rb");
    if (!image) return false;
    size_t got = fread(disk, 1, sizeof(disk), image);
    bool close_ok = fclose(image) == 0;
    device.block_count = sizeof(disk) / device.logical_block_size;
    return got == sizeof(disk) && close_ok;
}

static bool save_image(const char *path) {
    FILE *image = fopen(path, "wb");
    if (!image) return false;
    bool ok = fwrite(disk, 1, sizeof(disk), image) == sizeof(disk);
    return fclose(image) == 0 && ok;
}

static const char PERSIST_MARKER[] = "LARATIVA_PERSIST_V092\n";

int main(int argc, char **argv) {
    if (argc == 3 && strcmp(argv[1], "--persist-write") == 0) {
        if (!load_image(argv[2]) || !larativa_larafs_mount()) {
            puts("FAIL: LARAFS persistence write image could not mount"); return 1;
        }
        device.read_only = false; /* Host-only simulation of explicit write opt-in. */
        uint64_t written = 0;
        if (!larativa_larafs_write("/README.txt", 0, PERSIST_MARKER,
                                   sizeof(PERSIST_MARKER) - 1u, &written) ||
            written != sizeof(PERSIST_MARKER) - 1u || !save_image(argv[2])) {
            puts("FAIL: LARAFS persistence write phase failed"); return 1;
        }
        puts("PASS: LARAFS host persistence phase 1 wrote marker and saved image");
        return 0;
    }
    if (argc == 3 && strcmp(argv[1], "--persist-verify") == 0) {
        if (!load_image(argv[2]) || !larativa_larafs_mount()) {
            puts("FAIL: LARAFS persistence verify image could not mount"); return 1;
        }
        char marker[sizeof(PERSIST_MARKER)] = {0}; uint64_t read = 0;
        if (!larativa_larafs_read("/README.txt", 0, marker, sizeof(PERSIST_MARKER) - 1u, &read) ||
            read != sizeof(PERSIST_MARKER) - 1u ||
            memcmp(marker, PERSIST_MARKER, sizeof(PERSIST_MARKER) - 1u) != 0) {
            puts("FAIL: LARAFS host persistence marker did not survive a second process"); return 1;
        }
        puts("PASS: LARAFS host persistence marker survived a separate process/image reload");
        return 0;
    }
    if (argc == 2) {
        if (!load_image(argv[1])) { puts("FAIL: could not open generated LARAFS image"); return 1; }
        if (!larativa_larafs_mount()) { puts("FAIL: generated LARAFS image did not mount"); return 1; }
        larativa_fs_dirent_t generated_entry;
        if (!larativa_larafs_stat("/README.txt", &generated_entry) ||
            generated_entry.type != LARATIVA_FS_NODE_FILE || !generated_entry.read_only) {
            puts("FAIL: generated image README inode missing"); return 1;
        }
        char generated_text[128] = {0}; uint64_t generated_read = 0;
        if (!larativa_larafs_read("/README.txt", 0, generated_text, sizeof(generated_text) - 1u, &generated_read) ||
            generated_read == 0u || strstr(generated_text, "LARAFS v1 test volume") == NULL) {
            puts("FAIL: generated image README content mismatch"); return 1;
        }
        puts("PASS: Python-generated disposable LARAFS image mounts and README.txt reads through kernel parser");
        return 0;
    }
    if (argc == 4 && strcmp(argv[1], "--expect-elf") == 0) {
        if (!load_image(argv[2]) || !larativa_larafs_mount()) {
            puts("FAIL: LARAFS ELF image could not mount"); return 1;
        }
        FILE *expected_file = fopen(argv[3], "rb");
        if (!expected_file) { puts("FAIL: ELF fixture could not be opened"); return 1; }
        if (fseek(expected_file, 0, SEEK_END) != 0) { fclose(expected_file); return 1; }
        long expected_size = ftell(expected_file);
        if (expected_size <= 0 || fseek(expected_file, 0, SEEK_SET) != 0) { fclose(expected_file); return 1; }
        uint8_t *expected = (uint8_t *)malloc((size_t)expected_size);
        uint8_t *actual = (uint8_t *)malloc((size_t)expected_size);
        bool expected_ok = expected && fread(expected, 1, (size_t)expected_size, expected_file) == (size_t)expected_size;
        bool close_ok = fclose(expected_file) == 0;
        larativa_fs_dirent_t elf_entry; uint64_t read_count = 0;
        bool metadata_ok = larativa_larafs_stat("/BIN/ELFSMOKE.ELF", &elf_entry) &&
            elf_entry.type == LARATIVA_FS_NODE_FILE && elf_entry.size == (uint64_t)expected_size;
        bool content_ok = metadata_ok && actual &&
            larativa_larafs_read("/BIN/ELFSMOKE.ELF", 0, actual, (uint64_t)expected_size, &read_count) &&
            read_count == (uint64_t)expected_size && expected_ok && close_ok;
        for (long i = 0; content_ok && i < expected_size; ++i)
            if (actual[i] != 0u) content_ok = false;
        free(expected); free(actual);
        if (!content_ok) { puts("FAIL: generated LARAFS ELF path/content mismatch"); return 1; }
        puts("PASS: generated LARAFS image has a zero-filled /BIN/ELFSMOKE.ELF extent sized for the exact fixture; first boot must persist it");
        return 0;
    }
    build_valid_disk();
    if (!larativa_larafs_mount()) { puts("FAIL: valid image did not mount"); return 1; }
    larativa_fs_dirent_t entry;
    if (!larativa_larafs_stat("/hello.txt", &entry) || entry.type != LARATIVA_FS_NODE_FILE || !entry.read_only) {
        puts("FAIL: file stat mismatch"); return 1;
    }
    char output[96] = {0}; uint64_t count = 0;
    if (!larativa_larafs_read("/hello.txt", 0, output, sizeof(output), &count) ||
        count != sizeof(TEST_FILE_DATA) - 1u || memcmp(output, TEST_FILE_DATA, count) != 0) {
        puts("FAIL: file read mismatch"); return 1;
    }
    larativa_fs_dirent_t entries[4]; uint32_t entry_count = 0;
    if (!larativa_larafs_list("/", entries, 4, &entry_count) || entry_count != 1u ||
        strcmp(entries[0].name, "hello.txt") != 0) {
        puts("FAIL: root directory listing mismatch"); return 1;
    }
    const char patch[] = "WRITE"; uint64_t written = 0;
    if (larativa_larafs_write("/hello.txt", 0, patch, sizeof(patch) - 1u, &written) || written != 0u) {
        puts("FAIL: read-only filesystem accepted persistent write"); return 1;
    }
    device.read_only = false; /* Simulate explicit kernel opt-in after mount. */
    if (!larativa_larafs_write("/hello.txt", 0, patch, sizeof(patch) - 1u, &written) || written != sizeof(patch) - 1u) {
        puts("FAIL: bounded in-place file write failed"); return 1;
    }
    char changed[6] = {0};
    if (!larativa_larafs_read("/hello.txt", 0, changed, 5u, &count) || memcmp(changed, "WRITE", 5u) != 0) {
        puts("FAIL: in-place write was not readable"); return 1;
    }
    if (larativa_larafs_write("/hello.txt", sizeof(TEST_FILE_DATA) - 3u, patch, sizeof(patch), &written) || written != 0u) {
        puts("FAIL: persistent in-place write beyond EOF was not rejected"); return 1;
    }
    if (!larativa_larafs_write("/hello.txt", sizeof(TEST_FILE_DATA) - 3u, patch, 2u, &written) || written != 2u) {
        puts("FAIL: exact end-of-file in-place write failed"); return 1;
    }
    device.read_only = true;
    ((test_inode_t *)(void *)(disk + 2u * TEST_BLOCK_SIZE + sizeof(test_inode_t)))->checksum ^= 1u;
    if (larativa_larafs_mount()) { puts("FAIL: corrupted inode checksum was accepted"); return 1; }
    puts("PASS: LARAFS mount, lookup, read, read-only default, bounded in-place write, EOF overrun rejection and corrupt-inode rejection");
    return 0;
}
