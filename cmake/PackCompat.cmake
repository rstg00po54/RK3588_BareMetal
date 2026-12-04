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
