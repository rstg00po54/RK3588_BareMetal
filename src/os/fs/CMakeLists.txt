if(LOADER_DDR_RESIDENT)
    compile_object(fs_obj loader "${P}/fs/fat32_service.c" FLAGS ${os_compile_flags})
    list(APPEND loader_objects "${fs_obj}")
endif()
