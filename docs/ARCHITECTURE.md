# PANU Architecture

PANU (Pan Is Not UNIX!) is a Mach-shaped kernel that borrows XNU's component
model without inheriting its runtime complexity. The wasm32 port is the
reference port: the kernel is freestanding, has no MMU, and gets its
"hardware" from the host through a small import surface.

This document is the map. It describes what the tree actually implements today
and where the seams are for the pieces that come from XNU.

---

## 1. Reverse monolithic

A classic microkernel pushes subsystems out into user-space servers and pays
for it in IPC. A classic monolithic kernel keeps everything in one image and
pays for it in coupling: every driver is a rebuild of the kernel.

PANU inverts the *authoring* model while keeping the *artifact* monolithic:

- Every subsystem - core service, driver, filesystem, scheduler - is written
  as a **self-describing bundle**: a `*.bundle` directory with an
  `Info.plist.json` manifest.
- Bundles declare an identifier, an ABI, a kind, an entry point and their
  dependencies. They are composed at build time, not at runtime.
- `panbuild` **flattens** the bundles into a single kernel image. The result is
  one address space, one link, one boot - monolithic where it matters.
- At boot the kernel **replays a registry** of bundles in dependency order,
  instead of racing dyld-prelinked kexts.

So: modular like a microkernel in the source tree, monolithic like a classic
kernel in the image. That is the "reverse" part - the split happens at build
time rather than at runtime.

Consequences that the code already relies on:

- Bundle start order is deterministic (`pan_bundle_registry_order`).
- A bundle can be absent without changing the kernel's link line.
- Drivers are matched by provider class string instead of by class inheritance
  in the kernel binary (`pan_driverkit_probe`).
- Nothing needs `dlopen`, page-table games or a second address space to add a
  driver.

---

## 2. Source layout

```
arch/                       per-architecture ports
  wasm32/                   reference port (memory map, trap/event vectors, Wa trampoline)
Global/                     kernel core, linked into every image
  OSKern.cpp                kernel entry (pan_kernel_main)
  OSKextlib.cpp             XNU libkern/kext C interface (imported source)
  libkern/                  bootstrap subset of libkern (freestanding primitives, pan_log)
  pankernel/                boot pipeline, bundle registry, plist-json parser
GlobalInclude/              public kernel headers
  pankernel/                types, boot, bundle, arch, interrupts, driverkit, plistjson
  libkern/                  XNU libkern headers plus pan_support.h
  mach/, mach-o/            Mach and Mach-O definitions used by XNU-derived code
mach_compat/                Mach compatibility surface (boolean, kern_return, vm_types, mach_types, dyld_kernel)
bundles/                    example .bundle directories
components/                 out-of-tree side modules (Rust, Swift)
tools/                      host tooling (panbundle)
tests/host/                 host test suite for the arch-independent core
BUILD_CONFIG/               build system and per-target recipes
docs/                       this document
```

---

## 3. Boot pipeline

Boot is a fixed eight-stage walk (`Global/pankernel/boot.cpp`). Each stage is
idempotent and recorded in `pan_boot_context_t::stage_mask`, so a panic report
can say exactly how far the kernel got.

| Stage | Name | What happens |
| --- | --- | --- |
| 0 | `early` | registry storage, console, panic path |
| 1 | `arch` | `pan_arch_init`: memory layout, vector table reset |
| 2 | `mach_compat` | Mach trap / port namespace registration |
| 3 | `libkern` | libkern bootstrap goes live |
| 4 | `bundles` | bundles start in dependency order |
| 5 | `driverkit` | DriverKit provider matching |
| 6 | `services` | kernel service table published |
| 7 | `handoff` | release memory to the host / userspace |

Stages 2, 3, 6 and 7 are currently logging placeholders. Stages 0, 1, 4 and 5
are real: they initialise the registry, bring up arch, start bundles and match
drivers, and the host suite exercises them end to end.

---

## 4. plist-json

PANU reads and writes plists **as JSON** (`plist-json`), which is what
`plutil -convert json` produces. This keeps one parser for build recipes,
bundle manifests and driver tables, and removes the XML/binary plist split.

`Global/pankernel/plistjson.c` is a recursive-descent parser with:

- an allocation-configurable chunked arena, so the kernel uses its bump heap
  and host tools use `malloc`,
- sticky errors with a byte offset (`doc.error`, `doc.error_offset`),
- a flat result: objects are `keys` + `items` arrays, lookups are pointer
  arithmetic with no recursion at read time,
- no libc: `%` and `strtod` are not used, numbers are parsed by hand.

Limits: 48 levels of nesting, UTF-8 output, `\uXXXX` with surrogate pairs.
Trailing commas are tolerated; everything else is strict JSON.

Files:

- `BUILD_CONFIG/System.<target>.plist.json` - build recipe.
- `<name>.bundle/Info.plist.json` - bundle manifest.

`BUILD_CONFIG/System.wasm32.plist` is a legacy XML stub that points at the
canonical plist-json recipe, so XNU-style tooling still resolves.

---

## 5. Bundles

A bundle is a directory:

```
console.bundle/
  Info.plist.json
  <image or resources>
```

Manifest:

```json
{
  "PANU": {
    "Schema": 1,
    "Identifier": "org.panu.driver.console",
    "Version": "0.1.0",
    "BundleKind": "driver",
    "ABI": 1,
    "Entry": "pan_console_driver_start",
    "ProviderClass": "PANConsoleDevice",
    "DependsOn": ["org.panu.service.log"]
  }
}
```

- **Identifier** is the registry key and must be unique. `org.panu.*`.
- **BundleKind** is `driver`, `service`, `filesystem` or `scheduler`
  (`kext` is accepted as an alias for `driver`).
- **ABI** must equal `PANU_KERNEL_ABI` (currently `1`); mismatches fail with
  `PAN_EABI` instead of loading something that will trap.
- **Entry** names the side-module entry point. Declarative bundles may omit it.
- **ProviderClass** drives DriverKit matching.
- **DependsOn** is resolved into a start order; missing dependencies are
  `PAN_ENOENT`, cycles are `PAN_ECYCLE`.

The kernel side lives in `Global/pankernel/bundle.cpp`: parse, registry
(fixed 32 entries), topological order, start/stop, and provider matching.
Parsing takes manifest *bytes*, not a path: the caller owns file I/O, which is
what lets the same code run in the kernel and in host tests.

`tools/panbundle.py new|validate` creates and checks bundles on the host.

---

## 6. Language policy

| Language | Role | Where |
| --- | --- | --- |
| C | kernel core, arch port, plist-json | `Global/pankernel/*.c`, `arch/wasm32/arch.c` |
| C++ | boot, bundles, machine definitions | `Global/pankernel/*.cpp`, `arch/wasm32/*.cpp` |
| Wa | wasm-side boot trampoline | `arch/wasm32/machine.wasm.wa` |
| Rust | side modules (services, policy code) | `components/panservice` |
| Swift | side modules (DriverKit-style drivers) | `components/pand.swift` |
| Python | build system and host tooling | `BUILD_CONFIG/`, `tools/` |

The kernel image is C and C++ only, compiled freestanding (`-ffreestanding`,
`-fno-exceptions`, `-fno-rtti`, `-nostdlib`). Rust, Swift and Wa components are
**side modules**: built by their own toolchain, shipped inside a bundle and
started through `pan_bundle_ops_t`. That keeps the multi-language requirement
from dragging a runtime into the core, and a missing Rust/Swift/Wa toolchain
degrades to a skipped optional component instead of a broken build.

---

## 7. XNU reuse

PANU takes components from XNU rather than reimplementing them:

- **libkern** - `OSObject`, containers and kext support come from XNU and keep
  their headers under `GlobalInclude/libkern/`. `Global/libkern/pan_support.c`
  is only the bootstrap subset needed before libkern initialises (memcpy,
  strlen, `pan_log`), because the boot path must not depend on the objects it
  is about to construct.
- **IOKit -> DriverKit** - the driver model is IOKit's provider/client model
  with the matching step moved out of the kernel binary: `ProviderClass`
  matching over the bundle registry (`pankernel/driverkit.h`).
- **mach_compat/** - compatibility typedefs (`boolean_t`, `kern_return_t`,
  `vm_offset_t`, `task_t`, ...) and `dyld_kernel.h` so XNU-derived sources
  compile against PANU's vocabulary.
- **Kext compatibility** - `Global/OSKextlib.cpp` is the XNU C interface to
  kext loading, retained for source compatibility mapping onto bundles.

Licensing: XNU-derived files keep their Apple APSL 2.0 headers
(`LICENSE.apsl`). New PANU code is under `LICENSE`.

---

## 8. wasm32 port

`arch/wasm32/` is the reference port.

**Linear memory** (`arch/wasm32/wasm32.h`, `machine.defs.cpp`):

```
0x00000000 - 0x00000400   wasm runtime reserved
0x00000400 - 0x00100000   __data: image, rodata, bss
0x00100000 - 0x00110000   __stack (grows down from stack_top)
0x00110000 - 0x10000000   __heap: bundles, plist arenas, driver state
```

There is no MMU, so "virtual memory" is a bump allocator over the heap segment
(`pan_arch_alloc`, `pan_arch_alloc_reset`) plus a published segment table. The
`vm_map_*` headers exist for XNU source compatibility; they are not backed by
page tables.

**Interrupts.** Wasm traps cannot be hooked, so `machine.interrupts.cpp`
implements a 64-entry cooperative vector table. `pan_intr_raise` dispatches
synchronously when a handler is installed; otherwise it queues the event and
`pan_intr_pump` replays it, so a driver registered late still sees early
events. Timer, console, trap and bundle vectors are reserved.

**Console.** `pan_arch_console_write` calls an optional weak import
`pan_host_write` on wasm and `stderr` on the host build, which is what makes
`pan_log` usable in both.

**Trampoline.** `machine.wasm.wa` is the Wa-side boot shim. The kernel exports
`pan_kernel_main` and `pan_wasm32_enter`; the Wa module owns bring-up of the Wa
runtime and then hands over.

---

## 9. Build system

`BUILD_CONFIG/panbuild.py` is the CLI; `osbuild_min.py` is the engine.

```
python3 BUILD_CONFIG/panbuild.py validate   # recipes, sources, graph, bundles
python3 BUILD_CONFIG/panbuild.py plan       # resolved plan, no building
python3 BUILD_CONFIG/panbuild.py build      # compile, link, stage bundles
python3 BUILD_CONFIG/panbuild.py test       # host suite (gcc/g++)
python3 BUILD_CONFIG/panbuild.py clean
```

Validation checks the component graph (duplicate names, unknown dependencies,
cycles), source/language agreement, include directories, bundle manifests and
the host test sources. Build reports missing tools by name instead of failing
obscurely.

Adding a component means adding one entry to the recipe; the plan and the
compile/link steps follow from it.

---

## 10. Status

Implemented and covered by `tests/host/test_core.cpp` (runs on the host with
gcc/g++):

- plist-json parsing, escaping, unicode, error offsets;
- bundle manifest validation, ABI rejection, registry, duplicate detection;
- dependency ordering, missing dependencies, cycle detection;
- DriverKit provider matching;
- cooperative interrupt register/raise/queue/pump;
- boot pipeline end to end, including bundle start order;
- wasm32 layout, segment table and heap alignment.

Not implemented yet, in rough order:

1. **wasm32 image link** - the tree has no LLVM here, so `panbuild build`
   currently stops at "missing toolchain". The compile flags, link flags and
   exports are written; this needs a machine with clang + wasm-ld.
2. **Bundle file I/O in the kernel** - `pan_bundle_parse` takes bytes; the
   kernel still needs a VFS/initrd reader to hand it manifests.
3. **Side-module instantiation** - resolving `Entry` to a wasm module instance
   and wiring `pan_bundle_ops_t` to it.
4. **mach_compat behaviour** - trap namespace and ports are placeholders.
5. **XNU imports** - libkern/OSKext objects are present as headers and the C
   shim, not yet compiled into the image.
