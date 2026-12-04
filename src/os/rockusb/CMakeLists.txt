# RockUSB 运行期服务，仅编译本目录的实现及主入口。
function(compile_rockusb_objects result)
    compile_object(main_obj loader "${P}/rockusb.c" NAME usb_rock_emmc472
        FLAGS "-I${SRC}/drivers/usb" ${ARGN})
    set(objects "${main_obj}")
    foreach(source log.c reboot.c performance.c)
        compile_object(obj loader "${P}/rockusb/${source}" FLAGS ${ARGN})
        list(APPEND objects "${obj}")
    endforeach()
    set(${result} "${objects}" PARENT_SCOPE)
endfunction()
