/*
 * Bundle registry.
 *
 * A bundle manifest is plist-json:
 *
 *   {
 *     "PANU": {
 *       "Schema": 1,
 *       "Identifier": "org.panu.driver.console",
 *       "Version": "1.0.0",
 *       "BundleKind": "driver",
 *       "ABI": 1,
 *       "Entry": "pan_console_start",
 *       "ProviderClass": "PANConsoleDevice",
 *       "DependsOn": ["org.panu.service.log"]
 *     }
 *   }
 *
 * Top-level keys are accepted too, for hand-written test manifests.
 */
#include <pankernel/bundle.h>
#include <pankernel/driverkit.h>
#include <pankernel/plistjson.h>
#include <libkern/pan_support.h>

namespace {

const char *const kManifestRootKey = "PANU";

bool copy_field(char *dst, pan_size_t cap, const char *src)
{
    pan_size_t len = pan_strlen(src);

    if (len == 0 || len >= cap) {
        return false;
    }
    pan_memcpy(dst, src, len + 1);
    return true;
}

const pj_value_t *manifest_root(const pj_doc_t *doc)
{
    const pj_value_t *root = pj_root(doc);
    const pj_value_t *wrapped;

    if (root == NULL) {
        return NULL;
    }
    wrapped = pj_object_get(root, kManifestRootKey);
    return (wrapped != NULL && wrapped->type == PJ_OBJECT) ? wrapped : root;
}

pan_size_t registry_index(const pan_bundle_registry_t *registry,
                          const char *identifier)
{
    pan_size_t i;

    for (i = 0; i < registry->count; i++) {
        if (pan_strcmp(registry->bundles[i].identifier, identifier) == 0) {
            return i;
        }
    }
    return PAN_BUNDLE_MAX;
}

} // namespace

extern "C" const char *pan_bundle_kind_name(pan_bundle_kind_t kind)
{
    switch (kind) {
    case PAN_BUNDLE_KIND_DRIVER:     return "driver";
    case PAN_BUNDLE_KIND_SERVICE:    return "service";
    case PAN_BUNDLE_KIND_FILESYSTEM: return "filesystem";
    case PAN_BUNDLE_KIND_SCHEDULER:  return "scheduler";
    default:                         return "unknown";
    }
}

extern "C" pan_bundle_kind_t pan_bundle_kind_from_string(const char *name)
{
    if (name == NULL) {
        return PAN_BUNDLE_KIND_UNKNOWN;
    }
    if (pan_strcmp(name, "driver") == 0 || pan_strcmp(name, "kext") == 0) {
        return PAN_BUNDLE_KIND_DRIVER;
    }
    if (pan_strcmp(name, "service") == 0) {
        return PAN_BUNDLE_KIND_SERVICE;
    }
    if (pan_strcmp(name, "filesystem") == 0) {
        return PAN_BUNDLE_KIND_FILESYSTEM;
    }
    if (pan_strcmp(name, "scheduler") == 0) {
        return PAN_BUNDLE_KIND_SCHEDULER;
    }
    return PAN_BUNDLE_KIND_UNKNOWN;
}

extern "C" pan_status_t pan_bundle_parse(pan_bundle_t *out, const char *dir,
                                         const char *manifest, pan_size_t len,
                                         pj_allocator_t alloc,
                                         const pan_bundle_ops_t *ops)
{
    pj_doc_t          doc;
    const pj_value_t *root;
    const pj_value_t *node;
    const pj_value_t *dependencies;
    pan_status_t      status = PAN_OK;
    double            abi;
    pan_size_t        i;

    if (out == NULL || manifest == NULL || len == 0) {
        return PAN_EINVAL;
    }

    pan_memset(out, 0, sizeof(*out));
    out->abi = PAN_BUNDLE_ABI;
    out->ops = ops;

    if (dir != NULL) {
        if (pan_strlcpy(out->path, dir, PAN_BUNDLE_PATH_MAX) >= PAN_BUNDLE_PATH_MAX) {
            return PAN_EINVAL;
        }
    }

    status = pj_parse(&doc, alloc, manifest, len);
    if (status != PAN_OK) {
        return status;
    }

    root = manifest_root(&doc);
    if (root == NULL || root->type != PJ_OBJECT) {
        pj_free(&doc);
        return PAN_EFORMAT;
    }

    node = pj_object_get(root, "Schema");
    if (node != NULL && pj_get_number(node, 1.0) != 1.0) {
        pj_free(&doc);
        return PAN_EFORMAT;
    }

    node = pj_object_get(root, "Identifier");
    if (!copy_field(out->identifier, PAN_BUNDLE_ID_MAX, pj_get_string(node, ""))) {
        pj_free(&doc);
        return PAN_EINVAL;
    }

    node = pj_object_get(root, "Version");
    if (node != NULL &&
        !copy_field(out->version, PAN_BUNDLE_VERSION_MAX, pj_get_string(node, ""))) {
        pj_free(&doc);
        return PAN_EINVAL;
    }
    if (out->version[0] == '\0') {
        pan_strlcpy(out->version, "0.0.0", PAN_BUNDLE_VERSION_MAX);
    }

    node = pj_object_get(root, "BundleKind");
    out->kind = pan_bundle_kind_from_string(pj_get_string(node, NULL));
    if (out->kind == PAN_BUNDLE_KIND_UNKNOWN) {
        pj_free(&doc);
        return PAN_EINVAL;
    }

    abi = pj_get_number(pj_object_get(root, "ABI"), (double)PAN_BUNDLE_ABI);
    if (abi != (double)PAN_BUNDLE_ABI) {
        pj_free(&doc);
        return PAN_EABI;
    }
    out->abi = (pan_u32)abi;

    node = pj_object_get(root, "Entry");
    if (node != NULL && !copy_field(out->entry, PAN_BUNDLE_ENTRY_MAX,
                                    pj_get_string(node, ""))) {
        pj_free(&doc);
        return PAN_EINVAL;
    }

    node = pj_object_get(root, "ProviderClass");
    if (node != NULL) {
        const char *provider = pj_get_string(node, "");
        if (pan_strlen(provider) >= PAN_BUNDLE_CLASS_MAX) {
            pj_free(&doc);
            return PAN_EINVAL;
        }
        pan_strlcpy(out->provider_class, provider, PAN_BUNDLE_CLASS_MAX);
    }

    dependencies = pj_object_get(root, "DependsOn");
    if (dependencies != NULL) {
        if (dependencies->type != PJ_ARRAY) {
            pj_free(&doc);
            return PAN_EFORMAT;
        }
        if (dependencies->count > PAN_BUNDLE_MAX_DEPS) {
            pj_free(&doc);
            return PAN_ENOSPC;
        }
        for (i = 0; i < dependencies->count; i++) {
            const char *dependency =
                pj_get_string(pj_array_at(dependencies, i), NULL);
            char *slot = out->dependencies[out->dependency_count];

            if (!copy_field(slot, PAN_BUNDLE_ID_MAX, dependency)) {
                pj_free(&doc);
                return PAN_EINVAL;
            }
            out->dependency_count++;
        }
    }

    out->flags = (pan_u32)pj_get_number(pj_object_get(root, "Flags"), 0.0);

    pj_free(&doc);
    return PAN_OK;
}

extern "C" void pan_bundle_registry_init(pan_bundle_registry_t *registry)
{
    if (registry != NULL) {
        pan_memset(registry, 0, sizeof(*registry));
    }
}

extern "C" pan_status_t pan_bundle_registry_add(pan_bundle_registry_t *registry,
                                                const pan_bundle_t *bundle)
{
    if (registry == NULL || bundle == NULL || bundle->identifier[0] == '\0') {
        return PAN_EINVAL;
    }
    if (registry->count >= PAN_BUNDLE_MAX) {
        return PAN_ENOSPC;
    }
    if (registry_index(registry, bundle->identifier) != PAN_BUNDLE_MAX) {
        return PAN_EEXIST;
    }
    registry->bundles[registry->count] = *bundle;
    registry->count++;
    return PAN_OK;
}

extern "C" pan_bundle_t *pan_bundle_registry_find(pan_bundle_registry_t *registry,
                                                  const char *identifier)
{
    pan_size_t index;

    if (registry == NULL || identifier == NULL) {
        return NULL;
    }
    index = registry_index(registry, identifier);
    return (index == PAN_BUNDLE_MAX) ? NULL : &registry->bundles[index];
}

extern "C" pan_status_t pan_bundle_registry_order(
    const pan_bundle_registry_t *registry, pan_size_t *order, pan_size_t *count)
{
    unsigned char emitted[PAN_BUNDLE_MAX];
    pan_size_t    total;
    pan_size_t    emitted_count = 0;
    pan_size_t    i;

    if (registry == NULL || order == NULL || count == NULL) {
        return PAN_EINVAL;
    }

    total = registry->count;
    if (total > PAN_BUNDLE_MAX) {
        return PAN_ENOSPC;
    }
    pan_memset(emitted, 0, sizeof(emitted));

    for (i = 0; i < total; i++) {
        pan_size_t d;

        for (d = 0; d < registry->bundles[i].dependency_count; d++) {
            if (registry_index(registry,
                              registry->bundles[i].dependencies[d]) == PAN_BUNDLE_MAX) {
                return PAN_ENOENT;
            }
        }
    }

    while (emitted_count < total) {
        pan_size_t pick = PAN_BUNDLE_MAX;

        for (i = 0; i < total && pick == PAN_BUNDLE_MAX; i++) {
            pan_size_t d;
            bool       ready = true;

            if (emitted[i] != 0) {
                continue;
            }
            for (d = 0; d < registry->bundles[i].dependency_count; d++) {
                pan_size_t dep_index =
                    registry_index(registry, registry->bundles[i].dependencies[d]);
                if (dep_index != PAN_BUNDLE_MAX && emitted[dep_index] == 0) {
                    ready = false;
                    break;
                }
            }
            if (ready) {
                pick = i;
            }
        }

        if (pick == PAN_BUNDLE_MAX) {
            return PAN_ECYCLE;
        }
        order[emitted_count++] = pick;
        emitted[pick] = 1;
    }

    *count = emitted_count;
    return PAN_OK;
}

extern "C" pan_status_t pan_bundle_start_all(pan_bundle_registry_t *registry,
                                             pan_size_t *started)
{
    pan_size_t   order[PAN_BUNDLE_MAX];
    pan_size_t   count = 0;
    pan_size_t   i;
    pan_status_t status;

    if (started != NULL) {
        *started = 0;
    }
    if (registry == NULL || registry->count == 0) {
        return PAN_OK;
    }

    status = pan_bundle_registry_order(registry, order, &count);
    if (status != PAN_OK) {
        return status;
    }

    for (i = 0; i < count; i++) {
        pan_bundle_t *bundle = &registry->bundles[order[i]];

        if (bundle->loaded) {
            continue;
        }
        if (bundle->ops != NULL && bundle->ops->probe != NULL) {
            status = bundle->ops->probe(bundle);
            if (status != PAN_OK) {
                pan_log("bundle: %s probe failed: %s\n", bundle->identifier,
                        pan_status_string(status));
                return status;
            }
        }
        if (bundle->ops != NULL && bundle->ops->start != NULL) {
            status = bundle->ops->start(bundle);
            if (status != PAN_OK) {
                pan_log("bundle: %s start failed: %s\n", bundle->identifier,
                        pan_status_string(status));
                return status;
            }
        }
        bundle->loaded = 1;
        if (started != NULL) {
            (*started)++;
        }
        pan_log("bundle: started %s (%s %s)\n", bundle->identifier,
                pan_bundle_kind_name(bundle->kind), bundle->version);
    }

    return PAN_OK;
}

extern "C" void pan_bundle_stop_all(pan_bundle_registry_t *registry)
{
    pan_size_t i;

    if (registry == NULL) {
        return;
    }
    for (i = registry->count; i > 0; i--) {
        pan_bundle_t *bundle = &registry->bundles[i - 1];

        if (!bundle->loaded) {
            continue;
        }
        if (bundle->ops != NULL && bundle->ops->stop != NULL) {
            bundle->ops->stop(bundle);
        }
        bundle->loaded = 0;
    }
}

extern "C" int pan_bundle_matches(const pan_bundle_t *bundle,
                                  const char *provider_class)
{
    if (bundle == NULL || provider_class == NULL) {
        return 0;
    }
    if (bundle->provider_class[0] == '\0') {
        return 0;
    }
    return pan_strcmp(bundle->provider_class, provider_class) == 0;
}

extern "C" pan_size_t pan_driverkit_probe(pan_bundle_registry_t *registry,
                                          const char *provider_class,
                                          pan_bundle_t **matched,
                                          pan_size_t max)
{
    pan_size_t found = 0;
    pan_size_t i;

    if (registry == NULL || provider_class == NULL || matched == NULL || max == 0) {
        return 0;
    }

    for (i = 0; i < registry->count && found < max; i++) {
        pan_bundle_t *bundle = &registry->bundles[i];

        if (bundle->kind != PAN_BUNDLE_KIND_DRIVER) {
            continue;
        }
        if (pan_bundle_matches(bundle, provider_class)) {
            matched[found++] = bundle;
        }
    }
    return found;
}
