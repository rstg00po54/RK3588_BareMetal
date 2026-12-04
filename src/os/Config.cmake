# 常驻 Loader CODE472。
option(LOADER_VERBOSE_LOG "Verbose register and USB protocol logs at boot" OFF)
set(LOADER_USB_LEGACY OFF)
option(LOADER_DISPLAY "Experimental resident EBF410125 display" OFF)
if(LOADER_DISPLAY AND (EMMC_WL_SECTORS GREATER 0 OR NOT EMMC_WRITE_TEST_LBA STREQUAL "" OR NOT EMMC_ERASE_TEST_LBA STREQUAL ""))
    message(FATAL_ERROR "Resident display first-stage validation requires read-only eMMC")
endif()
set(LOADER_IRAM OFF)
set(LOADER_USB_MST23 ON)
set(LOADER_USB_DMA_DDR ON)
option(LOADER_COLD_RW_TEST "DDR resident OS: write/erase one explicit scratch group" OFF)
option(LOADER_SELF_UPDATE "Explicit verified CODE472 update at fixed LBA2048" OFF)
if(LOADER_SELF_UPDATE)
    if(NOT LOADER_COLD_RW_TEST)
        message(FATAL_ERROR "LOADER_SELF_UPDATE requires validated cold RW configuration")
    endif()
    list(APPEND emmc_write_flags -DLOADER_SELF_UPDATE=1)
endif()
if(LOADER_COLD_RW_TEST)
    if(LOADER_DISPLAY)
        message(FATAL_ERROR "Cold RW test and resident display must remain separate")
    endif()
    if(NOT EMMC_WRITE_TEST_LBA STREQUAL "65536" OR NOT EMMC_WL_SECTORS STREQUAL "1024" OR
       NOT EMMC_ERASE_TEST_LBA STREQUAL "65536" OR EMMC_ERASE_FULL_USER OR
       EMMC_WRITE_BOOT_AREA OR EMMC_ERASE_BOOT_AREA)
        message(FATAL_ERROR "Cold RW test permits only LBA 65536..66559, no boot-area or full erase")
    endif()
    if(NOT EMMC_HS200 OR NOT EMMC_WL_FAST_VERIFY OR EMMC_WL_CACHE_VERIFY)
        message(FATAL_ERROR "Cold RW test requires HS200 and batch verification without scoped MMU/DCache")
    endif()
    list(APPEND emmc_write_flags -DLOADER_COLD_RW_TEST=1)
    message(STATUS "Cold RW scratch: LBA 65536..66559 (512 KiB), erase group must be 1024 sectors")
endif()
if(NOT LOADER_COLD_RW_TEST AND (EMMC_WL_SECTORS GREATER 0 OR NOT EMMC_WRITE_TEST_LBA STREQUAL "" OR NOT EMMC_ERASE_TEST_LBA STREQUAL ""))
    message(FATAL_ERROR "DDR resident write/erase requires explicit LOADER_COLD_RW_TEST")
endif()
# 仅 CODE472 的可选版本标记，便于验证异版本 USB 自更新。
set(LOADER_BUILD_TAG "" CACHE STRING "Optional CODE472 UART build tag")
set(loader_tag_flags "")
if(NOT LOADER_BUILD_TAG STREQUAL "")
    string(LENGTH "${LOADER_BUILD_TAG}" loader_tag_len)
    if(loader_tag_len GREATER 48 OR NOT LOADER_BUILD_TAG MATCHES "^[A-Za-z0-9_.-]+$")
        message(FATAL_ERROR "LOADER_BUILD_TAG must be <=48 ASCII alphanumeric/._- characters")
    endif()
    list(APPEND loader_tag_flags "-DLOADER_BUILD_TAG=\"${LOADER_BUILD_TAG}\"")
endif()
option(LOADER_SINGLE_IMAGE "Build standalone MaskROM loader.bin with embedded CODE472" OFF)

add_library(os_config INTERFACE)
target_link_libraries(os_config INTERFACE
    firmware_absolute firmware_sections firmware_headers)
target_compile_definitions(os_config INTERFACE
    LOADER_DDR_RESIDENT=1 LOADER_IRAM=0 LOADER_USB_LEGACY=0
    LOADER_USB_MST23=1 LOADER_USB_DMA_DDR=1
    LOADER_VERBOSE_LOG=$<BOOL:${LOADER_VERBOSE_LOG}>
    LOADER_DISPLAY=$<BOOL:${LOADER_DISPLAY}>
    EMMC_SPEED_TEST=${EMMC_SPEED_TEST}
    EMMC_MULTI_READ=$<BOOL:${EMMC_MULTI_READ}>
    EMMC_ADMA2=$<BOOL:${EMMC_ADMA2}>
    EMMC_ADMA_FAST=$<BOOL:${EMMC_ADMA_FAST}>
    EMMC_HS200=$<BOOL:${EMMC_HS200}>)
target_compile_options(os_config INTERFACE ${loader_tag_flags} ${emmc_write_flags})
target_include_directories(os_config INTERFACE
    "${SRC}/os"
    "${SRC}/drivers/storage/emmc"
    "${SRC}/drivers/display/mipi/include")
