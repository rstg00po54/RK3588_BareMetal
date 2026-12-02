.section .text.boot,"ax",%progbits
.global _start
_start:
    .long 0x31504144, 1, 16, APP_KIND
    b app_main
