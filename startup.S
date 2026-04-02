/*
 * Vector table for Cortex-M4 / NVIC (96 external IRQs in QEMU stm32f405-soc).
 * USART1 global IRQ = 37 -> vector index 16 + 37 = 53.
 */
.syntax unified
.cpu cortex-m4
.fpu softvfp
.thumb

.section .isr_vector,"a",%progbits
.global g_pfnVectors
g_pfnVectors:
    .word _estack
    .word Reset_Handler
    .rept 14
    .word Default_Handler
    .endr
    /* External IRQs 0..36 */
    .rept 37
    .word Default_Handler
    .endr
    .word USART1_IRQHandler
    .rept 58
    .word Default_Handler
    .endr

.section .text.Reset_Handler
.global Reset_Handler
.type Reset_Handler, %function
Reset_Handler:
    ldr r0, =_estack
    mov sp, r0
    bl startup_init
    bl main
.Lhalt:
    b .Lhalt

.section .text.Default_Handler
.weak Default_Handler
.type Default_Handler, %function
Default_Handler:
    b Default_Handler
