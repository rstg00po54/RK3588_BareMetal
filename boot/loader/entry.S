/* CODE472 最小入口：PIC 复制到链接地址（DDR 或实验 IRAM）。
 * 不依赖 BootROM 栈，未开启 MMU 或数据缓存，不返回 BootROM。 */
.section .text.boot,"ax",%progbits
.global _start
_start:
    msr daifset, #0xf
#if LOADER_DDR_RESIDENT
    mov x19, x0
    mov x20, x1
#endif
    mrs x0, CurrentEL
    cmp x0, #0xc
    b.ne bad
    mrs x0, sctlr_el3
    tbnz x0, #0, bad
    tbnz x0, #2, bad

    adr x0, _start
    ldr x1, =_start
    cmp x0, x1
    b.eq enter
#if LOADER_DDR_RESIDENT
    /* Both source and destination are 4KiB aligned; no ADR +/-1MiB cap. */
    adrp x2, __image_end
    add x2, x2, :lo12:__image_end
#else
    adr x2, __image_end
#endif
1:
    ldr w3, [x0], #4
    str w3, [x1], #4
    cmp x0, x2
    b.lo 1b
    dsb sy
    ic iallu
    dsb sy
    isb
    ldr x0, =enter
    br x0
enter:
#if LOADER_IRAM || LOADER_DDR_RESIDENT
    ldr x0, =__loader_stack_top
#else
    movz x0, #0x1000
    movk x0, #0x0400, lsl #16
#endif
    msr spsel, #1
    mov sp, x0
    ldr x0, =__bss_start
    ldr x1, =__bss_end
2:
    cmp x0, x1
    b.hs 3f
    str xzr, [x0], #8
    b 2b
3:
#if LOADER_DDR_RESIDENT
    ldr x0, =loader_boot_cookie
    str w19, [x0]
    ldr x0, =loader_boot_limit
    str w20, [x0]
#endif
    bl emmc_probe_main
idle:
    wfe
    b idle

/* 入口状态不符合预期，仅打印并停止。 */
bad:
    movz x1, #0xfeb5, lsl #16
    adr x2, bad_msg
4:
    ldrb w0, [x2], #1
    cbz w0, idle
    mov w3, #0x8000
5:
    ldr w4, [x1, #0x14]
    tbnz w4, #5, 6f
    subs w3, w3, #1
    b.ne 5b
    b idle
6:
    str w0, [x1]
    b 4b
bad_msg:
    .asciz "\r\nemmc code472 entry state fail\r\n"
.balign 8
.ltorg
