; Citu Compiler — Apple Silicon (macOS AArch64 / Mach-O) Assembly
; source: 02_matrix_sensor_stats.citu
; peephole: 0 redundant loads eliminated, 0 load-to-mov rewrites, 0 redundant moves eliminated, 9 fallthrough branches removed, 0 no-op arith removed
    .section __TEXT,__text,regular,pure_instructions

    .globl _acceptReading
    .p2align 2
_acceptReading:
    sub sp, sp, #32
    stp x29, x30, [sp, #16]
    add x29, sp, #16
    stp x19, x20, [sp, #0]
    mov x19, x0
L_acceptReading_B0:
    mov x16, #0
    adrp x17, _citu_static_acceptReading_validCount@PAGE
    str x16, [x17, _citu_static_acceptReading_validCount@PAGEOFF]
    mov x17, #0
    cmp x19, x17
    b.ge L_acceptReading_B1
    b L_acceptReading_B2
L_acceptReading_B1:
    adrp x16, _citu_static_acceptReading_validCount@PAGE
    ldr x16, [x16, _citu_static_acceptReading_validCount@PAGEOFF]
    mov x17, #1
    add x20, x16, x17
    mov x16, x20
    adrp x17, _citu_static_acceptReading_validCount@PAGE
    str x16, [x17, _citu_static_acceptReading_validCount@PAGEOFF]
    adrp x16, L_.str.0@PAGE
    add x16, x16, L_.str.0@PAGEOFF
    sub sp, sp, #16
    str x16, [sp, #0]
    adrp x0, L_.str.1@PAGE
    add x0, x0, L_.str.1@PAGEOFF
    bl _printf
    add sp, sp, #16
    mov x16, x20
    sub sp, sp, #16
    str x16, [sp, #0]
    adrp x0, L_.str.2@PAGE
    add x0, x0, L_.str.2@PAGEOFF
    bl _printf
    add sp, sp, #16
    adrp x16, L_.str.3@PAGE
    add x16, x16, L_.str.3@PAGEOFF
    sub sp, sp, #16
    str x16, [sp, #0]
    adrp x0, L_.str.1@PAGE
    add x0, x0, L_.str.1@PAGEOFF
    bl _printf
    add sp, sp, #16
    mov x16, x19
    sub sp, sp, #16
    str x16, [sp, #0]
    adrp x0, L_.str.2@PAGE
    add x0, x0, L_.str.2@PAGEOFF
    bl _printf
    add sp, sp, #16
    adrp x0, L_.str.4@PAGE
    add x0, x0, L_.str.4@PAGEOFF
    bl _printf
    mov x0, #1
    ldp x19, x20, [sp, #0]
    ldp x29, x30, [sp, #16]
    add sp, sp, #32
    ret
L_acceptReading_B2:
    mov x0, #0
    ldp x19, x20, [sp, #0]
    ldp x29, x30, [sp, #16]
    add sp, sp, #32
    ret
L_acceptReading_B3:

    .globl _main
    .p2align 2
_main:
    sub sp, sp, #128
    stp x29, x30, [sp, #112]
    add x29, sp, #112
    stp x19, x20, [sp, #32]
    stp x21, x22, [sp, #48]
    stp x23, x24, [sp, #64]
    stp x25, x26, [sp, #80]
    stp x27, x28, [sp, #96]
L_main_B0:
    mov x19, #0
    mov x20, #0
    mov x21, #0
    adrp x16, L_.str.5@PAGE
    add x16, x16, L_.str.5@PAGEOFF
    sub sp, sp, #16
    str x16, [sp, #0]
    adrp x0, L_.str.1@PAGE
    add x0, x0, L_.str.1@PAGEOFF
    bl _printf
    add sp, sp, #16
    mov x16, #6
    sub sp, sp, #16
    str x16, [sp, #0]
    adrp x0, L_.str.2@PAGE
    add x0, x0, L_.str.2@PAGEOFF
    bl _printf
    add sp, sp, #16
    adrp x16, L_.str.6@PAGE
    add x16, x16, L_.str.6@PAGEOFF
    sub sp, sp, #16
    str x16, [sp, #0]
    adrp x0, L_.str.1@PAGE
    add x0, x0, L_.str.1@PAGEOFF
    bl _printf
    add sp, sp, #16
    adrp x0, L_.str.4@PAGE
    add x0, x0, L_.str.4@PAGEOFF
    bl _printf
    mov x22, #0
L_main_B1:
    mov x17, #2
    cmp x22, x17
    b.ge L_main_B4
L_main_B2:
    mov x23, #0
    b L_main_B34
L_main_B3:
    mov x17, #1
    add x9, x22, x17
    mov x22, x9
    b L_main_B1
L_main_B4:
    bl _printDivider
    mov x22, #0
    b L_main_B9
L_main_B5:
    mov x17, #3
    cmp x23, x17
    b.ge L_main_B8
L_main_B6:
    sub sp, sp, #32
    str xzr, [sp, #16]
    add x16, sp, #16
    str x16, [sp, #0]
    adrp x0, L_.str.2@PAGE
    add x0, x0, L_.str.2@PAGEOFF
    bl _scanf
    ldr x0, [sp, #16]
    add sp, sp, #32
    mov x9, x0
    add x10, x24, x23
    add x16, sp, #0
    str w9, [x16, x10, lsl #2]
L_main_B7:
    mov x17, #1
    add x9, x23, x17
    mov x23, x9
    b L_main_B5
L_main_B8:
    b L_main_B3
L_main_B9:
    mov x17, #2
    cmp x22, x17
    b.ge L_main_B12
L_main_B10:
    mov x23, #0
    b L_main_B36
L_main_B11:
    mov x17, #1
    add x9, x22, x17
    mov x22, x9
    b L_main_B9
L_main_B12:
    mov x17, #0
    cmp x20, x17
    b.le L_main_B25
    b L_main_B24
L_main_B13:
    mov x17, #3
    cmp x23, x17
    b.ge L_main_B16
L_main_B14:
    add x9, x25, x23
    add x16, sp, #0
    ldrsw x9, [x16, x9, lsl #2]
    mov x26, x9
    mov x17, #999
    cmp x9, x17
    b.ne L_main_B17
    b L_main_B18
L_main_B15:
    mov x17, #1
    add x9, x23, x17
    mov x23, x9
    b L_main_B13
L_main_B16:
    cmp x21, #0
    b.eq L_main_B21
    b L_main_B22
L_main_B17:
    mov x0, x26
    bl _acceptReading
    mov x9, x0
    cmp x9, #0
    cset x10, eq
    cmp x10, #0
    b.eq L_main_B19
    b L_main_B20
L_main_B18:
    mov x21, #1
    b L_main_B16
L_main_B19:
    add x9, x19, x26
    mov x19, x9
    mov x17, #1
    add x9, x20, x17
    mov x20, x9
    b L_main_B15
L_main_B20:
    adrp x16, L_.str.7@PAGE
    add x16, x16, L_.str.7@PAGEOFF
    sub sp, sp, #16
    str x16, [sp, #0]
    adrp x0, L_.str.1@PAGE
    add x0, x0, L_.str.1@PAGEOFF
    bl _printf
    add sp, sp, #16
    mov x16, x22
    sub sp, sp, #16
    str x16, [sp, #0]
    adrp x0, L_.str.2@PAGE
    add x0, x0, L_.str.2@PAGEOFF
    bl _printf
    add sp, sp, #16
    adrp x16, L_.str.8@PAGE
    add x16, x16, L_.str.8@PAGEOFF
    sub sp, sp, #16
    str x16, [sp, #0]
    adrp x0, L_.str.1@PAGE
    add x0, x0, L_.str.1@PAGEOFF
    bl _printf
    add sp, sp, #16
    mov x16, x23
    sub sp, sp, #16
    str x16, [sp, #0]
    adrp x0, L_.str.2@PAGE
    add x0, x0, L_.str.2@PAGEOFF
    bl _printf
    add sp, sp, #16
    adrp x16, L_.str.9@PAGE
    add x16, x16, L_.str.9@PAGEOFF
    sub sp, sp, #16
    str x16, [sp, #0]
    adrp x0, L_.str.1@PAGE
    add x0, x0, L_.str.1@PAGEOFF
    bl _printf
    add sp, sp, #16
    adrp x0, L_.str.4@PAGE
    add x0, x0, L_.str.4@PAGEOFF
    bl _printf
    b L_main_B15
L_main_B21:
    b L_main_B11
L_main_B22:
    b L_main_B12
L_main_B23:
    mov x26, #0
    b L_main_B26
L_main_B24:
    adrp x17, L_.flt.0@PAGE
    ldr x17, [x17, L_.flt.0@PAGEOFF]
    scvtf d0, x19
    fmov d1, x17
    fmul d0, d0, d1
    fmov x9, d0
    fmov d0, x9
    scvtf d1, x20
    fdiv d0, d0, d1
    fmov x27, d0
    adrp x16, L_.str.10@PAGE
    add x16, x16, L_.str.10@PAGEOFF
    sub sp, sp, #16
    str x16, [sp, #0]
    adrp x0, L_.str.1@PAGE
    add x0, x0, L_.str.1@PAGEOFF
    bl _printf
    add sp, sp, #16
    mov x16, x20
    sub sp, sp, #16
    str x16, [sp, #0]
    adrp x0, L_.str.2@PAGE
    add x0, x0, L_.str.2@PAGEOFF
    bl _printf
    add sp, sp, #16
    adrp x0, L_.str.4@PAGE
    add x0, x0, L_.str.4@PAGEOFF
    bl _printf
    adrp x16, L_.str.11@PAGE
    add x16, x16, L_.str.11@PAGEOFF
    sub sp, sp, #16
    str x16, [sp, #0]
    adrp x0, L_.str.1@PAGE
    add x0, x0, L_.str.1@PAGEOFF
    bl _printf
    add sp, sp, #16
    mov x16, x27
    sub sp, sp, #16
    str x16, [sp, #0]
    adrp x0, L_.str.12@PAGE
    add x0, x0, L_.str.12@PAGEOFF
    bl _printf
    add sp, sp, #16
    adrp x0, L_.str.4@PAGE
    add x0, x0, L_.str.4@PAGEOFF
    bl _printf
    b L_main_B23
L_main_B25:
    adrp x16, L_.str.13@PAGE
    add x16, x16, L_.str.13@PAGEOFF
    sub sp, sp, #16
    str x16, [sp, #0]
    adrp x0, L_.str.1@PAGE
    add x0, x0, L_.str.1@PAGEOFF
    bl _printf
    add sp, sp, #16
    adrp x0, L_.str.4@PAGE
    add x0, x0, L_.str.4@PAGEOFF
    bl _printf
    b L_main_B23
L_main_B26:
    mov x17, #2
    cmp x26, x17
    b.ge L_main_B28
L_main_B27:
    mov x27, #0
    mov x23, #0
    b L_main_B35
L_main_B28:
    mov x0, #0
    ldp x19, x20, [sp, #32]
    ldp x21, x22, [sp, #48]
    ldp x23, x24, [sp, #64]
    ldp x25, x26, [sp, #80]
    ldp x27, x28, [sp, #96]
    ldp x29, x30, [sp, #112]
    add sp, sp, #128
    ret
L_main_B29:
    mov x17, #3
    cmp x23, x17
    b.ge L_main_B32
L_main_B30:
    add x9, x28, x23
    add x16, sp, #0
    ldrsw x9, [x16, x9, lsl #2]
    add x10, x27, x9
    mov x27, x10
L_main_B31:
    mov x17, #1
    add x9, x23, x17
    mov x23, x9
    b L_main_B29
L_main_B32:
    adrp x16, L_.str.14@PAGE
    add x16, x16, L_.str.14@PAGEOFF
    sub sp, sp, #16
    str x16, [sp, #0]
    adrp x0, L_.str.1@PAGE
    add x0, x0, L_.str.1@PAGEOFF
    bl _printf
    add sp, sp, #16
    mov x16, x26
    sub sp, sp, #16
    str x16, [sp, #0]
    adrp x0, L_.str.2@PAGE
    add x0, x0, L_.str.2@PAGEOFF
    bl _printf
    add sp, sp, #16
    adrp x16, L_.str.15@PAGE
    add x16, x16, L_.str.15@PAGEOFF
    sub sp, sp, #16
    str x16, [sp, #0]
    adrp x0, L_.str.1@PAGE
    add x0, x0, L_.str.1@PAGEOFF
    bl _printf
    add sp, sp, #16
    mov x16, x27
    sub sp, sp, #16
    str x16, [sp, #0]
    adrp x0, L_.str.2@PAGE
    add x0, x0, L_.str.2@PAGEOFF
    bl _printf
    add sp, sp, #16
    adrp x0, L_.str.4@PAGE
    add x0, x0, L_.str.4@PAGEOFF
    bl _printf
    mov x17, #1
    add x9, x26, x17
    mov x26, x9
    b L_main_B26
L_main_B33:
L_main_B34:
    mov x17, #3
    mul x24, x22, x17
    b L_main_B5
L_main_B35:
    mov x17, #3
    mul x28, x26, x17
    b L_main_B29
L_main_B36:
    mov x17, #3
    mul x25, x22, x17
    b L_main_B13

    .p2align 2
_printDivider:
    sub sp, sp, #16
    stp x29, x30, [sp, #0]
    mov x29, sp
    adrp x0, L_.str.16@PAGE
    add x0, x0, L_.str.16@PAGEOFF
    bl _printf
    ldp x29, x30, [sp, #0]
    add sp, sp, #16
    ret

    .section __TEXT,__const
    .p2align 3
L_.flt.0:
    .double 1

    .section __TEXT,__cstring,cstring_literals
L_.str.0:
    .asciz "Valid reading #"
L_.str.1:
    .asciz "%s"
L_.str.2:
    .asciz "%lld"
L_.str.3:
    .asciz ": "
L_.str.4:
    .asciz "\n"
L_.str.5:
    .asciz "Enter "
L_.str.6:
    .asciz " readings (999 marks the end):"
L_.str.7:
    .asciz "Skipping faulty reading at ["
L_.str.8:
    .asciz "]["
L_.str.9:
    .asciz "]"
L_.str.10:
    .asciz "Valid readings: "
L_.str.11:
    .asciz "Average: "
L_.str.12:
    .asciz "%g"
L_.str.13:
    .asciz "No valid readings found."
L_.str.14:
    .asciz "Row "
L_.str.15:
    .asciz " raw total = "
L_.str.16:
    .asciz "----------------------------\n"

    .section __DATA,__data
    .p2align 3
_citu_static_acceptReading_validCount:
    .quad 0

.subsections_via_symbols
