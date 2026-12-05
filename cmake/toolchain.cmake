# bebbo's m68k-amigaos-gcc, for a standalone build of Emu68Meter:
#   cmake -S . -B build -DCMAKE_TOOLCHAIN_FILE=cmake/toolchain.cmake [-DTOOLCHAIN_PATH=<amiga-gcc folder>]
# Inside Emu68-tools the toolchain of the parent is used instead.

set(CMAKE_SYSTEM_NAME AmigaOS)
set(CMAKE_SYSTEM_PROCESSOR m68k)

set(TOOLCHAIN_PATH "$ENV{HOME}/amiga-gcc" CACHE PATH "Folder of bebbo's amiga-gcc")

set(CMAKE_C_COMPILER ${TOOLCHAIN_PATH}/bin/m68k-amigaos-gcc)
set(CMAKE_SYSROOT ${TOOLCHAIN_PATH})

# Nothing is run on the build machine: only compile and link a static library to test the compiler
set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
