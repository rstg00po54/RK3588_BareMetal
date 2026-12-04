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
set(ddr_link "${SRC}/loader/physical.ld")
set(ddr_limit 65536)
if(DDR_LARGE_SRAM)
    if(NOT DDR_NO_RETURN)
        message(FATAL_ERROR "Large SRAM experiment requires DDR_NO_RETURN=ON")
    endif()
    set(ddr_link "${SRC}/loader/physical-large.ld")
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

# DDR 执行探针、内存操作与训练对象。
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
compile_object(ddr_mem ddr "${MEMOPS}"
    FLAGS -Os -std=c11 -ffreestanding -fno-builtin ${ABS_FLAGS} -mgeneral-regs-only -mstrict-align)
file(GLOB core CONFIGURE_DEPENDS "${D}/core/*.c")
list(FILTER core EXCLUDE REGEX "/vendor1848_[^/]*\\.c$")
file(GLOB vendor CONFIGURE_DEPENDS "${D}/vendor/vendor1848_*.c")
set(ddr_objects "${blob_obj}" "${ddr_mem}")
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
compile_object(ddr_access ddr "${D}/physical/access.c" FLAGS ${FREESTANDING} ${ABS_FLAGS}
    -flto -ffunction-sections -fdata-sections -DVENDOR1848_PREFIX -DDDR_RETURN_ROM ${ddr_extra} ${ddr_profile}
    "-I${D}/core" "-I${D}/vendor" "-I${D}" "-I${D}/physical")
list(APPEND ddr_objects "${ddr_access}")

# 同一 memops 实现按应用 ABI 单独编译。
function(compile_app_memops result)
    compile_object(mem mipi "${MEMOPS}" FLAGS ${FREESTANDING} -fpie
        -ffixed-x18 -fno-tree-loop-distribute-patterns)
    set(${result} "${mem}" PARENT_SCOPE)
endfunction()

function(compile_os_memops result)
    compile_object(mem loader "${MEMOPS}" FLAGS ${ARGN})
    set(${result} "${mem}" PARENT_SCOPE)
endfunction()
