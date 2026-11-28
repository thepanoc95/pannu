#ifndef PANU_KERNEL_BOOT_H
#define PANU_KERNEL_BOOT_H

#include <pankernel/bundle.h>
#include <pankernel/types.h>

/*
 * Boot is a fixed, ordered pipeline. Each stage is idempotent so a panic
 * handler can report how far the kernel got.
 */
typedef enum pan_boot_stage {
    PAN_BOOT_EARLY = 0,   /* console, panic, registry storage        */
    PAN_BOOT_ARCH,        /* arch init: memory layout, trap vectors  */
    PAN_BOOT_MACH_COMPAT, /* Mach traps / ports compatibility        */
    PAN_BOOT_LIBKERN,     /* XNU libkern bootstrap                   */
    PAN_BOOT_BUNDLES,     /* start staged bundles in dep order       */
    PAN_BOOT_DRIVERKIT,   /* match drivers to providers              */
    PAN_BOOT_SERVICES,    /* publish kernel services                 */
    PAN_BOOT_HANDOFF,     /* release memory to userspace / host      */
    PAN_BOOT_STAGE_COUNT
} pan_boot_stage_t;

typedef struct pan_boot_context {
    const char           *arch_name;
    pan_u32               bits;
    int                   little_endian;
    pan_u32               stage_mask;  /* bit N set once stage N ran */
    pan_bundle_registry_t *registry;
} pan_boot_context_t;

PAN_BEGIN_DECLS

const char  *pan_boot_stage_name(pan_boot_stage_t stage);
pan_status_t pan_boot_stage_run(pan_boot_context_t *ctx, pan_boot_stage_t stage);
pan_status_t pan_kernel_boot(pan_boot_context_t *ctx);

PAN_END_DECLS

#endif /* PANU_KERNEL_BOOT_H */
