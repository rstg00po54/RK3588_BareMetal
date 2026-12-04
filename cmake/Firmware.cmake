# Shared compile profiles. Object libraries keep firmware variants independent.
add_library(firmware_c INTERFACE)
target_compile_options(firmware_c INTERFACE
    "$<$<COMPILE_LANGUAGE:C>:-Os;-std=c11;-ffreestanding;-fno-builtin;-fno-stack-protector;-fno-unwind-tables;-fno-asynchronous-unwind-tables;-mgeneral-regs-only;-mstrict-align;-Wall;-Wextra;-Werror>")

add_library(firmware_absolute INTERFACE)
target_link_libraries(firmware_absolute INTERFACE firmware_c)
target_compile_options(firmware_absolute INTERFACE
    "$<$<COMPILE_LANGUAGE:C>:-fno-pie;-fno-pic>")

add_library(firmware_sections INTERFACE)
target_compile_options(firmware_sections INTERFACE
    "$<$<COMPILE_LANGUAGE:C>:-ffunction-sections;-fdata-sections>")

add_library(firmware_lto INTERFACE)
target_compile_options(firmware_lto INTERFACE "$<$<COMPILE_LANGUAGE:C>:-flto>")
target_link_options(firmware_lto INTERFACE -Os -flto -mgeneral-regs-only)

add_library(firmware_app INTERFACE)
target_link_libraries(firmware_app INTERFACE firmware_c)
target_compile_options(firmware_app INTERFACE "$<$<COMPILE_LANGUAGE:C>:-fpie>")

add_library(firmware_graphics INTERFACE)
target_link_libraries(firmware_graphics INTERFACE firmware_app)
target_compile_options(firmware_graphics INTERFACE
    "$<$<COMPILE_LANGUAGE:C>:-ffixed-x18;-fno-tree-loop-distribute-patterns>")

add_library(firmware_headers INTERFACE)
target_include_directories(firmware_headers INTERFACE "${SRC}/include")

# Link with the real compiler driver (GNU LTO plugin); script changes force relink.
function(firmware_link target image script)
    set_target_properties(${target} PROPERTIES
        OUTPUT_NAME "${image}" SUFFIX ".elf" RUNTIME_OUTPUT_DIRECTORY "${OBJ}")
    target_link_options(${target} PRIVATE -nostdlib -static -no-pie
        -Wl,--build-id=none "-Wl,-T,${script},-Map,${OBJ}/${image}.map" ${ARGN})
    set_property(TARGET ${target} APPEND PROPERTY LINK_DEPENDS "${script}")
endfunction()

# Each binary has a single owner target; deleting a .bin also regenerates it.
function(firmware_binary target elf image limit kind)
    set(raw "${OBJ}/${image}.raw")
    set(binary "${OUT}/${image}.bin")
    add_custom_command(OUTPUT "${binary}"
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${OUT}" "${OBJ}"
        COMMAND "${CMAKE_OBJCOPY}" -O binary "$<TARGET_FILE:${elf}>" "${raw}"
        COMMAND "${Python3_EXECUTABLE}" "${ROOT}/cmake/check-bin.py"
            "${raw}" "${binary}" "${limit}" "${kind}"
        DEPENDS ${elf} "${ROOT}/cmake/check-bin.py"
        BYPRODUCTS "${raw}" VERBATIM)
    add_custom_target(${target} DEPENDS "${binary}")
endfunction()
