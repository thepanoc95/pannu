#ifndef PANU_KERNEL_BUNDLE_H
#define PANU_KERNEL_BUNDLE_H

/*
 * Bundles are the composition unit of PANU.
 *
 * Every subsystem - core service, DriverKit driver, filesystem, scheduler -
 * ships as a .bundle directory holding an Info.plist.json manifest plus its
 * image. panbuild flattens bundles into the kernel image ("reverse
 * monolithic": modular sources, monolithic artifact), and the kernel replays
 * the registry at boot in dependency order.
 */
#include <pankernel/plistjson.h>
#include <pankernel/types.h>

#define PAN_BUNDLE_SUFFIX        ".bundle"
#define PAN_BUNDLE_MANIFEST_NAME "Info.plist.json"
#define PAN_BUNDLE_ABI           PANU_KERNEL_ABI

#define PAN_BUNDLE_ID_MAX      128
#define PAN_BUNDLE_VERSION_MAX  32
#define PAN_BUNDLE_PATH_MAX    256
#define PAN_BUNDLE_ENTRY_MAX    64
#define PAN_BUNDLE_CLASS_MAX    64
#define PAN_BUNDLE_MAX          32
#define PAN_BUNDLE_MAX_DEPS      8

typedef enum pan_bundle_kind {
    PAN_BUNDLE_KIND_UNKNOWN = 0,
    PAN_BUNDLE_KIND_DRIVER = 1,
    PAN_BUNDLE_KIND_SERVICE = 2,
    PAN_BUNDLE_KIND_FILESYSTEM = 3,
    PAN_BUNDLE_KIND_SCHEDULER = 4
} pan_bundle_kind_t;

typedef struct pan_bundle pan_bundle_t;

/* Implemented by the bundle itself; may be NULL for declarative bundles. */
typedef struct pan_bundle_ops {
    pan_status_t (*probe)(pan_bundle_t *bundle);
    pan_status_t (*start)(pan_bundle_t *bundle);
    void         (*stop)(pan_bundle_t *bundle);
} pan_bundle_ops_t;

struct pan_bundle {
    char               identifier[PAN_BUNDLE_ID_MAX];
    char               version[PAN_BUNDLE_VERSION_MAX];
    char               path[PAN_BUNDLE_PATH_MAX];
    char               entry[PAN_BUNDLE_ENTRY_MAX];
    char               provider_class[PAN_BUNDLE_CLASS_MAX];
    pan_bundle_kind_t  kind;
    pan_u32            abi;
    pan_u32            flags;
    const pan_bundle_ops_t *ops;
    void              *image;      /* loaded image handle, if any */
    void              *priv;       /* bundle private state */
    pan_size_t         dependency_count;
    char               dependencies[PAN_BUNDLE_MAX_DEPS][PAN_BUNDLE_ID_MAX];
    int                loaded;
};

typedef struct pan_bundle_registry {
    pan_bundle_t bundles[PAN_BUNDLE_MAX];
    pan_size_t   count;
} pan_bundle_registry_t;

PAN_BEGIN_DECLS

const char        *pan_bundle_kind_name(pan_bundle_kind_t kind);
pan_bundle_kind_t  pan_bundle_kind_from_string(const char *name);

/*
 * Parse `manifest` (json bytes) as the manifest of the bundle in `dir`.
 * `out` is fully overwritten. Does not touch the filesystem: callers read the
 * manifest with their own VFS and hand the bytes over.
 */
pan_status_t pan_bundle_parse(pan_bundle_t *out, const char *dir,
                              const char *manifest, pan_size_t len,
                              pj_allocator_t alloc, const pan_bundle_ops_t *ops);

void         pan_bundle_registry_init(pan_bundle_registry_t *registry);
pan_status_t pan_bundle_registry_add(pan_bundle_registry_t *registry,
                                     const pan_bundle_t *bundle);
pan_bundle_t *pan_bundle_registry_find(pan_bundle_registry_t *registry,
                                       const char *identifier);

/*
 * Topological start order (dependencies first), deterministic for equal
 * candidates. Returns PAN_ENOENT for an unresolvable dependency and
 * PAN_ECYCLE for a cycle.
 */
pan_status_t pan_bundle_registry_order(const pan_bundle_registry_t *registry,
                                       pan_size_t *order, pan_size_t *count);

pan_status_t pan_bundle_start_all(pan_bundle_registry_t *registry,
                                  pan_size_t *started);
void         pan_bundle_stop_all(pan_bundle_registry_t *registry);

PAN_END_DECLS

#endif /* PANU_KERNEL_BUNDLE_H */
