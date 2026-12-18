#ifndef PAGE_H
#define PAGE_H

#include "storage_format.h"

#include <stdint.h>

// Status codes
enum page_insert_status {
    PAGE_INSERT_OK = 0,
    PAGE_INSERT_FULL,
    PAGE_INSERT_ERROR
};

enum page_insert_status page_insert_slot(
    unsigned char *page,
    const struct slot *record
);

int page_get_slot(
    const unsigned char *page,
    uint32_t index, struct slot *result
);

int page_write_slot(
    unsigned char *page,
    uint32_t slot_index,
    const struct slot *new_slot
);

#endif