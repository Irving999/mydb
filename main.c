#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <stdint.h>
#include <fcntl.h>
#include <errno.h>
#include <stddef.h>
#include <stdbool.h>

#define MAX_SLOTS 100
#define PAGE_SIZE 4096

struct db_header {
    uint8_t magic[4];
    uint16_t version;
    uint32_t page_count;
    uint32_t next_id;
};

struct page_header {
    uint32_t slot_count;
};

struct user {
    int id;
    char name[33];
    int age;
};

struct slot {
    struct user user;
    uint8_t active;
};

struct pager {
    int fd;
    uint32_t page_count;
};

struct search_result {
    uint32_t page_id;
    uint32_t slot_index;
    struct slot slot;
};

// Status codes
enum page_insert_status {
    PAGE_INSERT_OK = 0,
    PAGE_INSERT_FULL,
    PAGE_INSERT_ERROR
};

int next_id = 1;

int read_page(struct pager *pager, uint32_t page_id, unsigned char *page) {
    if (page_id >= pager->page_count) {
        fprintf(stderr, "page does not exist\n");
        return 1;
    }

    off_t offset = sizeof(struct db_header) + PAGE_SIZE * page_id;

    if (lseek(pager->fd, offset, SEEK_SET) == -1) {
        perror("lseek");
        return 1;
    }

    if (read(pager->fd, page, PAGE_SIZE) != PAGE_SIZE) {
        fprintf(stderr, "error reading bytes");
        return 1;
    }

    return 0;
}

int write_page(struct pager *pager, uint32_t page_id, const unsigned char *page) {
    if (page_id >= pager->page_count) {
        fprintf(stderr, "page does not exist\n");
        return 1;
    }

    off_t offset = sizeof(struct db_header) + page_id * PAGE_SIZE;

    if (lseek(pager->fd, offset, SEEK_SET) == -1) {
        perror("lseek");
        return 1;
    }

    if (write(pager->fd, page, PAGE_SIZE) < PAGE_SIZE) {
        fprintf(stderr, "error writing page\n");
        return 1;
    }

    return 0;
}


int allocate_page(struct pager *pager, const unsigned char *page) {
    uint32_t new_page_count = pager->page_count + 1;

    off_t offset = sizeof(struct db_header) + pager->page_count * PAGE_SIZE;

    if (lseek(pager->fd, offset, SEEK_SET) == -1) {
        perror("lseek");
        return 1;
    }

    if (write(pager->fd, page, PAGE_SIZE) != PAGE_SIZE) {
        fprintf(stderr, "error allocating page\n");
        return 1;
    }

    if (lseek(pager->fd, offsetof(struct db_header, page_count), SEEK_SET) == -1) {
        perror("lseek");
        return 1;
    }

    if (write(pager->fd, &new_page_count, sizeof(new_page_count)) != sizeof(new_page_count)) {
        fprintf(stderr, "error writing page header\n");
        return 1;
    }

    pager->page_count = new_page_count;

    return 0;
}


int page_insert_slot(unsigned char *page, const struct slot *record) {
    uint32_t slot_count;

    memcpy(&slot_count, page, sizeof(slot_count));

    int max_slot = (PAGE_SIZE - sizeof(struct page_header)) / sizeof(struct slot);

    if (slot_count > max_slot) {
        return PAGE_INSERT_ERROR;
    }

    if (slot_count == max_slot) {
        return PAGE_INSERT_FULL;
    }

    off_t offset = sizeof(struct page_header) + slot_count * sizeof(struct slot);
    memcpy(&page[offset], record, sizeof(struct slot));

    slot_count++;

    memcpy(page, &slot_count, sizeof(slot_count));

    return PAGE_INSERT_OK;
}


int page_get_slot(const unsigned char *page, uint32_t index, struct slot *result) {
    uint32_t slot_count;

    memcpy(&slot_count, page, sizeof(slot_count));

    int max_slot = (PAGE_SIZE - sizeof(struct page_header)) / sizeof(struct slot);

    if (index >= slot_count || slot_count > max_slot) {
        fprintf(stderr, "slot does not exist\n");
        return 1;
    }

    off_t offset = sizeof(struct page_header) + index * sizeof(struct slot);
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


int create_user(struct pager *pager, const char *name, int age) {
    // Validate name and age
    if (age <= 0) {
        fprintf(stderr, "age must be greater than 0\n");
        return 1;
    }

    if (strlen(name) > 32) {
        fprintf(stderr, "name is too long\n");
        return 1;
    }

    struct user new_user = {0};
    strcpy(new_user.name, name);
    new_user.age = age;
    new_user.id = next_id;

    // Persist next_id before updating memory
    uint32_t new_next_id = (uint32_t)next_id + 1;

    if (lseek(pager->fd, offsetof(struct db_header, next_id), SEEK_SET) == -1) {
        perror("lseek");
        return 1;
    }

    if (write(pager->fd, &new_next_id, sizeof(new_next_id)) != sizeof(new_next_id)) {
        fprintf(stderr, "error updating next id\n");
        return 1;
    }

    next_id = new_next_id;

    struct slot slot = {
        .user = new_user,
        .active = 1
    };

    unsigned char new_page[PAGE_SIZE] = {0};

    enum page_insert_status status;

    // Create new page if page count is zero
    if (pager->page_count == 0) {
        status = page_insert_slot(new_page, &slot);

        if (status == PAGE_INSERT_ERROR) {
            fprintf(stderr, "could not create new page\n");
            return 1;
        }

        if (allocate_page(pager, new_page) != 0) {
            fprintf(stderr, "could not create new page\n");
            return 1;
        }
    } else {
        // Check last page availability
        if (read_page(pager, pager->page_count - 1, new_page) != 0) {
            fprintf(stderr, "error reading last page\n");
            return 1;
        }

        status = page_insert_slot(new_page, &slot);

        // Last page is full, create new page
        if (status == PAGE_INSERT_FULL) {
            memset(new_page, 0, PAGE_SIZE);

            if (page_insert_slot(new_page, &slot) != 0) {
                fprintf(stderr, "could not create new page\n");
                return 1;
            }

            if (allocate_page(pager, new_page) != 0) {
                fprintf(stderr, "could not create new page\n");
                return 1;
            }
        } else if (status == PAGE_INSERT_OK) {
            // Write page to storage
            if (write_page(pager, pager->page_count - 1, new_page) != 0) {
                fprintf(stderr, "error writing into existing page\n");
                return 1;
            }
        } else {
            fprintf(stderr, "could not insert slot\n");
            return 1;
        }
    }

    return 0;
}


int find_user(struct pager *pager, int user_id, struct search_result *result) {
    unsigned char buffer[PAGE_SIZE];
    struct slot slot;

    // Find page user belongs to
    for (uint32_t page_id = 0; page_id < pager->page_count; page_id++) {
        if (read_page(pager, page_id, buffer) != 0) {
            fprintf(stderr, "error reading page\n");
            return 1;
        }

        uint32_t slot_count;

        memcpy(&slot_count, buffer, sizeof(slot_count));

        // Search for slot in current page
        for (uint32_t slot_id = 0; slot_id < slot_count; slot_id++) {
            if (page_get_slot(buffer, slot_id, &slot) != 0) {
                fprintf(stderr, "error readin slot\n");
                return 1;
            }

            // Verify slot is active and user id matches
            if (slot.user.id == user_id && slot.active == 1) {
                result->page_id = page_id;
                result->slot_index = slot_id;
                result->slot = slot;

                return 0;
            }
        }
    }

    return 1;
}


int update_user_age(struct pager *pager, int user_id, int new_age) {
    // Validate age
    if (new_age <= 0) {
        fprintf(stderr, "invalid age\n");
        return 1;
    }
    
    // Find the user
    struct search_result result;

    if (find_user(pager, user_id, &result) != 0) {
        fprintf(stderr, "user does not exist\n");
        return 1;
    }

    // Update user age
    unsigned char buffer[PAGE_SIZE];

    result.slot.user.age = new_age;

    if (read_page(pager, result.page_id, buffer) != 0) {
        fprintf(stderr, "error reading page\n");
        return 1;
    }

    if (page_write_slot(buffer, result.slot_index, &result.slot) != 0) {
        fprintf(stderr, "could not write slot\n");
        return 1;
    }

    if (write_page(pager, result.page_id, buffer) != 0) {
        fprintf(stderr, "could not write page to disk\n");
        return 1;
    }

    return 0;
}


int delete_user(struct pager *pager, int user_id) {
    struct search_result result;

    // Find user
    if (find_user(pager, user_id, &result) != 0) {
        fprintf(stderr, "could not find user or user no longer exists\n");
        return 1;
    }

    // Delete user
    unsigned char buffer[PAGE_SIZE];

    result.slot.active = 0;

    if (read_page(pager, result.page_id, buffer) != 0) {
        fprintf(stderr, "could not read page\n");
        return 1;
    }

    if (page_write_slot(buffer, result.slot_index, &result.slot) != 0) {
        fprintf(stderr, "could not write slot\n");
        return 1;
    }

    if (write_page(pager, result.page_id, buffer) != 0) {
        fprintf(stderr, "could not write page to disk\n");
        return 1;
    }

    return 0;
}


int get_all_users(struct pager *pager) {
    bool found_user = false;

    for (uint32_t page_index = 0; page_index < pager->page_count; page_index++) {
        unsigned char buffer[PAGE_SIZE];

        if (read_page(pager, page_index, buffer) != 0) {
            fprintf(stderr, "error readin page\n");
            return 1;
        }

        uint32_t slot_count;
        memcpy(&slot_count, buffer, sizeof(slot_count));

        for (uint32_t slot_index = 0; slot_index < slot_count; slot_index++) {
            struct slot slot;

            if (page_get_slot(buffer, slot_index, &slot) != 0) {
                fprintf(stderr, "error getting slot\n");
                return 1;
            }

            if (!slot.active) continue;

            found_user = true;

            printf("%d | %s | %d\n", slot.user.id, slot.user.name, slot.user.age);
        }
    }

    if (!found_user) {
        printf("Database is empty\n");
    }

    return 0;
}


int initialize_database(void) {
    int fd = open("users.db", O_CREAT | O_WRONLY | O_EXCL, 0644);

    if (fd == -1) {
        if (errno == EEXIST) {
            return 2;
        }

        perror("open");

        return 1;
    }

    struct db_header header = {
        .magic = {0x4D, 0x59, 0x44, 0x42},
        .version = 2,
        .page_count = 0,
        .next_id = 1
    };

    if (write(fd, &header, sizeof(header)) != sizeof(header)) {
        fprintf(stderr, "error declaring header\n");
        close(fd);
        unlink("users.db");

        return 1;
    }

    close(fd);

    return 0;
}


int open_database(struct pager *pager) {
    // Open database file
    int fd = open("users.db", O_RDWR);

    if (fd == -1) {
        perror("open");
        return 1;
    }

    // Validate database header from file
    struct db_header header;

    if (read(fd, &header, sizeof(header)) != sizeof(header)) {
        fprintf(stderr, "invalid header\n");
        close(fd);

        return 1;
    }

    uint8_t magic[] = {0x4D, 0x59, 0x44, 0x42};

    if (memcmp(header.magic, magic, sizeof(magic)) != 0 || header.version != 2) {
        fprintf(stderr, "incorrect filetype\n");
        close(fd);
        
        return 1;
    }

    next_id = header.next_id;

    // Load pager
    pager->fd = fd;
    pager->page_count = header.page_count;

    return 0;
}


int main() {
    if (initialize_database() == 1) {
        printf("error initializing database\n");
        return 1;
    }

    struct pager pager;

    if (open_database(&pager) == 1) {
        printf("error loading database\n");
        return 1;
    }

    while (1) {
        char input[256];

        printf("db > ");
        fflush(stdout);

        if (fgets(input, sizeof(input), stdin) == NULL) {
            break;
        }

        input[strcspn(input, "\n")] = '\0';

        char cmd[33];
        int parsed_items = sscanf(input, "%32s", cmd);

        if (parsed_items != 1) {
            continue;
        }

        if (strcmp(cmd, "exit") == 0) {
            break;
        } else if (strcmp(cmd, "list") == 0) {
            get_all_users(&pager);
        } else if (strcmp(cmd, "insert") == 0) {
            char name[33];
            int age;

            int args = sscanf(input, "insert %32s %d", name, &age);

            if (args != 2) {
                fprintf(stderr, "invalid arguments\n");
                continue;
            }

            int user_created = create_user(&pager, name, age);

            if (user_created == 0) {
                printf("User successfully created\n");
            } else {
                printf("Could not create user\n");
            }
        } else if (strcmp(cmd, "find") == 0) {
            int id;

            int arg = sscanf(input, "find %d", &id);

            if (arg != 1) {
                fprintf(stderr, "invalid argument\n");
                continue;
            }

            struct search_result result;

            if (find_user(&pager, id, &result) != 0) {
                printf("User does not exist\n");
                continue;
            }

            struct user user = result.slot.user;

            printf("%d | %s |%d", user.id, user.name, user.age);
        } else if (strcmp(cmd, "delete") == 0) {
            int id;

            int arg = sscanf(input, "delete %d", &id);

            if (arg != 1) {
                fprintf(stderr, "invalid argument\n");
                continue;
            }

            if (delete_user(&pager, id) != 0) {
                printf("Could not delete user\n");
                continue;
            }

            printf("User successfully deleted\n");
        } else if (strcmp(cmd, "update") == 0) {
            int id;
            int age;

            int args = sscanf(input, "update %d %d", &id, &age);

            if (args != 2) {
                fprintf(stderr, "invalid argument\n");
                continue;
            }

            if (update_user_age(&pager, id, age) != 0) {
                printf("Could not update user age\n");
                continue;
            }

            printf("User age updated\n");
        } else {
            printf("Unknown command\n");
            continue;
        }
    }

    close(pager.fd);
    return 0;
}