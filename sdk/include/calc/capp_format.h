#ifndef CALC_CAPP_FORMAT_H
#define CALC_CAPP_FORMAT_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum {
    CALC_CAPP_HEADER_SIZE_V0 = 128,
    CALC_CAPP_APPLICATION_ID_SIZE = 16,
    CALC_CAPP_ICON_WIDTH_V0 = 32,
    CALC_CAPP_ICON_HEIGHT_V0 = 32,
    CALC_CAPP_ICON_PALETTE_ENTRIES_V0 = 16,
    CALC_CAPP_ICON_PALETTE_BYTES_V0 = 32,
    CALC_CAPP_ICON_PIXEL_BYTES_V0 = 512,
    CALC_CAPP_ICON_PAYLOAD_BYTES_V0 = 544,
    CALC_CAPP_ICON_HEADER_SIZE_V0 = 24,
    CALC_CAPP_ICON_BYTES_V0 = 568,
    CALC_CAPP_SEGMENT_ENTRY_SIZE_V0 = 32,
    CALC_CAPP_RELOCATION_ENTRY_SIZE_V0 = 8,
    CALC_CAPP_MAX_RELOCATIONS_V0 = 65535,
    CALC_CAPP_RESOURCE_FORMAT = 5,
    CALC_CAPP_RESOURCE_CHUNK_BYTES = 1024,
    CALC_CAPP_RESOURCE_ENTRY_SIZE_V0 = 80,
    CALC_CAPP_RESOURCE_NAME_BYTES_V0 = 64,
    CALC_CAPP_MAX_RESOURCES_V0 = 32,
    CALC_CAPP_MAX_SEGMENTS_V0 = 6,
    CALC_CAPP_TARGET_PICOOS_RP2350_ARM_S = 1,
    /* Source-compatibility alias for the original single-board name. */
    CALC_CAPP_TARGET_PICO2W_RP2350_ARM_S = CALC_CAPP_TARGET_PICOOS_RP2350_ARM_S,
    CALC_CAPP_EXECUTION_XIP_SLOT_V0 = 1,
    CALC_CAPP_EXECUTION_HYBRID_V0 = 2,
    CALC_CAPP_MAX_FILE_SIZE_V0 = 16 * 1024 * 1024,
    CALC_CAPP_XIP_ADDRESS_V0 = 0x10180000,
    CALC_CAPP_XIP_LIMIT_V0 = 0x10400000,
    CALC_CAPP_APP_RAM_ADDRESS_V0 = 0x20050000,
    CALC_CAPP_SRAM_CODE_LIMIT_V0 = 0x20068000,
    CALC_CAPP_SRAM_DATA_ADDRESS_V0 = 0x20068000,
    CALC_CAPP_APP_RAM_LIMIT_V0 = 0x20080000
};

static const uint8_t CALC_CAPP_MAGIC[4] = {'C', 'A', 'P', 'P'};
static const uint8_t CALC_CAPP_METADATA_MAGIC[4] = {'M', 'E', 'T', 'A'};
static const uint8_t CALC_CAPP_ICON_MAGIC[4] = {'I', 'C', 'O', 'N'};

typedef enum CalcCappHashAlgorithm {
    CALC_CAPP_HASH_NONE = 0,
    CALC_CAPP_HASH_SHA256 = 1
} CalcCappHashAlgorithm;

typedef enum CalcCappIconFormat {
    CALC_CAPP_ICON_INDEXED4_RGB565 = 1
} CalcCappIconFormat;

typedef enum CalcCappSegmentType {
    CALC_CAPP_SEGMENT_XIP_IMAGE = 1,
    CALC_CAPP_SEGMENT_DATA = 2,
    CALC_CAPP_SEGMENT_BSS = 3,
    CALC_CAPP_SEGMENT_SRAM_IMAGE = 4,
    CALC_CAPP_SEGMENT_SRAM_DATA = 5,
    CALC_CAPP_SEGMENT_SRAM_BSS = 6
} CalcCappSegmentType;

typedef enum CalcCappFlags {
    CALC_CAPP_FLAG_EXECUTABLE = 1u << 0u,
    CALC_CAPP_STARTUP_ROUTED = 1u << 1u,
    CALC_CAPP_STARTUP_ETHERNET = 1u << 2u,
    CALC_CAPP_STARTUP_WIFI = 1u << 3u,
    CALC_CAPP_STARTUP_BLUETOOTH = 1u << 4u
} CalcCappFlags;

static inline int calc_capp_valid_flags(uint32_t flags) {
    const uint32_t networks = CALC_CAPP_STARTUP_ROUTED | CALC_CAPP_STARTUP_ETHERNET | CALC_CAPP_STARTUP_WIFI;
    const uint32_t network = flags & networks;
    const uint32_t known = networks | CALC_CAPP_FLAG_EXECUTABLE | CALC_CAPP_STARTUP_BLUETOOTH;
    return (flags & CALC_CAPP_FLAG_EXECUTABLE) && !(flags & ~known) && !(network & (network - 1u));
}

typedef enum CalcCappSegmentFlags {
    CALC_CAPP_SEGMENT_READ = 1u << 0u,
    CALC_CAPP_SEGMENT_WRITE = 1u << 1u,
    CALC_CAPP_SEGMENT_EXECUTE = 1u << 2u
} CalcCappSegmentFlags;

typedef enum CalcCappMetadataType {
    CALC_CAPP_METADATA_DISPLAY_NAME = 1,
    CALC_CAPP_METADATA_VERSION = 2,
    CALC_CAPP_METADATA_AUTHOR = 3,
    CALC_CAPP_METADATA_DESCRIPTION = 4
} CalcCappMetadataType;

typedef enum CalcCappRelocationKind {
    /* Add the difference between the installed and linked XIP addresses. */
    CALC_CAPP_RELOCATION_XIP_DELTA_32 = 1
} CalcCappRelocationKind;

/*
 * Binary files are always little-endian. These structures document logical
 * fields; readers must decode bytes explicitly rather than casting file data to
 * a structure. Exact field offsets are specified in docs/APP_FORMAT.md.
 */
typedef struct CalcCappHeaderV0 {
    uint16_t format_major;
    uint16_t format_minor;
    uint32_t header_size;
    uint32_t file_size;
    uint32_t flags;
    uint32_t abi_minimum;
    uint32_t abi_maximum;
    uint8_t application_id[CALC_CAPP_APPLICATION_ID_SIZE];
    uint32_t metadata_offset;
    uint32_t metadata_size;
    uint32_t icon_offset;
    uint32_t icon_size;
    uint32_t segment_table_offset;
    uint16_t segment_count;
    uint16_t segment_entry_size;
    uint32_t relocation_table_offset;
    uint32_t relocation_count;
    uint16_t relocation_entry_size;
    uint16_t entry_segment_index;
    uint32_t entry_offset;
    uint32_t requested_stack_size;
    uint32_t requested_heap_size;
    uint32_t hash_offset;
    uint16_t hash_size;
    uint16_t hash_algorithm;
    uint32_t target_id;
    uint32_t execution_model;
    /* Format 0.1+ hybrid packages store the SRAM entry offset at byte 108. */
    uint32_t alternate_entry_offset;
    /* Format 0.3+ packages store the resource directory at bytes 112..119. */
    uint32_t resource_table_offset;
    uint16_t resource_count;
    uint16_t resource_entry_size;
    /* Format 0.5: first resource byte, following the chunk digest table. */
    uint32_t resource_payload_offset;
} CalcCappHeaderV0;

typedef struct CalcCappSegmentV0 {
    uint16_t type;
    uint16_t flags;
    uint32_t file_offset;
    uint32_t file_size;
    uint32_t memory_address;
    uint32_t memory_size;
    uint32_t alignment;
    uint32_t reserved_0;
    uint32_t reserved_1;
} CalcCappSegmentV0;

typedef struct CalcCappRelocationV0 {
    /* CALC_CAPP_SEGMENT_XIP_IMAGE or CALC_CAPP_SEGMENT_DATA. */
    uint16_t location_segment_type;
    uint16_t kind;
    uint32_t offset;
} CalcCappRelocationV0;

typedef struct CalcCappResourceV0 {
    uint16_t name_size;
    uint16_t flags;
    uint32_t file_offset;
    uint32_t file_size;
    uint32_t reserved;
    uint8_t name[CALC_CAPP_RESOURCE_NAME_BYTES_V0];
} CalcCappResourceV0;

#ifdef __cplusplus
}
#endif

#endif
