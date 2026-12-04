# 自研 DDR CODE471：保持原构建的 stage2、LTO、对象字典序。
compile_object(ddr_entry ddr "${SRC}/loader/entry.S"
    FLAGS -DDDR_RETURN_ROM -DDDR1848_COMPACT_VECTORS ${ddr_profile})
list(APPEND ddr_objects "${ddr_entry}")
compile_object(boot_obj ddr "${SRC}/loader/boot.c" FLAGS ${FREESTANDING} ${ABS_FLAGS}
    -flto -ffunction-sections -fdata-sections -DVENDOR1848_PREFIX -DDDR_RETURN_ROM ${ddr_extra} ${ddr_profile}
    "-I${D}/core" "-I${D}/vendor" "-I${D}" "-I${D}/physical")
list(APPEND ddr_objects "${boot_obj}")
if(DDR_NO_RETURN)
    compile_object(direct_usb ddr "${SRC}/loader/usb_download.c" NAME usb_direct471
        FLAGS ${FREESTANDING} ${ABS_FLAGS} -flto -ffunction-sections -fdata-sections ${ddr_extra} ${ddr_profile})
    list(APPEND ddr_objects "${direct_usb}")
endif()
if(DDR_EMMC_BOOT)
    set(boot_emmc_flags ${FREESTANDING} ${ABS_FLAGS}
        -flto -ffunction-sections -fdata-sections -DDDR_EMMC_BOOT ${loader_resident_flag}
        -DLOADER_VERBOSE_LOG=0 -DEMMC_SPEED_TEST=0 -DEMMC_MULTI_READ=0
        -DEMMC_ADMA2=0 -DEMMC_ADMA_FAST=0 -DEMMC_HS200=0
        "-I${E}" "-I${SRC}/include" "-I${SRC}/os")
    compile_object(flash_obj ddr-emmc "${SRC}/loader/flash_boot.c" FLAGS ${boot_emmc_flags})
    compile_object(probe_obj ddr-emmc "${SRC}/os/main.c" FLAGS ${boot_emmc_flags})
    compile_emmc_objects(emmc_boot_objects ddr-emmc ${boot_emmc_flags})
    list(APPEND ddr_objects "${flash_obj}" "${probe_obj}" ${emmc_boot_objects})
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
