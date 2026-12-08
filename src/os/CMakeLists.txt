add_executable(os arch/arm64/entry.S app_manager.c)
set_source_files_properties(arch/arm64/entry.S PROPERTIES
    COMPILE_DEFINITIONS emmc_probe_main=usb_main)

target_link_libraries(os PRIVATE os_config
    emmc_runtime usb_driver os_memops)
if(LOADER_DISPLAY)
    target_link_libraries(os PRIVATE display_resident)
endif()

add_subdirectory(kernel)
add_subdirectory(log)
add_subdirectory(mmu)
add_subdirectory(rockusb)
add_subdirectory(shell)
add_subdirectory(fs)

firmware_link(os os "${CMAKE_CURRENT_SOURCE_DIR}/kernel/os.ld"
    -Wl,--gc-sections,--no-undefined
    "-Wl,--defsym=__ddr_image_base=${LM_DDR_IMAGE_BASE}"
    "-Wl,--defsym=__ddr_image_max=${loader_image_limit}"
    "-Wl,--defsym=__ddr_bss_end=${LM_DDR_BSS_END}"
    "-Wl,--defsym=__ddr_stack_top=${LM_DDR_STACK_TOP}")
firmware_binary(os-firmware os os ${loader_image_limit} raw)
