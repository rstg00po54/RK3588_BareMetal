.section .text.boot,"ax",%progbits
.global _start
_start:
 /* Preserve the validated ROM entry checks and initial stack accesses.
  * The autonomous loader never returns to ROM. */
 mrs x9,spsel
 cbz x9,halt
 mrs x9,daif
 cmp x9,#0x3c0
 b.ne halt
 sub sp,sp,#144
 stp x18,x19,[sp]
 stp x20,x21,[sp,#16]
 stp x22,x23,[sp,#32]
 stp x24,x25,[sp,#48]
 stp x26,x27,[sp,#64]
 stp x28,x29,[sp,#80]
 str x30,[sp,#96]
 mrs x9,vbar_el3
 str x9,[sp,#104]
 mrs x9,daif
 str x9,[sp,#112]
 mrs x9,cntfrq_el0
 str x9,[sp,#120]
 mov x19,sp
 msr daifset,#0xf
 mrs x0,CurrentEL
 cmp x0,#12
 b.ne halt
 mrs x0,SCTLR_EL3
 mov x1,#0x1005
 tst x0,x1
 b.ne halt
 adr x0,_start
 movz x1,#0x1000
 movk x1,#0xff00,lsl #16
 cmp x0,x1
 b.ne halt
 msr spsel,#1
 adr x0,__stack_top
 mov sp,x0
 /* Generate the original 16 branch slots in NOLOAD SRAM. EL3 M/C/I
  * were verified off above, so no executable bytes need be uploaded. */
 adr x0,__vectors_start
 mov x1,x0
 adr x2,fatal
 adr x3,sync_handler
 mov w4,#0x14000000
 mov w5,#0
 mov w7,#0xb
3: tst w5,w7
 csel x6,x3,x2,eq
 sub x6,x6,x1
 asr x6,x6,#2
 and w6,w6,#0x03ffffff
 orr w6,w6,w4
 str w6,[x1]
 add x1,x1,#128
 add w5,w5,#1
 cmp w5,#16
 b.lo 3b
 dsb sy
 msr vbar_el3,x0
 isb
 adr x0,__bss_start
 adr x1,__bss_end
1: cmp x0,x1
 b.hs 2f
 str xzr,[x0],#8
 b 1b
2:
 bl boot_main
halt: wfe
 b halt
.global probe32,probe_store32
probe32:
probe_load: ldr w2,[x0]
 str w2,[x1]
 mov w0,#1
 ret
probe_store32:
probe_store: str w1,[x0]
 dsb sy
 mov w0,#1
 ret
probe_fail: mov w0,#0
 ret
sync_handler:
 mrs x3,esr_el3
 lsr x3,x3,#26
 cmp x3,#0x25
 b.ne fatal
 mrs x3,elr_el3
 adr x4,probe_load
 cmp x3,x4
 b.eq recover
 adr x4,probe_store
 cmp x3,x4
 b.ne fatal
recover:
 adr x3,probe_fail
 msr elr_el3,x3
 eret
fatal:
 /* Fatal DDR execution/stack test must report on known SRAM stack. */
 adr x3,__stack_top
 mov sp,x3
 mrs x0,esr_el3
 mrs x1,elr_el3
 mrs x2,far_el3
 b boot_fatal
