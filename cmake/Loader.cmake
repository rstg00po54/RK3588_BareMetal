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
    compile_object(direct_usb ddr "${ROOT}/loader/usb_download.c" NAME usb_direct471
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
