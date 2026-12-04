# Independent RLB1 and IDB images; single-image payload never replaces IDB.
add_custom_command(OUTPUT "${OUT}/loader-payload.bin"
    COMMAND "${Python3_EXECUTABLE}" "${ROOT}/tools/pack-loader-payload.py"
        "${OUT}/code472.bin" "${OUT}/loader-payload.bin" --limit ${loader_image_limit}
    DEPENDS os-firmware "${OUT}/code472.bin" "${ROOT}/tools/pack-loader-payload.py"
    VERBATIM)
add_custom_target(emmc-payload DEPENDS "${OUT}/loader-payload.bin")

add_custom_command(OUTPUT "${OUT}/idbloader.img"
    COMMAND "${Python3_EXECUTABLE}" "${ROOT}/tools/pack-idb.py"
        "${OUT}/code471.bin" "${OUT}/idbloader.img"
    DEPENDS loader-firmware "${OUT}/code471.bin" "${ROOT}/tools/pack-idb.py"
    VERBATIM)
add_custom_target(idb-image DEPENDS "${OUT}/idbloader.img")

if(LOADER_SINGLE_IMAGE)
    set(single_blob "${CMAKE_CURRENT_BINARY_DIR}/single-payload.S")
    file(GENERATE OUTPUT "${single_blob}" CONTENT
".section .single_payload,\"a\",%progbits\n.balign 4\n.incbin \"${OUT}/loader-payload.bin\"\n")
    set_source_files_properties("${single_blob}" PROPERTIES
        OBJECT_DEPENDS "${OUT}/loader-payload.bin")
endif()
