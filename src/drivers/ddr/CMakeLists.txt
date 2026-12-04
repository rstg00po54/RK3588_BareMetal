# Fixed DDR1848 training profile; internal driver macros remain unchanged.
add_library(ddr_config INTERFACE)
target_link_libraries(ddr_config INTERFACE
    firmware_absolute firmware_sections firmware_lto)
target_compile_definitions(ddr_config INTERFACE
    VENDOR1848_PREFIX DDR_RETURN_ROM DDR_LARGE_SRAM DDR_EMMC_BOOT
    DDR_NO_RETURN DDR_RMW_COMPACT DDR_COMPACT DDR_COLD_ONLY)
target_include_directories(ddr_config INTERFACE
    "${CMAKE_CURRENT_SOURCE_DIR}"
    "${CMAKE_CURRENT_SOURCE_DIR}/core"
    "${CMAKE_CURRENT_SOURCE_DIR}/vendor"
    "${CMAKE_CURRENT_SOURCE_DIR}/physical")

add_library(ddr_training OBJECT
    core/adjust.c
    core/channel.c
    core/clock.c
    core/controller.c
    core/ddr.c
    core/dfs.c
    core/map.c
    core/native.c
    core/phy.c
    core/timing.c
    core/training.c
    vendor/vendor1848_50bc.c
    vendor/vendor1848_bridge.c
    vendor/vendor1848_cb78.c
    vendor/vendor1848_delay.c
    vendor/vendor1848_group.c
    vendor/vendor1848_late_channel.c
    vendor/vendor1848_late_entry.c
    vendor/vendor1848_main.c
    vendor/vendor1848_prefix.c
    vendor/vendor1848_scan.c
    vendor/vendor1848_set.c
    vendor/vendor1848_tempmap.c
    vendor/vendor1848_voltage.c
    vendor/vendor1848_vref.c
    physical/access.c)
target_link_libraries(ddr_training PRIVATE ddr_config)

add_library(ddr_memops OBJECT physical/memops.c)
target_compile_options(ddr_memops PRIVATE
    -Os -std=c11 -ffreestanding -fno-builtin -fno-pie -fno-pic
    -mgeneral-regs-only -mstrict-align)

add_library(os_memops OBJECT physical/memops.c)
target_link_libraries(os_memops PRIVATE os_config)

add_library(app_memops OBJECT physical/memops.c)
target_link_libraries(app_memops PRIVATE firmware_graphics)
