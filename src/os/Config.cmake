# 常驻 OS 配置；eMMC 运行模式及写擦窗口由 emmc_config 管理。
option(LOADER_VERBOSE_LOG "Verbose register and USB protocol logs at boot" OFF)
option(LOADER_DISPLAY "Experimental resident EBF410125 display" OFF)
option(LOADER_SELF_UPDATE "Explicit verified CODE472 update at fixed LBA2048" OFF)

if(LOADER_DISPLAY AND LOADER_COLD_RW_TEST)
    message(FATAL_ERROR "Resident display requires read-only eMMC")
endif()
if(LOADER_SELF_UPDATE AND NOT LOADER_COLD_RW_TEST)
    message(FATAL_ERROR "LOADER_SELF_UPDATE requires explicit scratch write/erase")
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
    firmware_absolute firmware_sections firmware_headers emmc_config)
target_compile_definitions(os_config INTERFACE
    LOADER_DDR_RESIDENT=1 LOADER_IRAM=0 LOADER_USB_LEGACY=0
    LOADER_USB_MST23=1 LOADER_USB_DMA_DDR=1
    LOADER_VERBOSE_LOG=$<BOOL:${LOADER_VERBOSE_LOG}>
    LOADER_DISPLAY=$<BOOL:${LOADER_DISPLAY}>)
if(LOADER_SELF_UPDATE)
    target_compile_definitions(os_config INTERFACE LOADER_SELF_UPDATE=1)
endif()
target_compile_options(os_config INTERFACE ${loader_tag_flags})
target_include_directories(os_config INTERFACE
    "${SRC}/os"
    "${SRC}/drivers/storage/emmc"
    "${SRC}/drivers/display/mipi/include")
