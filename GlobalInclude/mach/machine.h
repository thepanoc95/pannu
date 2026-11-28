#ifndef _MACH_MACHINE_H_
#define _MACH_MACHINE_H_

/*
 * PANU cpu type table. wasm32 is the reference port; the other constants are
 * kept so XNU sources that switch on CPU_TYPE_* still compile.
 */
#include <stdint.h>

typedef int32_t cpu_type_t;
typedef int32_t cpu_subtype_t;
typedef int32_t cpu_threadtype_t;

#define CPU_ARCH_ABI64      0x01000000
#define CPU_ARCH_ABI64_32   0x02000000

#define CPU_TYPE_ANY        ((cpu_type_t)-1)
#define CPU_TYPE_X86        ((cpu_type_t)7)
#define CPU_TYPE_X86_64     (CPU_TYPE_X86 | CPU_ARCH_ABI64)
#define CPU_TYPE_ARM        ((cpu_type_t)12)
#define CPU_TYPE_ARM64      (CPU_TYPE_ARM | CPU_ARCH_ABI64)
#define CPU_TYPE_WASM       ((cpu_type_t)0x00FF)
#define CPU_TYPE_WASM32     ((cpu_type_t)CPU_TYPE_WASM)
#define CPU_TYPE_WASM64     (CPU_TYPE_WASM | CPU_ARCH_ABI64)

#define CPU_SUBTYPE_MASK    0xff000000
#define CPU_SUBTYPE_LIB64   0x80000000
#define CPU_SUBTYPE_MULTIPLE ((cpu_subtype_t)-1)
#define CPU_SUBTYPE_WASM32_GENERIC ((cpu_subtype_t)0)

#endif /* _MACH_MACHINE_H_ */
