#include <im_storage_partition_map.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <os/os.h>

struct partition_child {
    im_storage_block_device_t device;
    char *name;
};

struct partition_parent_registration {
    im_storage_block_device_t *parent;
    struct partition_child *children;
    uint32_t count;
    uint32_t capacity;
    struct partition_parent_registration *next;
};

static DEFINE_MUTEX(s_partition_registry_lock);
static struct partition_parent_registration *s_partition_parents;

static struct partition_parent_registration *find_parent_locked(
    im_storage_block_device_t *parent)
{
    struct partition_parent_registration *registration;

    for (registration = s_partition_parents; registration != NULL;
         registration = registration->next) {
        if (registration->parent == parent)
            return registration;
    }
    return NULL;
}

static void registration_destroy(
    struct partition_parent_registration *registration)
{
    uint32_t index;

    if (registration == NULL)
        return;
    for (index = 0U; index < registration->capacity; ++index)
        free(registration->children[index].name);
    free(registration->children);
    free(registration);
}

error_code_t im_storage_partition_publish(im_storage_block_device_t *parent)
{
    struct partition_parent_registration *registration;
    struct im_storage_partition_map *map;
    uint32_t index;
    int parse_status;
    error_code_t status = IM_OK;

    if (parent == NULL || !parent->available || parent->name == NULL)
        return IM_ERR_INVALID_PARAM;
    map = malloc(sizeof(*map));
    if (map == NULL)
        return IM_ERR_NO_MEMORY;
    parse_status = im_storage_partition_map_read(parent, map);
    if (parse_status != IM_STORAGE_PARTITION_OK &&
        parse_status != IM_STORAGE_PARTITION_ERR_IO &&
        parse_status != IM_STORAGE_PARTITION_ERR_PARAM) {
        parse_status = im_storage_partition_map_whole_device(
            &(struct im_storage_partition_source) {
                .read = NULL,
                .context = NULL,
                .block_size = parent->geometry.logical_block_size,
                .block_count = parent->geometry.block_count,
            },
            map);
    }
    if (parse_status != IM_STORAGE_PARTITION_OK) {
        status = parse_status == IM_STORAGE_PARTITION_ERR_IO ? IM_ERR_IO :
            IM_ERR_INVALID_PARAM;
        goto out_free_map;
    }
    registration = malloc(sizeof(*registration));
    if (registration == NULL) {
        status = IM_ERR_NO_MEMORY;
        goto out_free_map;
    }
    registration->parent = parent;
    registration->count = 0U;
    registration->capacity = map->count;
    registration->next = NULL;
    registration->children = calloc(map->count,
                                    sizeof(*registration->children));
    if (registration->children == NULL) {
        free(registration);
        status = IM_ERR_NO_MEMORY;
        goto out_free_map;
    }

    os_mutex_lock(&s_partition_registry_lock);
    if (find_parent_locked(parent) != NULL) {
        os_mutex_unlock(&s_partition_registry_lock);
        registration_destroy(registration);
        status = IM_ERR_ALREADY_REGISTERED;
        goto out_free_map;
    }
    registration->next = s_partition_parents;
    s_partition_parents = registration;

    for (index = 0U; index < map->count; ++index) {
        struct partition_child *child = &registration->children[index];
        size_t name_size = strlen(parent->name) + 12U;
        child->name = malloc(name_size);
        if (child->name == NULL) {
            status = IM_ERR_NO_MEMORY;
            goto rollback;
        }
        (void)snprintf(child->name, name_size, "%sp%lu", parent->name,
                       (unsigned long)index);
        child->device.name = child->name;
        child->device.geometry.logical_block_size =
            parent->geometry.logical_block_size;
        child->device.geometry.block_count = map->entries[index].block_count;
        child->device.geometry.erase_granularity_blocks =
            parent->geometry.erase_granularity_blocks;
        child->device.parent = parent;
        child->device.parent_offset = map->entries[index].first_lba *
                                      parent->geometry.logical_block_size;
        status = im_storage_block_device_register(&child->device);
        if (status != IM_OK)
            goto rollback;
        registration->count = index + 1U;
    }
    os_mutex_unlock(&s_partition_registry_lock);
    status = IM_OK;
    goto out_free_map;

rollback:
    while (registration->count != 0U) {
        struct partition_child *child =
            &registration->children[registration->count - 1U];

        (void)im_storage_block_device_unregister(&child->device);
        registration->count--;
    }
    {
        struct partition_parent_registration **link;

        for (link = &s_partition_parents; *link != NULL;
             link = &(*link)->next) {
            if (*link == registration) {
                *link = registration->next;
                break;
            }
        }
    }
    os_mutex_unlock(&s_partition_registry_lock);
    registration_destroy(registration);
out_free_map:
    free(map);
    return status;
}

error_code_t im_storage_partition_unpublish(im_storage_block_device_t *parent)
{
    struct partition_parent_registration **link;
    struct partition_parent_registration *registration = NULL;
    error_code_t first = IM_OK;

    if (parent == NULL)
        return IM_ERR_INVALID_PARAM;
    os_mutex_lock(&s_partition_registry_lock);
    for (link = &s_partition_parents; *link != NULL; link = &(*link)->next) {
        if ((*link)->parent == parent) {
            registration = *link;
            *link = registration->next;
            break;
        }
    }
    os_mutex_unlock(&s_partition_registry_lock);
    if (registration == NULL)
        return IM_ERR_NOT_FOUND;
    while (registration->count != 0U) {
        struct partition_child *child =
            &registration->children[registration->count - 1U];
        error_code_t status;

        child->device.available = false;
        status = im_storage_block_device_unregister(&child->device);
        if (first == IM_OK && status != IM_OK)
            first = status;
        registration->count--;
    }
    registration_destroy(registration);
    return first;
}
