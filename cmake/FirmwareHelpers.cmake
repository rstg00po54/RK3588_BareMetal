# 每个源文件单独生成对象；头文件依赖由 GCC depfile 提供。
function(compile_object result group source)
    cmake_parse_arguments(C "" "NAME" "FLAGS;DEPENDS" ${ARGN})
    # 迁移源码文件时允许保留原对象名称和链接顺序。
    if(C_NAME)
        set(name "${C_NAME}")
    else()
        get_filename_component(name "${source}" NAME_WE)
    endif()
    set(dir "${OBJ}/${group}")
    file(MAKE_DIRECTORY "${dir}")
    set(obj "${dir}/${name}.o")
    add_custom_command(OUTPUT "${obj}"
        COMMAND "${AARCH64_CC}" ${C_FLAGS} -MMD -MF "${obj}.d" -MT "${obj}" -c "${source}" -o "${obj}"
        DEPENDS "${source}" ${C_DEPENDS}
        DEPFILE "${obj}.d"
        VERBATIM)
    set(${result} "${obj}" PARENT_SCOPE)
endfunction()

function(raw_binary name elf limit kind)
    set(raw "${OBJ}/${name}.raw")
    add_custom_command(OUTPUT "${OUT}/${name}.bin"
        COMMAND "${AARCH64_OBJCOPY}" -O binary ${ARGN} "${elf}" "${raw}"
        COMMAND "${Python3_EXECUTABLE}" "${ROOT}/cmake/check-bin.py" "${raw}" "${OUT}/${name}.bin" "${limit}" "${kind}"
        DEPENDS "${elf}" "${ROOT}/cmake/check-bin.py"
        BYPRODUCTS "${raw}" VERBATIM)
endfunction()
