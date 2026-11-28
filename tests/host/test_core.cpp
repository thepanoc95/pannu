/*
 * Host-side tests for the arch-independent PANU core.
 *
 * These compile and run with gcc/g++ on the host, which is what makes the
 * kernel core testable without a wasm32 toolchain.
 */
#include <pankernel/arch.h>
#include <pankernel/boot.h>
#include <pankernel/bundle.h>
#include <pankernel/driverkit.h>
#include <pankernel/interrupts.h>
#include <pankernel/plistjson.h>
#include <libkern/pan_support.h>

#include "wasm32.h"

#include <cstdio>
#include <cstring>

static int g_failures = 0;

#define CHECK(cond)                                                          \
    do {                                                                     \
        if (!(cond)) {                                                       \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);      \
            g_failures++;                                                    \
        }                                                                    \
    } while (0)

#define CHECK_STATUS(expr, want)                                             \
    do {                                                                     \
        pan_status_t status_ = (expr);                                       \
        if (status_ != (want)) {                                             \
            std::printf("FAIL %s:%d: %s = %d, want %d\n", __FILE__, __LINE__, \
                        #expr, (int)status_, (int)(want));                   \
            g_failures++;                                                    \
        }                                                                    \
    } while (0)

static const char *kLogManifest = R"manifest({
  "PANU": {
    "Schema": 1,
    "Identifier": "org.panu.service.log",
    "Version": "1.2.3",
    "BundleKind": "service",
    "ABI": 1,
    "Entry": "pan_log_start"
  }
})manifest";

static const char *kDriverManifest = R"manifest({
  "PANU": {
    "Schema": 1,
    "Identifier": "org.panu.driver.console",
    "Version": "0.1.0",
    "BundleKind": "driver",
    "ABI": 1,
    "Entry": "pan_console_start",
    "ProviderClass": "PANConsoleDevice",
    "DependsOn": ["org.panu.service.log"]
  }
})manifest";

static pan_status_t make_bundle(pan_bundle_t *bundle, const char *dir,
                                const char *manifest)
{
    return pan_bundle_parse(bundle, dir, manifest, pan_strlen(manifest),
                            pj_allocator_default(), nullptr);
}

static void test_json_document(void)
{
    const char *text =
        "{\"name\":\"pankernel\",\"abi\":1,\"big\":true,"
        "\"tags\":[\"mach\",\"wasm\"],\"nested\":{\"depth\":2},"
        "\"escaped\":\"line\\nbreak\",\"unicode\":\"\\u00e9\\u4e16\"}";
    pj_doc_t          doc;
    const pj_value_t *root;
    const pj_value_t *nested;
    const pj_value_t *tags;

    CHECK_STATUS(pj_parse(&doc, pj_allocator_default(), text, pan_strlen(text)),
                 PAN_OK);
    root = pj_root(&doc);
    CHECK(root != nullptr);
    CHECK(root->type == PJ_OBJECT);
    CHECK(root->count == 7);
    CHECK(std::strcmp(pj_get_string(pj_object_get(root, "name"), ""),
                      "pankernel") == 0);
    CHECK(pj_get_number(pj_object_get(root, "abi"), -1.0) == 1.0);
    CHECK(pj_get_bool(pj_object_get(root, "big"), 0) == 1);
    CHECK(pj_get_bool(pj_object_get(root, "missing"), 0) == 0);

    tags = pj_object_get(root, "tags");
    CHECK(tags != nullptr && tags->type == PJ_ARRAY);
    CHECK(pj_count(tags) == 2);
    CHECK(std::strcmp(pj_get_string(pj_array_at(tags, 1), ""), "wasm") == 0);
    CHECK(pj_array_at(tags, 2) == nullptr);

    nested = pj_object_get(root, "nested");
    CHECK(pj_get_number(pj_object_get(nested, "depth"), 0) == 2.0);

    CHECK(std::strcmp(pj_get_string(pj_object_get(root, "escaped"), ""),
                      "line\nbreak") == 0);
    CHECK(std::memcmp(pj_get_string(pj_object_get(root, "unicode"), ""),
                      "\xC3\xA9\xE4\xB8\x96", 5) == 0);

    CHECK(std::strcmp(pj_type_name(PJ_OBJECT), "object") == 0);
    pj_free(&doc);
    CHECK(pj_root(&doc) == nullptr);
}

static void test_json_errors(void)
{
    pj_doc_t bad;

    CHECK_STATUS(pj_parse(&bad, pj_allocator_default(), "{\"a\":}", 6), PAN_EINVAL);
    CHECK(bad.error != nullptr);
    CHECK(bad.error_offset > 0);
    pj_free(&bad);

    CHECK_STATUS(pj_parse(&bad, pj_allocator_default(), "{} trailing", 11),
                 PAN_EINVAL);
    pj_free(&bad);

    CHECK_STATUS(pj_parse(&bad, pj_allocator_default(), "", 0), PAN_EINVAL);

    CHECK_STATUS(pj_parse(&bad, pj_allocator_default(), "\"unterminated", 13),
                 PAN_EINVAL);
    pj_free(&bad);
}

static void test_bundle_manifest(void)
{
    pan_bundle_t bundle;

    CHECK_STATUS(make_bundle(&bundle, "bundles/log.bundle", kLogManifest), PAN_OK);
    CHECK(std::strcmp(bundle.identifier, "org.panu.service.log") == 0);
    CHECK(std::strcmp(bundle.version, "1.2.3") == 0);
    CHECK(bundle.kind == PAN_BUNDLE_KIND_SERVICE);
    CHECK(bundle.abi == PAN_BUNDLE_ABI);
    CHECK(bundle.dependency_count == 0);
    CHECK(std::strcmp(bundle.path, "bundles/log.bundle") == 0);

    CHECK_STATUS(make_bundle(&bundle, "bundles/console.bundle", kDriverManifest),
                 PAN_OK);
    CHECK(bundle.kind == PAN_BUNDLE_KIND_DRIVER);
    CHECK(std::strcmp(bundle.provider_class, "PANConsoleDevice") == 0);
    CHECK(bundle.dependency_count == 1);
    CHECK(std::strcmp(bundle.dependencies[0], "org.panu.service.log") == 0);
    CHECK(pan_bundle_matches(&bundle, "PANConsoleDevice") == 1);
    CHECK(pan_bundle_matches(&bundle, "PANOtherDevice") == 0);

    CHECK_STATUS(make_bundle(&bundle, "bad.bundle",
                             "{\"PANU\":{\"Identifier\":\"x.y\","
                             "\"BundleKind\":\"service\",\"ABI\":2}}"),
                 PAN_EABI);

    CHECK_STATUS(make_bundle(&bundle, "bad.bundle",
                             "{\"PANU\":{\"BundleKind\":\"service\",\"ABI\":1}}"),
                 PAN_EINVAL);

    CHECK_STATUS(make_bundle(&bundle, "bad.bundle",
                             "{\"PANU\":{\"Identifier\":\"x.y\","
                             "\"BundleKind\":\"router\",\"ABI\":1}}"),
                 PAN_EINVAL);

    CHECK_STATUS(make_bundle(&bundle, "bad.bundle", "not json at all"), PAN_EINVAL);
}

static void test_registry_order(void)
{
    pan_bundle_registry_t registry;
    pan_bundle_t          driver;
    pan_bundle_t          service;
    pan_size_t            order[PAN_BUNDLE_MAX];
    pan_size_t            count = 0;
    pan_bundle_t         *found;

    pan_bundle_registry_init(&registry);
    CHECK_STATUS(make_bundle(&driver, "bundles/console.bundle", kDriverManifest),
                 PAN_OK);
    CHECK_STATUS(make_bundle(&service, "bundles/log.bundle", kLogManifest), PAN_OK);

    /* Add the dependent first to prove the order is computed, not insertion. */
    CHECK_STATUS(pan_bundle_registry_add(&registry, &driver), PAN_OK);
    CHECK_STATUS(pan_bundle_registry_add(&registry, &service), PAN_OK);
    CHECK_STATUS(pan_bundle_registry_add(&registry, &service), PAN_EEXIST);

    found = pan_bundle_registry_find(&registry, "org.panu.service.log");
    CHECK(found != nullptr);
    CHECK(pan_bundle_registry_find(&registry, "org.panu.missing") == nullptr);

    CHECK_STATUS(pan_bundle_registry_order(&registry, order, &count), PAN_OK);
    CHECK(count == 2);
    CHECK(order[0] == 1);
    CHECK(order[1] == 0);

    pan_size_t started = 0;
    CHECK_STATUS(pan_bundle_start_all(&registry, &started), PAN_OK);
    CHECK(started == 2);
    CHECK(registry.bundles[0].loaded == 1);
    CHECK(registry.bundles[1].loaded == 1);

    pan_bundle_stop_all(&registry);
    CHECK(registry.bundles[0].loaded == 0);
}

static void test_order_errors(void)
{
    pan_bundle_registry_t registry;
    pan_bundle_t          bundle;
    pan_size_t            order[PAN_BUNDLE_MAX];
    pan_size_t            count = 0;

    pan_bundle_registry_init(&registry);
    CHECK_STATUS(make_bundle(&bundle, "bundles/console.bundle", kDriverManifest),
                 PAN_OK);
    CHECK_STATUS(pan_bundle_registry_add(&registry, &bundle), PAN_OK);
    CHECK_STATUS(pan_bundle_registry_order(&registry, order, &count), PAN_ENOENT);

    pan_bundle_registry_init(&registry);
    CHECK_STATUS(make_bundle(&bundle, "a.bundle",
                             "{\"PANU\":{\"Identifier\":\"a\","
                             "\"BundleKind\":\"service\",\"ABI\":1,"
                             "\"DependsOn\":[\"b\"]}}"),
                 PAN_OK);
    CHECK_STATUS(pan_bundle_registry_add(&registry, &bundle), PAN_OK);
    CHECK_STATUS(make_bundle(&bundle, "b.bundle",
                             "{\"PANU\":{\"Identifier\":\"b\","
                             "\"BundleKind\":\"service\",\"ABI\":1,"
                             "\"DependsOn\":[\"a\"]}}"),
                 PAN_OK);
    CHECK_STATUS(pan_bundle_registry_add(&registry, &bundle), PAN_OK);
    CHECK_STATUS(pan_bundle_registry_order(&registry, order, &count), PAN_ECYCLE);
}

static void test_driverkit(void)
{
    pan_bundle_registry_t registry;
    pan_bundle_t          driver;
    pan_bundle_t          service;
    pan_bundle_t         *matched[PAN_DRIVERKIT_MAX_MATCHES];

    pan_bundle_registry_init(&registry);
    CHECK_STATUS(make_bundle(&service, "bundles/log.bundle", kLogManifest), PAN_OK);
    CHECK_STATUS(make_bundle(&driver, "bundles/console.bundle", kDriverManifest),
                 PAN_OK);
    CHECK_STATUS(pan_bundle_registry_add(&registry, &service), PAN_OK);
    CHECK_STATUS(pan_bundle_registry_add(&registry, &driver), PAN_OK);

    CHECK(pan_driverkit_probe(&registry, "PANConsoleDevice", matched,
                              PAN_DRIVERKIT_MAX_MATCHES) == 1);
    CHECK(pan_driverkit_probe(&registry, "PANStorageDevice", matched,
                              PAN_DRIVERKIT_MAX_MATCHES) == 0);
}

static pan_u32 g_timer_ticks = 0;

static void on_timer(pan_u32 vector, void *ctx)
{
    PAN_UNUSED(vector);
    PAN_UNUSED(ctx);
    g_timer_ticks++;
}

static void test_interrupts(void)
{
    pan_intr_reset();
    CHECK(pan_intr_dispatch_count() == 0);

    CHECK_STATUS(pan_intr_register(PAN_INTR_VECTOR_TIMER, on_timer, nullptr), PAN_OK);
    CHECK_STATUS(pan_intr_raise(PAN_INTR_VECTOR_TIMER), PAN_OK);
    CHECK(g_timer_ticks == 1);
    CHECK(pan_intr_dispatch_count() == 1);

    CHECK_STATUS(pan_intr_unregister(PAN_INTR_VECTOR_TIMER), PAN_OK);
    CHECK_STATUS(pan_intr_raise(PAN_INTR_VECTOR_TIMER), PAN_ENOENT);
    CHECK(pan_intr_pending(PAN_INTR_VECTOR_TIMER) == 1);

    CHECK_STATUS(pan_intr_register(PAN_INTR_VECTOR_TIMER, on_timer, nullptr), PAN_OK);
    CHECK_STATUS(pan_intr_pump(), PAN_OK);
    CHECK(g_timer_ticks == 2);

    CHECK_STATUS(pan_intr_raise(PAN_INTR_VECTORS), PAN_EINVAL);
    CHECK_STATUS(pan_intr_register(0, nullptr, nullptr), PAN_EINVAL);
}

static void test_boot(void)
{
    pan_boot_context_t    context;
    pan_bundle_registry_t registry;
    pan_bundle_t          driver;
    pan_bundle_t          service;

    pan_memset(&context, 0, sizeof(context));
    pan_bundle_registry_init(&registry);
    CHECK_STATUS(make_bundle(&service, "bundles/log.bundle", kLogManifest), PAN_OK);
    CHECK_STATUS(make_bundle(&driver, "bundles/console.bundle", kDriverManifest),
                 PAN_OK);
    CHECK_STATUS(pan_bundle_registry_add(&registry, &driver), PAN_OK);
    CHECK_STATUS(pan_bundle_registry_add(&registry, &service), PAN_OK);
    context.registry = &registry;

    CHECK_STATUS(pan_kernel_boot(&context), PAN_OK);
    CHECK(context.arch_name != nullptr);
    CHECK(std::strcmp(context.arch_name, "wasm32") == 0);
    CHECK(context.bits == 32);
    CHECK(context.little_endian == 1);
    CHECK(context.stage_mask == (1u << PAN_BOOT_STAGE_COUNT) - 1u);
    CHECK(registry.bundles[0].loaded == 1);
    CHECK(registry.bundles[1].loaded == 1);
    CHECK(std::strcmp(pan_boot_stage_name(PAN_BOOT_BUNDLES), "bundles") == 0);
}

static void test_arch(void)
{
    pan_mem_layout_t layout;
    pan_addr_t       first;

    CHECK_STATUS(pan_arch_memory_layout(&layout), PAN_OK);
    CHECK(layout.page_size == 65536u);
    CHECK(layout.stack_top > layout.stack_bottom);
    CHECK(layout.heap_limit > layout.heap_bottom);

    CHECK(pan_wasm32_segment_count() == 3);
    CHECK_STATUS(pan_wasm32_segment(0, nullptr, nullptr, nullptr, nullptr), PAN_OK);
    CHECK(pan_wasm32_segment(3, nullptr, nullptr, nullptr, nullptr) == PAN_EINVAL);

    pan_arch_alloc_reset();
    first = (pan_addr_t)pan_arch_alloc(16, 32);
    CHECK(first != 0);
    CHECK((first % 32u) == 0);
    CHECK(pan_arch_alloc_used() >= 16);
    pan_arch_alloc_reset();
    CHECK(pan_arch_alloc_used() == 0);
}

int main(void)
{
    test_json_document();
    test_json_errors();
    test_bundle_manifest();
    test_registry_order();
    test_order_errors();
    test_driverkit();
    test_interrupts();
    test_boot();
    test_arch();

    if (g_failures != 0) {
        std::printf("%d check(s) failed\n", g_failures);
        return 1;
    }
    std::printf("all PANU core checks passed\n");
    return 0;
}
