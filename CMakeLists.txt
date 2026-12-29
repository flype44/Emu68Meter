cmake_minimum_required(VERSION 3.14.0)
project(Emu68Meter VERSION 0.5.0 LANGUAGES C)

# Standalone build with bebbo's m68k-amigaos-gcc 6.5:
#
#   cmake -S . -B build -DCMAKE_TOOLCHAIN_FILE=cmake/toolchain.cmake [-DTOOLCHAIN_PATH=~/amiga-gcc]
#   cmake --build build
#
# Inside Emu68-tools or Emu68Contribs: add_subdirectory(Emu68Meter) with the toolchain of the parent.

# SDI_compiler.h is the only header that is not in the NDK of the toolchain
find_path(SDI_INCLUDE_DIR SDI_compiler.h
    HINTS ${CMAKE_SYSROOT}/include ${CMAKE_SYSROOT}/m68k-amigaos/include ${CMAKE_SYSROOT}/m68k-amigaos/ndk-include
    DOC "Folder holding SDI_compiler.h (Include_H of the SDK)")

find_program(VASM vasmm68k_mot HINTS ${CMAKE_SYSROOT}/bin REQUIRED)
find_program(M68K_STRIP m68k-amigaos-strip HINTS ${CMAKE_SYSROOT}/bin REQUIRED)

# vasm writes a hunk object: this ld does not read elf, and aout refuses "SECTION .text".
set(ASSEMBLY_O ${CMAKE_CURRENT_BINARY_DIR}/Assembly.o)
add_custom_command(OUTPUT ${ASSEMBLY_O}
    COMMAND ${VASM} -Fhunk -m68020 -m68882 -quiet -o ${ASSEMBLY_O} ${CMAKE_CURRENT_SOURCE_DIR}/src/Assembly.a
    DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/src/Assembly.a
    VERBATIM
)

add_executable(Emu68Meter
    src/Main.c
    src/Gui.c
    src/Meter.c
    src/Stats.c
    src/Skin.c
    src/SkinData.c
    src/Png.c
    src/Prefs.c
    src/Log.c
    src/Rexx.c
    src/DeviceTree.c
    src/MailBox.c
    src/Thermal.c
    src/Reader.c
    src/Ppc.c
    ${ASSEMBLY_O}
)

# -fno-peephole2, -fno-if-conversion, -fno-common, -Wno-parentheses: see the Makefile.
target_compile_options(Emu68Meter PRIVATE
    -noixemul -O2 -fno-peephole2 -fno-if-conversion -fno-common -m68020 -std=gnu89 -g
    -Wall -Wextra -Wno-pointer-sign -Wno-parentheses)
target_include_directories(Emu68Meter PRIVATE include)
if(SDI_INCLUDE_DIR)
    target_compile_options(Emu68Meter PRIVATE -idirafter ${SDI_INCLUDE_DIR})
endif()
target_link_options(Emu68Meter PRIVATE -noixemul -m68020)
target_link_libraries(Emu68Meter PRIVATE mui)
set_source_files_properties(${ASSEMBLY_O} PROPERTIES EXTERNAL_OBJECT TRUE GENERATED TRUE)

# Emu68Meter.sym keeps the debug symbols, Emu68Meter is stripped
add_custom_command(TARGET Emu68Meter POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy $<TARGET_FILE:Emu68Meter> $<TARGET_FILE:Emu68Meter>.sym
    COMMAND ${M68K_STRIP} $<TARGET_FILE:Emu68Meter>
    VERBATIM
)

install(PROGRAMS ${CMAKE_CURRENT_BINARY_DIR}/Emu68Meter DESTINATION Emu68Meter/)
