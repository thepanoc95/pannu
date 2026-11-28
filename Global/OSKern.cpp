/*
 * PANU kernel entry.
 *
 * The arch trampoline (Wa for wasm32, or the host test harness) calls
 * pan_kernel_main(). Everything after that is the shared, arch-independent
 * boot pipeline in Global/pankernel/boot.cpp.
 */
extern "C" {
#include <pankernel/boot.h>
#include <pankernel/bundle.h>
#include <pankernel/version.h>
#include <libkern/pan_support.h>
}

static pan_bundle_registry_t g_kernel_bundles;

extern "C" int pan_kernel_main(void)
{
    pan_boot_context_t context;
    pan_status_t       status;

    pan_memset(&context, 0, sizeof(context));
    pan_bundle_registry_init(&g_kernel_bundles);
    context.registry = &g_kernel_bundles;
    context.stage_mask = 0;

    pan_log("PANU %s (%s) kernel ABI %d\n", PANU_VERSION_STRING,
            PANU_CODENAME, PANU_KERNEL_ABI);

    status = pan_kernel_boot(&context);
    if (status != PAN_OK) {
        pan_log("PANU: boot failed at stage mask 0x%x: %s\n",
                (unsigned)context.stage_mask, pan_status_string(status));
        return 1;
    }

    pan_log("PANU: up on %s\n",
            context.arch_name != nullptr ? context.arch_name : "unknown");
    return 0;
}
