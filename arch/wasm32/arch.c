/*
 * wasm32 reference port: early console, memory layout, halt and bump heap.
 */
#include "wasm32.h"

#include <pankernel/arch.h>
#include <pankernel/interrupts.h>
#include <libkern/pan_support.h>

#if !defined(__wasm__)
#include <stdio.h>
#include <stdlib.h>
#endif

static pan_mem_layout_t g_layout;
static pan_addr_t       g_heap_top;
static int              g_layout_ready;

extern int pan_kernel_main(void);

void pan_arch_console_write(const char *s, pan_size_t n)
{
    if (s == NULL || n == 0) {
        return;
    }

#if defined(__wasm__)
    /*
     * The Wa trampoline (machine.wasm.wa) imports this; it is optional so a
     * headless kernel still links.
     */
    extern void pan_host_write(const char *s, unsigned int n) PAN_WEAK;

    if (pan_host_write != NULL) {
        pan_host_write(s, (unsigned int)n);
    }
#else
    (void)fwrite(s, 1, (size_t)n, stderr);
#endif
}

pan_status_t pan_arch_memory_layout(pan_mem_layout_t *out)
{
    if (out == NULL) {
        return PAN_EINVAL;
    }
    if (!g_layout_ready) {
        pan_status_t status = pan_wasm32_layout(&g_layout);
        if (status != PAN_OK) {
            return status;
        }
        g_layout_ready = 1;
        g_heap_top = g_layout.heap_bottom;
    }
    *out = g_layout;
    return PAN_OK;
}

pan_status_t pan_arch_init(pan_boot_context_t *ctx)
{
    pan_status_t status;

    if (ctx == NULL) {
        return PAN_EINVAL;
    }

    status = pan_arch_memory_layout(&g_layout);
    if (status != PAN_OK) {
        return status;
    }
    g_heap_top = g_layout.heap_bottom;
    g_layout_ready = 1;

    pan_intr_reset();

    ctx->arch_name = PAN_WASM32_NAME;
    ctx->bits = 32;
    ctx->little_endian = 1;

    pan_log("arch: %s %u-bit, %u byte pages, heap %p..%p\n", ctx->arch_name,
            (unsigned)ctx->bits, (unsigned)g_layout.page_size,
            (void *)g_layout.heap_bottom, (void *)g_layout.heap_limit);
    return PAN_OK;
}

PAN_NORETURN void pan_arch_halt(int code)
{
    pan_log("arch: halt (%d)\n", code);
#if defined(__wasm__)
    __builtin_trap();
#else
    exit(code);
#endif
    for (;;) {
        /* unreachable */
    }
}

void *pan_arch_alloc(pan_size_t size, pan_size_t align)
{
    pan_addr_t base;
    pan_addr_t mask;

    if (size == 0) {
        return NULL;
    }
    if (!g_layout_ready) {
        if (pan_arch_memory_layout(&g_layout) != PAN_OK) {
            return NULL;
        }
    }
    if (align == 0) {
        align = 8;
    }

    mask = (pan_addr_t)align - 1u;
    base = (g_heap_top + mask) & ~mask;

    if ((base + size) < base || (base + size) > g_layout.heap_limit) {
        return NULL;
    }
    g_heap_top = base + size;
    return (void *)base;
}

void pan_arch_alloc_reset(void)
{
    if (!g_layout_ready) {
        (void)pan_arch_memory_layout(&g_layout);
    }
    g_heap_top = g_layout.heap_bottom;
}

pan_size_t pan_arch_alloc_used(void)
{
    return (pan_size_t)(g_heap_top - g_layout.heap_bottom);
}

pan_status_t pan_wasm32_enter(void)
{
    return (pan_kernel_main() == 0) ? PAN_OK : PAN_EINVAL;
}
