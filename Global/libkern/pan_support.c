/*
 * libkern bootstrap subset: string/memory primitives and pan_log().
 * No libc: the kernel core must link with -nostdlib on wasm32.
 */
#include <libkern/pan_support.h>
#include <pankernel/arch.h>

#include <stdarg.h>

void *pan_memset(void *dst, int c, pan_size_t n)
{
    unsigned char *p = (unsigned char *)dst;

    while (n-- > 0) {
        *p++ = (unsigned char)c;
    }
    return dst;
}

void *pan_memcpy(void *dst, const void *src, pan_size_t n)
{
    unsigned char       *d = (unsigned char *)dst;
    const unsigned char *s = (const unsigned char *)src;

    while (n-- > 0) {
        *d++ = *s++;
    }
    return dst;
}

int pan_memcmp(const void *a, const void *b, pan_size_t n)
{
    const unsigned char *x = (const unsigned char *)a;
    const unsigned char *y = (const unsigned char *)b;

    while (n-- > 0) {
        if (*x != *y) {
            return (int)*x - (int)*y;
        }
        x++;
        y++;
    }
    return 0;
}

pan_size_t pan_strlen(const char *s)
{
    pan_size_t n = 0;

    if (s == NULL) {
        return 0;
    }
    while (s[n] != '\0') {
        n++;
    }
    return n;
}

int pan_strcmp(const char *a, const char *b)
{
    if (a == NULL || b == NULL) {
        return (a == b) ? 0 : (a == NULL ? -1 : 1);
    }
    while (*a != '\0' && *a == *b) {
        a++;
        b++;
    }
    return (int)(unsigned char)*a - (int)(unsigned char)*b;
}

int pan_strncmp(const char *a, const char *b, pan_size_t n)
{
    while (n > 0 && *a != '\0' && *a == *b) {
        a++;
        b++;
        n--;
    }
    if (n == 0) {
        return 0;
    }
    return (int)(unsigned char)*a - (int)(unsigned char)*b;
}

pan_size_t pan_strlcpy(char *dst, const char *src, pan_size_t cap)
{
    pan_size_t n = pan_strlen(src);

    if (cap > 0) {
        pan_size_t copy = (n < (cap - 1)) ? n : (cap - 1);
        pan_memcpy(dst, src, copy);
        dst[copy] = '\0';
    }
    return n;
}

const char *pan_status_string(pan_status_t status)
{
    switch (status) {
    case PAN_OK:        return "ok";
    case PAN_EINVAL:    return "invalid argument";
    case PAN_ENOENT:    return "not found";
    case PAN_ENOMEM:    return "out of memory";
    case PAN_EEXIST:    return "already exists";
    case PAN_EABI:      return "unsupported bundle ABI";
    case PAN_ECYCLE:    return "dependency cycle";
    case PAN_ENOSPC:    return "table full";
    case PAN_ENOTSUP:   return "not supported";
    case PAN_EFORMAT:   return "malformed container";
    default:            return "unknown error";
    }
}

static pan_size_t format_unsigned(char *buf, pan_u64 value, unsigned base,
                                  int upper)
{
    const char *digits = upper ? "0123456789ABCDEF" : "0123456789abcdef";
    char        tmp[32];
    pan_size_t  i = 0;
    pan_size_t  n = 0;

    if (value == 0) {
        tmp[i++] = '0';
    }
    while (value != 0) {
        tmp[i++] = digits[(unsigned)(value % base)];
        value /= base;
    }
    while (i > 0) {
        buf[n++] = tmp[--i];
    }
    return n;
}

static void log_flush(char *buf, pan_size_t *used)
{
    if (*used > 0) {
        pan_arch_console_write(buf, *used);
        *used = 0;
    }
}

void pan_log(const char *fmt, ...)
{
    char        out[192];
    pan_size_t  n = 0;
    va_list     ap;

    if (fmt == NULL) {
        return;
    }

    va_start(ap, fmt);
    while (*fmt != '\0') {
        if (n > (sizeof(out) - 48u)) {
            log_flush(out, &n);
        }

        if (*fmt != '%') {
            out[n++] = *fmt++;
            continue;
        }

        fmt++;
        switch (*fmt) {
        case 's': {
            const char *s = va_arg(ap, const char *);
            if (s == NULL) {
                s = "(null)";
            }
            while (*s != '\0') {
                if (n > (sizeof(out) - 8u)) {
                    log_flush(out, &n);
                }
                out[n++] = *s++;
            }
            break;
        }
        case 'c':
            out[n++] = (char)va_arg(ap, int);
            break;
        case 'd':
        case 'i': {
            int        v = va_arg(ap, int);
            pan_u64    magnitude;
            if (v < 0) {
                out[n++] = '-';
                magnitude = (pan_u64)(-(pan_i64)v);
            } else {
                magnitude = (pan_u64)v;
            }
            n += format_unsigned(&out[n], magnitude, 10u, 0);
            break;
        }
        case 'u':
            n += format_unsigned(&out[n], (pan_u64)va_arg(ap, unsigned), 10u, 0);
            break;
        case 'x':
            n += format_unsigned(&out[n], (pan_u64)va_arg(ap, unsigned), 16u, 0);
            break;
        case 'X':
            n += format_unsigned(&out[n], (pan_u64)va_arg(ap, unsigned), 16u, 1);
            break;
        case 'p':
            out[n++] = '0';
            out[n++] = 'x';
            n += format_unsigned(&out[n], (pan_u64)(pan_addr_t)va_arg(ap, void *),
                                 16u, 0);
            break;
        case '%':
            out[n++] = '%';
            break;
        case '\0':
            out[n++] = '%';
            fmt--;
            break;
        default:
            out[n++] = '%';
            out[n++] = *fmt;
            break;
        }
        fmt++;
    }
    va_end(ap);

    log_flush(out, &n);
}
