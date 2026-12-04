/* CODE472 最小入口：PIC 复制到 DDR 链接地址。
 * 不依赖 BootROM 栈，未开启 MMU 或数据缓存，不返回 BootROM。 */
.section .text.boot,"ax",%progbits
.global _start
_start:
    msr daifset, #0xf
    mov x19, x0
    mov x20, x1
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
    /* Both source and destination are 4KiB aligned; no ADR +/-1MiB cap. */
    adrp x2, __image_end
    add x2, x2, :lo12:__image_end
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
    ldr x0, =__loader_stack_top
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
    ldr x0, =loader_boot_cookie
    str w19, [x0]
    ldr x0, =loader_boot_limit
    str w20, [x0]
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
