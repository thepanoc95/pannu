#ifndef PANU_KERNEL_INTERRUPTS_H
#define PANU_KERNEL_INTERRUPTS_H

/*
 * wasm32 has no hardware interrupts: the port exposes a cooperative vector
 * table instead. Timer ticks, console readiness and bundle events are raised
 * by the host trampoline or the scheduler pump and dispatched synchronously.
 */
#include <pankernel/types.h>

#define PAN_INTR_VECTORS        64
#define PAN_INTR_VECTOR_TIMER    0
#define PAN_INTR_VECTOR_CONSOLE  1
#define PAN_INTR_VECTOR_TRAP     2
#define PAN_INTR_VECTOR_BUNDLE   3
#define PAN_INTR_VECTOR_FIRST_FREE 4

typedef void (*pan_intr_handler_t)(pan_u32 vector, void *ctx);

PAN_BEGIN_DECLS

pan_status_t pan_intr_register(pan_u32 vector, pan_intr_handler_t handler,
                               void *ctx);
pan_status_t pan_intr_unregister(pan_u32 vector);

/*
 * Raises a vector. If a handler is registered it runs immediately; otherwise
 * the raise is queued for pan_intr_pump() (which is how a handler installed
 * later observes an event that fired during early boot).
 */
pan_status_t pan_intr_raise(pan_u32 vector);
pan_status_t pan_intr_pump(void);

void     pan_intr_reset(void);
pan_u32  pan_intr_pending(pan_u32 vector);
pan_u32  pan_intr_dispatch_count(void);

PAN_END_DECLS

#endif /* PANU_KERNEL_INTERRUPTS_H */
