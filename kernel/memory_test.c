#include "memory.h"
#include "console.h"
#include "interrupts.h"

#define TEST_VIRTUAL 0x2000000000ull
#define HIGH_TEST_VIRTUAL (TEST_VIRTUAL + 0x400000)

static int test_physical(void) {
    u32 before = pmm_free_pages();
    u64 first = pmm_alloc_page();
    u64 second = pmm_alloc_page();
    int passed = 0;
    if (first && second && first != second) {
        volatile u64 *a = (volatile u64 *)first;
        volatile u64 *b = (volatile u64 *)second;
        *a = 0x1122334455667788ull;
        *b = 0x8877665544332211ull;
        passed = *a == 0x1122334455667788ull && *b == 0x8877665544332211ull;
        if (pmm_free_page(first)) {
            passed = passed && !pmm_free_page(first);
            u64 reused = pmm_alloc_page();
            passed = passed && reused == first;
            first = reused;
        } else
            passed = 0;
        passed = passed && !pmm_free_page(0x1000);
    }
    if (first)
        pmm_free_page(first);
    if (second && second != first)
        pmm_free_page(second);
    return passed && pmm_free_pages() == before;
}

static int test_virtual(void) {
    u32 before = pmm_free_pages();
    u64 first = pmm_alloc_page();
    u64 second = pmm_alloc_page();
    u64 translated = 0;
    /* Cross a 2 MiB boundary so the mappings use separate page tables. */
    const u64 first_virtual = TEST_VIRTUAL + 0x1ff000;
    const u64 second_virtual = TEST_VIRTUAL + 0x200000;
    int first_mapped = first && vmm_map(first_virtual, first);
    int second_mapped = second && vmm_map(second_virtual, second);
    int passed = 0;
    if (first_mapped && second_mapped) {
        volatile u64 *virtual_value = (volatile u64 *)(first_virtual + 24);
        volatile u64 *physical_value = (volatile u64 *)(first + 24);
        *virtual_value = 0xa5a5c3c3f0f05a5aull;
        passed = *physical_value == 0xa5a5c3c3f0f05a5aull &&
                 vmm_translate(first_virtual + 24, &translated) &&
                 translated == first + 24 &&
                 !vmm_map(first_virtual, first) &&
                 !vmm_map(0x1000, first) &&
                 !vmm_map(VMM_FAULT_ADDRESS, first);

        u64 highest = pmm_managed_limit() - PAGE_SIZE;
        passed = passed && vmm_translate(highest, &translated) && translated == highest;

        u64 unmapped = vmm_unmap(first_virtual);
        first_mapped = 0;
        passed = passed && unmapped == first &&
                 !vmm_translate(first_virtual, &translated) &&
                 vmm_translate(second_virtual, &translated) && translated == second;
    }
    if (first_mapped)
        vmm_unmap(first_virtual);
    if (second_mapped) {
        u64 unmapped = vmm_unmap(second_virtual);
        passed = passed && unmapped == second &&
                 !vmm_translate(second_virtual, &translated);
    }
    if (first)
        pmm_free_page(first);
    if (second)
        pmm_free_page(second);
    return passed && pmm_free_pages() == before;
}

static int test_heap(void) {
    u32 before = pmm_free_pages();
    u8 *small = kmalloc(32);
    u8 *middle = kmalloc(200);
    u8 *large = kmalloc(9000);
    u8 *reused = 0;
    int passed = 0;

    if (small && middle && large) {
        int correct_alignment = !(((u64)small | (u64)middle | (u64)large) & 15);
        for (unsigned i = 0; i < 32; i++)
            small[i] = (u8)i;
        for (unsigned i = 0; i < 9000; i++)
            large[i] = (u8)(i * 7);
        passed = correct_alignment;
        for (unsigned i = 0; i < 32; i++)
            passed &= small[i] == (u8)i;
        for (unsigned i = 0; i < 9000; i++)
            passed &= large[i] == (u8)(i * 7);
        if (kfree(middle)) {
            passed = passed && !kfree(middle);
            u8 *old_middle = middle;
            middle = 0;
            reused = kmalloc(128);
            passed = passed && reused == old_middle;
        } else
            passed = 0;
        passed = passed && !kmalloc(0) && !kfree(small + 1);
    }

    if (small)
        kfree(small);
    if (middle)
        kfree(middle);
    if (large)
        kfree(large);
    if (reused)
        kfree(reused);
    return passed && pmm_free_pages() == before;
}

/* When firmware supplies RAM above 4 GiB, exercise an actual frame there,
   both through the direct map and a new 4 KiB virtual mapping. */
static int test_high_memory(void) {
    u32 before = pmm_free_pages();
    u64 high = pmm_alloc_page_above(0x100000000ull);
    if (!high)
        return -1;
    int mapped = vmm_map(HIGH_TEST_VIRTUAL, high);
    int passed = 0;
    if (mapped) {
        volatile u64 *physical = (volatile u64 *)high;
        volatile u64 *virtual_value = (volatile u64 *)HIGH_TEST_VIRTUAL;
        *virtual_value = 0x123456789abcdef0ull;
        u64 translated = 0;
        passed = *physical == 0x123456789abcdef0ull &&
                 vmm_translate(HIGH_TEST_VIRTUAL, &translated) &&
                 translated == high;
        u64 unmapped = vmm_unmap(HIGH_TEST_VIRTUAL);
        passed = passed && unmapped == high;
    }
    pmm_free_page(high);
    return passed && pmm_free_pages() == before;
}

void memory_selftest(void) {
    /* Keep the allocator's before/after checks consistent with task cleanup. */
    u64 flags = irq_save();
    int physical = test_physical();
    int virtual_memory = test_virtual();
    int heap = test_heap();
    int high = test_high_memory();
    irq_restore(flags);
    print(physical ? "PMM allocation/release: PASS\n" : "PMM allocation/release: FAIL\n");
    print(virtual_memory ? "VMM map/unmap: PASS\n" : "VMM map/unmap: FAIL\n");
    print(heap ? "Kernel heap allocation/reuse: PASS\n" : "Kernel heap allocation/reuse: FAIL\n");
    if (high < 0)
        print("RAM above 4 GiB: SKIP\n");
    else
        print(high ? "RAM above 4 GiB: PASS\n" : "RAM above 4 GiB: FAIL\n");
    print(physical && virtual_memory && heap && high != 0
          ? "Memory self-test passed.\n" : "Memory self-test failed.\n");
}
