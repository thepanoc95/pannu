#ifndef _MACH_BOOLEAN_H_
#define _MACH_BOOLEAN_H_

/* Mach compatibility shim used by XNU-derived sources. */
typedef int boolean_t;

#ifndef TRUE
#define TRUE  1
#endif
#ifndef FALSE
#define FALSE 0
#endif

#endif /* _MACH_BOOLEAN_H_ */
