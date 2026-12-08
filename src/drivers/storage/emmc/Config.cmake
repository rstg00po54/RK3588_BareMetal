# OS 固定使用已实测的 HS200 + ADMA2；启动期 PIO 独立配置。
add_library(emmc_config INTERFACE)
target_compile_definitions(emmc_config INTERFACE
    EMMC_SPEED_TEST=2
    EMMC_MULTI_READ=1
    EMMC_ADMA2=1
    EMMC_ADMA_FAST=1
    EMMC_HS200=1)

# Runtime storage is read/write/erase by default. The private legacy
# test command retains its scratch address; normal LBA I/O does not use it.
target_compile_definitions(emmc_config INTERFACE
    RK3588_EMMC_WRITE_TEST=1
    EMMC_WRITE_TEST_LBA=65536u
    EMMC_WL_SECTORS=128u
    EMMC_WL_FAST_VERIFY=1
    EMMC_WL_TUNED_VERIFY=1
    EMMC_ERASE_TEST=1
    EMMC_ERASE_TEST_LBA=65536u)
