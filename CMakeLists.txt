cmake_minimum_required(VERSION 3.20)
project(RK3588_BareMetal NONE)

# 可选统一构建主机工具；默认固件构建不依赖主机 libusb/readline。
option(RKBOOT_HOST "Build native rkboot host tool alongside firmware" OFF)
if(RKBOOT_HOST)
    enable_testing()
    add_subdirectory(src/host/rkboot host/rkboot)
endif()

# 固定 GNU 工具链，保留已经实测的链接参数和对象顺序。
set(CROSS_COMPILE "$ENV{CROSS_COMPILE}" CACHE STRING "GNU cross compiler prefix")
if(NOT CROSS_COMPILE)
    set(CROSS_COMPILE aarch64-linux-gnu-)
endif()
find_program(AARCH64_CC NAMES ${CROSS_COMPILE}gcc REQUIRED)
find_program(AARCH64_LD NAMES ${CROSS_COMPILE}ld REQUIRED)
find_program(AARCH64_OBJCOPY NAMES ${CROSS_COMPILE}objcopy REQUIRED)
find_package(Python3 REQUIRED COMPONENTS Interpreter)

set(ROOT "${CMAKE_CURRENT_SOURCE_DIR}")
set(SRC "${ROOT}/src")
set(OUT "${CMAKE_CURRENT_BINARY_DIR}/bin")
set(OBJ "${CMAKE_CURRENT_BINARY_DIR}/obj")
set(D "${SRC}/drivers/ddr")
set(E "${SRC}/drivers/storage/emmc")
set(A "${SRC}/apps/ddr")
set(M "${SRC}/drivers/display/mipi")
set(R "${ROOT}/reference/rkbin")
set(MEMOPS "${D}/physical/memops.c")
file(MAKE_DIRECTORY "${OUT}" "${OBJ}")

set(FREESTANDING -Os -std=c11 -ffreestanding -fno-builtin -fno-stack-protector
    -fno-unwind-tables -fno-asynchronous-unwind-tables -mgeneral-regs-only -mstrict-align
    -Wall -Wextra -Werror)
set(ABS_FLAGS -fno-pie -fno-pic)
# 按原构建顺序加载模块；include 共享同一 CMake 作用域。
include("${ROOT}/cmake/DDRProfile.cmake")
include("${ROOT}/cmake/FirmwareHelpers.cmake")
include("${ROOT}/cmake/Loader.cmake")
include("${ROOT}/cmake/OS.cmake")
include("${ROOT}/cmake/Images.cmake")
include("${ROOT}/cmake/Applications.cmake")
include("${ROOT}/cmake/PackCompat.cmake")

# 独立构建两个启动阶段；保留原始二进制文件名及现有固件目标。
add_custom_target(loader-firmware DEPENDS "${OUT}/code471.bin")
add_custom_target(os-firmware DEPENDS "${OUT}/code472.bin")

add_custom_target(firmware ALL DEPENDS
    ${packed_loader} ${emmc_payload} ${single_image} "${OUT}/code471.bin" "${OUT}/code472.bin"
    "${OUT}/hello.bin" "${OUT}/emmc.bin" "${OUT}/mipi.bin" "${OUT}/display_demo.bin")
message(STATUS "GNU cross compiler: ${AARCH64_CC}")
message(STATUS "All firmware output: ${OUT}")
