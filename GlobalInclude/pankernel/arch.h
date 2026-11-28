#ifndef PANU_KERNEL_ARCH_H
#define PANU_KERNEL_ARCH_H

/*
 * Architecture contract. Each port under arch/<name>/ implements these.
 * The wasm32 port is the reference port; its real entry points live in
 * arch/wasm32/wasm32.h.
 */
#include <pankernel/boot.h>

typedef struct pan_mem_layout {
    pan_addr_t data_base;
    pan_addr_t stack_bottom;
    pan_addr_t stack_top;
    pan_addr_t heap_bottom;
    pan_addr_t heap_limit;
    pan_u32    page_size;
} pan_mem_layout_t;

PAN_BEGIN_DECLS

pan_status_t pan_arch_init(pan_boot_context_t *ctx);

/* Early console: must work before libkern/VFS exist. */
void pan_arch_console_write(const char *s, pan_size_t n);

PAN_NORETURN void pan_arch_halt(int code);

pan_status_t pan_arch_memory_layout(pan_mem_layout_t *out);

/* Bump heap over the arch heap region (bundle images, plist arenas). */
void      *pan_arch_alloc(pan_size_t size, pan_size_t align);
void       pan_arch_alloc_reset(void);
pan_size_t pan_arch_alloc_used(void);

PAN_END_DECLS

#endif /* PANU_KERNEL_ARCH_H */
