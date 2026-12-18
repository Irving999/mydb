#include "../storage_format.h"
#include "../page.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static uint32_t get_slot_count(const unsigned char *page) {
    uint32_t count;
    memcpy(&count, page, sizeof(count));
    return count;
}

static struct slot make_slot(int id, const char *name, int age) {
    struct slot slot = {0};

    slot.user.id = id;
    strcpy(slot.user.name, name);
    slot.user.age = age;
    slot.active = 1;

    return slot;
}

static void assert_slot_equal(
    const struct slot *actual,
    const struct slot *expected
) {
    assert(actual->user.id == expected->user.id);
    assert(strcmp(actual->user.name, expected->user.name) == 0);
    assert(actual->user.age == expected->user.age);
    assert(actual->active == expected->active);
}


void test_page_insert_slot(void) {
    unsigned char page[PAGE_SIZE] = {0};
    struct slot slot = make_slot(1, "Alice", 21);

    assert(get_slot_count(page) == 0);
    assert(page_insert_slot(page, &slot) == PAGE_INSERT_OK);
    assert(get_slot_count(page) == 1);

    // Verify the inserted record.
    struct slot result;

    assert(page_get_slot(page, 0, &result) == 0);
    assert_slot_equal(&result, &slot);

    printf("Page insertion test passed!\n");
}


void test_page_capacity(void) {
    unsigned char page[PAGE_SIZE] = {0};

    uint32_t capacity =
        (PAGE_SIZE - sizeof(struct page_header))
        / sizeof(struct slot);

    // Fill every available slot.
    for (uint32_t i = 0; i < capacity; i++) {
        struct slot slot = make_slot((int)i + 1, "Alice", 21);

        assert(page_insert_slot(page, &slot) == PAGE_INSERT_OK);
    }

    assert(get_slot_count(page) == capacity);

    // Verify every inserted record.
    for (uint32_t i = 0; i < capacity; i++) {
        struct slot result;
        struct slot expected = make_slot((int)i + 1, "Alice", 21);

        assert(page_get_slot(page, i, &result) == 0);
        assert_slot_equal(&result, &expected);
    }

    // Preserve the original page to detect accidental modifications.
    unsigned char original[PAGE_SIZE];
    memcpy(original, page, PAGE_SIZE);

    struct slot extra = make_slot((int)capacity + 1, "Bob", 25);

    assert(page_insert_slot(page, &extra) == PAGE_INSERT_FULL);
    assert(memcmp(page, original, PAGE_SIZE) == 0);

    printf("Page capacity test passed!\n");
}


void test_page_write_slot(void) {
    unsigned char page[PAGE_SIZE] = {0};

    struct slot alice = make_slot(1, "Alice", 21);
    struct slot bob = make_slot(2, "Bob", 25);
    struct slot charlie = make_slot(3, "Charlie", 30);

    assert(page_insert_slot(page, &alice) == PAGE_INSERT_OK);
    assert(page_insert_slot(page, &bob) == PAGE_INSERT_OK);
    assert(page_insert_slot(page, &charlie) == PAGE_INSERT_OK);

    // Overwrite the middle slot.
    bob.user.age = 40;

    assert(page_write_slot(page, 1, &bob) == 0);

    struct slot result;

    // Verify the modified record.
    assert(page_get_slot(page, 1, &result) == 0);
    assert_slot_equal(&result, &bob);

    // Verify neighboring records remain unchanged.
    assert(page_get_slot(page, 0, &result) == 0);
    assert_slot_equal(&result, &alice);

    assert(page_get_slot(page, 2, &result) == 0);
    assert_slot_equal(&result, &charlie);

    assert(get_slot_count(page) == 3);

    printf("Page overwrite test passed!\n");
}


void test_invalid_slot_indices(void) {
    unsigned char page[PAGE_SIZE] = {0};

    struct slot slot = make_slot(1, "Alice", 21);
    struct slot result;

    // An empty page has no valid slot indices.
    assert(page_get_slot(page, 0, &result) != 0);
    assert(page_write_slot(page, 0, &slot) != 0);

    assert(page_insert_slot(page, &slot) == PAGE_INSERT_OK);

    unsigned char original[PAGE_SIZE];
    memcpy(original, page, PAGE_SIZE);

    // Only slot index 0 is valid.
    assert(page_get_slot(page, 1, &result) != 0);
    assert(page_get_slot(page, UINT32_MAX, &result) != 0);

    assert(page_write_slot(page, 1, &slot) != 0);
    assert(page_write_slot(page, UINT32_MAX, &slot) != 0);

    // Rejected operations must not modify the page.
    assert(memcmp(page, original, PAGE_SIZE) == 0);

    printf("Invalid slot indices test passed!\n");
}


void test_corrupted_page(void) {
    unsigned char page[PAGE_SIZE] = {0};

    uint32_t capacity =
        (PAGE_SIZE - sizeof(struct page_header))
        / sizeof(struct slot);

    // Simulate corrupted page metadata.
    uint32_t invalid_count = capacity + 1;
    memcpy(page, &invalid_count, sizeof(invalid_count));

    unsigned char original[PAGE_SIZE];
    memcpy(original, page, PAGE_SIZE);

    struct slot slot = make_slot(1, "Alice", 21);
    struct slot result;

    assert(page_insert_slot(page, &slot) == PAGE_INSERT_ERROR);
    assert(page_get_slot(page, 0, &result) != 0);
    assert(page_write_slot(page, 0, &slot) != 0);

    // Verify the corrupted page was not modified.
    assert(memcmp(page, original, PAGE_SIZE) == 0);

    printf("Corrupted page test passed!\n");
}


int main(void) {
    test_page_insert_slot();
    test_page_capacity();
    test_page_write_slot();
    test_invalid_slot_indices();
    test_corrupted_page();

    printf("\nAll page tests passed!\n");

    return 0;
}