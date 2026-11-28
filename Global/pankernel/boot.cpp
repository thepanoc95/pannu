/*
 * Kernel boot pipeline.
 *
 * Reverse-monolithic boot: the kernel image already contains every core
 * component, so boot is a fixed stage walk rather than a server spawn race.
 * Bundles are started in dependency order between LIBKERN and DRIVERKIT.
 */
#include <pankernel/arch.h>
#include <pankernel/boot.h>
#include <pankernel/driverkit.h>
#include <libkern/pan_support.h>

namespace {

pan_bundle_registry_t g_boot_registry;

const char *const kStageNames[PAN_BOOT_STAGE_COUNT] = {
    "early",
    "arch",
    "mach_compat",
    "libkern",
    "bundles",
    "driverkit",
    "services",
    "handoff",
};

pan_status_t stage_early(pan_boot_context_t *ctx)
{
    if (ctx->registry == NULL) {
        pan_bundle_registry_init(&g_boot_registry);
        ctx->registry = &g_boot_registry;
    }
    if (ctx->arch_name == NULL) {
        ctx->arch_name = "unknown";
    }
    return PAN_OK;
}

pan_status_t stage_bundles(pan_boot_context_t *ctx)
{
    pan_bundle_registry_t *registry = ctx->registry;
    pan_size_t             started = 0;
    pan_status_t           status;

    if (registry == NULL || registry->count == 0) {
        pan_log("bundles: no bundles staged, core is running bare\n");
        return PAN_OK;
    }

    status = pan_bundle_start_all(registry, &started);
    if (status != PAN_OK) {
        return status;
    }
    pan_log("bundles: %u of %u started\n", (unsigned)started,
            (unsigned)registry->count);
    return PAN_OK;
}

pan_status_t stage_driverkit(pan_boot_context_t *ctx)
{
    pan_bundle_registry_t *registry = ctx->registry;
    pan_bundle_t          *matched[PAN_DRIVERKIT_MAX_MATCHES];
    pan_size_t             drivers = 0;
    pan_size_t             count;
    pan_size_t             i;

    if (registry == NULL) {
        return PAN_OK;
    }

    count = pan_driverkit_probe(registry, "PANConsoleDevice", matched,
                                PAN_DRIVERKIT_MAX_MATCHES);
    for (i = 0; i < registry->count; i++) {
        if (registry->bundles[i].kind == PAN_BUNDLE_KIND_DRIVER) {
            drivers++;
        }
    }

    pan_log("driverkit: %u driver bundle(s), %u matched PANConsoleDevice\n",
            (unsigned)drivers, (unsigned)count);
    return PAN_OK;
}

} // namespace

extern "C" const char *pan_boot_stage_name(pan_boot_stage_t stage)
{
    if ((unsigned)stage >= (unsigned)PAN_BOOT_STAGE_COUNT) {
        return "?";
    }
    return kStageNames[stage];
}

extern "C" pan_status_t pan_boot_stage_run(pan_boot_context_t *ctx,
                                           pan_boot_stage_t stage)
{
    if (ctx == NULL) {
        return PAN_EINVAL;
    }

    switch (stage) {
    case PAN_BOOT_EARLY:
        return stage_early(ctx);
    case PAN_BOOT_ARCH:
        return pan_arch_init(ctx);
    case PAN_BOOT_MACH_COMPAT:
        /* Mach trap and port namespace compatibility is mach_compat/. */
        pan_log("mach_compat: trap namespace registered\n");
        return PAN_OK;
    case PAN_BOOT_LIBKERN:
        pan_log("libkern: bootstrap primitives online\n");
        return PAN_OK;
    case PAN_BOOT_BUNDLES:
        return stage_bundles(ctx);
    case PAN_BOOT_DRIVERKIT:
        return stage_driverkit(ctx);
    case PAN_BOOT_SERVICES:
        pan_log("services: publishing kernel service table\n");
        return PAN_OK;
    case PAN_BOOT_HANDOFF:
        pan_log("handoff: kernel boot complete, %s endian, %u-bit\n",
                ctx->little_endian ? "little" : "big", (unsigned)ctx->bits);
        return PAN_OK;
    default:
        return PAN_EINVAL;
    }
}

extern "C" pan_status_t pan_kernel_boot(pan_boot_context_t *ctx)
{
    int index;

    if (ctx == NULL) {
        return PAN_EINVAL;
    }

    for (index = (int)PAN_BOOT_EARLY; index < (int)PAN_BOOT_STAGE_COUNT; index++) {
        pan_boot_stage_t stage = (pan_boot_stage_t)index;
        pan_status_t status = pan_boot_stage_run(ctx, stage);

        if (status != PAN_OK) {
            pan_log("boot: stage %s failed: %s\n", pan_boot_stage_name(stage),
                    pan_status_string(status));
            return status;
        }
        ctx->stage_mask |= (pan_u32)(1u << (pan_u32)stage);
    }

    return PAN_OK;
}
