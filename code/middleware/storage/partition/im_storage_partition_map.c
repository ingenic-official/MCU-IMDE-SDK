#include <im_storage_partition_map.h>

#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#define MBR_SIZE 512U
#define MAX_BLOCK_SIZE 4096U
#define MBR_ENTRY_OFFSET 446U
#define MBR_ENTRY_SIZE 16U
#define MBR_ENTRY_COUNT 4U

static int add_entry(const struct im_storage_partition_source *source,
                     struct im_storage_partition_map *map, uint64_t first_lba,
                     uint64_t block_count, uint8_t type);

static int is_extended(uint8_t type)
{
    return (type == 0x05U) || (type == 0x0fU) || (type == 0x85U);
}

static uint32_t get_le32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static uint64_t get_le64(const uint8_t *p)
{
    return (uint64_t)get_le32(p) | ((uint64_t)get_le32(p + 4) << 32);
}

static uint32_t crc32_update(uint32_t crc, const uint8_t *data, size_t length)
{
    size_t bit;

    while (length-- != 0U) {
        crc ^= *data++;
        for (bit = 0U; bit < 8U; ++bit)
            crc = (crc >> 1) ^ (0xedb88320U & (0U - (crc & 1U)));
    }
    return crc;
}

static int read_gpt_entry_prefix(const struct im_storage_partition_source *source,
                                 uint64_t entries_lba, uint64_t byte_offset,
                                 uint8_t entry[128],
                                 uint8_t *block)
{
    uint32_t in_block = (uint32_t)(byte_offset % source->block_size);
    uint32_t first_length = source->block_size - in_block;

    if (first_length > 128U)
        first_length = 128U;
    if (source->read(source->context,
                     entries_lba + byte_offset / source->block_size,
                     1U, block) != 0)
        return IM_STORAGE_PARTITION_ERR_IO;
    memcpy(entry, &block[in_block], first_length);
    if (first_length != 128U) {
        if (source->read(source->context,
                         entries_lba + byte_offset / source->block_size + 1U,
                         1U, block) != 0)
            return IM_STORAGE_PARTITION_ERR_IO;
        memcpy(&entry[first_length], block, 128U - first_length);
    }
    return IM_STORAGE_PARTITION_OK;
}

static int parse_gpt(const struct im_storage_partition_source *source,
                     struct im_storage_partition_map *map,
                     uint8_t *block)
{
    uint64_t entries_lba;
    uint64_t entry_bytes;
    uint64_t first_usable_lba;
    uint64_t last_usable_lba;
    uint64_t offset;
    uint32_t entry_count;
    uint32_t entry_size;
    uint32_t header_size;
    uint32_t expected_crc;
    uint32_t crc;

    if (source->read(source->context, 1U, 1U, block) != 0)
        return IM_STORAGE_PARTITION_ERR_IO;
    if (memcmp(block, "EFI PART", 8U) != 0)
        return IM_STORAGE_PARTITION_ERR_FORMAT;
    header_size = get_le32(&block[12]);
    if ((header_size < 92U) || (header_size > source->block_size) ||
        (get_le64(&block[24]) != 1U))
        return IM_STORAGE_PARTITION_ERR_FORMAT;
    expected_crc = get_le32(&block[16]);
    memset(&block[16], 0, 4U);
    crc = ~crc32_update(0xffffffffU, block, header_size);
    if (crc != expected_crc)
        return IM_STORAGE_PARTITION_ERR_FORMAT;
    expected_crc = get_le32(&block[16]);

    first_usable_lba = get_le64(&block[40]);
    last_usable_lba = get_le64(&block[48]);
    if ((first_usable_lba > last_usable_lba) ||
        (last_usable_lba >= source->block_count))
        return IM_STORAGE_PARTITION_ERR_RANGE;
    entries_lba = get_le64(&block[72]);
    entry_count = get_le32(&block[80]);
    entry_size = get_le32(&block[84]);
    expected_crc = get_le32(&block[88]);
    if ((entry_count == 0U) || (entry_count > 4096U) ||
        (entry_size < 128U) || (entry_size > source->block_size) ||
        ((entry_size & 7U) != 0U))
        return IM_STORAGE_PARTITION_ERR_FORMAT;
    entry_bytes = (uint64_t)entry_count * entry_size;
    if ((entries_lba >= source->block_count) ||
        ((entry_bytes + source->block_size - 1U) / source->block_size >
         source->block_count - entries_lba))
        return IM_STORAGE_PARTITION_ERR_RANGE;

    crc = 0xffffffffU;
    for (offset = 0U; offset < entry_bytes; offset += source->block_size) {
        size_t valid = (size_t)(entry_bytes - offset);
        if (valid > source->block_size)
            valid = source->block_size;
        if (source->read(source->context,
                         entries_lba + offset / source->block_size,
                         1U, block) != 0)
            return IM_STORAGE_PARTITION_ERR_IO;
        crc = crc32_update(crc, block, valid);
    }
    if (~crc != expected_crc)
        return IM_STORAGE_PARTITION_ERR_FORMAT;

    map->scheme = IM_STORAGE_PARTITION_SCHEME_GPT;
    for (offset = 0U; offset < entry_bytes; offset += entry_size) {
        uint8_t entry[128];
        uint64_t first_lba;
        uint64_t last_lba;
        uint32_t i;
        int status;

        status = read_gpt_entry_prefix(source, entries_lba, offset, entry,
                                       block);
        if (status != IM_STORAGE_PARTITION_OK)
            return status;
        for (i = 0U; (i < 16U) && (entry[i] == 0U); ++i) {}
        if (i == 16U)
            continue;
        first_lba = get_le64(&entry[32]);
        last_lba = get_le64(&entry[40]);
        if ((last_lba < first_lba) || (first_lba < first_usable_lba) ||
            (last_lba > last_usable_lba))
            return IM_STORAGE_PARTITION_ERR_RANGE;
        status = add_entry(source, map, first_lba,
                           last_lba - first_lba + 1U, 0U);
        if (status != IM_STORAGE_PARTITION_OK)
            return status;
        map->entries[map->count - 1U].attributes = get_le64(&entry[48]);
        for (i = 0U; i + 1U < IM_STORAGE_PARTITION_NAME_CAPACITY; ++i) {
            uint16_t character = (uint16_t)entry[56U + i * 2U] |
                                 ((uint16_t)entry[57U + i * 2U] << 8);
            if (character == 0U)
                break;
            map->entries[map->count - 1U].name[i] =
                character < 0x80U ? (char)character : '?';
        }
    }
    return map->count != 0U ? IM_STORAGE_PARTITION_OK : IM_STORAGE_PARTITION_ERR_FORMAT;
}

static int add_entry(const struct im_storage_partition_source *source,
                     struct im_storage_partition_map *map, uint64_t first_lba,
                     uint64_t block_count, uint8_t type)
{
    uint32_t i;
    uint64_t end_lba;

    if (block_count == 0U)
        return IM_STORAGE_PARTITION_OK;
    if ((first_lba >= source->block_count) ||
        (block_count > source->block_count - first_lba))
        return IM_STORAGE_PARTITION_ERR_RANGE;
    if (map->count == IM_STORAGE_PARTITION_MAP_CAPACITY)
        return IM_STORAGE_PARTITION_ERR_CAPACITY;

    end_lba = first_lba + block_count;
    for (i = 0U; i < map->count; ++i) {
        uint64_t other_end = map->entries[i].first_lba +
                             map->entries[i].block_count;
        if ((first_lba < other_end) &&
            (map->entries[i].first_lba < end_lba))
            return IM_STORAGE_PARTITION_ERR_OVERLAP;
    }

    map->entries[map->count].first_lba = first_lba;
    map->entries[map->count].block_count = block_count;
    map->entries[map->count].type = type;
    ++map->count;
    return IM_STORAGE_PARTITION_OK;
}

static int parse_extended_mbr(const struct im_storage_partition_source *source,
                              struct im_storage_partition_map *map,
                              uint64_t base_lba, uint64_t container_blocks,
                              uint8_t *ebr)
{
    uint64_t current_lba = base_lba;
    uint32_t depth;

    if ((base_lba >= source->block_count) ||
        (container_blocks > source->block_count - base_lba))
        return IM_STORAGE_PARTITION_ERR_RANGE;
    for (depth = 0U; depth < IM_STORAGE_PARTITION_MAP_CAPACITY; ++depth) {
        const uint8_t *logical;
        const uint8_t *link;
        uint64_t relative_lba;
        uint64_t next_lba;
        int status;

        if ((current_lba < base_lba) ||
            (current_lba >= base_lba + container_blocks))
            return IM_STORAGE_PARTITION_ERR_RANGE;
        if (source->read(source->context, current_lba, 1U, ebr) != 0)
            return IM_STORAGE_PARTITION_ERR_IO;
        if ((ebr[510] != 0x55U) || (ebr[511] != 0xaaU))
            return IM_STORAGE_PARTITION_ERR_FORMAT;
        logical = &ebr[MBR_ENTRY_OFFSET];
        link = logical + MBR_ENTRY_SIZE;
        relative_lba = get_le32(&logical[8]);
        if ((logical[4] == 0U) || is_extended(logical[4]))
            return IM_STORAGE_PARTITION_ERR_FORMAT;
        if (relative_lba > source->block_count - current_lba)
            return IM_STORAGE_PARTITION_ERR_RANGE;
        if (current_lba + relative_lba < base_lba ||
            current_lba + relative_lba >= base_lba + container_blocks ||
            get_le32(&logical[12]) > base_lba + container_blocks -
                                      (current_lba + relative_lba))
            return IM_STORAGE_PARTITION_ERR_RANGE;
        status = add_entry(source, map, current_lba + relative_lba,
                           get_le32(&logical[12]), logical[4]);
        if (status != IM_STORAGE_PARTITION_OK)
            return status;
        if (link[4] == 0U)
            return IM_STORAGE_PARTITION_OK;
        if (!is_extended(link[4]))
            return IM_STORAGE_PARTITION_ERR_FORMAT;
        next_lba = base_lba + get_le32(&link[8]);
        if (next_lba == current_lba)
            return IM_STORAGE_PARTITION_ERR_FORMAT;
        current_lba = next_lba;
    }
    return IM_STORAGE_PARTITION_ERR_CAPACITY;
}

static int im_storage_partition_map_parse_impl(
    const struct im_storage_partition_source *source,
    struct im_storage_partition_map *map, uint8_t *block)
{
    uint32_t i;

    if ((source == NULL) || (map == NULL) || (source->read == NULL) ||
        (source->block_size < MBR_SIZE) ||
        (source->block_size > MAX_BLOCK_SIZE) ||
        (source->block_count < 2U))
        return IM_STORAGE_PARTITION_ERR_PARAM;

    memset(map, 0, sizeof(*map));
    if (source->read(source->context, 0U, 1U, block) != 0)
        return IM_STORAGE_PARTITION_ERR_IO;
    if ((block[510] != 0x55U) || (block[511] != 0xaaU))
        return IM_STORAGE_PARTITION_ERR_FORMAT;

    if (block[MBR_ENTRY_OFFSET + 4U] == 0xeeU)
        return parse_gpt(source, map, block);

    map->scheme = IM_STORAGE_PARTITION_SCHEME_MBR;
    for (i = 0U; i < MBR_ENTRY_COUNT; ++i) {
        const uint8_t *entry = &block[MBR_ENTRY_OFFSET + i * MBR_ENTRY_SIZE];
        int status;

        if (entry[4] == 0U)
            continue;
        if (is_extended(entry[4]))
            status = parse_extended_mbr(source, map, get_le32(&entry[8]),
                                        get_le32(&entry[12]), block);
        else
            status = add_entry(source, map, get_le32(&entry[8]),
                               get_le32(&entry[12]), entry[4]);
        if (status != IM_STORAGE_PARTITION_OK)
            return status;
    }

    return map->count != 0U ? IM_STORAGE_PARTITION_OK : IM_STORAGE_PARTITION_ERR_FORMAT;
}

int im_storage_partition_map_parse(const struct im_storage_partition_source *source,
                            struct im_storage_partition_map *map)
{
    uint8_t *block;
    int status;

    if ((source == NULL) || (map == NULL) || (source->read == NULL) ||
        (source->block_size < MBR_SIZE) ||
        (source->block_size > MAX_BLOCK_SIZE) ||
        (source->block_count < 2U))
        return IM_STORAGE_PARTITION_ERR_PARAM;
    block = malloc(source->block_size);
    if (block == NULL)
        return IM_STORAGE_PARTITION_ERR_IO;
    status = im_storage_partition_map_parse_impl(source, map, block);
    free(block);
    return status;
}

int im_storage_partition_map_configure(
    const struct im_storage_partition_source *source,
    const struct im_storage_partition_entry *entries, uint32_t count,
    struct im_storage_partition_map *map)
{
    uint32_t i;

    if ((source == NULL) || (entries == NULL) || (map == NULL) ||
        (source->block_size == 0U) || (source->block_count == 0U) ||
        (count == 0U) || (count > IM_STORAGE_PARTITION_MAP_CAPACITY))
        return IM_STORAGE_PARTITION_ERR_PARAM;
    memset(map, 0, sizeof(*map));
    map->scheme = IM_STORAGE_PARTITION_SCHEME_CONFIGURED;
    for (i = 0U; i < count; ++i) {
        int status = add_entry(source, map, entries[i].first_lba,
                               entries[i].block_count, entries[i].type);
        if (status != IM_STORAGE_PARTITION_OK)
            return status;
        map->entries[i].attributes = entries[i].attributes;
        strncpy(map->entries[i].name, entries[i].name,
                IM_STORAGE_PARTITION_NAME_CAPACITY - 1U);
    }
    return IM_STORAGE_PARTITION_OK;
}

int im_storage_partition_map_whole_device(
    const struct im_storage_partition_source *source, struct im_storage_partition_map *map)
{
    struct im_storage_partition_entry entry;
    int status;

    if ((source == NULL) || (map == NULL))
        return IM_STORAGE_PARTITION_ERR_PARAM;
    memset(&entry, 0, sizeof(entry));
    entry.block_count = source->block_count;
    status = im_storage_partition_map_configure(source, &entry, 1U, map);
    if (status == IM_STORAGE_PARTITION_OK)
        map->scheme = IM_STORAGE_PARTITION_SCHEME_WHOLE_DEVICE;
    return status;
}
