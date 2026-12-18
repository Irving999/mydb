#include "storage_format.h"
#include "database.h"
#include "pager.h"

#include <stdio.h>
#include <string.h>
#include <unistd.h>

int main(void) {
    if (initialize_database("users.db") == 1) {
        printf("error initializing database\n");
        return 1;
    }

    struct pager pager;

    if (open_database(&pager, "users.db") == 1) {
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

            printf("%d | %s |%d\n", user.id, user.name, user.age);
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

    close_database(&pager);
    return 0;
}