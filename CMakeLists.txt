cmake_minimum_required(VERSION 3.20)
project(RK3588_BareMetal NONE)

# 可选统一构建主机工具；默认固件构建不依赖主机 libusb/readline。
option(RKBOOT_HOST "Build native rkboot host tool alongside firmware" OFF)
if(RKBOOT_HOST)
    enable_testing()
    add_subdirectory(host/rkboot)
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
set(OUT "${CMAKE_CURRENT_BINARY_DIR}/bin")
set(OBJ "${CMAKE_CURRENT_BINARY_DIR}/obj")
set(D "${ROOT}/drivers/ddr")
set(E "${ROOT}/drivers/storage/emmc")
set(A "${ROOT}/apps/ddr")
set(M "${ROOT}/drivers/display/mipi")
set(R "${ROOT}/reference/rkbin")
set(MEMOPS "${D}/physical/memops.c")
file(MAKE_DIRECTORY "${OUT}" "${OBJ}")

set(FREESTANDING -Os -std=c11 -ffreestanding -fno-builtin -fno-stack-protector
    -fno-unwind-tables -fno-asynchronous-unwind-tables -mgeneral-regs-only -mstrict-align
    -Wall -Wextra -Werror)
set(ABS_FLAGS -fno-pie -fno-pic)
# 默认保持已实测 -Os；只对 CODE471 核心及 LTO 链接追加体积实验参数。
set(DDR_EXTRA_FLAGS "" CACHE STRING "Optional CODE471 size optimization flags; experimental")
separate_arguments(ddr_extra NATIVE_COMMAND "${DDR_EXTRA_FLAGS}")
option(DDR_COLD_ONLY "Trim unused runtime DFS dispatcher cases from CODE471" OFF)
option(DDR_COMPACT "Experimental DDR structural size reduction" OFF)
option(DDR_RMW_COMPACT "Reuse out-of-line register read-modify-write helpers" OFF)
option(DDR_TABLE_PARAMS "Generate fixed LPDDR4X 528/1848 MHz parameter tables" OFF)
option(DDR_BOARD_NATIVE "Use the new fixed-board LPDDR4X cold channel driver" OFF)
option(DDR_NO_RETURN "Direct USB takeover after DDR training (validated board baseline)" ON)
set(ddr_profile "")
option(DDR_LARGE_SRAM "Experimental 512KiB code + 256KiB SRAM state layout" OFF)
set(ddr_link "${ROOT}/loader/physical.ld")
set(ddr_limit 65536)
if(DDR_LARGE_SRAM)
    if(NOT DDR_NO_RETURN)
        message(FATAL_ERROR "Large SRAM experiment requires DDR_NO_RETURN=ON")
    endif()
    set(ddr_link "${ROOT}/loader/physical-large.ld")
    set(ddr_limit 524288)
    list(APPEND ddr_profile -DDDR_LARGE_SRAM)
endif()
option(DDR_EMMC_BOOT "Experimental self eMMC stage2 load; no BootROM return" OFF)
if(DDR_EMMC_BOOT)
    if(NOT DDR_LARGE_SRAM OR NOT DDR_NO_RETURN)
        message(FATAL_ERROR "DDR_EMMC_BOOT requires DDR_LARGE_SRAM=ON and DDR_NO_RETURN=ON")
    endif()
    list(APPEND ddr_profile -DDDR_EMMC_BOOT)
endif()
if(DDR_NO_RETURN)
    if(DDR_BOARD_NATIVE)
        message(FATAL_ERROR "DDR_NO_RETURN uses the validated V4 base, disable DDR_BOARD_NATIVE")
    endif()
    set(DDR_COLD_ONLY ON)
    set(DDR_COMPACT ON)
    set(DDR_RMW_COMPACT ON)
    list(APPEND ddr_profile -DDDR_NO_RETURN)
    message(STATUS "DDR: direct USB takeover; use rkboot boot (or tools/direct-boot.py fallback), not rkdeveloptool db")
endif()
if(DDR_BOARD_NATIVE)
    # 单板驱动建立在 V4 已验证结构上；预计算表可独立打开。
    set(DDR_COLD_ONLY ON)
    set(DDR_COMPACT ON)
    set(DDR_RMW_COMPACT ON)
    list(APPEND ddr_profile -DDDR_BOARD_NATIVE)
    message(STATUS "DDR: native four-channel LPDDR4X board driver")
endif()
if(DDR_TABLE_PARAMS)
    if(NOT DDR_RMW_COMPACT)
        message(FATAL_ERROR "DDR_TABLE_PARAMS requires DDR_RMW_COMPACT=ON")
    endif()
    list(APPEND ddr_profile -DDDR_TABLE_PARAMS)
    find_program(DDR_HOST_CC NAMES cc gcc REQUIRED)
    set(ddr_fixed_header "${OBJ}/ddr_fixed_params.inc")
    add_custom_command(OUTPUT "${ddr_fixed_header}"
        COMMAND "${Python3_EXECUTABLE}" "${ROOT}/tools/gen-ddr-fixed-params.py"
            --cc "${DDR_HOST_CC}" --source "${D}/core/timing.c" --output "${ddr_fixed_header}"
        DEPENDS "${ROOT}/tools/gen-ddr-fixed-params.py" "${D}/core/timing.c"
            "${D}/core/internal.h" "${D}/core/param_data.inc"
        VERBATIM)
    message(STATUS "DDR: generated fixed parameter tables with host regression test")
endif()
if(DDR_RMW_COMPACT)
    if(NOT DDR_COMPACT)
        message(FATAL_ERROR "DDR_RMW_COMPACT requires DDR_COMPACT=ON")
    endif()
    list(APPEND ddr_profile -DDDR_RMW_COMPACT)
    message(STATUS "DDR: shared register RMW helpers enabled")
endif()
if(DDR_COMPACT)
    if(NOT DDR_COLD_ONLY)
        message(FATAL_ERROR "DDR_COMPACT requires DDR_COLD_ONLY=ON")
    endif()
    list(APPEND ddr_profile -DDDR_COMPACT)
    message(STATUS "DDR: compact structural refactor enabled")
endif()
if(DDR_COLD_ONLY)
    list(APPEND ddr_profile -DDDR_COLD_ONLY)
    message(STATUS "DDR: experimental cold-only build")
endif()



# 每个源文件单独生成对象；头文件依赖由 GCC depfile 提供。
function(compile_object result group source)
    cmake_parse_arguments(C "" "" "FLAGS;DEPENDS" ${ARGN})
    get_filename_component(name "${source}" NAME_WE)
    set(dir "${OBJ}/${group}")
    file(MAKE_DIRECTORY "${dir}")
    set(obj "${dir}/${name}.o")
    add_custom_command(OUTPUT "${obj}"
        COMMAND "${AARCH64_CC}" ${C_FLAGS} -MMD -MF "${obj}.d" -MT "${obj}" -c "${source}" -o "${obj}"
        DEPENDS "${source}" ${C_DEPENDS}
        DEPFILE "${obj}.d"
        VERBATIM)
    set(${result} "${obj}" PARENT_SCOPE)
endfunction()

function(raw_binary name elf limit kind)
    set(raw "${OBJ}/${name}.raw")
    add_custom_command(OUTPUT "${OUT}/${name}.bin"
        COMMAND "${AARCH64_OBJCOPY}" -O binary ${ARGN} "${elf}" "${raw}"
        COMMAND "${Python3_EXECUTABLE}" "${ROOT}/cmake/check-bin.py" "${raw}" "${OUT}/${name}.bin" "${limit}" "${kind}"
        DEPENDS "${elf}" "${ROOT}/cmake/check-bin.py"
        BYPRODUCTS "${raw}" VERBATIM)
endfunction()

# 自研 DDR CODE471：保持原构建的 stage2、LTO、对象字典序。
compile_object(stage2 stage2 "${D}/physical/stage2.c"
    FLAGS -Os -ffreestanding -fno-pic -fno-pie -fno-stack-protector
    -fno-unwind-tables -fno-asynchronous-unwind-tables -mgeneral-regs-only)
set(stage2_elf "${OBJ}/stage2.elf")
add_custom_command(OUTPUT "${stage2_elf}"
    COMMAND "${AARCH64_CC}" -nostdlib -static -no-pie
        "-Wl,--build-id=none,-T,${D}/physical/stage2.ld" "${stage2}" -o "${stage2_elf}"
    DEPENDS "${stage2}" "${D}/physical/stage2.ld" VERBATIM)
raw_binary(stage2 "${stage2_elf}" 512 raw)

set(blob "${OBJ}/stage2-blob.S")
file(GENERATE OUTPUT "${blob}" CONTENT
".section .rodata.stage2,\"a\",%progbits\n.balign 4\n.global stage2_blob_start,stage2_blob_end\nstage2_blob_start:\n.incbin \"${OUT}/stage2.bin\"\nstage2_blob_end:\n")
compile_object(blob_obj ddr "${blob}" DEPENDS "${OUT}/stage2.bin")
compile_object(ddr_entry ddr "${ROOT}/loader/entry.S"
    FLAGS -DDDR_RETURN_ROM -DDDR1848_COMPACT_VECTORS ${ddr_profile})
compile_object(ddr_mem ddr "${MEMOPS}"
    FLAGS -Os -std=c11 -ffreestanding -fno-builtin ${ABS_FLAGS} -mgeneral-regs-only -mstrict-align)
file(GLOB core CONFIGURE_DEPENDS "${D}/core/*.c")
list(FILTER core EXCLUDE REGEX "/vendor1848_[^/]*\\.c$")
file(GLOB vendor CONFIGURE_DEPENDS "${D}/vendor/vendor1848_*.c")
set(ddr_objects "${blob_obj}" "${ddr_entry}" "${ddr_mem}")
foreach(src IN LISTS core vendor)
    set(params_flags "")
    set(params_deps "")
    if(DDR_TABLE_PARAMS AND src STREQUAL "${D}/core/timing.c")
        list(APPEND params_flags "-I${OBJ}")
        list(APPEND params_deps "${ddr_fixed_header}")
    endif()
    compile_object(obj ddr "${src}" FLAGS ${FREESTANDING} ${ABS_FLAGS}
        -flto -ffunction-sections -fdata-sections -DVENDOR1848_PREFIX -DDDR_RETURN_ROM ${ddr_extra} ${ddr_profile}
        "-I${D}/core" "-I${D}/vendor" "-I${D}" "-I${D}/physical" ${params_flags}
        DEPENDS ${params_deps})
    list(APPEND ddr_objects "${obj}")
endforeach()
foreach(src "${ROOT}/loader/boot.c" "${D}/physical/access.c")
    compile_object(obj ddr "${src}" FLAGS ${FREESTANDING} ${ABS_FLAGS}
        -flto -ffunction-sections -fdata-sections -DVENDOR1848_PREFIX -DDDR_RETURN_ROM ${ddr_extra} ${ddr_profile}
        "-I${D}/core" "-I${D}/vendor" "-I${D}" "-I${D}/physical")
    list(APPEND ddr_objects "${obj}")
endforeach()
if(DDR_NO_RETURN)
    compile_object(direct_usb ddr "${ROOT}/drivers/usb/usb_direct471.c"
        FLAGS ${FREESTANDING} ${ABS_FLAGS} -flto -ffunction-sections -fdata-sections ${ddr_extra} ${ddr_profile})
    list(APPEND ddr_objects "${direct_usb}")
endif()
option(LOADER_DDR_RESIDENT "Run CODE472 in DDR, derive image capacity from region bounds" OFF)
file(READ "${ROOT}/include/loader_memory_map.h" loader_layout)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${ROOT}/include/loader_memory_map.h")
foreach(key LM_DDR_IMAGE_BASE LM_DDR_IMAGE_END LM_DDR_BSS_END LM_DDR_STACK_TOP LM_STAGE_BASE LM_APP_BASE LM_GUARD_BYTES LM_LOADER_SLOT_LBA LM_LOADER_SLOT_END LM_LOADER_LEGACY_MAX)
    string(REGEX MATCH "#define[ \t]+${key}[ \t]+(0x[0-9a-fA-F]+|[0-9]+)" found "${loader_layout}")
    if(NOT found)
        message(FATAL_ERROR "Missing loader layout boundary: ${key}")
    endif()
    math(EXPR ${key} "${CMAKE_MATCH_1}")
endforeach()
math(EXPR loader_runtime_span "${LM_DDR_IMAGE_END}-${LM_DDR_IMAGE_BASE}")
math(EXPR loader_stage_span "(${LM_APP_BASE}-${LM_STAGE_BASE}-${LM_GUARD_BYTES}) & ~511")
math(EXPR loader_media_span "(${LM_LOADER_SLOT_END}-${LM_LOADER_SLOT_LBA}-1)*512")
set(loader_image_limit ${LM_LOADER_LEGACY_MAX})
if(LOADER_DDR_RESIDENT)
    set(loader_image_limit ${loader_runtime_span})
    foreach(span loader_stage_span loader_media_span)
        if(${span} LESS loader_image_limit)
            set(loader_image_limit ${${span}})
        endif()
    endforeach()
endif()
message(STATUS "CODE472 image limit from layout: ${loader_image_limit} bytes")
set(loader_resident_flag "-DLOADER_DDR_RESIDENT=$<BOOL:${LOADER_DDR_RESIDENT}>")
if(DDR_EMMC_BOOT)
    foreach(src "${ROOT}/loader/flash_boot.c" "${ROOT}/os/main.c"
        "${E}/rk3588_emmc.c" "${E}/rk3588_sdhci.c" "${E}/rk3588_mmc_card.c")
        compile_object(obj ddr-emmc "${src}" FLAGS ${FREESTANDING} ${ABS_FLAGS}
            -flto -ffunction-sections -fdata-sections -DDDR_EMMC_BOOT ${loader_resident_flag}
            -DLOADER_VERBOSE_LOG=0 -DEMMC_SPEED_TEST=0 -DEMMC_MULTI_READ=0
            -DEMMC_ADMA2=0 -DEMMC_ADMA_FAST=0 -DEMMC_HS200=0
            "-I${E}" "-I${ROOT}/include" "-I${ROOT}/os")
        list(APPEND ddr_objects "${obj}")
    endforeach()
endif()
list(SORT ddr_objects)
set(ddr_elf "${OBJ}/code471.elf")
add_custom_command(OUTPUT "${ddr_elf}"
    COMMAND "${AARCH64_CC}" -Os -flto -nostdlib -static -no-pie -mgeneral-regs-only ${ddr_extra}
        -Wl,--gc-sections,--build-id=none,--no-undefined
        "-Wl,-T,${ddr_link},-Map,${OBJ}/code471.map"
        ${ddr_objects} -o "${ddr_elf}"
    DEPENDS ${ddr_objects} "${ddr_link}" VERBATIM)
raw_binary(code471 "${ddr_elf}" ${ddr_limit} raw)

# 常驻 Loader CODE472。
option(LOADER_VERBOSE_LOG "Verbose register and USB protocol logs at boot" OFF)
option(EMMC_MULTI_READ "Experimental CMD18 multi-block read" OFF)
option(EMMC_ADMA2 "Experimental ADMA2 32-bit read-only DMA" OFF)
option(EMMC_ADMA_FAST "Shared eMMC/USB buffer and quiet read timing" OFF)
option(EMMC_HS200 "Experimental HS200 on fixed 1.8V eMMC IO board" OFF)
set(EMMC_SPEED_TEST "0" CACHE STRING "0: verified 375kHz; 1: 24MHz legacy; 2: 24MHz then HS SDR approx 50MHz")
set_property(CACHE EMMC_SPEED_TEST PROPERTY STRINGS 0 1 2)
if(NOT EMMC_SPEED_TEST MATCHES "^[012]$")
    message(FATAL_ERROR "EMMC_SPEED_TEST must be 0, 1 or 2")
endif()
if(EMMC_ADMA2 AND (NOT EMMC_MULTI_READ OR NOT EMMC_SPEED_TEST STREQUAL "2"))
    message(FATAL_ERROR "EMMC_ADMA2 requires EMMC_MULTI_READ=ON and EMMC_SPEED_TEST=2")
endif()
if(EMMC_ADMA_FAST AND NOT EMMC_ADMA2)
    message(FATAL_ERROR "EMMC_ADMA_FAST requires EMMC_ADMA2=ON")
endif()
if(EMMC_HS200 AND NOT EMMC_ADMA_FAST)
    message(FATAL_ERROR "EMMC_HS200 requires EMMC_ADMA_FAST=ON")
endif()
# 默认不编译写入接口；显式指定四扇区测试窗口才开启。
set(EMMC_WRITE_TEST_LBA "" CACHE STRING "Explicit decimal LBA for four-sector destructive test")
set(EMMC_WL_SECTORS "0" CACHE STRING "Explicit RockUSB write window length (0 disables wl)")
option(EMMC_WRITE_BOOT_AREA "Explicitly permit user-area writes below LBA65536" OFF)
option(EMMC_WL_FAST_VERIFY "Batch ADMA2 write readback verification" OFF)
option(EMMC_WL_TUNED_VERIFY "Paired memory operations and bounded EXT_CSD checks" OFF)
option(EMMC_WL_CACHE_VERIFY "Scoped EL3 MMU and DCache for CPU write verification" OFF)
option(EMMC_WL_DMA_EXT_CSD "Use ADMA2 for write policy EXT_CSD reads" OFF)
option(EMMC_WL_COMPACT_POLICY "Reuse CMD23 ready-state check for cached multi-block writes" OFF)
set(EMMC_ERASE_TEST_LBA "" CACHE STRING "Explicit user-area start LBA for single erase group")
option(EMMC_ERASE_BOOT_AREA "Explicitly permit erase test below LBA65536" OFF)
option(EMMC_ERASE_FULL_USER "Allow aligned erase across entire user area" OFF)
if(EMMC_ERASE_FULL_USER AND (NOT EMMC_ERASE_BOOT_AREA OR NOT EMMC_ERASE_TEST_LBA STREQUAL "0"))
    message(FATAL_ERROR "Full user erase requires EMMC_ERASE_BOOT_AREA=ON and EMMC_ERASE_TEST_LBA=0")
endif()
set(emmc_write_flags "")
if(EMMC_ERASE_FULL_USER)
    list(APPEND emmc_write_flags -DEMMC_ERASE_FULL_USER=1)
endif()
if(NOT EMMC_ERASE_TEST_LBA STREQUAL "")
    if(NOT EMMC_HS200 OR NOT EMMC_ERASE_TEST_LBA MATCHES "^(0|[1-9][0-9]*)$" OR EMMC_ERASE_TEST_LBA GREATER 4294967295)
        message(FATAL_ERROR "Erase requires HS200 and explicit decimal start LBA")
    endif()
    if(EMMC_ERASE_TEST_LBA LESS 65536 AND NOT EMMC_ERASE_BOOT_AREA)
        message(FATAL_ERROR "Low LBA erase requires EMMC_ERASE_BOOT_AREA=ON")
    endif()
    list(APPEND emmc_write_flags -DEMMC_ERASE_TEST=1 "-DEMMC_ERASE_TEST_LBA=${EMMC_ERASE_TEST_LBA}u")
endif()
if(EMMC_WL_COMPACT_POLICY)
    if(NOT EMMC_WL_TUNED_VERIFY)
        message(FATAL_ERROR "EMMC_WL_COMPACT_POLICY requires EMMC_WL_TUNED_VERIFY=ON")
    endif()
    list(APPEND emmc_write_flags -DEMMC_WL_COMPACT_POLICY=1)
endif()
if(EMMC_WL_DMA_EXT_CSD)
    if(NOT EMMC_WL_TUNED_VERIFY)
        message(FATAL_ERROR "EMMC_WL_DMA_EXT_CSD requires EMMC_WL_TUNED_VERIFY=ON")
    endif()
    list(APPEND emmc_write_flags -DEMMC_WL_DMA_EXT_CSD=1)
endif()
if(EMMC_WL_CACHE_VERIFY)
    if(NOT EMMC_WL_TUNED_VERIFY)
        message(FATAL_ERROR "EMMC_WL_CACHE_VERIFY requires EMMC_WL_TUNED_VERIFY=ON")
    endif()
    list(APPEND emmc_write_flags -DEMMC_WL_CACHE_VERIFY=1)
endif()
if(EMMC_WL_TUNED_VERIFY)
    if(NOT EMMC_WL_FAST_VERIFY)
        message(FATAL_ERROR "EMMC_WL_TUNED_VERIFY requires EMMC_WL_FAST_VERIFY=ON")
    endif()
    list(APPEND emmc_write_flags -DEMMC_WL_TUNED_VERIFY=1)
endif()
if(EMMC_WL_FAST_VERIFY)
    if(EMMC_WL_SECTORS LESS 4)
        message(FATAL_ERROR "EMMC_WL_FAST_VERIFY requires EMMC_WL_SECTORS >=4")
    endif()
    list(APPEND emmc_write_flags -DEMMC_WL_FAST_VERIFY=1)
endif()
if(NOT EMMC_WL_SECTORS MATCHES "^(0|[1-9][0-9]*)$" OR EMMC_WL_SECTORS GREATER 4294967295)
    message(FATAL_ERROR "Invalid EMMC_WL_SECTORS")
endif()
if(EMMC_WL_SECTORS GREATER 0)
    if(EMMC_WRITE_TEST_LBA STREQUAL "" OR EMMC_WL_SECTORS LESS 4)
        message(FATAL_ERROR "wl requires explicit EMMC_WRITE_TEST_LBA and window >=4 sectors")
    endif()
    list(APPEND emmc_write_flags "-DEMMC_WL_SECTORS=${EMMC_WL_SECTORS}u")
endif()
if(NOT EMMC_WRITE_TEST_LBA STREQUAL "")
    if(NOT EMMC_HS200 OR NOT EMMC_WRITE_TEST_LBA MATCHES "^(0|[1-9][0-9]*)$" OR
       EMMC_WRITE_TEST_LBA GREATER 4294967291)
        message(FATAL_ERROR "Write test requires HS200 and explicit decimal LBA")
    endif()
    if(EMMC_WRITE_TEST_LBA LESS 65536 AND NOT EMMC_WRITE_BOOT_AREA)
        message(FATAL_ERROR "Low LBA write requires EMMC_WRITE_BOOT_AREA=ON")
    endif()
    list(APPEND emmc_write_flags -DRK3588_EMMC_WRITE_TEST=1 "-DEMMC_WRITE_TEST_LBA=${EMMC_WRITE_TEST_LBA}u")
endif()
option(LOADER_USB_LEGACY "Diagnostic: preserve original MaskROM USB takeover sequence" OFF)
option(LOADER_DISPLAY "Experimental resident EBF410125 display" OFF)
if(LOADER_DISPLAY AND (EMMC_WL_SECTORS GREATER 0 OR NOT EMMC_WRITE_TEST_LBA STREQUAL "" OR NOT EMMC_ERASE_TEST_LBA STREQUAL ""))
    message(FATAL_ERROR "Resident display first-stage validation requires read-only eMMC")
endif()
set(P "${ROOT}/os")
option(LOADER_IRAM "Experimental CODE472 and all USB DMA in System SRAM" OFF)
option(LOADER_USB_MST23 "Experimental measured MaskROM USB master access policy" OFF)
option(LOADER_USB_DMA_DDR "Keep CODE472 in IRAM but use DDR USB DMA for firewall A/B" OFF)
option(LOADER_COLD_RW_TEST "Autonomous IRAM loader: write/erase one explicit scratch group" OFF)
option(LOADER_SELF_UPDATE "Explicit verified CODE472 update at fixed LBA2048" OFF)
if(LOADER_SELF_UPDATE)
    if(NOT LOADER_COLD_RW_TEST)
        message(FATAL_ERROR "LOADER_SELF_UPDATE requires validated cold RW configuration")
    endif()
    list(APPEND emmc_write_flags -DLOADER_SELF_UPDATE=1)
endif()
if(LOADER_COLD_RW_TEST)
    if(NOT DDR_EMMC_BOOT OR NOT DDR_LARGE_SRAM OR (NOT LOADER_IRAM AND NOT LOADER_DDR_RESIDENT) OR
       NOT LOADER_USB_MST23 OR NOT LOADER_USB_DMA_DDR OR LOADER_USB_LEGACY OR LOADER_DISPLAY)
        message(FATAL_ERROR "Cold RW test requires resident loader + DDR USB DMA + MST23, no legacy USB or resident display")
    endif()
    if(NOT EMMC_WRITE_TEST_LBA STREQUAL "65536" OR NOT EMMC_WL_SECTORS STREQUAL "1024" OR
       NOT EMMC_ERASE_TEST_LBA STREQUAL "65536" OR EMMC_ERASE_FULL_USER OR
       EMMC_WRITE_BOOT_AREA OR EMMC_ERASE_BOOT_AREA)
        message(FATAL_ERROR "Cold RW test permits only LBA 65536..66559, no boot-area or full erase")
    endif()
    if(NOT EMMC_HS200 OR NOT EMMC_WL_FAST_VERIFY OR EMMC_WL_CACHE_VERIFY)
        message(FATAL_ERROR "Cold RW test requires HS200 and batch verification without scoped MMU/DCache")
    endif()
    list(APPEND emmc_write_flags -DLOADER_COLD_RW_TEST=1)
    message(STATUS "Cold RW scratch: LBA 65536..66559 (512 KiB), erase group must be 1024 sectors")
endif()
if(LOADER_USB_DMA_DDR AND ((NOT LOADER_IRAM AND NOT LOADER_DDR_RESIDENT) OR NOT LOADER_USB_MST23))
    message(FATAL_ERROR "LOADER_USB_DMA_DDR requires resident loader and MST23")
endif()
if(LOADER_USB_MST23)
    if(NOT DDR_EMMC_BOOT OR LOADER_USB_LEGACY)
        message(FATAL_ERROR "LOADER_USB_MST23 requires autonomous nonlegacy boot")
    endif()
    if(NOT LOADER_COLD_RW_TEST AND (EMMC_WL_SECTORS GREATER 0 OR NOT EMMC_WRITE_TEST_LBA STREQUAL "" OR NOT EMMC_ERASE_TEST_LBA STREQUAL ""))
        message(FATAL_ERROR "LOADER_USB_MST23 write/erase requires explicit LOADER_COLD_RW_TEST")
    endif()
endif()
# 仅 CODE472 的可选版本标记，便于验证异版本 USB 自更新。
set(LOADER_BUILD_TAG "" CACHE STRING "Optional CODE472 UART build tag")
set(loader_tag_flags "")
if(NOT LOADER_BUILD_TAG STREQUAL "")
    string(LENGTH "${LOADER_BUILD_TAG}" loader_tag_len)
    if(loader_tag_len GREATER 48 OR NOT LOADER_BUILD_TAG MATCHES "^[A-Za-z0-9_.-]+$")
        message(FATAL_ERROR "LOADER_BUILD_TAG must be <=48 ASCII alphanumeric/._- characters")
    endif()
    list(APPEND loader_tag_flags "-DLOADER_BUILD_TAG=\"${LOADER_BUILD_TAG}\"")
endif()
set(loader_link "${P}/probe.ld")
set(loader_link_flags "")
if(LOADER_DDR_RESIDENT)
    if(LOADER_IRAM OR NOT DDR_EMMC_BOOT OR NOT DDR_LARGE_SRAM OR
       NOT LOADER_USB_MST23 OR NOT LOADER_USB_DMA_DDR OR NOT LOADER_COLD_RW_TEST)
        message(FATAL_ERROR "DDR resident requires the explicit autonomous cold RW profile, IRAM=OFF")
    endif()
    set(loader_link "${P}/probe-ddr.ld")
    list(APPEND loader_link_flags
        "-Wl,--defsym=__ddr_image_base=${LM_DDR_IMAGE_BASE}"
        "-Wl,--defsym=__ddr_image_max=${loader_image_limit}"
        "-Wl,--defsym=__ddr_bss_end=${LM_DDR_BSS_END}"
        "-Wl,--defsym=__ddr_stack_top=${LM_DDR_STACK_TOP}")
endif()
if(LOADER_IRAM)
    if(NOT DDR_LARGE_SRAM OR NOT DDR_EMMC_BOOT OR LOADER_USB_LEGACY)
        message(FATAL_ERROR "LOADER_IRAM requires DDR_LARGE_SRAM=ON, DDR_EMMC_BOOT=ON, LOADER_USB_LEGACY=OFF")
    endif()
    if(NOT LOADER_COLD_RW_TEST AND (EMMC_WL_SECTORS GREATER 0 OR NOT EMMC_WRITE_TEST_LBA STREQUAL "" OR NOT EMMC_ERASE_TEST_LBA STREQUAL ""))
        message(FATAL_ERROR "LOADER_IRAM write/erase requires explicit LOADER_COLD_RW_TEST")
    endif()
    set(loader_link "${P}/probe-iram.ld")
endif()
compile_object(loader_entry loader "${P}/entry.S" FLAGS -Demmc_probe_main=usb_main ${loader_resident_flag} "-DLOADER_IRAM=$<BOOL:${LOADER_IRAM}>")
compile_object(mmu_probe loader "${P}/mmu_probe.S")
set(loader_objects "${loader_entry}" "${mmu_probe}")
foreach(src "${ROOT}/drivers/usb/usb_rock_emmc472.c"
    "${ROOT}/drivers/usb/rk3588_usb2_hw.c" "${ROOT}/drivers/usb/usb_bot.c" "${ROOT}/drivers/usb/usb_descriptors.c" "${ROOT}/drivers/usb/dwc3_ep.c" "${P}/main.c" "${P}/mmu_layout.c"
    "${E}/rk3588_emmc.c" "${E}/rk3588_sdhci.c" "${E}/rk3588_mmc_card.c" "${MEMOPS}")
    compile_object(obj loader "${src}" FLAGS ${FREESTANDING} ${ABS_FLAGS} ${loader_resident_flag} -ffunction-sections -fdata-sections ${loader_tag_flags} "-DLOADER_VERBOSE_LOG=$<BOOL:${LOADER_VERBOSE_LOG}>" "-DEMMC_SPEED_TEST=${EMMC_SPEED_TEST}" "-DEMMC_MULTI_READ=$<BOOL:${EMMC_MULTI_READ}>" "-DEMMC_ADMA2=$<BOOL:${EMMC_ADMA2}>" "-DEMMC_ADMA_FAST=$<BOOL:${EMMC_ADMA_FAST}>" "-DEMMC_HS200=$<BOOL:${EMMC_HS200}>" ${emmc_write_flags} "-DLOADER_DISPLAY=$<BOOL:${LOADER_DISPLAY}>" "-DLOADER_USB_LEGACY=$<BOOL:${LOADER_USB_LEGACY}>" "-DLOADER_IRAM=$<BOOL:${LOADER_IRAM}>" "-DLOADER_USB_MST23=$<BOOL:${LOADER_USB_MST23}>" "-DLOADER_USB_DMA_DDR=$<BOOL:${LOADER_USB_DMA_DDR}>" "-I${E}" "-I${P}" "-I${ROOT}/include" "-I${M}/include")
    list(APPEND loader_objects "${obj}")
endforeach()
if(LOADER_DISPLAY)
    compile_object(resident_display loader "${M}/runtime/ebf410125.c"
        FLAGS ${FREESTANDING} ${ABS_FLAGS} "-I${M}/include")
    list(APPEND loader_objects "${resident_display}")
endif()
list(SORT loader_objects)
set(loader_elf "${OBJ}/code472.elf")
add_custom_command(OUTPUT "${loader_elf}"
    COMMAND "${AARCH64_CC}" -nostdlib -static -no-pie
        "-Wl,--gc-sections,--build-id=none,--no-undefined,-T,${loader_link},-Map,${OBJ}/code472.map" ${loader_link_flags}
        ${loader_objects} -o "${loader_elf}"
    DEPENDS ${loader_objects} "${loader_link}" VERBATIM)
raw_binary(code472 "${loader_elf}" ${loader_image_limit} raw)
set(emmc_payload "")
if(DDR_EMMC_BOOT)
    add_custom_command(OUTPUT "${OUT}/loader-payload.bin"
        COMMAND "${Python3_EXECUTABLE}" "${ROOT}/tools/pack-loader-payload.py"
            "${OUT}/code472.bin" "${OUT}/loader-payload.bin" --limit ${loader_image_limit}
        DEPENDS "${OUT}/code472.bin" "${ROOT}/tools/pack-loader-payload.py" VERBATIM)
    set(emmc_payload "${OUT}/loader-payload.bin")
    add_custom_target(emmc-payload DEPENDS "${emmc_payload}")
    add_custom_command(OUTPUT "${OUT}/idbloader.img"
        COMMAND "${Python3_EXECUTABLE}" "${ROOT}/tools/pack-idb.py"
            "${OUT}/code471.bin" "${OUT}/idbloader.img"
        DEPENDS "${OUT}/code471.bin" "${ROOT}/tools/pack-idb.py" VERBATIM)
    add_custom_target(idb-image DEPENDS "${OUT}/idbloader.img")
    list(APPEND emmc_payload "${OUT}/idbloader.img")
endif()

# 单镜像仅作为 MaskROM 下载产物，绝不替换独立 CODE471/IDB。
option(LOADER_SINGLE_IMAGE "Build standalone MaskROM loader.bin with embedded CODE472" OFF)
set(single_image "")
if(LOADER_SINGLE_IMAGE)
    if(NOT DDR_EMMC_BOOT OR NOT DDR_LARGE_SRAM OR (NOT LOADER_IRAM AND NOT LOADER_DDR_RESIDENT) OR
       NOT LOADER_USB_MST23 OR NOT LOADER_USB_DMA_DDR)
        message(FATAL_ERROR "LOADER_SINGLE_IMAGE requires autonomous IRAM + DDR DMA + MST23 configuration")
    endif()
    set(single_blob "${OBJ}/single-payload.S")
    file(GENERATE OUTPUT "${single_blob}" CONTENT
".section .single_payload,\"a\",%progbits\n.balign 4\n.incbin \"${OUT}/loader-payload.bin\"\n")
    compile_object(single_payload single "${single_blob}" DEPENDS "${OUT}/loader-payload.bin")
    compile_object(single_main single "${ROOT}/loader/boot.c" FLAGS ${FREESTANDING} ${ABS_FLAGS}
        -flto -ffunction-sections -fdata-sections -DVENDOR1848_PREFIX -DDDR_RETURN_ROM -DDDR_SINGLE_IMAGE ${ddr_extra} ${ddr_profile}
        "-I${D}/core" "-I${D}/vendor" "-I${D}" "-I${D}/physical")
    compile_object(single_handoff single "${ROOT}/loader/single_boot.c" FLAGS ${FREESTANDING} ${ABS_FLAGS}
        -flto -ffunction-sections -fdata-sections ${loader_resident_flag} "-I${ROOT}/include")
    set(single_objects ${ddr_objects})
    list(REMOVE_ITEM single_objects "${OBJ}/ddr/boot.o")
    list(APPEND single_objects "${single_main}" "${single_handoff}" "${single_payload}")
    list(SORT single_objects)
    set(single_elf "${OBJ}/loader.elf")
    set(single_link "${ROOT}/loader/physical-single.ld")
    add_custom_command(OUTPUT "${single_elf}"
        COMMAND "${AARCH64_CC}" -Os -flto -nostdlib -static -no-pie -mgeneral-regs-only ${ddr_extra}
            -Wl,--gc-sections,--build-id=none,--no-undefined
            "-Wl,-T,${single_link},-Map,${OBJ}/loader.map"
            ${single_objects} -o "${single_elf}"
        DEPENDS ${single_objects} "${single_link}" VERBATIM)
    raw_binary(loader "${single_elf}" 524288 raw)
    set(single_image "${OUT}/loader.bin")
    add_custom_target(single-loader DEPENDS "${single_image}")
endif()

# 普通应用、eMMC 测试应用。
foreach(name hello emmc)
    if(name STREQUAL "hello")
        set(kind 0)
    else()
        set(kind 2)
    endif()
    compile_object(entry "app-${name}" "${A}/entry.S" FLAGS "-DAPP_KIND=${kind}")
    compile_object(main "app-${name}" "${A}/${name}.c" FLAGS ${FREESTANDING} -fpie)
    set(elf "${OBJ}/${name}.elf")
    add_custom_command(OUTPUT "${elf}"
        COMMAND "${AARCH64_LD}" -T "${A}/link.ld" "${entry}" "${main}" -o "${elf}"
        DEPENDS "${entry}" "${main}" "${A}/link.ld" VERBATIM)
    raw_binary("${name}" "${elf}" 65536 "${kind}")
endforeach()

# MIPI：原生 C 实机验证版本，复用通用 DAP1 入口。
compile_object(mipi_entry mipi-c "${A}/entry.S" FLAGS -DAPP_KIND=1)
compile_object(mipi_main mipi-c "${A}/mipi.c" FLAGS ${FREESTANDING} -fpie
    -ffixed-x18 -fno-tree-loop-distribute-patterns "-I${M}/include" "-I${ROOT}/include")
compile_object(mipi_driver mipi "${M}/runtime/ebf410125.c" FLAGS ${FREESTANDING} -fpie
    -ffixed-x18 -fno-tree-loop-distribute-patterns "-I${M}/include")
compile_object(mipi_draw mipi "${M}/src/fb_draw.c" FLAGS ${FREESTANDING} -fpie
    -ffixed-x18 -fno-tree-loop-distribute-patterns "-I${M}/include")
compile_object(mipi_mem mipi "${MEMOPS}" FLAGS ${FREESTANDING} -fpie
    -ffixed-x18 -fno-tree-loop-distribute-patterns)
set(mipi_elf "${OBJ}/mipi.elf")
add_custom_command(OUTPUT "${mipi_elf}"
    COMMAND "${AARCH64_LD}" -T "${A}/link.ld"
        "${mipi_entry}" "${mipi_main}" "${mipi_driver}" "${mipi_draw}" "${mipi_mem}" -o "${mipi_elf}"
    DEPENDS "${mipi_entry}" "${mipi_main}" "${mipi_driver}" "${mipi_draw}" "${mipi_mem}" "${A}/link.ld"
    VERBATIM)
raw_binary(mipi "${mipi_elf}" 65536 1)
add_custom_target(mipi-app DEPENDS "${OUT}/mipi.bin")

# 纯绘图应用，复用普通应用槽；不携带显示硬件驱动。
compile_object(graphics_entry graphics "${A}/entry.S" FLAGS -DAPP_KIND=0)
compile_object(graphics_main graphics "${A}/display_demo.c" FLAGS ${FREESTANDING} -fpie
    -ffixed-x18 -fno-tree-loop-distribute-patterns "-I${ROOT}/include" "-I${M}/include")
set(graphics_elf "${OBJ}/display_demo.elf")
add_custom_command(OUTPUT "${graphics_elf}"
    COMMAND "${AARCH64_LD}" -T "${A}/link.ld" "${graphics_entry}" "${graphics_main}" "${mipi_draw}" "${mipi_mem}" -o "${graphics_elf}"
    DEPENDS "${graphics_entry}" "${graphics_main}" "${mipi_draw}" "${mipi_mem}" "${A}/link.ld"
    VERBATIM)
raw_binary(display_demo "${graphics_elf}" 65536 0)

# 自动打包冷启动镜像；直连实验只生成原始镜像，禁止误用 db。
set(packed_loader "")
if(NOT DDR_NO_RETURN)
add_custom_command(OUTPUT "${OUT}/rk3588-loader.bin"
    COMMAND "${CMAKE_COMMAND}" "-DRKBIN=${R}" "-DDDR_BIN=${OUT}/code471.bin"
        "-DUSB_BIN=${OUT}/code472.bin" "-DLOADER_BIN=${OUT}/rk3588-loader.bin"
        "-DINI_FILE=${OBJ}/loader.ini" -P "${ROOT}/cmake/PackLoader.cmake"
    DEPENDS "${OUT}/code471.bin" "${OUT}/code472.bin"
        "${R}/RKBOOT/RK3588MINIALL.ini" "${R}/tools/boot_merger" "${ROOT}/cmake/PackLoader.cmake"
    BYPRODUCTS "${OBJ}/loader.ini" VERBATIM)
    set(packed_loader "${OUT}/rk3588-loader.bin")
endif()

# 独立构建两个启动阶段；保留原始二进制文件名及现有固件目标。
add_custom_target(loader-firmware DEPENDS "${OUT}/code471.bin")
add_custom_target(os-firmware DEPENDS "${OUT}/code472.bin")

add_custom_target(firmware ALL DEPENDS
    ${packed_loader} ${emmc_payload} ${single_image} "${OUT}/code471.bin" "${OUT}/code472.bin"
    "${OUT}/hello.bin" "${OUT}/emmc.bin" "${OUT}/mipi.bin" "${OUT}/display_demo.bin")
message(STATUS "GNU cross compiler: ${AARCH64_CC}")
message(STATUS "All firmware output: ${OUT}")
