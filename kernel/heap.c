#include "memory.h"
#include "interrupts.h"

#define HEAP_BASE 0x4000000000ull
#define HEAP_LIMIT (64ull * 1024 * 1024)
#define HEAP_ALIGN 16ull

struct heap_block {
    u64 size;
    struct heap_block *next;
    int free;
} __attribute__((aligned(16)));

_Static_assert(sizeof(struct heap_block) % HEAP_ALIGN == 0, "Heap header alignment");

static struct heap_block *heap_head;
static u64 heap_mapped;

static void release_pages(u64 start, u64 bytes) {
    for (u64 offset = 0; offset < bytes; offset += PAGE_SIZE) {
        u64 physical = vmm_unmap(start + offset);
        if (physical)
            pmm_free_page(physical);
    }
}

static struct heap_block *grow_heap(u64 size, struct heap_block *tail) {
    u64 needed = size + sizeof(struct heap_block);
    if (tail && tail->free)
        needed = size - tail->size;
    u64 bytes = (needed + PAGE_SIZE - 1) & ~(PAGE_SIZE - 1);
    if (bytes > HEAP_LIMIT - heap_mapped)
        return 0;

    u64 start = HEAP_BASE + heap_mapped;
    u64 mapped = 0;
    while (mapped < bytes) {
        u64 physical = pmm_alloc_page();
        if (!physical || !vmm_map(start + mapped, physical)) {
            if (physical)
                pmm_free_page(physical);
            release_pages(start, mapped);
            return 0;
        }
        mapped += PAGE_SIZE;
    }
    heap_mapped += bytes;

    if (tail && tail->free) {
        tail->size += bytes;
        return tail;
    }
    struct heap_block *block = (struct heap_block *)start;
    block->size = bytes - sizeof(*block);
    block->next = 0;
    block->free = 1;
    if (tail)
        tail->next = block;
    else
        heap_head = block;
    return block;
}

static void *kmalloc_locked(u64 size) {
    if (!size || size > HEAP_LIMIT - sizeof(struct heap_block))
        return 0;
    size = (size + HEAP_ALIGN - 1) & ~(HEAP_ALIGN - 1);

    struct heap_block *block = heap_head;
    struct heap_block *tail = 0;
    while (block) {
        if (block->free && block->size >= size)
            break;
        tail = block;
        block = block->next;
    }
    if (!block)
        block = grow_heap(size, tail);
    if (!block)
        return 0;

    if (block->size - size >= sizeof(*block) + HEAP_ALIGN) {
        struct heap_block *next = (struct heap_block *)((u8 *)(block + 1) + size);
        next->size = block->size - size - sizeof(*block);
        next->next = block->next;
        next->free = 1;
        block->next = next;
        block->size = size;
    }
    block->free = 0;
    return block + 1;
}

static void merge_next(struct heap_block *block) {
    struct heap_block *next = block->next;
    block->size += sizeof(*block) + next->size;
    block->next = next->next;
}

static int kfree_locked(void *pointer) {
    if (!pointer)
        return 1;
    struct heap_block *previous = 0;
    struct heap_block *block = heap_head;
    while (block && block + 1 != pointer) {
        previous = block;
        block = block->next;
    }
    if (!block || block->free)
        return 0;
    block->free = 1;
    if (block->next && block->next->free)
        merge_next(block);
    if (previous && previous->free)
        merge_next(previous);

    /* When the heap becomes empty, return its physical pages and page
       tables to the PMM instead of keeping the arena resident. */
    if (heap_head->free && !heap_head->next) {
        u64 mapped = heap_mapped;
        heap_head = 0;
        heap_mapped = 0;
        release_pages(HEAP_BASE, mapped);
    }
    return 1;
}

void *kmalloc(u64 size) {
    u64 flags = irq_save();
    void *pointer = kmalloc_locked(size);
    irq_restore(flags);
    return pointer;
}

int kfree(void *pointer) {
    u64 flags = irq_save();
    int result = kfree_locked(pointer);
    irq_restore(flags);
    return result;
}
