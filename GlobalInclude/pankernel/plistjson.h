#ifndef PANU_KERNEL_PLISTJSON_H
#define PANU_KERNEL_PLISTJSON_H

/*
 * plist-json: the plist data model serialised as JSON.
 *
 * PANU uses plist-json everywhere a Mach/XNU component would read a binary or
 * XML plist: build recipes (BUILD_CONFIG/System.<arch>.plist.json), bundle
 * manifests (<name>.bundle/Info.plist.json) and driver matching tables.
 *
 * The parser is allocation-configurable so the same code runs in the kernel
 * (bump allocator over linear memory) and in host tools (malloc).
 */
#include <pankernel/types.h>

typedef struct pj_value      pj_value_t;
typedef struct pj_doc        pj_doc_t;
typedef struct pj_allocator  pj_allocator_t;

typedef enum pj_type {
    PJ_NULL = 0,
    PJ_BOOL,
    PJ_NUMBER,
    PJ_STRING,
    PJ_ARRAY,
    PJ_OBJECT
} pj_type_t;

struct pj_value {
    pj_type_t type;
    union {
        int         boolean;
        double      number;
        const char *string;
    } as;
    pan_size_t        count;   /* PJ_ARRAY / PJ_OBJECT */
    const char *const *keys;   /* PJ_OBJECT, count entries */
    const pj_value_t *items;   /* PJ_ARRAY / PJ_OBJECT, count entries */
};

typedef void *(*pj_alloc_fn)(void *ctx, pan_size_t size);
typedef void  (*pj_free_fn)(void *ctx, void *ptr);

struct pj_allocator {
    pj_alloc_fn alloc;
    pj_free_fn  free;
    void       *ctx;
};

struct pj_doc {
    pj_allocator_t    alloc;
    void             *arena_state;   /* internal chunk list */
    const pj_value_t *root;
    pan_size_t        error_offset;  /* byte offset of the parse error */
    const char       *error;         /* static message, NULL on success */
};

PAN_BEGIN_DECLS

/* malloc/free backed allocator; unavailable in freestanding builds. */
pj_allocator_t pj_allocator_default(void);

/*
 * Parse `len` bytes of JSON. On failure returns PAN_EINVAL and leaves
 * doc->error / doc->error_offset set. The document must be released with
 * pj_free() even after a failed parse.
 */
pan_status_t pj_parse(pj_doc_t *doc, pj_allocator_t alloc,
                      const char *text, pan_size_t len);
void         pj_free(pj_doc_t *doc);

const pj_value_t *pj_root(const pj_doc_t *doc);

const pj_value_t *pj_object_get(const pj_value_t *object, const char *key);
const pj_value_t *pj_array_at(const pj_value_t *array, pan_size_t index);
pan_size_t        pj_count(const pj_value_t *value);

const char *pj_get_string(const pj_value_t *value, const char *fallback);
double      pj_get_number(const pj_value_t *value, double fallback);
int         pj_get_bool(const pj_value_t *value, int fallback);

const char *pj_type_name(pj_type_t type);

PAN_END_DECLS

#endif /* PANU_KERNEL_PLISTJSON_H */
