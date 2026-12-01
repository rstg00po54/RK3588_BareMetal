/* Read-only reference snapshot after stock DDR, CODE472 entry.
 * Position-independent, no stack, inherited UART2. No flash/USB writes. */
.section .text.boot,"ax",%progbits
.global _start
_start:
 msr daifset,#0xf
 movz x19,#0xfeb5,lsl #16
 adr x0,banner
 bl puts
 mrs x0,CurrentEL
 bl hex64
 adr x20,regs
loop:
 ldr x21,[x20],#8
 cbz x21,done
 mov x0,x21
 bl hex64
 ldr w0,[x21]
 bl hex64
 b loop
done:
 adr x0,finish
 bl puts
idle:
 wfe
 b idle
putc:
 mov w2,#0x8000
1: ldr w1,[x19,#0x14]
 tbnz w1,#5,2f
 subs w2,w2,#1
 b.ne 1b
 ret
2: str w0,[x19]
 ret
puts:
 mov x9,x30
 mov x10,x0
3: ldrb w0,[x10],#1
 cbz w0,4f
 bl putc
 b 3b
4: ret x9
hex64:
 mov x11,x30
 mov x12,x0
 mov w13,#60
 adr x14,digits
5: lsr x0,x12,x13
 and w0,w0,#15
 ldrb w0,[x14,x0]
 bl putc
 subs w13,w13,#4
 b.ge 5b
 mov w0,#13
 bl putc
 mov w0,#10
 bl putc
 ret x11
banner: .asciz "\r\nVENDOR DDR CODE472 REFERENCE\r\n"
finish: .asciz "VENDOR DDR REFERENCE DONE\r\n"
digits: .ascii "0123456789abcdef"
.balign 8
regs:
 .quad 0xfe010000,0xfe010004,0xfe010008,0xfe01000c
 .quad 0xfe010010,0xfe010014,0xfe010018,0xfe01001c
 .quad 0xfe010020,0xfe010024,0xfe010028,0xfe01002c
 .quad 0xfe010030,0xfe010034,0xfe010038,0xfe01003c
 .quad 0xfe010040,0xfe010044
 .quad 0xfe0100f0,0xfe0100f4,0xfe0100f8,0xfe0100fc
 .quad 0xfd58a208,0xfd58a20c,0xfd58a210,0xfd58a214
 .quad 0
