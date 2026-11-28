#ifndef _MACH_VM_TYPES_H_
#define _MACH_VM_TYPES_H_

#include <stdint.h>

/* Mach compatibility shim used by XNU-derived sources. */
typedef uintptr_t vm_offset_t;
typedef uintptr_t vm_address_t;
typedef uintptr_t vm_size_t;
typedef uint64_t  mach_vm_address_t;
typedef uint64_t  mach_vm_offset_t;
typedef uint64_t  mach_vm_size_t;
typedef uint32_t  mach_msg_type_number_t;

#endif /* _MACH_VM_TYPES_H_ */
