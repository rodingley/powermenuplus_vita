@ Import stub for SceSysmem's free memory (user library 0x37FE725A), under our
@ own name: vitasdk's stub library for it differs between SDK versions.
@ NID from vita-headers' db (SceSysmem.yml).
.arm
.section .vitalink.fstubs.SceSysmem,"ax",%progbits
.align 4

.global po_sceKernelGetFreeMemorySize
.type po_sceKernelGetFreeMemorySize, %function
po_sceKernelGetFreeMemorySize:
.word 0x00000000
.word 0x37FE725A
.word 0x87CC580B
.inst 0xE320F000
.size po_sceKernelGetFreeMemorySize, 16

.section .note.GNU-stack,"",%progbits
