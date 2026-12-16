#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <stdint.h>
#include <fcntl.h>
#include <errno.h>

#define MAX_SLOTS 100
#define PAGE_SIZE 4096

struct db_header {
    uint8_t magic[4];
    uint16_t version;
    uint32_t next_id;
    uint32_t slot_count;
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

struct slot slots[MAX_SLOTS];

int active_count = 0;
int slot_count = 0;
int next_id = 1;

int page_insert_slot(unsigned char *page, const struct slot *record) {
    uint32_t slot_count;

    memcpy(&slot_count, page, sizeof(slot_count));

    int max_slot = (PAGE_SIZE - sizeof(struct page_header)) / sizeof(struct slot);

    if (slot_count >= max_slot) {
        fprintf(stderr, "page is full\n");
        return -1;
    }

    off_t offset = sizeof(struct page_header) + slot_count * sizeof(struct slot);
    memcpy(&page[offset], record, sizeof(struct slot));

    slot_count++;

    memcpy(page, &slot_count, sizeof(slot_count));

    return 0;
}

int page_get_slot(const unsigned char *page, uint32_t index, struct slot *result) {
    uint32_t slot_count;

    memcpy(&slot_count, page, sizeof(slot_count));

    int max_slot = (PAGE_SIZE - sizeof(struct page_header)) / sizeof(struct slot);

    if (index >= slot_count || slot_count > max_slot) {
        fprintf(stderr, "slot does not exist\n");
        return -1;
    }

    off_t offset = sizeof(struct page_header) + index * sizeof(struct slot);
    memcpy(result, &page[offset], sizeof(struct slot));

    return 0;
}

int write_header() {
    int fd = open("users.db", O_WRONLY);

    if (fd == -1) {
        perror("open");
        return 1;
    }

    struct db_header header = {
        .magic = {0x4D, 0x59, 0x44, 0x42},
        .version = 1,
        .next_id = next_id,
        .slot_count = slot_count
    };

    if (write(fd, &header, sizeof(struct db_header))
            != sizeof(struct db_header)) {
        fprintf(stderr, "error writing header\n");
        close(fd);
        return 1;
    }

    close(fd);
    return 0;
}

int write_slot(int index) {
    if (index >= slot_count || index < 0) {
        fprintf(stderr, "invalid index\n");
        return 1;
    }

    int fd = open("users.db", O_WRONLY);

    if (fd == -1) {
        perror("open");
        return 1;
    }

    off_t offset = sizeof(struct db_header)
        + index * sizeof(struct slot);

    if (lseek(fd, offset, SEEK_SET) == -1) {
        perror("lseek");
        close(fd);
        return 1;
    }

    int bytes_written = write(fd, &slots[index], sizeof(struct slot));

    if (bytes_written != sizeof(struct slot)) {
        fprintf(stderr, "error writing slot\n");
        close(fd);
        return 1;
    }

    close(fd);
    return 0;
}

int create_user(const char *name, int age) {
    if (slot_count == MAX_SLOTS) {
        fprintf(stderr, "database is full\n");
        return 1;
    }

    if (age <= 0) {
        fprintf(stderr, "Age must be greater than 0\n");
        return 1;
    }

    if (strlen(name) > 32) {
        fprintf(stderr, "name is too long\n");
        return 1;
    }

    struct user user;
    user.id = next_id++;
    user.age = age;
    strcpy(user.name, name);

    struct slot slot;
    slot.user = user;
    slot.active = 1;

    active_count++;
    slots[slot_count] = slot;

    if (write_slot(slot_count++) != 0) {
        return 1;
    }

    if (write_header() != 0) {
        return 1;
    }

    return 0;
}

struct user *find_user(int id) {
    for (int i = 0; i < slot_count; i++) {
        if (id == slots[i].user.id && slots[i].active) {
            return &slots[i].user;
        }
    }

    return NULL;
}

int find_slot_index(int user_id) {
    for (int i = 0; i < slot_count; i++) {
        if (user_id == slots[i].user.id && slots[i].active) {
            return i;
        }
    }

    return -1;
}

int update_user_age(int user_id, int new_age) {
    if (new_age <= 0) {
        fprintf(stderr, "Age must be greater than 0\n");
        return 1;
    }

    int slot_index = find_slot_index(user_id);

    if (slot_index == -1) {
        fprintf(stderr, "User does not exist\n");
        return 1;
    }

    slots[slot_index].user.age = new_age;

    if (write_slot(slot_index) != 0) {
        return 1;
    }

    return 0;
}

int delete_user(int user_id) {
    int slot_index = find_slot_index(user_id);

    if (slot_index == -1) {
        fprintf(stderr, "User could not be found\n");
        return 1;
    }

    slots[slot_index].active = 0;

    if (write_slot(slot_index) != 0) {
        return 1;
    }

    active_count--;

    return 0;
}

void get_all_users() {
    if (active_count == 0) {
        printf("Database is empty\n");
    }

    for (int i = 0; i < slot_count; i++) {
        if (slots[i].active) {
            printf("%d | %s | %d\n",
                slots[i].user.id,
                slots[i].user.name,
                slots[i].user.age
            );
        }
    }
}

int initialize_database() {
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
        .version = 1,
        .next_id = 1,
        .slot_count = 0
    };

    write(fd, &header, sizeof(header));
    close(fd);
    return 0;
}

int open_database() {
    int fd = open("users.db", O_RDONLY);

    if (fd == -1) {
        perror("open");
        return 1;
    }

    struct db_header header;

    if (read(fd, &header, sizeof(header)) != sizeof(header)) {
        fprintf(stderr, "invalid header\n");
        close(fd);
        return 1;
    }

    uint8_t magic[] = {0x4D, 0x59, 0x44, 0x42};

    if (memcmp(header.magic, magic, sizeof(magic)) != 0
            || header.version != 1) {
        fprintf(stderr, "incorrect filetype\n");
        close(fd);
        return 1;
    }

    if (header.slot_count > MAX_SLOTS) {
        fprintf(stderr, "could not load slots\n");
        close(fd);
        return 1;
    }

    for (int i = 0; i < (int)header.slot_count; i++) {
        struct slot slot;

        int bytes_read = read(fd, &slot, sizeof(slot));

        if (bytes_read != sizeof(slot)) {
            fprintf(stderr, "could not read slot\n");
            close(fd);
            return 1;
        }

        slots[i] = slot;

        if (slot.active == 1) {
            active_count++;
        }
    }

    slot_count = header.slot_count;
    next_id = header.next_id;

    close(fd);
    return 0;
}

int main() {
    if (initialize_database() == 1) {
        printf("errors initializing database\n");
        return 1;
    }

    if (open_database() != 0) {
        printf("error loading db\n");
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
            return 0;
        } else if (strcmp(cmd, "list") == 0) {
            get_all_users();
        } else if (strcmp(cmd, "insert") == 0) {
            char name[33];
            int age;

            int args = sscanf(input, "insert %32s %d", name, &age);

            if (args != 2) {
                fprintf(stderr, "invalid arguments\n");
                continue;
            }

            int user_created = create_user(name, age);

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

            struct user *user = find_user(id);

            if (user == NULL) {
                fprintf(stderr, "User does not exist\n");
                continue;
            }

            printf("%d | %s | %d\n", user->id, user->name, user->age);
        } else if (strcmp(cmd, "delete") == 0) {
            int id;

            int arg = sscanf(input, "delete %d", &id);

            if (arg != 1) {
                fprintf(stderr, "invalid argument\n");
                continue;
            }

            if (delete_user(id) != 0) {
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

            if (update_user_age(id, age) != 0) {
                fprintf(stderr, "could not update user\n");
                continue;
            }

            printf("User age updated\n");
        } else {
            printf("Unknown command\n");
            continue;
        }
    }

    return 0;
}