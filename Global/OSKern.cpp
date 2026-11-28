extern "C" {
#include "mach/machine.h"
#include "DriverKit/DriverGlobal.h"
#include "mach/emulated_ipc.h"

#include "System/Exports.h"

#include "mach-o/loader.h"
}

#include "DriverKit/c++/DriverKitMain.hpp"
#include "mach/SystemIpc.hpp"

#if defined(__TARGET_ARCH_WASM32__)
    extern "C" {
        #include "arch/wasm32.h"
    }


class OSBoot {
    static void OSBoot::Init() {}
    static void OSBoot::ArchLoader() {}
}