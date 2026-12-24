#ifndef XURA_MEMORY_H
#define XURA_MEMORY_H

#include "types.h"

#define PAGE_SIZE 4096ull
#define PHYSICAL_MEMORY_LIMIT (64ull * 1024 * 1024 * 1024)
#define VMM_DYNAMIC_BASE PHYSICAL_MEMORY_LIMIT
#define VMM_FAULT_ADDRESS VMM_DYNAMIC_BASE

int memory_init(void);
void memory_print_stats(void);
void memory_print_map(void);
void memory_selftest(void);

u64 pmm_alloc_page(void);
u64 pmm_alloc_page_above(u64 minimum);
int pmm_free_page(u64 physical);
u32 pmm_free_pages(void);
u64 pmm_managed_limit(void);

int vmm_map(u64 virtual_address, u64 physical_address);
u64 vmm_unmap(u64 virtual_address);
int vmm_translate(u64 virtual_address, u64 *physical_address);

void *kmalloc(u64 size);
int kfree(void *pointer);

#endif
