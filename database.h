#ifndef DATABASE_H
#define DATABASE_H

#include "storage_format.h"
#include "pager.h"
#include <stdint.h>

struct search_result {
    uint32_t page_id;
    uint32_t slot_index;
    struct slot slot;
};

int create_user(
    struct pager *pager,
    const char *name, int age
);

int find_user(
    struct pager *pager,
    int user_id,
    struct search_result *result
);

int update_user_age(
    struct pager *pager,
    int user_id,
    int new_age
);

int delete_user(
    struct pager *pager,
    int user_id
);

int get_all_users(
    struct pager *pager
);

int initialize_database(
    const char *filename
);

int open_database(
    struct pager *pager,
    const char *filename
);

int close_database(
    struct pager *pager
);

#endif