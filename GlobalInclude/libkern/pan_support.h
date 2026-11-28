#ifndef PANU_LIBKERN_SUPPORT_H
#define PANU_LIBKERN_SUPPORT_H

/*
 * Bootstrap subset of libkern.
 *
 * The full libkern (OSObject, OSArray, OSDictionary, ...) comes from XNU.
 * This header only declares the freestanding primitives the PANU core needs
 * before libkern is initialised, so the boot path has no libc dependency.
 */
#include <pankernel/types.h>

PAN_BEGIN_DECLS

void      *pan_memset(void *dst, int c, pan_size_t n);
void      *pan_memcpy(void *dst, const void *src, pan_size_t n);
int        pan_memcmp(const void *a, const void *b, pan_size_t n);
pan_size_t pan_strlen(const char *s);
int        pan_strcmp(const char *a, const char *b);
int        pan_strncmp(const char *a, const char *b, pan_size_t n);
pan_size_t pan_strlcpy(char *dst, const char *src, pan_size_t cap);

/* Minimal printf: %s %c %d %i %u %x %X %p %% (no float, no width). */
void pan_log(const char *fmt, ...) PAN_PRINTF(1, 2);

PAN_END_DECLS

#endif /* PANU_LIBKERN_SUPPORT_H */
