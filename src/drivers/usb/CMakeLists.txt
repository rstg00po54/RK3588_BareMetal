# 公共 USB 协议及硬件驱动：由 OS 传入已校验的配置。
function(compile_usb_objects result)
    set(objects "")
    foreach(source rk3588_usb2_hw.c usb_bot.c usb_descriptors.c dwc3_ep.c)
        compile_object(obj loader "${SRC}/drivers/usb/${source}" FLAGS ${ARGN})
        list(APPEND objects "${obj}")
    endforeach()
    set(${result} "${objects}" PARENT_SCOPE)
endfunction()
