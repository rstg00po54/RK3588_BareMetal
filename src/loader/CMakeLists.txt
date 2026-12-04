# Both boot images share the DDR initialization and SRAM entry.
add_library(loader_common OBJECT entry.S boot.c usb_download.c)
target_link_libraries(loader_common PRIVATE ddr_config)

add_executable(loader_flash flash_boot.c handoff_flash.c)
target_link_libraries(loader_flash PRIVATE
    emmc_pio_config loader_common ddr_training ddr_memops emmc_pio)
firmware_link(loader_flash code471 "${CMAKE_CURRENT_SOURCE_DIR}/physical-large.ld"
    -Wl,--gc-sections,--no-undefined)
firmware_binary(loader-firmware loader_flash code471 524288 raw)

include(Images.cmake)

if(LOADER_SINGLE_IMAGE)
    add_executable(loader_single single_boot.c handoff_single.c "${single_blob}")
    target_link_libraries(loader_single PRIVATE
        firmware_absolute firmware_sections firmware_lto firmware_headers
        loader_common ddr_training ddr_memops)
    target_compile_definitions(loader_single PRIVATE LOADER_DDR_RESIDENT=1)
    add_dependencies(loader_single emmc-payload)
    firmware_link(loader_single loader "${CMAKE_CURRENT_SOURCE_DIR}/physical-single.ld"
        -Wl,--gc-sections,--no-undefined)
    firmware_binary(single-loader loader_single loader 524288 raw)
endif()
