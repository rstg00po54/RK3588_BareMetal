compile_object(shell_obj loader "${P}/shell/shell.c" FLAGS ${os_compile_flags})
list(APPEND loader_objects "${shell_obj}")
