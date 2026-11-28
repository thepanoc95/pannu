// PANU side module written in Swift.
//
// Built out of tree for a wasm32 target with a SwiftWasm toolchain:
//   swiftc -target wasm32-unknown-wasi -enable-experimental-feature Extern \
//          -parse-as-library -c pand.swift
//
// Like the Rust component this ships inside a bundle, never inside the
// monolithic kernel image.

@_cdecl("pan_component_abi")
public func panComponentABI() -> Int32 {
    return 1
}

@_cdecl("pand_start")
public func pandStart() -> Int32 {
    return 0
}
