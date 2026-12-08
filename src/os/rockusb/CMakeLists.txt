target_sources(os PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/service.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/shell_commands.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/usb_bot.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/usb_descriptors.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/controller_adapter.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/transport.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/statistics.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/hotload_commands.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/write_test.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/bulk_protocol.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/control_events.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/performance.c")
