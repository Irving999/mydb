#include <assert.h>
#include <sys/stat.h>

#define main database_main
#include "../main.c"
#undef main


struct pager setup_db(void) {
    int fd = open("test.db", O_CREAT | O_RDWR | O_TRUNC, 0644);

    assert(fd != -1);

    struct db_header header = {
        .magic = {0x4D, 0x59, 0x44, 0x42},
        .version = 1,
        .next_id = 1,
        .page_count = 0
    };

    assert(write(fd, &header, sizeof(header)) == sizeof(header));

    struct pager pager = {
        .fd = fd,
        .page_count = 0
    };

    next_id = header.next_id;

    return pager;
}


void close_db(int fd) {
    close(fd);
    unlink("test.db");
}


void test_allocation_once(struct pager *pager) {
    // Allocate one page
    unsigned char page[PAGE_SIZE];
    memset(page, 'A', PAGE_SIZE);

    assert(allocate_page(pager, page) == 0);

    // Verify disk and memory page count increases
    uint32_t page_count;

    assert(lseek(pager->fd, offsetof(struct db_header, page_count), SEEK_SET) != -1);
    assert(read(pager->fd, &page_count, sizeof(page_count)) == sizeof(page_count));
    assert(page_count == 1);
    assert(pager->page_count == 1);

    // Ensure contents of page do not change
    unsigned char buffer[PAGE_SIZE];

    assert(read_page(pager, 0, buffer) == 0);
    assert(memcmp(page, buffer, PAGE_SIZE) == 0);

    printf("Single allocation test passed!\n");
}


void test_multiple_allocations(struct pager *pager) {
    // Allocate two pages
    unsigned char page1[PAGE_SIZE];
    unsigned char page2[PAGE_SIZE];

    memset(page1, 'A', PAGE_SIZE);
    memset(page2, 'B', PAGE_SIZE);

    assert(allocate_page(pager, page1) == 0);
    assert(allocate_page(pager, page2) == 0);

    // Verify page count increases accordingly
    uint32_t page_count;

    assert(lseek(pager->fd, offsetof(struct db_header, page_count), SEEK_SET) != -1);
    assert(read(pager->fd, &page_count, sizeof(page_count)) == sizeof(page_count));
    assert(page_count == 2);
    assert(pager->page_count == 2);

    // Verify contents remain unchanged
    unsigned char buffer1[PAGE_SIZE];
    unsigned char buffer2[PAGE_SIZE];

    assert(read_page(pager, 0, buffer1) == 0);
    assert(read_page(pager, 1, buffer2) == 0);

    assert(memcmp(page1, buffer1, PAGE_SIZE) == 0);
    assert(memcmp(page2, buffer2, PAGE_SIZE) == 0);

    printf("Multiple allocations test passed!\n");
}


void test_page_overwrite(struct pager *pager) {
    // Create two distinct pages
    unsigned char page[PAGE_SIZE];
    memset(page, 'A', PAGE_SIZE);
    assert(allocate_page(pager, page) == 0);

    memset(page, 'B', PAGE_SIZE);
    assert(allocate_page(pager, page) == 0);

    // Overwrite second page
    memset(page, 'C', PAGE_SIZE);
    assert(write_page(pager, 0, page) == 0);

    unsigned char buffer[PAGE_SIZE];
    assert(read_page(pager, 0, buffer) == 0);
    assert(memcmp(page, buffer, PAGE_SIZE) == 0);

    // Verify neighboring page remains unchanged
    memset(page, 'B', PAGE_SIZE);
    assert(read_page(pager, 1, buffer) == 0);
    assert(memcmp(buffer, page, PAGE_SIZE) == 0);

    // Verify overwriting does not change disk and memory page count
    uint32_t page_count;

    assert(lseek(pager->fd, offsetof(struct db_header, page_count), SEEK_SET) != -1);
    assert(read(pager->fd, &page_count, sizeof(page_count)) == sizeof(page_count));
    assert(page_count == 2);
    assert(pager->page_count == 2);

    printf("Page overwrite test passed!\n");
}

void test_invalid_page_is_rejected(struct pager *pager) {
    // Allocate one valid page.
    unsigned char page[PAGE_SIZE];
    memset(page, 'A', PAGE_SIZE);
    assert(allocate_page(pager, page) == 0);

    unsigned char buffer[PAGE_SIZE];

    // Verify that invalid page IDs are rejected.
    assert(read_page(pager, 1, buffer) != 0);
    assert(read_page(pager, 999, buffer) != 0);

    // Use different contents to detect accidental overwrites.
    memset(buffer, 'B', PAGE_SIZE);

    assert(write_page(pager, 1, buffer) != 0);
    assert(write_page(pager, 999, buffer) != 0);

    // Verify that the valid page remains unchanged.
    assert(read_page(pager, 0, buffer) == 0);
    assert(memcmp(page, buffer, PAGE_SIZE) == 0);

    // Verify that rejected operations did not change metadata.
    uint32_t page_count;

    assert(lseek(pager->fd,
        offsetof(struct db_header, page_count), SEEK_SET) != -1);

    assert(read(pager->fd, &page_count, sizeof(page_count))
        == sizeof(page_count));

    assert(page_count == 1);
    assert(pager->page_count == 1);

    // Verify that invalid writes did not extend the file.
    struct stat st;
    assert(fstat(pager->fd, &st) == 0);
    assert(st.st_size == (off_t)(sizeof(struct db_header) + PAGE_SIZE));

    printf("Invalid page tests passed!\n");
}

void test_persistence(struct pager *pager) {
    unsigned char page[PAGE_SIZE];
    unsigned char buffer[PAGE_SIZE];

    // Allocate two distinguishable pages.
    memset(page, 'A', PAGE_SIZE);
    assert(allocate_page(pager, page) == 0);

    memset(page, 'B', PAGE_SIZE);
    assert(allocate_page(pager, page) == 0);

    // Close without deleting the database.
    assert(close(pager->fd) == 0);

    // Reopen without truncating existing contents.
    int fd = open("test.db", O_RDWR);
    assert(fd != -1);

    // Recover metadata from the database file.
    struct db_header header;
    assert(read(fd, &header, sizeof(header)) == sizeof(header));
    assert(header.page_count == 2);

    // Reconstruct the pager using persisted metadata.
    pager->fd = fd;
    pager->page_count = header.page_count;

    // Verify the first page survived.
    memset(page, 'A', PAGE_SIZE);
    assert(read_page(pager, 0, buffer) == 0);
    assert(memcmp(page, buffer, PAGE_SIZE) == 0);

    // Verify the second page survived.
    memset(page, 'B', PAGE_SIZE);
    assert(read_page(pager, 1, buffer) == 0);
    assert(memcmp(page, buffer, PAGE_SIZE) == 0);

    printf("Persistence test passed!\n");
}

void test_user_insertion(struct pager *pager) {
    uint32_t capacity =
        (PAGE_SIZE - sizeof(struct page_header))
        / sizeof(struct slot);

    // Fill the first page completely.
    for (uint32_t i = 0; i < capacity; i++) {
        assert(create_user(pager, "Alice", 21) == 0);
    }

    assert(pager->page_count == 1);

    // Inserting another user must allocate a second page.
    assert(create_user(pager, "Bob", 25) == 0);
    assert(pager->page_count == 2);

    unsigned char page[PAGE_SIZE];
    struct slot record;

    // Verify the last user in the first page.
    assert(read_page(pager, 0, page) == 0);
    assert(page_get_slot(page, capacity - 1, &record) == 0);
    assert(record.user.id == capacity);
    assert(strcmp(record.user.name, "Alice") == 0);
    assert(record.user.age == 21);
    assert(record.active == 1);

    // Verify the first user in the second page.
    assert(read_page(pager, 1, page) == 0);
    assert(page_get_slot(page, 0, &record) == 0);
    assert(record.user.id == capacity + 1);
    assert(strcmp(record.user.name, "Bob") == 0);
    assert(record.user.age == 25);
    assert(record.active == 1);

    printf("User insertion test passed!\n");
}


void test_find_user(struct pager *pager) {
    struct search_result result;

    // Searching an empty database should fail.
    assert(find_user(pager, 1, &result) != 0);

    uint32_t capacity =
        (PAGE_SIZE - sizeof(struct page_header))
        / sizeof(struct slot);

    // Fill the first page.
    for (uint32_t i = 0; i < capacity; i++) {
        assert(create_user(pager, "Alice", 21) == 0);
    }

    // Force allocation of a second page.
    assert(create_user(pager, "Bob", 25) == 0);

    // Verify a record in the first page.
    assert(find_user(pager, 1, &result) == 0);
    assert(result.page_id == 0);
    assert(result.slot_index == 0);
    assert(result.slot.user.id == 1);
    assert(strcmp(result.slot.user.name, "Alice") == 0);
    assert(result.slot.user.age == 21);

    // Verify a record in the second page.
    assert(find_user(pager, capacity + 1, &result) == 0);
    assert(result.page_id == 1);
    assert(result.slot_index == 0);
    assert(result.slot.user.id == capacity + 1);
    assert(strcmp(result.slot.user.name, "Bob") == 0);
    assert(result.slot.user.age == 25);
    assert(result.slot.active == 1);

    // Searching for a nonexistent user should fail.
    assert(find_user(pager, capacity + 2, &result) != 0);

    printf("Find user test passed!\n");
}


void test_find_inactive_user(struct pager *pager) {
    assert(create_user(pager, "Alice", 21) == 0);

    unsigned char page[PAGE_SIZE];
    struct slot slot;

    assert(read_page(pager, 0, page) == 0);
    assert(page_get_slot(page, 0, &slot) == 0);

    // Simulate logical deletion.
    slot.active = 0;
    memcpy(page + sizeof(struct page_header),
           &slot, sizeof(slot));

    assert(write_page(pager, 0, page) == 0);

    // Inactive records should not be returned.
    struct search_result result;
    assert(find_user(pager, 1, &result) != 0);

    printf("Find inactive user test passed!\n");
}

void test_update_user_age(struct pager *pager) {
    // Create three neighboring records.
    assert(create_user(pager, "Alice", 21) == 0);
    assert(create_user(pager, "Bob", 25) == 0);
    assert(create_user(pager, "Charlie", 30) == 0);

    // Update a record with a nonzero slot index.
    assert(update_user_age(pager, 2, 40) == 0);

    struct search_result result;

    // Verify the updated user.
    assert(find_user(pager, 2, &result) == 0);
    assert(result.slot.user.age == 40);
    assert(result.slot.user.id == 2);
    assert(strcmp(result.slot.user.name, "Bob") == 0);
    assert(result.slot.active == 1);
    assert(result.slot_index == 1);

    // Verify neighboring records remain unchanged.
    assert(find_user(pager, 1, &result) == 0);
    assert(result.slot.user.age == 21);
    assert(strcmp(result.slot.user.name, "Alice") == 0);

    assert(find_user(pager, 3, &result) == 0);
    assert(result.slot.user.age == 30);
    assert(strcmp(result.slot.user.name, "Charlie") == 0);

    // Updating must not allocate another page.
    assert(pager->page_count == 1);

    printf("Update user age test passed!\n");
}


void test_invalid_user_updates(struct pager *pager) {
    assert(create_user(pager, "Alice", 21) == 0);

    // Reject invalid ages.
    assert(update_user_age(pager, 1, 0) != 0);
    assert(update_user_age(pager, 1, -5) != 0);

    // Reject nonexistent users.
    assert(update_user_age(pager, 999, 30) != 0);

    struct search_result result;

    // Failed updates must leave the existing record unchanged.
    assert(find_user(pager, 1, &result) == 0);
    assert(result.slot.user.age == 21);
    assert(strcmp(result.slot.user.name, "Alice") == 0);
    assert(pager->page_count == 1);

    printf("Invalid user updates test passed!\n");
}


void test_delete_user(struct pager *pager) {
    // Create three neighboring records.
    assert(create_user(pager, "Alice", 21) == 0);
    assert(create_user(pager, "Bob", 25) == 0);
    assert(create_user(pager, "Charlie", 30) == 0);

    // Delete the middle record.
    assert(delete_user(pager, 2) == 0);

    struct search_result result;

    // Deleted users must not be accessible or modifiable.
    assert(find_user(pager, 2, &result) != 0);
    assert(delete_user(pager, 2) != 0);
    assert(update_user_age(pager, 40, 2) != 0);

    // Reject deletion of nonexistent users.
    assert(delete_user(pager, 999) != 0);

    // Verify neighboring records remain intact.
    assert(find_user(pager, 1, &result) == 0);
    assert(result.slot.user.age == 21);
    assert(strcmp(result.slot.user.name, "Alice") == 0);

    assert(find_user(pager, 3, &result) == 0);
    assert(result.slot.user.age == 30);
    assert(strcmp(result.slot.user.name, "Charlie") == 0);

    // Verify that the deleted slot still exists physically.
    unsigned char buffer[PAGE_SIZE];
    struct slot slot;

    assert(read_page(pager, 0, buffer) == 0);
    assert(page_get_slot(buffer, 1, &slot) == 0);

    assert(slot.active == 0);
    assert(slot.user.id == 2);
    assert(slot.user.age == 25);
    assert(strcmp(slot.user.name, "Bob") == 0);

    // Logical deletion must preserve allocated slot count.
    uint32_t slot_count;
    memcpy(&slot_count, buffer, sizeof(slot_count));

    assert(slot_count == 3);
    assert(pager->page_count == 1);

    printf("Delete user test passed!\n");
}


int main(void) {
    struct pager pager = setup_db();
    test_allocation_once(&pager);
    close_db(pager.fd);

    pager = setup_db();
    test_multiple_allocations(&pager);
    close(pager.fd);

    pager = setup_db();
    test_page_overwrite(&pager);
    close_db(pager.fd);

    pager = setup_db();
    test_invalid_page_is_rejected(&pager);
    close_db(pager.fd);

    pager = setup_db();
    test_persistence(&pager);
    close_db(pager.fd);

    pager = setup_db();
    test_user_insertion(&pager);
    close_db(pager.fd);

    pager = setup_db();
    test_find_user(&pager);
    close_db(pager.fd);

    pager = setup_db();
    test_find_inactive_user(&pager);
    close_db(pager.fd);

    pager = setup_db();
    test_update_user_age(&pager);
    close_db(pager.fd);

    pager = setup_db();
    test_invalid_user_updates(&pager);
    close_db(pager.fd);

    pager = setup_db();
    test_delete_user(&pager);
    close_db(pager.fd);

    return 0;
}