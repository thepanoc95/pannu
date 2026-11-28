#ifndef _MACH_MACH_TYPES_H_
#define _MACH_MACH_TYPES_H_

#include <mach/boolean.h>
#include <mach/kern_return.h>
#include <mach/vm_types.h>

/*
 * Mach compatibility shim used by XNU-derived sources.
 * PANU has no port rights; these are opaque handles into its service table.
 */
typedef struct pan_task   *task_t;
typedef struct pan_thread *thread_t;
typedef struct pan_host   *host_t;
typedef struct pan_task   *task_port_t;
typedef struct pan_host   *host_priv_t;

#define TASK_NULL       ((task_t)0)
#define THREAD_NULL     ((thread_t)0)
#define HOST_NULL       ((host_t)0)
#define HOST_PRIV_NULL  ((host_priv_t)0)

#endif /* _MACH_MACH_TYPES_H_ */
