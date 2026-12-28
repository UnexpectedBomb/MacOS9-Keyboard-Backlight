cmake_minimum_required(VERSION 3.13)
project(KeyboardLight C)

# Keyboard Light's resident PowerPC fragment (kbdlight_resident.pef). NECQuiet's shape: a native driver whose main is
# DoDriverIO (patched after MakePEF), exporting DoDriverIO + TheDriverDescription + InstallMe, so
# InstallDriverFromMemory can make it resident. The 68K INIT and the Rez packing are build-kbdlight.sh's.
#
#   cmake -B build -DCMAKE_TOOLCHAIN_FILE=$HOME/Retro68-build/toolchain/powerpc-apple-macos/cmake/retroppc.toolchain.cmake
#   cmake --build build --target kbdlight_pef
# The QEMU variant: add -DCMAKE_C_FLAGS=-DKL_QTEST (build-kbdlight.sh qtest).

add_library(KbdLightResident SHARED kbdlight_resident.c)
target_compile_options(KbdLightResident PRIVATE -Wall -Wextra -Wno-multichar -Wno-unused-parameter)
set_target_properties(KbdLightResident PROPERTIES
    LINK_FLAGS "-Wl,-bE:${CMAKE_CURRENT_SOURCE_DIR}/kbdlight_resident.exp")
target_link_libraries(KbdLightResident
    NameRegistryLib DriverServicesLib DriverLoaderLib InterfaceLib)

set(PATCH_MAIN ${CMAKE_CURRENT_SOURCE_DIR}/../../scripts/patch-pef-main.py)
add_custom_command(OUTPUT kbdlight_resident.pef
    COMMAND ${MAKE_PEF} libKbdLightResident.so -o kbdlight_resident.pef
    COMMAND /usr/bin/env python3 -I ${PATCH_MAIN} kbdlight_resident.pef DoDriverIO
    DEPENDS KbdLightResident ${PATCH_MAIN}
    COMMENT "MakePEF + main->DoDriverIO -> kbdlight_resident.pef")
add_custom_target(kbdlight_pef ALL DEPENDS kbdlight_resident.pef)
