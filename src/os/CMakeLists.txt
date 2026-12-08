add_executable(os main.c arch/arm64/entry.S arch/arm64/timer.c)

target_link_libraries(os PRIVATE os_config
    emmc_runtime os_memops)
if(LOADER_DISPLAY)
    target_link_libraries(os PRIVATE display_resident)
endif()

add_subdirectory(kernel)
add_subdirectory(log)
add_subdirectory(mmu)
if(OS_ROCKUSB)
    target_link_libraries(os PRIVATE usb_driver)
    add_subdirectory(rockusb)
else()
    target_sources(os PRIVATE rockusb/disabled.c)
endif()
add_subdirectory(shell)
add_subdirectory(fs)

firmware_link(os os "${CMAKE_CURRENT_SOURCE_DIR}/kernel/os.ld"
    -Wl,--gc-sections,--no-undefined
    "-Wl,--defsym=__ddr_image_base=${LM_DDR_IMAGE_BASE}"
    "-Wl,--defsym=__ddr_image_max=${loader_image_limit}"
    "-Wl,--defsym=__ddr_bss_end=${LM_DDR_BSS_END}"
    "-Wl,--defsym=__ddr_stack_top=${LM_DDR_STACK_TOP}")
firmware_binary(os-firmware os os ${loader_image_limit} raw)
