# PANU - Pan Is Not UNIX!

A Mach-shaped kernel with a reverse-monolithic composition model, targeting
wasm32 as its reference port. Components are authored as `.bundle` directories
described by plist-json manifests and flattened into one kernel image at build
time.

See [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) for the design, the boot
pipeline, the bundle format and the wasm32 memory model.

## Layout

```
arch/wasm32/          reference port: memory map, event vectors, Wa trampoline
Global/               kernel core (entry, boot, bundles, plist-json, libkern subset)
GlobalInclude/        public kernel headers (pankernel/, libkern/, mach/, mach-o/)
mach_compat/          Mach compatibility surface for XNU-derived sources
bundles/              example .bundle directories
components/           out-of-tree side modules (Rust, Swift)
BUILD_CONFIG/         build system and per-target recipes
tools/                host tooling (panbundle)
tests/host/           host test suite for the arch-independent core
```

## Build

```sh
python3 BUILD_CONFIG/panbuild.py validate   # recipes, sources, graph, bundles
python3 BUILD_CONFIG/panbuild.py plan       # resolved plan
python3 BUILD_CONFIG/panbuild.py build      # needs clang/clang++ + wasm-ld
python3 BUILD_CONFIG/panbuild.py test       # host suite, needs gcc/g++
```

The build recipe is `BUILD_CONFIG/System.wasm32.plist.json`. Languages are
declared per component: C and C++ build into the kernel image; Rust, Swift and
Wa components are optional side modules that ship inside bundles. A missing
optional toolchain skips the component instead of failing the build.

## Bundles

```sh
python3 tools/panbundle.py new bundles/net.bundle --kind driver \
    --provider PANNetworkDevice --entry pan_net_start
python3 tools/panbundle.py validate bundles/*.bundle
```

A manifest declares `Identifier`, `Version`, `BundleKind`, `ABI`, `Entry`,
`ProviderClass` and `DependsOn`. The kernel starts bundles in dependency order
and rejects any ABI it does not implement.

## Status

The arch-independent core builds and passes its host test suite:
plist-json, bundle manifests and registry, dependency ordering and cycles,
DriverKit matching, the cooperative interrupt table, and the boot pipeline.

The wasm32 image link is written but unverified in this environment (no LLVM
toolchain installed here); `panbuild build` reports the missing tools. Kernel
side bundle file I/O and side-module instantiation are the next pieces - see
status section 10 of the architecture document.

## License

XNU-derived files retain their Apple APSL 2.0 headers (`LICENSE.apsl`). New
PANU code is under `LICENSE`.
