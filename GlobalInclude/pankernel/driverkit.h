#ifndef PANU_KERNEL_DRIVERKIT_H
#define PANU_KERNEL_DRIVERKIT_H

/*
 * DriverKit (adapted from IOKit) provider matching.
 *
 * A driver bundle declares "ProviderClass" in its manifest instead of
 * inheriting from IOService in the kernel binary; matching is a registry walk,
 * which keeps drivers out of the prelinked core.
 */
#include <pankernel/bundle.h>

#define PAN_DRIVERKIT_MAX_MATCHES 16

PAN_BEGIN_DECLS

int pan_bundle_matches(const pan_bundle_t *bundle, const char *provider_class);

/* Fills `matched` (newest registry entry first) and returns the count. */
pan_size_t pan_driverkit_probe(pan_bundle_registry_t *registry,
                               const char *provider_class,
                               pan_bundle_t **matched, pan_size_t max);

PAN_END_DECLS

#endif /* PANU_KERNEL_DRIVERKIT_H */
