/*
 * PANU - Pan Is Not UNIX!
 * Base kernel types. Freestanding-safe: only <stdint.h> / <stddef.h>.
 * See LICENSE for terms.
 */
#ifndef PANU_KERNEL_TYPES_H
#define PANU_KERNEL_TYPES_H

#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
#  define PAN_BEGIN_DECLS extern "C" {
#  define PAN_END_DECLS }
#else
#  define PAN_BEGIN_DECLS
#  define PAN_END_DECLS
#endif

#if defined(__clang__) || defined(__GNUC__)
#  define PAN_NORETURN __attribute__((noreturn))
#  define PAN_WEAK __attribute__((weak))
#  define PAN_PRINTF(fmt_index, first_arg) \
       __attribute__((format(printf, fmt_index, first_arg)))
#else
#  define PAN_NORETURN
#  define PAN_WEAK
#  define PAN_PRINTF(fmt_index, first_arg)
#endif

typedef uint8_t   pan_u8;
typedef uint16_t  pan_u16;
typedef uint32_t  pan_u32;
typedef uint64_t  pan_u64;
typedef int8_t    pan_i8;
typedef int16_t   pan_i16;
typedef int32_t   pan_i32;
typedef int64_t   pan_i64;

typedef size_t     pan_size_t;
typedef uintptr_t  pan_addr_t;
typedef int32_t    pan_status_t;
typedef int        pan_bool_t;

#ifndef PAN_TRUE
#  define PAN_TRUE  1
#  define PAN_FALSE 0
#endif

/* Kernel status codes. Negative on failure, mirroring the Mach style. */
#define PAN_OK          0
#define PAN_EINVAL    (-1)   /* malformed input, missing or bad field   */
#define PAN_ENOENT    (-2)   /* file, bundle or dependency not found    */
#define PAN_ENOMEM    (-3)
#define PAN_EEXIST    (-4)
#define PAN_EABI      (-5)   /* unsupported bundle ABI                  */
#define PAN_ECYCLE    (-6)   /* dependency cycle                        */
#define PAN_ENOSPC    (-7)   /* registry or fixed table full            */
#define PAN_ENOTSUP   (-8)
#define PAN_EFORMAT   (-9)   /* structurally invalid container          */

#define PAN_ARRAY_COUNT(a) ((pan_size_t)(sizeof(a) / sizeof((a)[0])))
#define PAN_UNUSED(x) ((void)(x))

/* Bundle ABI this kernel core understands. Bump on breaking changes. */
#define PANU_KERNEL_ABI 1

PAN_BEGIN_DECLS

const char *pan_status_string(pan_status_t status);

PAN_END_DECLS

#endif /* PANU_KERNEL_TYPES_H */
