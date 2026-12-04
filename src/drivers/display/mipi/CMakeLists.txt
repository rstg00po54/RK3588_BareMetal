# Separate absolute resident driver and position-independent application driver.
if(LOADER_DISPLAY)
    add_library(display_resident OBJECT runtime/ebf410125.c)
    target_link_libraries(display_resident PRIVATE firmware_absolute)
    target_include_directories(display_resident PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")
endif()

add_library(display_app OBJECT runtime/ebf410125.c)
target_link_libraries(display_app PRIVATE firmware_graphics)
target_include_directories(display_app PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")

add_library(display_draw OBJECT src/fb_draw.c)
target_link_libraries(display_draw PRIVATE firmware_graphics)
target_include_directories(display_draw PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")
