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
