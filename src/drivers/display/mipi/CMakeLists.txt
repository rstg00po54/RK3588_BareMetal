# 同一显示实现分别支持 OS 常驻模式与独立应用。
function(compile_resident_display result)
    compile_object(obj loader "${M}/runtime/ebf410125.c"
        FLAGS ${FREESTANDING} ${ABS_FLAGS} "-I${M}/include")
    set(${result} "${obj}" PARENT_SCOPE)
endfunction()

function(compile_mipi_app_drivers driver_result draw_result)
    compile_object(driver mipi "${M}/runtime/ebf410125.c" FLAGS ${FREESTANDING} -fpie
        -ffixed-x18 -fno-tree-loop-distribute-patterns "-I${M}/include")
    compile_object(draw mipi "${M}/src/fb_draw.c" FLAGS ${FREESTANDING} -fpie
        -ffixed-x18 -fno-tree-loop-distribute-patterns "-I${M}/include")
    set(${driver_result} "${driver}" PARENT_SCOPE)
    set(${draw_result} "${draw}" PARENT_SCOPE)
endfunction()
