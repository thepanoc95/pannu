/*
 * wasm32 interrupt emulation.
 *
 * Wasm traps cannot be hooked, so PANU models interrupts as a vector table
 * driven by the host trampoline and the scheduler pump. A raise with no
 * handler is queued and replayed by pan_intr_pump(), which is how drivers
 * registered late still observe early events.
 */
#include <pankernel/interrupts.h>
#include <libkern/pan_support.h>

namespace {

struct Slot {
    pan_intr_handler_t handler;
    void              *ctx;
    pan_u32            pending;
};

Slot   g_slots[PAN_INTR_VECTORS];
pan_u32 g_dispatch_count;
bool   g_ready;

void clear_slots()
{
    pan_memset(g_slots, 0, sizeof(g_slots));
    g_dispatch_count = 0;
    g_ready = true;
}

bool valid_vector(pan_u32 vector)
{
    return vector < PAN_INTR_VECTORS;
}

} // namespace

extern "C" pan_status_t pan_intr_register(pan_u32 vector,
                                          pan_intr_handler_t handler, void *ctx)
{
    if (!g_ready) {
        clear_slots();
    }
    if (!valid_vector(vector) || handler == nullptr) {
        return PAN_EINVAL;
    }
    if (g_slots[vector].handler != nullptr &&
        g_slots[vector].handler != handler) {
        return PAN_EEXIST;
    }
    g_slots[vector].handler = handler;
    g_slots[vector].ctx = ctx;
    return PAN_OK;
}

extern "C" pan_status_t pan_intr_unregister(pan_u32 vector)
{
    if (!valid_vector(vector)) {
        return PAN_EINVAL;
    }
    g_slots[vector].handler = nullptr;
    g_slots[vector].ctx = nullptr;
    g_slots[vector].pending = 0;
    return PAN_OK;
}

extern "C" pan_status_t pan_intr_raise(pan_u32 vector)
{
    Slot *slot;

    if (!g_ready) {
        clear_slots();
    }
    if (!valid_vector(vector)) {
        return PAN_EINVAL;
    }

    slot = &g_slots[vector];
    if (slot->handler == nullptr) {
        if (slot->pending < 0xFFFFFFFFu) {
            slot->pending++;
        }
        return PAN_ENOENT;
    }

    slot->handler(vector, slot->ctx);
    g_dispatch_count++;
    return PAN_OK;
}

extern "C" pan_status_t pan_intr_pump(void)
{
    pan_u32 vector;

    if (!g_ready) {
        clear_slots();
    }

    for (vector = 0; vector < PAN_INTR_VECTORS; vector++) {
        Slot *slot = &g_slots[vector];

        if (slot->handler == nullptr || slot->pending == 0) {
            continue;
        }
        while (slot->pending > 0) {
            slot->pending--;
            slot->handler(vector, slot->ctx);
            g_dispatch_count++;
        }
    }
    return PAN_OK;
}

extern "C" void pan_intr_reset(void)
{
    clear_slots();
}

extern "C" pan_u32 pan_intr_pending(pan_u32 vector)
{
    if (!valid_vector(vector)) {
        return 0;
    }
    return g_slots[vector].pending;
}

extern "C" pan_u32 pan_intr_dispatch_count(void)
{
    return g_dispatch_count;
}
