cb78: a9bb7bfd  stp x29, x30, [sp, #-0x50]!
cb7c: 910003fd  mov x29, sp
cb80: a90363f7  stp x23, x24, [sp, #0x30]
cb84: 2a0103f7  mov w23, w1
cb88: d37beae3  lsl x3, x23, #5
cb8c: a90153f3  stp x19, x20, [sp, #0x10]
cb90: 8b030004  add x4, x0, x3
cb94: 710006ff  cmp w23, #0x1
cb98: a9025bf5  stp x21, x22, [sp, #0x20]
cb9c: aa0003f3  mov x19, x0
cba0: f8636818  ldr x24, [x0, x3]
cba4: a94cd003  ldp x3, x20, [x0, #0xc8]
cba8: f9400496  ldr x22, [x4, #0x8]
cbac: 9a838294  csel x20, x20, x3, hi
cbb0: f90023f9  str x25, [sp, #0x40]
cbb4: aa0203f9  mov x25, x2
cbb8: 97fffb75  bl 0xb98c
cbbc: 120002ea  and w10, w23, #0x1
cbc0: 52800602  mov w2, #0x30
cbc4: 32103c00  orr w0, w0, #0xffff0000
cbc8: 1b027d42  mul w2, w10, w2
cbcc: 11006041  add w1, w2, #0x18
cbd0: b8216a80  str w0, [x20, x1]
cbd4: 11001040  add w0, w2, #0x4
cbd8: 528002e1  mov w1, #0x17
cbdc: 11009042  add w2, w2, #0x24
cbe0: 72a003e1  movk w1, #0x1f, lsl #16
cbe4: b8206a81  str w1, [x20, x0]
cbe8: 91404300  add x0, x24, #0x10, lsl #12
cbec: b9410001  ldr w1, [x0, #0x100]
cbf0: 360004c1  tbz w1, #0x0, 0xcc88
cbf4: 5285ffe1  mov w1, #0x2fff
cbf8: 1101314a  add w10, w10, #0x4c
cbfc: 72a5ffe1  movk w1, #0x2fff, lsl #16
cc00: d37e1d4a  ubfiz x10, x10, #2, #8
cc04: b8226a81  str w1, [x20, x2]
cc08: 320283e1  mov w1, #0x40004000
cc0c: b82a6a81  str w1, [x20, x10]
cc10: b94e06c1  ldr w1, [x22, #0xe04]
cc14: 32010021  orr w1, w1, #0x80000000
cc18: b90e06c1  str w1, [x22, #0xe04]
cc1c: f9407661  ldr x1, [x19, #0xe8]
cc20: b4000081  cbz x1, 0xcc30
cc24: b9418001  ldr w1, [x0, #0x180]
cc28: 32170021  orr w1, w1, #0x200
cc2c: b9018001  str w1, [x0, #0x180]
cc30: d2800d81  mov x1, #0x6c
cc34: 9b017eed  mul x13, x23, x1
cc38: b86d6b21  ldr w1, [x25, x13]
cc3c: 7100083f  cmp w1, #0x2
cc40: 52800061  mov w1, #0x3
cc44: 1a9f0423  csinc w3, w1, wzr, eq
cc48: b940ee61  ldr w1, [x19, #0xec]
cc4c: 35000221  cbnz w1, 0xcc90
cc50: b9418001  ldr w1, [x0, #0x180]
cc54: 12186c21  and w1, w1, #0xffffff0f
cc58: b9018001  str w1, [x0, #0x180]
cc5c: b940ea61  ldr w1, [x19, #0xe8]
cc60: 35000221  cbnz w1, 0xcca4
cc64: b9418001  ldr w1, [x0, #0x180]
cc68: 121c6c21  and w1, w1, #0xfffffff0
cc6c: a94153f3  ldp x19, x20, [sp, #0x10]
cc70: a9425bf5  ldp x21, x22, [sp, #0x20]
cc74: a94363f7  ldp x23, x24, [sp, #0x30]
cc78: f94023f9  ldr x25, [sp, #0x40]
cc7c: b9018001  str w1, [x0, #0x180]
cc80: a8c57bfd  ldp x29, x30, [sp], #0x50
cc84: d65f03c0  ret
cc88: 52840001  mov w1, #0x2000
cc8c: 17ffffdb  b 0xcbf8
cc90: b9418002  ldr w2, [x0, #0x180]
cc94: 12186c42  and w2, w2, #0xffffff0f
cc98: 2a031042  orr w2, w2, w3, lsl #4
cc9c: b9018002  str w2, [x0, #0x180]
cca0: 17ffffef  b 0xcc5c
cca4: b9418001  ldr w1, [x0, #0x180]
cca8: 121c6c21  and w1, w1, #0xfffffff0
ccac: 2a030021  orr w1, w1, w3
ccb0: 17ffffef  b 0xcc6c
