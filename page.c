#include "storage_format.h"
#include "page.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

enum page_insert_status page_insert_slot(unsigned char *page, const struct slot *record) {
    uint32_t slot_count;

    memcpy(&slot_count, page, sizeof(slot_count));

    size_t max_slot = (PAGE_SIZE - sizeof(struct page_header)) / sizeof(struct slot);

    if (slot_count > max_slot) {
        return PAGE_INSERT_ERROR;
    }

    if (slot_count == max_slot) {
        return PAGE_INSERT_FULL;
    }

    size_t offset = sizeof(struct page_header) + slot_count * sizeof(struct slot);
    memcpy(&page[offset], record, sizeof(struct slot));

    slot_count++;

    memcpy(page, &slot_count, sizeof(slot_count));

    return PAGE_INSERT_OK;
}


int page_get_slot(const unsigned char *page, uint32_t index, struct slot *result) {
    uint32_t slot_count;

    memcpy(&slot_count, page, sizeof(slot_count));

    size_t max_slot = (PAGE_SIZE - sizeof(struct page_header)) / sizeof(struct slot);

    if (index >= slot_count || slot_count > max_slot) {
        fprintf(stderr, "slot does not exist\n");
        return 1;
    }

    size_t offset = sizeof(struct page_header) + index * sizeof(struct slot);
    memcpy(result, &page[offset], sizeof(struct slot));

    return 0;
}


int page_write_slot(unsigned char *page, uint32_t slot_index, const struct slot *new_slot) {
    uint32_t slot_count;

    memcpy(&slot_count, page, sizeof(slot_count));

    size_t max_slot = (PAGE_SIZE - sizeof(struct page_header)) / sizeof(struct slot);

    if (slot_index >= slot_count || slot_count > max_slot) {
        return 1;
    }

    size_t offset = sizeof(struct page_header) + slot_index * sizeof(struct slot);

    memcpy(page + offset, new_slot, sizeof(struct slot));

    return 0;
}