# Validate memory and storage configuration before creating any targets.
include(include/CMakeLists.txt)
include(drivers/storage/emmc/Config.cmake)
include(os/Config.cmake)

add_subdirectory(drivers)
add_subdirectory(os)
add_subdirectory(loader)
add_subdirectory(apps)
