#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
E=src/drivers/storage/emmc
O=$(mktemp -d)
trap 'rm -rf "$O"' EXIT
CC=${HOST_CC:-cc}
flags='-std=c11 -O2 -Wall -Wextra -Werror'
"$CC" $flags -I"$E" "$E/rk3588_emmc.c" "$E/test_emmc_model.c" -o "$O/emmc"
"$O/emmc"
"$CC" $flags -I"$E" "$E/rk3588_sdhci.c" "$E/test_sdhci_model.c" -o "$O/sdhci"
"$O/sdhci"
"$CC" $flags -I"$E" "$E/rk3588_sdhci.c" "$E/rk3588_mmc_card.c" "$E/test_mmc_card_model.c" -o "$O/card"
"$O/card"
"$CC" $flags -I"$E" "$E/rk3588_sdhci.c" "$E/test_sdhci_multiblock.c" -o "$O/multi"
"$O/multi"
"$CC" $flags -I"$E" "$E/rk3588_sdhci.c" "$E/test_sdhci_adma.c" -o "$O/adma"
"$O/adma"
"$CC" $flags -DRK3588_EMMC_WRITE_TEST=1 -I"$E" "$E/rk3588_sdhci.c" "$E/test_sdhci_write.c" -o "$O/write"
"$O/write"
"$CC" $flags -DEMMC_ERASE_TEST=1 -I"$E" "$E/rk3588_sdhci.c" "$E/test_sdhci_erase.c" -o "$O/erase"
"$O/erase"
