# wasm32 machine description.
#
# panbuild (BUILD_CONFIG/panbuild.py) is the canonical build system; this
# fragment mirrors BUILD_CONFIG/System.wasm32.plist.json for make-based builds.

ARCH := wasm32
CC   := clang
CXX  := clang++
WACC := wa
LD   := wasm-ld

CFLAGS   := -target wasm32-unknown-unknown -std=c11 -ffreestanding \
            -fno-builtin -fno-stack-protector -Wall -Wextra -O2 \
            -IGlobalInclude -Imach_compat -Iarch/wasm32
CXXFLAGS := -target wasm32-unknown-unknown -std=c++17 -ffreestanding \
            -fno-builtin -fno-exceptions -fno-rtti -fno-stack-protector \
            -Wall -Wextra -O2 \
            -IGlobalInclude -Imach_compat -Iarch/wasm32
LDFLAGS  := --no-entry --export=pan_kernel_main --export=pan_wasm32_enter \
            --export-memory --allow-undefined \
            --initial-memory=16777216 --max-memory=268435456

ARCH_SPECIFIC_SRCS := arch.c \
                      machine.defs.cpp \
                      machine.interrupts.cpp \
                      machine.wasm.wa
