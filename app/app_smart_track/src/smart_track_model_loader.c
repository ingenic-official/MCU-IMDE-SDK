/**
 * @file smart_track_model_loader.c
 * @brief Raw-partition model image loader for the smart-track application.
 *
 * The image lives in the Burner partition named smart_track and is read
 * directly from Flash. No DFS/FatFs is involved: the SFC device layer publishes
 * the Burner partition table and the NOR or NAND object, and the TNPU
 * multi-object interface consumes the loaded buffer in place.
 *
 * The two Flash types differ only in how a byte range is fetched:
 *
 * - NOR: im_sfc_nor_read() takes a flat Flash address, so the whole range is
 *   one transfer.
 * - NAND: im_sfc_nand_read() addresses a single page (block, page, column) and
 *   must not cross it, so the range is walked page by page. The walk stays
 *   inside the data area (column < page_size) and never lands in the spare
 *   bytes, because im_sfc_nand_read() can return the whole page including
 *   spare. Partition offsets map to chip blocks directly, exactly as
 *   im_mtd_raw_read() does: the Burner partition table is block addressed, so
 *   byte X inside the partition lives at chip byte partition->offset + X. A
 *   factory bad block is therefore not remapped; the partition blocks are
 *   scanned once at init so a bad part is reported up front instead of
 *   surfacing as a CRC mismatch later.
 */
#include <stdlib.h>
#include <string.h>

#include "im_log.h"
#include "im_sfc_device.h"

#if defined(CONFIG_MIDDLEWARE_SFC_NOR)
#include "im_sfc_nor.h"
#elif defined(CONFIG_MIDDLEWARE_SFC_NAND)
#include "im_sfc_nand.h"
#else
#error "smart_track_model_loader needs CONFIG_MIDDLEWARE_SFC_NOR or CONFIG_MIDDLEWARE_SFC_NAND"
#endif

#include "smart_track_model_loader.h"

/** @brief Flash and partition snapshot taken by smart_track_model_flash_init(). */
typedef struct {
#if defined(CONFIG_MIDDLEWARE_SFC_NOR)
    im_sfc_nor_t *nor;
    const im_sfc_nor_partition_t *partition;
#else
    im_sfc_nand_t *nand;
    const im_sfc_nand_partition_t *partition;
#endif
} smart_track_model_flash_t;

static smart_track_model_flash_t s_flash;

/** @brief Copy a Flash name into a NUL-terminated local string. */
static void smart_track_model_name_copy(char *out,
                                        uint32_t out_size,
                                        const char *in,
                                        uint32_t in_size)
{
    uint32_t length = 0U;

    while ((length < in_size) && (in[length] != '\0')) {
        length++;
    }
    if (length >= out_size) {
        length = out_size - 1U;
    }
    (void)memcpy(out, in, length);
    out[length] = '\0';
}

/** @brief zlib-compatible CRC-32 (polynomial 0xEDB88320, init 0). */
static uint32_t smart_track_model_crc32(const uint8_t *data, uint32_t size)
{
    uint32_t crc = 0xFFFFFFFFU;
    uint32_t index;
    uint8_t bit;

    for (index = 0U; index < size; index++) {
        crc ^= data[index];
        for (bit = 0U; bit < 8U; bit++) {
            crc = (crc >> 1) ^ (0xEDB88320U & (0U - (crc & 1U)));
        }
    }

    return ~crc;
}

/** @brief Allocate a 64-byte aligned buffer whose size is also cached. */
static void *smart_track_model_malloc_aligned(uint32_t size)
{
    uintptr_t raw;
    uintptr_t aligned;
    void *block;

    block = malloc((size_t)size + SMART_TRACK_MODEL_ALIGNMENT - 1U + sizeof(void *));
    if (block == NULL) {
        return NULL;
    }

    raw = (uintptr_t)block + sizeof(void *);
    aligned = (raw + SMART_TRACK_MODEL_ALIGNMENT - 1U) &
              ~((uintptr_t)SMART_TRACK_MODEL_ALIGNMENT - 1U);
    ((void **)aligned)[-1] = block;

    return (void *)aligned;
}

static void smart_track_model_free_aligned(void *data)
{
    if (data != NULL) {
        free(((void **)data)[-1]);
    }
}

#if defined(CONFIG_MIDDLEWARE_SFC_NOR)
/** @brief Read a byte range from the model partition, with a bounds check. */
static error_code_t smart_track_model_partition_read(uint32_t offset,
                                                     uint32_t size,
                                                     uint8_t *buffer)
{
    error_code_t ret;

    if ((offset > s_flash.partition->size) ||
        (size > (s_flash.partition->size - offset))) {
        IM_LOGE("model image range 0x%lx+0x%lx is outside partition %s (0x%lx)",
                (unsigned long)offset,
                (unsigned long)size,
                SMART_TRACK_MODEL_PARTITION_NAME,
                (unsigned long)s_flash.partition->size);
        return IM_ERR_IO;
    }

    ret = im_sfc_nor_read(s_flash.nor,
                          s_flash.partition->offset + offset,
                          size,
                          buffer,
                          0U);
    if (ret != IM_OK) {
        IM_LOGE("model image read 0x%lx+0x%lx failed ret=%d",
                (unsigned long)offset,
                (unsigned long)size,
                (int)ret);
    }

    return ret;
}
#else
/**
 * @brief Read a byte range from the model partition, one NAND page at a time.
 *
 * im_sfc_nand_read() addresses a single page (block, page, column) and cannot
 * cross it, so the range is split at every page boundary. The Burner partition
 * layout is data-area only: the spare bytes take no room in the byte offsets
 * (the same convention the SFC shell uses to walk the parameter block), so the
 * page stride is page_size, every column stays below page_size and no read
 * touches the spare area.
 */
static error_code_t smart_track_model_partition_read(uint32_t offset,
                                                     uint32_t size,
                                                     uint8_t *buffer)
{
    const im_sfc_nand_flash_info_t *info = &s_flash.nand->flash_info;
    uint32_t page_size = info->page_size;
    uint32_t pages_per_block = info->pages_per_block;
    uint32_t chip_offset;
    uint32_t done = 0U;
    error_code_t ret;

    if ((page_size == 0U) || (pages_per_block == 0U)) {
        IM_LOGE("NAND geometry is invalid");
        return IM_ERR_NOT_READY;
    }
    if ((offset > s_flash.partition->size) ||
        (size > (s_flash.partition->size - offset))) {
        IM_LOGE("model image range 0x%lx+0x%lx is outside partition %s (0x%lx)",
                (unsigned long)offset,
                (unsigned long)size,
                SMART_TRACK_MODEL_PARTITION_NAME,
                (unsigned long)s_flash.partition->size);
        return IM_ERR_IO;
    }

    /* The Burner table addresses the chip in pages of data bytes, so byte X of
     * the partition is page (base + X) / page_size of the data area. */
    chip_offset = s_flash.partition->offset + offset;

    while (done < size) {
        uint32_t global_page = chip_offset / page_size;
        uint32_t column = chip_offset % page_size;
        uint32_t page = global_page % pages_per_block;
        uint32_t block = global_page / pages_per_block;
        uint32_t chunk = page_size - column;

        if (chunk > (size - done)) {
            chunk = size - done;
        }

        ret = im_sfc_nand_read(s_flash.nand, block, page, column,
                               &buffer[done], chunk, 0U);
        if (ret != IM_OK) {
            IM_LOGE("model image read 0x%lx+0x%lx failed at block %lu page %lu "
                    "column %lu ret=%d",
                    (unsigned long)offset,
                    (unsigned long)size,
                    (unsigned long)block, (unsigned long)page,
                    (unsigned long)column, (int)ret);
            return ret;
        }

        done += chunk;
        chip_offset += chunk;
    }

    return IM_OK;
}
#endif

/** @brief Read and validate the image header. */
static error_code_t smart_track_model_read_header(
    smart_track_model_image_header_t *header)
{
    error_code_t ret;

    ret = smart_track_model_partition_read(0U, (uint32_t)sizeof(*header),
                                           (uint8_t *)header);
    if (ret != IM_OK) {
        return ret;
    }

    if (header->magic != SMART_TRACK_MODEL_IMAGE_MAGIC) {
        IM_LOGE("model image magic 0x%08lx mismatch @0x%lx",
                (unsigned long)header->magic,
                (unsigned long)s_flash.partition->offset);
        return IM_ERR_IO;
    }
    if ((header->version_major != SMART_TRACK_MODEL_IMAGE_VERSION_MAJOR) ||
        (header->version_minor != SMART_TRACK_MODEL_IMAGE_VERSION_MINOR)) {
        IM_LOGE("model image version %u.%u is not supported",
                (unsigned int)header->version_major,
                (unsigned int)header->version_minor);
        return IM_ERR_IO;
    }
    if ((header->entry_count == 0U) ||
        (header->entry_count > SMART_TRACK_MODEL_ENTRY_MAX) ||
        (header->entry_count >
         (s_flash.partition->size - (uint32_t)sizeof(*header)) /
             (uint32_t)sizeof(smart_track_model_entry_t))) {
        IM_LOGE("model image entry count %lu is invalid",
                (unsigned long)header->entry_count);
        return IM_ERR_IO;
    }

    return IM_OK;
}

/** @brief Read the entry table into a stack buffer of ENTRY_MAX entries. */
static error_code_t smart_track_model_read_entries(
    const smart_track_model_image_header_t *header,
    smart_track_model_entry_t *entries)
{
    return smart_track_model_partition_read(
        (uint32_t)sizeof(*header),
        header->entry_count * (uint32_t)sizeof(*entries),
        (uint8_t *)entries);
}

/** @brief Find an entry by name; returns NULL when it is absent. */
static const smart_track_model_entry_t *smart_track_model_entry_find(
    const smart_track_model_entry_t *entries,
    uint32_t entry_count,
    const char *name)
{
    uint32_t index;

    for (index = 0U; index < entry_count; index++) {
        if (strncmp(entries[index].name, name,
                    SMART_TRACK_MODEL_NAME_MAX) == 0) {
            return &entries[index];
        }
    }

    return NULL;
}

/** @brief Read and CRC-check one entry payload into an aligned buffer. */
static error_code_t smart_track_model_entry_read(
    const smart_track_model_entry_t *entry,
    smart_track_model_buf_t *buf)
{
    uint32_t crc;
    error_code_t ret;

    if ((entry->size == 0U) ||
        (entry->offset > s_flash.partition->size) ||
        (entry->size > (s_flash.partition->size - entry->offset))) {
        IM_LOGE("model entry range 0x%lx+0x%lx is outside partition",
                (unsigned long)entry->offset,
                (unsigned long)entry->size);
        return IM_ERR_IO;
    }

    buf->data = smart_track_model_malloc_aligned(entry->size);
    if (buf->data == NULL) {
        IM_LOGE("model entry %lu bytes allocation failed",
                (unsigned long)entry->size);
        return IM_ERR_NO_MEMORY;
    }
    buf->size = entry->size;

    ret = smart_track_model_partition_read(entry->offset, entry->size,
                                           (uint8_t *)buf->data);
    if (ret != IM_OK) {
        smart_track_model_unload(buf);
        return ret;
    }

    crc = smart_track_model_crc32((const uint8_t *)buf->data, buf->size);
    if (crc != entry->crc32) {
        IM_LOGE("model entry crc32 0x%08lx != image 0x%08lx",
                (unsigned long)crc, (unsigned long)entry->crc32);
        smart_track_model_unload(buf);
        return IM_ERR_IO;
    }

    return IM_OK;
}

#if defined(CONFIG_MIDDLEWARE_SFC_NOR)
error_code_t smart_track_model_flash_init(void)
{
    im_sfc_nor_t *nor;
    const im_sfc_nor_partition_t *partition = NULL;
    char name[SMART_TRACK_MODEL_NAME_MAX + 1U];
    uint32_t index;
    error_code_t ret;

    if (s_flash.partition != NULL) {
        return IM_OK;
    }

    ret = im_sfc_device_start(IM_SFC_DEVICE_ID_DEFAULT);
    if (ret != IM_OK) {
        IM_LOGE("SFC device start failed ret=%d (is the Burner parameter "
                "block present at the configured offset?)", (int)ret);
        return ret;
    }

    nor = im_sfc_device_nor_get(IM_SFC_DEVICE_ID_DEFAULT);
    if (nor == NULL) {
        IM_LOGE("SFC NOR object is not ready");
        return IM_ERR_NOT_READY;
    }

    smart_track_model_name_copy(name, sizeof(name), nor->flash_info.name,
                                (uint32_t)sizeof(nor->flash_info.name));
    IM_LOGI("SFC NOR ready: %s id=0x%06lx chip=0x%lx erase=0x%lx "
            "quad=%d partitions=%lu",
            name,
            (unsigned long)nor->chip_id,
            (unsigned long)nor->flash_info.chip_size,
            (unsigned long)nor->flash_info.erase_size,
            (int)nor->quad_enabled,
            (unsigned long)nor->partitions.num_partition_info);

    for (index = 0U; index < nor->partitions.num_partition_info; index++) {
        const im_sfc_nor_partition_t *item = &nor->partitions.partition[index];

        smart_track_model_name_copy(name, sizeof(name), item->name,
                                    (uint32_t)sizeof(item->name));
        IM_LOGI("partition[%lu]: %s offset=0x%08lx size=0x%08lx",
                (unsigned long)index, name,
                (unsigned long)item->offset,
                (unsigned long)item->size);

        if (strcmp(name, SMART_TRACK_MODEL_PARTITION_NAME) == 0) {
            partition = item;
        }
    }

    if (partition == NULL) {
        IM_LOGE("partition %s is missing from the Burner parameter block",
                SMART_TRACK_MODEL_PARTITION_NAME);
        return IM_ERR_NOT_FOUND;
    }
    IM_LOGI("partition %s: offset=0x%08lx size=0x%08lx",
            SMART_TRACK_MODEL_PARTITION_NAME,
            (unsigned long)partition->offset,
            (unsigned long)partition->size);

    s_flash.nor = nor;
    s_flash.partition = partition;

    return IM_OK;
}
#else
/**
 * @brief Report the factory bad blocks inside the model partition.
 *
 * The Burner table addresses the chip in blocks and does not skip bad blocks
 * (the same mapping im_mtd_raw uses), so a bad block inside the partition
 * would corrupt the image bytes stored there. The scan is informational: the
 * image is normally only a few blocks, and a read or CRC failure points at the
 * offending block anyway. A bad block within the used range does show up as
 * such in the console before the first read, which makes the CRC message
 * unambiguous.
 */
static void smart_track_model_nand_report_blocks(void)
{
    const im_sfc_nand_flash_info_t *info = &s_flash.nand->flash_info;
    uint32_t block_size = info->page_size * info->pages_per_block;
    uint32_t first_block;
    uint32_t block_count;
    uint32_t bad_count = 0U;
    uint32_t offset;
    error_code_t ret;

    if (block_size == 0U) {
        return;
    }
    if (((s_flash.partition->offset % block_size) != 0U) ||
        ((s_flash.partition->size % block_size) != 0U)) {
        IM_LOGW("partition %s is not block aligned (0x%lx+0x%lx, block 0x%lx)",
                SMART_TRACK_MODEL_PARTITION_NAME,
                (unsigned long)s_flash.partition->offset,
                (unsigned long)s_flash.partition->size,
                (unsigned long)block_size);
        return;
    }

    first_block = s_flash.partition->offset / block_size;
    block_count = s_flash.partition->size / block_size;

    for (offset = 0U; offset < block_count; offset++) {
        bool bad = false;

        ret = im_sfc_nand_is_bad_block(s_flash.nand, first_block + offset, &bad);
        if (ret != IM_OK) {
            IM_LOGW("bad-block check of chip block %lu failed ret=%d",
                    (unsigned long)(first_block + offset), (int)ret);
            return;
        }
        if (bad) {
            bad_count++;
            IM_LOGW("model partition block %lu (chip block %lu) is factory bad",
                    (unsigned long)offset,
                    (unsigned long)(first_block + offset));
        }
    }

    if (bad_count != 0U) {
        IM_LOGW("model partition %s has %lu factory bad block(s) over %lu "
                "blocks; data stored there is not readable",
                SMART_TRACK_MODEL_PARTITION_NAME,
                (unsigned long)bad_count, (unsigned long)block_count);
    }
}

error_code_t smart_track_model_flash_init(void)
{
    im_sfc_nand_t *nand;
    const im_sfc_nand_partition_t *partition = NULL;
    char name[SMART_TRACK_MODEL_NAME_MAX + 1U];
    uint32_t index;
    error_code_t ret;

    if (s_flash.partition != NULL) {
        return IM_OK;
    }

    ret = im_sfc_device_start(IM_SFC_DEVICE_ID_DEFAULT);
    if (ret != IM_OK) {
        IM_LOGE("SFC device start failed ret=%d (is the Burner parameter "
                "block present at the configured offset?)", (int)ret);
        return ret;
    }

    nand = im_sfc_device_nand_get(IM_SFC_DEVICE_ID_DEFAULT);
    if (nand == NULL) {
        IM_LOGE("SFC NAND object is not ready");
        return IM_ERR_NOT_READY;
    }

    smart_track_model_name_copy(name, sizeof(name), nand->flash_info.name,
                                (uint32_t)sizeof(nand->flash_info.name));
    IM_LOGI("SFC NAND ready: %s id=0x%06lx page=0x%lx+0x%lx pages/block=%lu "
            "blocks=%lu quad=%d partitions=%lu",
            name,
            (unsigned long)nand->chip_id,
            (unsigned long)nand->flash_info.page_size,
            (unsigned long)nand->flash_info.spare_size,
            (unsigned long)nand->flash_info.pages_per_block,
            (unsigned long)nand->flash_info.block_count,
            (int)nand->quad_enabled,
            (unsigned long)nand->partitions.num_partition_info);

    for (index = 0U; index < nand->partitions.num_partition_info; index++) {
        const im_sfc_nand_partition_t *item =
            &nand->partitions.partition[index];

        smart_track_model_name_copy(name, sizeof(name), item->name,
                                    (uint32_t)sizeof(item->name));
        IM_LOGI("partition[%lu]: %s offset=0x%08lx size=0x%08lx",
                (unsigned long)index, name,
                (unsigned long)item->offset,
                (unsigned long)item->size);

        if (strcmp(name, SMART_TRACK_MODEL_PARTITION_NAME) == 0) {
            partition = item;
        }
    }

    if (partition == NULL) {
        IM_LOGE("partition %s is missing from the Burner parameter block",
                SMART_TRACK_MODEL_PARTITION_NAME);
        return IM_ERR_NOT_FOUND;
    }
    IM_LOGI("partition %s: offset=0x%08lx size=0x%08lx",
            SMART_TRACK_MODEL_PARTITION_NAME,
            (unsigned long)partition->offset,
            (unsigned long)partition->size);

    s_flash.nand = nand;
    s_flash.partition = partition;

    smart_track_model_nand_report_blocks();

    return IM_OK;
}
#endif

error_code_t smart_track_model_flash_dump_image(void)
{
    smart_track_model_image_header_t header;
    smart_track_model_entry_t entries[SMART_TRACK_MODEL_ENTRY_MAX];
    smart_track_model_buf_t buf;
    char name[SMART_TRACK_MODEL_NAME_MAX + 1U];
    uint32_t index;
    error_code_t ret;

    if (s_flash.partition == NULL) {
        return IM_ERR_NOT_READY;
    }

    ret = smart_track_model_read_header(&header);
    if (ret != IM_OK) {
        return ret;
    }

    IM_LOGI("MOBL header: version=%u.%u entries=%lu",
            (unsigned int)header.version_major,
            (unsigned int)header.version_minor,
            (unsigned long)header.entry_count);

    ret = smart_track_model_read_entries(&header, entries);
    if (ret != IM_OK) {
        return ret;
    }

    for (index = 0U; index < header.entry_count; index++) {
        smart_track_model_name_copy(name, sizeof(name), entries[index].name,
                                    (uint32_t)sizeof(entries[index].name));
        IM_LOGI("entry[%lu]: %-12s offset=0x%08lx size=0x%08lx crc=0x%08lx",
                (unsigned long)index, name,
                (unsigned long)entries[index].offset,
                (unsigned long)entries[index].size,
                (unsigned long)entries[index].crc32);

        buf = (smart_track_model_buf_t){0};
        ret = smart_track_model_entry_read(&entries[index], &buf);
        if (ret != IM_OK) {
            IM_LOGE("entry[%lu] %s check failed ret=%d",
                    (unsigned long)index, name, (int)ret);
            return ret;
        }
        IM_LOGI("entry[%lu] %s crc OK", (unsigned long)index, name);
        smart_track_model_unload(&buf);
    }

    IM_LOGI("MOBL image check done: %lu entries OK",
            (unsigned long)header.entry_count);

    return IM_OK;
}

error_code_t smart_track_model_load(const char *name, smart_track_model_buf_t *buf)
{
    smart_track_model_image_header_t header;
    smart_track_model_entry_t entries[SMART_TRACK_MODEL_ENTRY_MAX];
    const smart_track_model_entry_t *entry;
    error_code_t ret;

    if ((name == NULL) || (buf == NULL)) {
        return IM_ERR_INVALID_PARAM;
    }
    buf->data = NULL;
    buf->size = 0U;

    if (s_flash.partition == NULL) {
        return IM_ERR_NOT_READY;
    }

    ret = smart_track_model_read_header(&header);
    if (ret != IM_OK) {
        return ret;
    }

    ret = smart_track_model_read_entries(&header, entries);
    if (ret != IM_OK) {
        return ret;
    }

    entry = smart_track_model_entry_find(entries, header.entry_count, name);
    if (entry == NULL) {
        IM_LOGE("model entry %s is missing from the image", name);
        return IM_ERR_NOT_FOUND;
    }

    return smart_track_model_entry_read(entry, buf);
}

void smart_track_model_unload(smart_track_model_buf_t *buf)
{
    if (buf == NULL) {
        return;
    }

    smart_track_model_free_aligned(buf->data);
    buf->data = NULL;
    buf->size = 0U;
}
