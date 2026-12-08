# One storage implementation, separately compiled for boot PIO and runtime DMA.
set(emmc_sources rk3588_emmc.c rk3588_sdhci.c rk3588_mmc_card.c)
add_library(emmc_pio_config INTERFACE)
target_link_libraries(emmc_pio_config INTERFACE
    firmware_absolute firmware_sections firmware_lto firmware_headers)
target_include_directories(emmc_pio_config INTERFACE
    "${CMAKE_CURRENT_SOURCE_DIR}" "${SRC}/os")
target_compile_definitions(emmc_pio_config INTERFACE
    DDR_EMMC_BOOT LOADER_DDR_RESIDENT=1 LOADER_VERBOSE_LOG=0
    EMMC_SPEED_TEST=0 EMMC_MULTI_READ=0 EMMC_ADMA2=0 EMMC_ADMA_FAST=0 EMMC_HS200=0)

option(LOADER_FLASH_WRITE "Enable experimental SRAM fixed-slot PIO flash writes" OFF)
if(LOADER_FLASH_WRITE)
    target_compile_definitions(emmc_pio_config INTERFACE LOADER_FLASH_WRITE=1)
endif()

add_library(emmc_pio OBJECT ${emmc_sources} "${SRC}/os/main.c")
target_link_libraries(emmc_pio PRIVATE emmc_pio_config)

add_library(emmc_runtime OBJECT ${emmc_sources} "${SRC}/os/main.c")
target_link_libraries(emmc_runtime PRIVATE os_config)
