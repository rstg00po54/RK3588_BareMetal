# OS 固定使用已实测的 HS200 + ADMA2；启动期 PIO 独立配置。
add_library(emmc_config INTERFACE)
target_compile_definitions(emmc_config INTERFACE
    EMMC_SPEED_TEST=2
    EMMC_MULTI_READ=1
    EMMC_ADMA2=1
    EMMC_ADMA_FAST=1
    EMMC_HS200=1)

# 仅允许显式启用固定 scratch 窗口；不提供启动区或整盘写擦配置。
option(LOADER_COLD_RW_TEST "Enable scratch write/erase (LBA 65536..66559)" OFF)
if(LOADER_COLD_RW_TEST)
    target_compile_definitions(emmc_config INTERFACE
        LOADER_COLD_RW_TEST=1
        RK3588_EMMC_WRITE_TEST=1
        EMMC_WRITE_TEST_LBA=65536u
        EMMC_WL_SECTORS=1024u
        EMMC_WL_FAST_VERIFY=1
        EMMC_WL_TUNED_VERIFY=1
        EMMC_ERASE_TEST=1
        EMMC_ERASE_TEST_LBA=65536u)
    message(STATUS "eMMC scratch: LBA 65536..66559 (512 KiB), erase group must be 1024 sectors")
endif()
