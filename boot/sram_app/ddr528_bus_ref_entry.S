.section .text.boot,"ax",%progbits
.global _start
_start:
    msr daifset, #0xf
    adr x0, msg_start
    bl puts_raw
    mrs x20, CurrentEL
    lsr x0, x20, #2
    add w0, w0, #48
    bl putc_raw
    mov w0, #10
    bl putc_raw
    cmp x20, #12
    b.ne bad_el
    adr x21, _start
    tst x21, #0xfff
    b.ne bad_align
    msr spsel, #1
    adr x0, __stack_top
    mov sp, x0
    adr x0, vectors
    msr vbar_el3, x0
    isb
    adr x0, __bss_start
    adr x1, __bss_end
1:
    cmp x0, x1
    b.hs 2f
    str xzr, [x0], #8
    b 1b
2:
    adr x0, msg_ready
    bl puts_raw
    bl boot_main
3:
    wfe
    b 3b
bad_el:
    adr x0, msg_bad_el
    bl puts_raw
    b 3b
bad_align:
    adr x0, msg_bad_align
    bl puts_raw
    b 3b

/* UART2 early marker; no stack or global state required. */
putc_raw:
    mov w3, w0
    movz x1, #0xfeb5, lsl #16
    mov w2, #0x8000
4:
    ldr w4, [x1, #0x14]
    tbnz w4, #5, 5f
    subs w2, w2, #1
    b.ne 4b
    ret
5:
    str w3, [x1]
    ret
puts_raw:
    mov x22, x30
    mov x19, x0
6:
    ldrb w0, [x19], #1
    cbz w0, 7f
    bl putc_raw
    b 6b
7:
    mov x30, x22
    ret

/* Return 1 on success; recover only a synchronous data abort at this load. */
.global probe32
probe32:
probe_load:
    ldr w2, [x0]
    str w2, [x1]
    mov w0, #1
    ret
probe_fail:
    mov w0, #0
    ret
sync_handler:
    mrs x3, esr_el3
    lsr x3, x3, #26
    cmp x3, #0x25
    b.ne fatal
    mrs x3, elr_el3
    adr x4, probe_load
    cmp x3, x4
    b.ne fatal
    adr x3, probe_fail
    msr elr_el3, x3
    eret
fatal:
    mrs x0, esr_el3
    mrs x1, elr_el3
    mrs x2, far_el3
    b boot_fatal

.balign 2048
vectors:
.macro slot target
    b \target
    .balign 128
.endm
    slot sync_handler
    slot fatal
    slot fatal
    slot fatal
    slot sync_handler
    slot fatal
    slot fatal
    slot fatal
    slot fatal
    slot fatal
    slot fatal
    slot fatal
    slot fatal
    slot fatal
    slot fatal
    slot fatal

.section .rodata
msg_start: .asciz "\r\n[ENTRY] CODE472 start EL="
msg_ready: .asciz "\r\n[ENTRY] EL3 ready; entering read-only probe\r\n"
msg_bad_el: .asciz "\r\n[ENTRY] EL mismatch; stopped\r\n"
msg_bad_align: .asciz "\r\n[ENTRY] load address not 4KiB aligned; stopped\r\n"
