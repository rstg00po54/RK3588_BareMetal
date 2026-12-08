cmake_minimum_required(VERSION 3.20)

# Host-only builds must select their toolchain before the firmware default.
option(RKBOOT_HOST_ONLY "Build only the rkboot host program" OFF)
if(RKBOOT_HOST_ONLY)
    project(RK3588_Host LANGUAGES C)
    enable_testing()
    add_subdirectory(src/host/rkboot host/rkboot)
    return()
endif()

set(CMAKE_TOOLCHAIN_FILE "${CMAKE_CURRENT_SOURCE_DIR}/cmake/aarch64-toolchain.cmake"
    CACHE FILEPATH "Firmware cross toolchain")
project(RK3588_BareMetal LANGUAGES C ASM)

if(NOT CMAKE_SYSTEM_PROCESSOR STREQUAL "aarch64")
    message(FATAL_ERROR "Firmware requires AArch64 toolchain; use a fresh build directory")
endif()

find_package(Python3 REQUIRED COMPONENTS Interpreter)
set(ROOT "${CMAKE_CURRENT_SOURCE_DIR}")
set(SRC "${ROOT}/src")
set(OUT "${CMAKE_CURRENT_BINARY_DIR}/bin")
set(OBJ "${CMAKE_CURRENT_BINARY_DIR}/obj")
file(MAKE_DIRECTORY "${OUT}" "${OBJ}")

include(cmake/Firmware.cmake)
add_subdirectory(src)

# Native host tools use their own CMake/compiler, never the firmware toolchain.
option(RKBOOT_HOST "Build native rkboot host tool alongside firmware" OFF)
if(RKBOOT_HOST)
    include(cmake/Host.cmake)
endif()

add_custom_target(firmware ALL)
add_dependencies(firmware loader-firmware os-firmware emmc-payload idb-image
    hello-bin emmc-bin mipi-app display-demo-bin)
