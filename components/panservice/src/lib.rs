//! PANU side module written in Rust.
//!
//! Built out of tree with:
//!   rustc --target wasm32-unknown-unknown --crate-type cdylib -O \
//!         src/lib.rs -o panservice.wasm
//!
//! The kernel never links these directly: a side module ships inside a bundle
//! and is started through pan_bundle_ops_t, which is what keeps the kernel
//! image monolithic without forcing every service to be C++.

#![no_std]

pub const PANU_COMPONENT_ABI: u32 = 1;

/// The kernel reads this to reject side modules built against another ABI.
#[no_mangle]
pub extern "C" fn pan_component_abi() -> u32 {
    PANU_COMPONENT_ABI
}

/// Entry point named by the bundle manifest's "Entry" key.
#[no_mangle]
pub extern "C" fn panservice_start() -> i32 {
    0
}
