@ vim:filetype=armasm
#include <sys/syscall.h>

.global sys_cacheflush @ void *start_addr, void *end_addr

sys_cacheflush:
    mov     r2, #0
    str     r7, [sp, #-4]!
    mov     r7, #(0x0f0002 & 0xff)
    orr     r7, r7, #(0x0f0002 & 0x00ff00)
    orr     r7, r7, #(0x0f0002 & 0xff0000)
    swi     0
    ldr     r7, [sp], #4
    bx      lr

.global spend_cycles
spend_cycles:
    mov r0,r0,lsr #2
  0:subs r0, r0, #1
    bne 0b
    bx lr

