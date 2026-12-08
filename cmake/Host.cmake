include(ExternalProject)
enable_testing()

set(host_build "${CMAKE_BINARY_DIR}/host/rkboot")
ExternalProject_Add(rkboot
    SOURCE_DIR "${SRC}/host/rkboot"
    BINARY_DIR "${host_build}"
    CMAKE_ARGS "-DCMAKE_BUILD_TYPE=Debug"
    INSTALL_COMMAND ""
    BUILD_ALWAYS TRUE
    USES_TERMINAL_BUILD TRUE)

# Also expose the native tests at the top-level CTest entry point.
add_test(NAME rkboot_model COMMAND "${host_build}/rkboot" selftest)
add_test(NAME usb_bot_codec COMMAND "${host_build}/usb_bot_test")
add_test(NAME usb_descriptors COMMAND "${host_build}/usb_descriptors_test")
add_test(NAME dwc3_ep_model COMMAND "${host_build}/dwc3_ep_test")
add_test(NAME loader_mmu_model COMMAND "${host_build}/loader_mmu_test")
add_test(NAME fat32_ro_model COMMAND "${host_build}/fat32_ro_test")
add_test(NAME loader_flash_image_model COMMAND "${host_build}/loader_flash_image_test")
add_test(NAME loader_log_stamp_model COMMAND "${host_build}/loader_log_stamp_test")
add_test(NAME kernel_message_model COMMAND "${host_build}/kernel_message_test")
