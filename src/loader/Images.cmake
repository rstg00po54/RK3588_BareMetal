# Independent storage packaging; the raw loader and OS are never linked together.
add_custom_command(OUTPUT "${OUT}/os.img"
    COMMAND "${Python3_EXECUTABLE}" "${ROOT}/tools/pack-loader-payload.py"
        "${OUT}/os.bin" "${OUT}/os.img" --limit ${loader_image_limit}
    DEPENDS os-firmware "${OUT}/os.bin" "${ROOT}/tools/pack-loader-payload.py"
    VERBATIM)
add_custom_target(emmc-payload DEPENDS "${OUT}/os.img")

add_custom_command(OUTPUT "${OUT}/loader.img"
    COMMAND "${Python3_EXECUTABLE}" "${ROOT}/tools/pack-idb.py"
        "${OUT}/loader.bin" "${OUT}/loader.img"
    DEPENDS loader-firmware "${OUT}/loader.bin" "${ROOT}/tools/pack-idb.py"
    VERBATIM)
add_custom_target(idb-image DEPENDS "${OUT}/loader.img")
