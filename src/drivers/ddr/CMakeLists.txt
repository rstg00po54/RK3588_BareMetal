# 正式 DDR1848：固定已实测 V4 compact/cold-only 路径。
# DDR_RETURN_ROM 仅作为驱动内部的原厂参考策略开关，一级 Loader 不返回 ROM。
set(DDR_NO_RETURN ON)
set(DDR_LARGE_SRAM ON)
set(DDR_EMMC_BOOT ON)
set(ddr_link "${SRC}/loader/physical-large.ld")
set(ddr_limit 524288)
set(ddr_extra "")
set(ddr_profile -DDDR_LARGE_SRAM -DDDR_EMMC_BOOT -DDDR_NO_RETURN
    -DDDR_RMW_COMPACT -DDDR_COMPACT -DDDR_COLD_ONLY)

compile_object(ddr_mem ddr "${MEMOPS}"
    FLAGS -Os -std=c11 -ffreestanding -fno-builtin ${ABS_FLAGS} -mgeneral-regs-only -mstrict-align)
file(GLOB core CONFIGURE_DEPENDS "${D}/core/*.c")
list(FILTER core EXCLUDE REGEX "/vendor1848_[^/]*\\.c$")
file(GLOB vendor CONFIGURE_DEPENDS "${D}/vendor/vendor1848_*.c")
set(ddr_objects "${ddr_mem}")
foreach(src IN LISTS core vendor)
    compile_object(obj ddr "${src}" FLAGS ${FREESTANDING} ${ABS_FLAGS}
        -flto -ffunction-sections -fdata-sections -DVENDOR1848_PREFIX -DDDR_RETURN_ROM ${ddr_extra} ${ddr_profile}
        "-I${D}/core" "-I${D}/vendor" "-I${D}" "-I${D}/physical")
    list(APPEND ddr_objects "${obj}")
endforeach()
compile_object(ddr_access ddr "${D}/physical/access.c" FLAGS ${FREESTANDING} ${ABS_FLAGS}
    -flto -ffunction-sections -fdata-sections -DVENDOR1848_PREFIX -DDDR_RETURN_ROM ${ddr_extra} ${ddr_profile}
    "-I${D}/core" "-I${D}/vendor" "-I${D}" "-I${D}/physical")
list(APPEND ddr_objects "${ddr_access}")

# 同一 memops 实现按应用 ABI 单独编译。
function(compile_app_memops result)
    compile_object(mem mipi "${MEMOPS}" FLAGS ${FREESTANDING} -fpie
        -ffixed-x18 -fno-tree-loop-distribute-patterns)
    set(${result} "${mem}" PARENT_SCOPE)
endfunction()

function(compile_os_memops result)
    compile_object(mem loader "${MEMOPS}" FLAGS ${ARGN})
    set(${result} "${mem}" PARENT_SCOPE)
endfunction()
