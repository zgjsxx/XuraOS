#include "memory.h"
#include "console.h"
#include "interrupts.h"

#define E820_ADDRESS 0x5000
#define E820_ENTRIES 128
#define E820_USABLE 1
#define FIRST_FREE_PHYSICAL 0x200000ull
#define PHYSICAL_CAP PHYSICAL_MEMORY_LIMIT
#define LARGE_PAGE_SIZE 0x200000ull
#define PML4_ADDRESS 0x30000ull
#define PDPT_ADDRESS 0x31000ull
#define FIRST_PD_ADDRESS 0x32000ull
#define GIGABYTE (1ull << 30)
#define BOOT_PD_COUNT (PHYSICAL_CAP / GIGABYTE)
#define PAGE_PRESENT 1ull
#define PAGE_WRITABLE 2ull
#define PAGE_USER 4ull
#define PAGE_LARGE 0x80ull
#define PAGE_ADDRESS_MASK 0x000ffffffffff000ull
#define LOWER_CANONICAL_END 0x0000800000000000ull

struct e820_entry {
    u64 base;
    u64 length;
    u32 type;
    u32 attributes;
};

struct boot_memory_map {
    u16 count;
    u16 complete;
    u8 reserved[12];
    struct e820_entry entries[E820_ENTRIES];
};

_Static_assert(sizeof(struct e820_entry) == 24, "Invalid E820 entry layout");
_Static_assert(__builtin_offsetof(struct boot_memory_map, entries) == 16,
               "Invalid boot memory map layout");

static const struct boot_memory_map *const boot_map =
    (const struct boot_memory_map *)E820_ADDRESS;
static u8 *usable_bitmap;
static u8 *allocated_bitmap;
static u32 page_count;
static u32 free_count;
static u32 usable_count;
static u32 next_free_page;
static u64 bitmap_base;
static u64 bitmap_size;
static u64 user_data_flags;

static u64 align_up(u64 address, u64 alignment) {
    return (address + alignment - 1) & ~(alignment - 1);
}

static u64 align_down(u64 address, u64 alignment) {
    return address & ~(alignment - 1);
}

static int entry_enabled(const struct e820_entry *entry) {
    return entry->length && (entry->attributes & 1);
}

static u64 capped_end(const struct e820_entry *entry) {
    if (entry->base >= PHYSICAL_CAP)
        return PHYSICAL_CAP;
    if (entry->length > PHYSICAL_CAP - entry->base)
        return PHYSICAL_CAP;
    return entry->base + entry->length;
}

static int bit_get(const u8 *bitmap, u32 page) {
    return (bitmap[page / 8] >> (page % 8)) & 1;
}

static int boot_table_space_usable(u64 limit) {
    u64 end = FIRST_PD_ADDRESS + align_up(limit, GIGABYTE) / GIGABYTE * PAGE_SIZE;
    for (u64 page = PML4_ADDRESS; page < end; page += PAGE_SIZE) {
        int usable = 0;
        for (unsigned i = 0; i < boot_map->count; i++) {
            const struct e820_entry *entry = &boot_map->entries[i];
            if (!entry_enabled(entry) || entry->base >= PHYSICAL_CAP)
                continue;
            u64 entry_end = capped_end(entry);
            if (entry->type == E820_USABLE) {
                if (entry->base <= page && entry_end >= page + PAGE_SIZE)
                    usable = 1;
            } else if (entry->base < page + PAGE_SIZE && entry_end > page)
                return 0;
        }
        if (!usable)
            return 0;
    }
    return 1;
}

static void bit_set(u8 *bitmap, u32 page, int value) {
    u8 mask = (u8)(1u << (page % 8));
    if (value)
        bitmap[page / 8] |= mask;
    else
        bitmap[page / 8] &= (u8)~mask;
}

static void set_usable_range(u64 start, u64 end, int usable) {
    if (start >= end)
        return;
    u64 limit = (u64)page_count * PAGE_SIZE;
    if (end > limit)
        end = limit;
    for (u64 address = start; address < end; address += PAGE_SIZE)
        bit_set(usable_bitmap, (u32)(address / PAGE_SIZE), usable);
}

/* Find space for the allocator's two bitmaps inside usable RAM. Overlapping
   reserved descriptors take precedence regardless of the map's ordering. */
static u64 find_bitmap_space(u64 size) {
    for (unsigned i = 0; i < boot_map->count; i++) {
        const struct e820_entry *entry = &boot_map->entries[i];
        if (!entry_enabled(entry) || entry->type != E820_USABLE ||
            entry->base >= PHYSICAL_CAP)
            continue;
        u64 start = align_up(entry->base, PAGE_SIZE);
        u64 end = align_down(capped_end(entry), PAGE_SIZE);
        if (start < FIRST_FREE_PHYSICAL)
            start = FIRST_FREE_PHYSICAL;
        while (start < end && size <= end - start) {
            u64 next = start;
            for (unsigned j = 0; j < boot_map->count; j++) {
                const struct e820_entry *reserved = &boot_map->entries[j];
                if (!entry_enabled(reserved) || reserved->type == E820_USABLE ||
                    reserved->base >= PHYSICAL_CAP)
                    continue;
                u64 reserved_end = align_up(capped_end(reserved), PAGE_SIZE);
                if (reserved->base < start + size && reserved_end > next)
                    next = reserved_end;
            }
            if (next == start)
                return start;
            start = next;
        }
    }
    return 0;
}

static void flush_page(u64 address) {
    __asm__ volatile ("invlpg (%0)" : : "r"(address) : "memory");
}

static void flush_address_space(void) {
    u64 root;
    __asm__ volatile ("mov %%cr3, %0; mov %0, %%cr3" : "=&r"(root) : : "memory");
}

void activate_address_space(u64 root) {
    u64 current;
    __asm__ volatile ("mov %%cr3, %0" : "=r"(current));
    if (!root)
        root = PML4_ADDRESS;
    if (current != root)
        __asm__ volatile ("mov %0, %%cr3" : : "r"(root) : "memory");
}

/* Extend the bootstrap identity map using up to 64 page-directory pages at
   0x32000-0x71fff. An address in managed RAM is then directly usable
   by the kernel, including addresses of newly allocated page-table frames. */
static void extend_identity_map(u64 limit) {
    u64 *const pdpt = (u64 *)PDPT_ADDRESS;
    u64 mapped_end = align_up(limit, LARGE_PAGE_SIZE);
    for (unsigned gigabyte = 0; gigabyte < BOOT_PD_COUNT; gigabyte++) {
        u64 start = (u64)gigabyte << 30;
        if (start >= mapped_end)
            break;
        u64 *directory = (u64 *)(FIRST_PD_ADDRESS + gigabyte * PAGE_SIZE);
        for (unsigned i = 0; i < 512; i++) {
            u64 physical = start + i * LARGE_PAGE_SIZE;
            directory[i] = physical < mapped_end
                ? physical | PAGE_PRESENT | PAGE_WRITABLE | PAGE_LARGE : 0;
        }
        pdpt[gigabyte] = (u64)directory | PAGE_PRESENT | PAGE_WRITABLE;
    }
    flush_address_space();
}

int memory_init(void) {
    if (!boot_map->complete || !boot_map->count || boot_map->count > E820_ENTRIES) {
        print("Memory initialization failed: incomplete BIOS E820 map.\n");
        return 0;
    }

    u64 limit = 0;
    for (unsigned i = 0; i < boot_map->count; i++) {
        const struct e820_entry *entry = &boot_map->entries[i];
        if (entry_enabled(entry) && entry->type == E820_USABLE &&
            entry->base < PHYSICAL_CAP) {
            u64 end = align_down(capped_end(entry), PAGE_SIZE);
            if (end > limit)
                limit = end;
        }
    }
    if (limit <= FIRST_FREE_PHYSICAL) {
        print("Memory initialization failed: insufficient usable RAM.\n");
        return 0;
    }
    if (!boot_table_space_usable(limit)) {
        print("Memory initialization failed: bootstrap tables overlap reserved RAM.\n");
        return 0;
    }
    page_count = (u32)(limit / PAGE_SIZE);
    u64 bytes_per_bitmap = (page_count + 7u) / 8u;
    bitmap_size = align_up(bytes_per_bitmap * 2, PAGE_SIZE);
    bitmap_base = find_bitmap_space(bitmap_size);
    if (!bitmap_base) {
        print("Memory initialization failed: no space for page bitmaps.\n");
        return 0;
    }

    extend_identity_map(limit);
    usable_bitmap = (u8 *)bitmap_base;
    allocated_bitmap = usable_bitmap + bytes_per_bitmap;
    for (u64 i = 0; i < bitmap_size; i++)
        usable_bitmap[i] = 0;

    for (unsigned i = 0; i < boot_map->count; i++) {
        const struct e820_entry *entry = &boot_map->entries[i];
        if (entry_enabled(entry) && entry->type == E820_USABLE &&
            entry->base < PHYSICAL_CAP)
            set_usable_range(align_up(entry->base, PAGE_SIZE),
                             align_down(capped_end(entry), PAGE_SIZE), 1);
    }
    for (unsigned i = 0; i < boot_map->count; i++) {
        const struct e820_entry *entry = &boot_map->entries[i];
        if (entry_enabled(entry) && entry->type != E820_USABLE &&
            entry->base < PHYSICAL_CAP)
            set_usable_range(align_down(entry->base, PAGE_SIZE),
                             align_up(capped_end(entry), PAGE_SIZE), 0);
    }

    /* Keep the loader, kernel, stack, firmware data and bootstrap tables
       out of the allocator. The dynamically placed bitmaps are also owned. */
    set_usable_range(0, FIRST_FREE_PHYSICAL, 0);
    set_usable_range(bitmap_base, bitmap_base + bitmap_size, 0);
    usable_count = 0;
    for (u32 i = 0; i < page_count; i++) {
        if (bit_get(usable_bitmap, i))
            usable_count++;
    }
    free_count = usable_count;
    next_free_page = (u32)(FIRST_FREE_PHYSICAL / PAGE_SIZE);
    if (!free_count) {
        print("Memory initialization failed: no allocatable pages.\n");
        return 0;
    }
    return 1;
}

static u64 pmm_alloc_page_above_locked(u64 minimum) {
    if (free_count == 0)
        return 0;
    if (minimum >= pmm_managed_limit())
        return 0;
    u32 start = (u32)(align_up(minimum, PAGE_SIZE) / PAGE_SIZE);
    if (start < next_free_page)
        start = next_free_page;
    for (u32 page = start; page < page_count; page++) {
        if (bit_get(usable_bitmap, page) && !bit_get(allocated_bitmap, page)) {
            bit_set(allocated_bitmap, page, 1);
            free_count--;
            /* A high-address allocation must not skip free lower pages. */
            if (start == next_free_page)
                next_free_page = page + 1;
            return (u64)page * PAGE_SIZE;
        }
    }
    return 0;
}

u64 pmm_alloc_page_above(u64 minimum) {
    u64 flags = irq_save();
    u64 result = pmm_alloc_page_above_locked(minimum);
    irq_restore(flags);
    return result;
}

u64 pmm_alloc_page(void) {
    return pmm_alloc_page_above(0);
}

static int page_is_allocated(u64 physical) {
    if ((physical & (PAGE_SIZE - 1)) || physical / PAGE_SIZE >= page_count)
        return 0;
    u32 page = (u32)(physical / PAGE_SIZE);
    return bit_get(usable_bitmap, page) && bit_get(allocated_bitmap, page);
}

static int pmm_free_page_locked(u64 physical) {
    if (!page_is_allocated(physical))
        return 0;
    u32 page = (u32)(physical / PAGE_SIZE);
    bit_set(allocated_bitmap, page, 0);
    free_count++;
    if (page < next_free_page)
        next_free_page = page;
    return 1;
}

int pmm_free_page(u64 physical) {
    u64 flags = irq_save();
    int result = pmm_free_page_locked(physical);
    irq_restore(flags);
    return result;
}

u32 pmm_free_pages(void) {
    return free_count;
}

u64 pmm_managed_limit(void) {
    return (u64)page_count * PAGE_SIZE;
}

static unsigned table_index(u64 address, unsigned level) {
    return (unsigned)((address >> (39 - level * 9)) & 0x1ff);
}

static int dynamic_address(u64 address) {
    return address >= VMM_DYNAMIC_BASE && address < USER_BASE &&
           address != VMM_FAULT_ADDRESS && !(address & (PAGE_SIZE - 1));
}

static void clear_page(u64 *table) {
    for (unsigned i = 0; i < 512; i++)
        table[i] = 0;
}

void user_space_init(void) {
    u32 features;
    __asm__ volatile ("cpuid" : "=d"(features) : "a"(0x80000001u) : "rbx", "rcx");
    if (features & (1u << 20)) {
        u32 low, high;
        __asm__ volatile ("rdmsr" : "=a"(low), "=d"(high) : "c"(0xc0000080u));
        low |= 1u << 11;
        __asm__ volatile ("wrmsr" : : "a"(low), "d"(high), "c"(0xc0000080u) : "memory");
        user_data_flags = 1ull << 63;
    }
    /* The kernel uses only general registers. Trap floating-point/SIMD
       instructions until the scheduler supports per-process FPU state. */
    u64 cr0;
    __asm__ volatile ("mov %%cr0, %0" : "=r"(cr0));
    cr0 |= (1ull << 16) | (1ull << 3);
    __asm__ volatile ("mov %0, %%cr0" : : "r"(cr0) : "memory");
}

int user_nx_enabled(void) {
    return user_data_flags != 0;
}

/* The shared kernel subtree is supervisor-only. Each user root owns a
   separate PML4[1] subtree, with a read-only image and two writable pages. */
u64 user_space_create(const struct executable *image) {
    if (!image->count)
        return 0;
    u64 frames[4 + EXECUTABLE_SEGMENTS * 8 + USER_HEAP_PAGES];
    unsigned count = 0;
    u64 mapped[EXECUTABLE_SEGMENTS * 8] = {0};
    unsigned mapped_count = 0;
    while (count < 4) {
        u64 page = pmm_alloc_page();
        if (!page) {
            while (count)
                pmm_free_page(frames[--count]);
            return 0;
        }
        frames[count++] = page;
        clear_page((u64 *)page);
    }
    u64 *root = (u64 *)frames[0];
    u64 *pdpt = (u64 *)frames[1];
    u64 *pd = (u64 *)frames[2];
    u64 *pt = (u64 *)frames[3];
    u64 flags = PAGE_PRESENT | PAGE_WRITABLE | PAGE_USER;
    root[0] = *(const u64 *)PML4_ADDRESS;
    root[1] = frames[1] | flags;
    pdpt[0] = frames[2] | flags;
    pd[0] = frames[3] | flags;
    for (unsigned segment = 0; segment < image->count; segment++) {
        const struct executable_segment *s = &image->segments[segment];
        unsigned pages = (unsigned)((s->memsz + PAGE_SIZE - 1) / PAGE_SIZE);
        u64 page_flags = PAGE_PRESENT | PAGE_USER;
        if (s->flags & 2)
            page_flags |= PAGE_WRITABLE | user_data_flags;
        for (unsigned page = 0; page < pages; page++) {
            u64 physical = pmm_alloc_page();
            if (!physical)
                goto failed;
            clear_page((u64 *)physical);
            unsigned index = (unsigned)((s->address - USER_BASE) / PAGE_SIZE) + page;
            if (index >= 4 + USER_HEAP_PAGES || (pt[index] & PAGE_PRESENT)) {
                pmm_free_page(physical);
                goto failed;
            }
            pt[index] = physical | page_flags;
            mapped[mapped_count++] = physical;
            u64 start = (u64)page * PAGE_SIZE;
            for (u64 i = 0; i < PAGE_SIZE && start + i < s->filesz; i++)
                ((u8 *)physical)[i] = s->data[start + i];
        }
    }
    for (unsigned page = 2; page <= 3; page++) {
        u64 stack = pmm_alloc_page();
        if (!stack)
            goto failed;
        clear_page((u64 *)stack);
        pt[page] = stack | flags | user_data_flags;
        mapped[mapped_count++] = stack;
    }
    return frames[0];
failed:
    for (unsigned i = 0; i < mapped_count; i++)
        pmm_free_page(mapped[i]);
    for (unsigned i = 0; i < count; i++)
        pmm_free_page(frames[i]);
    return 0;
}

static u64 *user_table(u64 entry);
static u64 *user_pt(u64 root);

u64 user_space_clone(u64 source_root) {
    u64 frames[4];
    unsigned count = 0;
    while (count < 4) {
        u64 page = pmm_alloc_page();
        if (!page)
            goto failed_tables;
        frames[count++] = page;
        clear_page((u64 *)page);
    }
    u64 *source_pt = user_pt(source_root);
    u64 *root = (u64 *)frames[0];
    u64 *pdpt = (u64 *)frames[1];
    u64 *pd = (u64 *)frames[2];
    u64 *pt = (u64 *)frames[3];
    u64 flags = PAGE_PRESENT | PAGE_WRITABLE | PAGE_USER;
    root[0] = *(const u64 *)PML4_ADDRESS;
    root[1] = frames[1] | flags;
    pdpt[0] = frames[2] | flags;
    pd[0] = frames[3] | flags;
    for (unsigned index = 0; index < 4 + USER_HEAP_PAGES; index++) {
        if (!(source_pt[index] & PAGE_PRESENT))
            continue;
        u64 page = pmm_alloc_page();
        if (!page)
            goto failed_pages;
        clear_page((u64 *)page);
        for (unsigned byte = 0; byte < PAGE_SIZE; byte++)
            ((u8 *)page)[byte] = ((const u8 *)user_table(source_pt[index]))[byte];
        pt[index] = page | (source_pt[index] & ~PAGE_ADDRESS_MASK);
    }
    return frames[0];
failed_pages:
    for (unsigned index = 0; index < 4 + USER_HEAP_PAGES; index++)
        if (pt[index] & PAGE_PRESENT)
            pmm_free_page((u64)user_table(pt[index]));
    for (unsigned index = 0; index < count; index++)
        pmm_free_page(frames[index]);
    return 0;
failed_tables:
    while (count)
        pmm_free_page(frames[--count]);
    return 0;
}

static u64 *user_table(u64 entry) {
    return (u64 *)(entry & PAGE_ADDRESS_MASK);
}

static u64 *user_pt(u64 root) {
    u64 *pdpt = user_table(((u64 *)root)[1]);
    u64 *pd = user_table(pdpt[0]);
    return user_table(pd[0]);
}

/* Only the running process can change its private user page table. */
u64 user_alloc_page(u64 root) {
    u64 *pt = user_pt(root);
    for (unsigned i = 4; i < 4 + USER_HEAP_PAGES; i++) {
        if (pt[i] & PAGE_PRESENT)
            continue;
        u64 page = pmm_alloc_page();
        if (!page)
            return 0;
        clear_page((u64 *)page);
        pt[i] = page | PAGE_PRESENT | PAGE_WRITABLE | PAGE_USER | user_data_flags;
        u64 address = USER_BASE + i * PAGE_SIZE;
        flush_page(address);
        return address;
    }
    return 0;
}

int user_free_page(u64 root, u64 address) {
    if (address < USER_STACK_TOP || address >= USER_END || (address & (PAGE_SIZE - 1)))
        return 0;
    u64 *slot = &user_pt(root)[table_index(address, 3)];
    if (!(*slot & PAGE_PRESENT))
        return 0;
    u64 page = (u64)user_table(*slot);
    *slot = 0;
    flush_page(address);
    return pmm_free_page(page);
}

void user_space_destroy(u64 root) {
    u64 *pdpt = user_table(((u64 *)root)[1]);
    u64 *pd = user_table(pdpt[0]);
    u64 *pt = user_table(pd[0]);
    for (unsigned i = 0; i < 4 + USER_HEAP_PAGES; i++) {
        if (pt[i] & PAGE_PRESENT)
            pmm_free_page((u64)user_table(pt[i]));
    }
    pmm_free_page((u64)pt);
    pmm_free_page((u64)pd);
    pmm_free_page((u64)pdpt);
    pmm_free_page(root);
}

static int user_access(u64 root, u64 address, u64 size, u64 required) {
    if (address < USER_BASE || address >= USER_END || size > USER_END - address)
        return 0;
    const u64 *pt = (const u64 *)root;
    for (unsigned level = 0; level < 3; level++) {
        u64 entry = pt[table_index(address, level)];
        if ((entry & required) != required)
            return 0;
        pt = user_table(entry);
    }
    for (u64 page = align_down(address, PAGE_SIZE); page < address + size; page += PAGE_SIZE) {
        if ((pt[table_index(page, 3)] & required) != required)
            return 0;
    }
    return 1;
}

int user_writable(u64 root, u64 address, u64 size) {
    return user_access(root, address, size, PAGE_PRESENT | PAGE_USER | PAGE_WRITABLE);
}

int user_copy_to(u64 root, u64 address, const u8 *buffer, u64 size) {
    if (!user_writable(root, address, size))
        return 0;
    const u64 *pt = user_pt(root);
    for (u64 i = 0; i < size; i++) {
        u64 entry = pt[table_index(address + i, 3)];
        ((u8 *)user_table(entry))[(address + i) & (PAGE_SIZE - 1)] = buffer[i];
    }
    return 1;
}

int user_copy_from(u64 root, u8 *buffer, u64 address, u64 size) {
    if (!user_access(root, address, size, PAGE_PRESENT | PAGE_USER))
        return 0;
    const u64 *pt = user_pt(root);
    for (u64 i = 0; i < size; i++) {
        u64 entry = pt[table_index(address + i, 3)];
        buffer[i] = ((const u8 *)user_table(entry))[(address + i) & (PAGE_SIZE - 1)];
    }
    return 1;
}

static int vmm_map_locked(u64 virtual_address, u64 physical_address) {
    if (!dynamic_address(virtual_address) || !page_is_allocated(physical_address))
        return 0;
    u64 *table = (u64 *)PML4_ADDRESS;
    u64 *new_slots[3];
    unsigned created = 0;

    for (unsigned level = 0; level < 3; level++) {
        u64 *slot = &table[table_index(virtual_address, level)];
        if (!(*slot & PAGE_PRESENT)) {
            u64 frame = pmm_alloc_page();
            if (!frame)
                goto rollback;
            clear_page((u64 *)frame);
            *slot = frame | PAGE_PRESENT | PAGE_WRITABLE;
            new_slots[created++] = slot;
        } else if (*slot & PAGE_LARGE) {
            goto rollback;
        }
        table = (u64 *)(*slot & PAGE_ADDRESS_MASK);
    }

    u64 *leaf = &table[table_index(virtual_address, 3)];
    if (*leaf & PAGE_PRESENT)
        goto rollback;
    *leaf = physical_address | PAGE_PRESENT | PAGE_WRITABLE;
    flush_page(virtual_address);
    return 1;

rollback:
    while (created) {
        u64 *slot = new_slots[--created];
        u64 frame = *slot & PAGE_ADDRESS_MASK;
        *slot = 0;
        pmm_free_page(frame);
    }
    flush_page(virtual_address);
    return 0;
}

int vmm_map(u64 virtual_address, u64 physical_address) {
    u64 flags = irq_save();
    int result = vmm_map_locked(virtual_address, physical_address);
    irq_restore(flags);
    return result;
}

static int table_empty(const u64 *table) {
    for (unsigned i = 0; i < 512; i++) {
        if (table[i] & PAGE_PRESENT)
            return 0;
    }
    return 1;
}

static u64 vmm_unmap_locked(u64 virtual_address) {
    if (!dynamic_address(virtual_address))
        return 0;
    u64 *table = (u64 *)PML4_ADDRESS;
    u64 *parents[3];
    for (unsigned level = 0; level < 3; level++) {
        u64 *slot = &table[table_index(virtual_address, level)];
        if (!(*slot & PAGE_PRESENT) || (*slot & PAGE_LARGE))
            return 0;
        parents[level] = slot;
        table = (u64 *)(*slot & PAGE_ADDRESS_MASK);
    }

    u64 *leaf = &table[table_index(virtual_address, 3)];
    if (!(*leaf & PAGE_PRESENT))
        return 0;
    u64 physical = *leaf & PAGE_ADDRESS_MASK;
    *leaf = 0;
    flush_page(virtual_address);

    /* Free private, now-empty page-table pages bottom-up. The bootstrap
       PDPT is below the allocator's range and always remains mapped. */
    int reclaimed = 0;
    for (int level = 2; level >= 0; level--) {
        if (!table_empty(table) || !page_is_allocated((u64)table))
            break;
        *parents[level] = 0;
        pmm_free_page((u64)table);
        reclaimed = 1;
        if (level)
            table = (u64 *)align_down((u64)parents[level], PAGE_SIZE);
    }
    if (reclaimed)
        flush_address_space();
    return physical;
}

u64 vmm_unmap(u64 virtual_address) {
    u64 flags = irq_save();
    u64 result = vmm_unmap_locked(virtual_address);
    irq_restore(flags);
    return result;
}

static int vmm_translate_locked(u64 virtual_address, u64 *physical_address) {
    if (!physical_address || virtual_address >= LOWER_CANONICAL_END)
        return 0;
    const u64 *table = (const u64 *)PML4_ADDRESS;
    for (unsigned level = 0; level < 4; level++) {
        u64 entry = table[table_index(virtual_address, level)];
        if (!(entry & PAGE_PRESENT))
            return 0;
        if (level == 3) {
            *physical_address = (entry & PAGE_ADDRESS_MASK) | (virtual_address & (PAGE_SIZE - 1));
            return 1;
        }
        if ((level == 1 || level == 2) && (entry & PAGE_LARGE)) {
            u64 size = 1ull << (39 - level * 9);
            *physical_address = (entry & PAGE_ADDRESS_MASK & ~(size - 1)) |
                                (virtual_address & (size - 1));
            return 1;
        }
        table = (const u64 *)(entry & PAGE_ADDRESS_MASK);
    }
    return 0;
}

int vmm_translate(u64 virtual_address, u64 *physical_address) {
    u64 flags = irq_save();
    int result = vmm_translate_locked(virtual_address, physical_address);
    irq_restore(flags);
    return result;
}

void memory_print_stats(void) {
    u32 available = pmm_free_pages();
    print("E820 entries: ");
    print_number(boot_map->count);
    print("\nManaged address limit: ");
    print_hex(pmm_managed_limit());
    print("\nUsable pages: ");
    print_number(usable_count);
    print("\nFree pages: ");
    print_number(available);
    print("\nAllocated pages: ");
    print_number(usable_count - available);
    print("\nFree memory: ");
    print_number((u64)available * PAGE_SIZE / 1024 / 1024);
    print(" MiB\nPage bitmap base: ");
    print_hex(bitmap_base);
    print("\n");
}

static const char *memory_type(u32 type) {
    switch (type) {
    case 1: return "usable";
    case 2: return "reserved";
    case 3: return "ACPI reclaimable";
    case 4: return "ACPI NVS";
    case 5: return "bad memory";
    default: return "reserved/other";
    }
}

void memory_print_map(void) {
    print("BIOS E820 memory map (base, length, type):\n");
    for (unsigned i = 0; i < boot_map->count; i++) {
        const struct e820_entry *entry = &boot_map->entries[i];
        print_hex(entry->base);
        print("  ");
        print_hex(entry->length);
        print("  ");
        print(memory_type(entry->type));
        if (!entry_enabled(entry))
            print(" (ignored)");
        print("\n");
    }
}
