#ifndef SRAM_BOOT_H
#define SRAM_BOOT_H
#include "main_map.h"
#include "main_handoff.h"
/* Caller-owned non-overlapping workspace, not the vendor's fixed addresses. */
#define SRAM_WORK_SIZE 0x3c00u
#define SRAM_H_OFF 0x3440u
#define SRAM_R_OFF 0x3550u
#define SRAM_P_OFF 0x38b0u
#define SRAM_T_OFF 0x3950u
int sram_workspace_prepare(dfs_native *, uint64_t workspace, unsigned size);
int sram_workspace_preflight(dfs_native *, uint64_t workspace, unsigned type);
/* ONLY for model/test backends until the original main's omitted steps are resolved. */
int sram_model_cold(dfs_native *, uint64_t workspace, unsigned size, unsigned type,
                    main_mapped_result *);
#endif
