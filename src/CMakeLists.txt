# 使用 include 保持自定义固件对象生成与链接规则在同一目录作用域。
# 公共配置及驱动规则在各自源码目录，按依赖顺序装配。
include("${SRC}/drivers/CMakeLists.txt")
include("${SRC}/include/CMakeLists.txt")
include("${SRC}/os/rockusb/CMakeLists.txt")
include("${SRC}/loader/CMakeLists.txt")
include("${SRC}/os/CMakeLists.txt")
include("${SRC}/loader/Images.cmake")
include("${SRC}/apps/CMakeLists.txt")
include("${ROOT}/cmake/PackCompat.cmake")
