#ifndef PANU_ARCH_WASM32_H
#define PANU_ARCH_WASM32_H

/*
 * wasm32 reference port.
 *
 * Linear memory map (bytes):
 *   0x00000000 - 0x00000400  wasm runtime reserved (shadow stack guard)
 *   0x00000400 - 0x00100000  __data: kernel image, rodata, bss
 *   0x00100000 - 0x00110000  __stack (grows down from stack_top)
 *   0x00110000 - 0x10000000  __heap: bundles, plist arenas, driver state
 */
#include <pankernel/arch.h>
#include <pankernel/interrupts.h>

#define PAN_WASM32_NAME         "wasm32"
#define PAN_WASM32_PAGE_SIZE    65536u
#define PAN_WASM32_DATA_BASE    0x00000400u
#define PAN_WASM32_STACK_TOP    0x00100000u
#define PAN_WASM32_STACK_SIZE   (64u * 1024u)
#define PAN_WASM32_HEAP_BOTTOM  0x00110000u
#define PAN_WASM32_HEAP_LIMIT   0x10000000u

PAN_BEGIN_DECLS

/* Exported to the Wa/WAT trampoline; see machine.wasm.wa. */
pan_status_t pan_wasm32_enter(void);

pan_status_t pan_wasm32_layout(pan_mem_layout_t *out);

int pan_wasm32_segment_count(void);
int pan_wasm32_segment(int index, const char **name, pan_addr_t *base,
                       pan_addr_t *size, const char **perms);

PAN_END_DECLS

#endif /* PANU_ARCH_WASM32_H */
