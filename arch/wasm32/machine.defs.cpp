/*
 * wasm32 machine definitions: linear memory segments.
 *
 * Wasm has no page tables, so "segments" here are the linker-visible regions
 * of the single linear memory. They are published through the PANU arch API
 * so the bundle loader and heap can reason about where they may write.
 */
#include "wasm32.h"

#include <pankernel/arch.h>

namespace {

struct Segment {
    const char *name;
    pan_addr_t  base;
    pan_addr_t  size;
    const char *perms;
};

const Segment kSegments[] = {
    { "__data", PAN_WASM32_DATA_BASE,
      PAN_WASM32_STACK_TOP - PAN_WASM32_DATA_BASE, "rw-" },
    { "__stack", PAN_WASM32_STACK_TOP - PAN_WASM32_STACK_SIZE,
      PAN_WASM32_STACK_SIZE, "rw-" },
    { "__heap", PAN_WASM32_HEAP_BOTTOM,
      PAN_WASM32_HEAP_LIMIT - PAN_WASM32_HEAP_BOTTOM, "rw-" },
};

const pan_size_t kSegmentCount =
    (pan_size_t)(sizeof(kSegments) / sizeof(kSegments[0]));

} // namespace

extern "C" int pan_wasm32_segment_count(void)
{
    return (int)kSegmentCount;
}

extern "C" int pan_wasm32_segment(int index, const char **name,
                                  pan_addr_t *base, pan_addr_t *size,
                                  const char **perms)
{
    if (index < 0 || (pan_size_t)index >= kSegmentCount) {
        return (int)PAN_EINVAL;
    }
    if (name != nullptr) {
        *name = kSegments[index].name;
    }
    if (base != nullptr) {
        *base = kSegments[index].base;
    }
    if (size != nullptr) {
        *size = kSegments[index].size;
    }
    if (perms != nullptr) {
        *perms = kSegments[index].perms;
    }
    return (int)PAN_OK;
}

extern "C" pan_status_t pan_wasm32_layout(pan_mem_layout_t *out)
{
    if (out == nullptr) {
        return PAN_EINVAL;
    }
    out->data_base = PAN_WASM32_DATA_BASE;
    out->stack_bottom = PAN_WASM32_STACK_TOP - PAN_WASM32_STACK_SIZE;
    out->stack_top = PAN_WASM32_STACK_TOP;
    out->heap_bottom = PAN_WASM32_HEAP_BOTTOM;
    out->heap_limit = PAN_WASM32_HEAP_LIMIT;
    out->page_size = PAN_WASM32_PAGE_SIZE;
    return PAN_OK;
}
