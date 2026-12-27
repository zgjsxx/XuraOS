#ifndef XURA_MEMORY_H
#define XURA_MEMORY_H

#include "types.h"
#include "user_abi.h"
#include "elf.h"

#define PAGE_SIZE 4096ull
#define PHYSICAL_MEMORY_LIMIT (64ull * 1024 * 1024 * 1024)
#define VMM_DYNAMIC_BASE PHYSICAL_MEMORY_LIMIT
#define VMM_FAULT_ADDRESS VMM_DYNAMIC_BASE
#define USER_STACK_TOP (USER_BASE + 4 * PAGE_SIZE)
#define USER_END (USER_STACK_TOP + USER_HEAP_PAGES * PAGE_SIZE)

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

void user_space_init(void);
int user_nx_enabled(void);
u64 user_space_create(const struct executable *image);
u64 user_space_clone(u64 root);
void user_space_destroy(u64 root);
u64 user_alloc_page(u64 root);
int user_free_page(u64 root, u64 address);
int user_copy_from(u64 root, u8 *buffer, u64 address, u64 size);
int user_writable(u64 root, u64 address, u64 size);
int user_copy_to(u64 root, u64 address, const u8 *buffer, u64 size);
void activate_address_space(u64 root);

void *kmalloc(u64 size);
int kfree(void *pointer);

#endif
