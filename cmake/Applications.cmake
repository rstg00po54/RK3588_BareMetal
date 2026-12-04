# 普通应用、eMMC 测试应用。
foreach(name hello emmc)
    if(name STREQUAL "hello")
        set(kind 0)
    else()
        set(kind 2)
    endif()
    compile_object(entry "app-${name}" "${A}/entry.S" FLAGS "-DAPP_KIND=${kind}")
    compile_object(main "app-${name}" "${A}/${name}.c" FLAGS ${FREESTANDING} -fpie)
    set(elf "${OBJ}/${name}.elf")
    add_custom_command(OUTPUT "${elf}"
        COMMAND "${AARCH64_LD}" -T "${A}/link.ld" "${entry}" "${main}" -o "${elf}"
        DEPENDS "${entry}" "${main}" "${A}/link.ld" VERBATIM)
    raw_binary("${name}" "${elf}" 65536 "${kind}")
endforeach()

# MIPI：原生 C 实机验证版本，复用通用 DAP1 入口。
compile_object(mipi_entry mipi-c "${A}/entry.S" FLAGS -DAPP_KIND=1)
compile_object(mipi_main mipi-c "${A}/mipi.c" FLAGS ${FREESTANDING} -fpie
    -ffixed-x18 -fno-tree-loop-distribute-patterns "-I${M}/include" "-I${ROOT}/include")
compile_object(mipi_driver mipi "${M}/runtime/ebf410125.c" FLAGS ${FREESTANDING} -fpie
    -ffixed-x18 -fno-tree-loop-distribute-patterns "-I${M}/include")
compile_object(mipi_draw mipi "${M}/src/fb_draw.c" FLAGS ${FREESTANDING} -fpie
    -ffixed-x18 -fno-tree-loop-distribute-patterns "-I${M}/include")
compile_object(mipi_mem mipi "${MEMOPS}" FLAGS ${FREESTANDING} -fpie
    -ffixed-x18 -fno-tree-loop-distribute-patterns)
set(mipi_elf "${OBJ}/mipi.elf")
add_custom_command(OUTPUT "${mipi_elf}"
    COMMAND "${AARCH64_LD}" -T "${A}/link.ld"
        "${mipi_entry}" "${mipi_main}" "${mipi_driver}" "${mipi_draw}" "${mipi_mem}" -o "${mipi_elf}"
    DEPENDS "${mipi_entry}" "${mipi_main}" "${mipi_driver}" "${mipi_draw}" "${mipi_mem}" "${A}/link.ld"
    VERBATIM)
raw_binary(mipi "${mipi_elf}" 65536 1)
add_custom_target(mipi-app DEPENDS "${OUT}/mipi.bin")

# 纯绘图应用，复用普通应用槽；不携带显示硬件驱动。
compile_object(graphics_entry graphics "${A}/entry.S" FLAGS -DAPP_KIND=0)
compile_object(graphics_main graphics "${A}/display_demo.c" FLAGS ${FREESTANDING} -fpie
    -ffixed-x18 -fno-tree-loop-distribute-patterns "-I${ROOT}/include" "-I${M}/include")
set(graphics_elf "${OBJ}/display_demo.elf")
add_custom_command(OUTPUT "${graphics_elf}"
    COMMAND "${AARCH64_LD}" -T "${A}/link.ld" "${graphics_entry}" "${graphics_main}" "${mipi_draw}" "${mipi_mem}" -o "${graphics_elf}"
    DEPENDS "${graphics_entry}" "${graphics_main}" "${mipi_draw}" "${mipi_mem}" "${A}/link.ld"
    VERBATIM)
raw_binary(display_demo "${graphics_elf}" 65536 0)
