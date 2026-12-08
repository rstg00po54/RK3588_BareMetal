target_sources(os PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/service.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/transport.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/control.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/bulk.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/codec.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/diagnostics.c")
