CC := emcc
CXX := emc++
WACC := wa


ARCH_SPECIFIC_SRCS := arch.c \
						machine.defs.cpp
						machine.interrups.cpp
						machine.wasm.wat