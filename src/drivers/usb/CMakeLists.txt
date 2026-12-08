add_library(usb_driver OBJECT
    rk3588_usb2_hw.c
    rk3588_dwc3.c
    usb_bot.c
    usb_descriptors.c
    dwc3_ep.c)
target_link_libraries(usb_driver PRIVATE os_config)
target_include_directories(usb_driver PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
