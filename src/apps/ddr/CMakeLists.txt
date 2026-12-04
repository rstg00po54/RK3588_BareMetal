function(add_ddr_app target image kind main)
    add_executable(${target} entry.S "${main}")
    target_link_libraries(${target} PRIVATE firmware_app)
    target_compile_definitions(${target} PRIVATE APP_KIND=${kind})
    firmware_link(${target} "${image}" "${CMAKE_CURRENT_SOURCE_DIR}/link.ld")
endfunction()

add_ddr_app(hello_app hello 0 hello.c)
firmware_binary(hello-bin hello_app hello 65536 0)

add_ddr_app(emmc_app emmc 2 emmc.c)
firmware_binary(emmc-bin emmc_app emmc 65536 2)

add_ddr_app(mipi_app mipi 1 mipi.c)
target_link_libraries(mipi_app PRIVATE
    firmware_graphics firmware_headers display_app display_draw app_memops)
firmware_binary(mipi-app mipi_app mipi 65536 1)

add_ddr_app(display_demo_app display_demo 0 display_demo.c)
target_link_libraries(display_demo_app PRIVATE
    firmware_graphics firmware_headers display_draw app_memops)
firmware_binary(display-demo-bin display_demo_app display_demo 65536 0)
