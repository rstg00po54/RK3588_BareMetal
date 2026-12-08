# One SRAM executable for both BootROM download and eMMC IDB.
add_executable(loader entry.S boot.c usb_download.c flash_boot.c flash_storage.c loader_shell.c handoff.c
    "${SRC}/drivers/usb/rk3588_usb2_hw.c")
target_include_directories(loader PRIVATE "${SRC}/drivers/usb")
target_link_libraries(loader PRIVATE ddr_config emmc_pio_config
    ddr_training ddr_memops emmc_pio)
firmware_link(loader loader "${CMAKE_CURRENT_SOURCE_DIR}/link.ld"
    -Wl,--gc-sections,--no-undefined)
firmware_binary(loader-firmware loader loader 524288 raw)
include(Images.cmake)
