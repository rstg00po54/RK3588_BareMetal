target_sources(os PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/../rockusb.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/hardware.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/endpoints.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/statistics.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/shell_commands.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/hotload_commands.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/write_test.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/bulk_protocol.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/control_events.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/log.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/reboot.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/performance.c")
