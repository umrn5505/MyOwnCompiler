; Citu Compiler — Apple Silicon (macOS AArch64 / Mach-O) Assembly
; source: 01_grade_calculator.citu
; peephole: 0 redundant loads eliminated, 0 load-to-mov rewrites, 0 redundant moves eliminated, 8 fallthrough branches removed, 0 no-op arith removed
    .section __TEXT,__text,regular,pure_instructions

    .globl _addBonus
    .p2align 2
_addBonus:
    sub sp, sp, #16
    stp x29, x30, [sp, #0]
    add x29, sp, #0
    mov x9, x0
    mov x10, x1
L_addBonus_B0:
    add x11, x9, x10
    mov x9, x11
    mov x17, #100
    cmp x11, x17
    b.le L_addBonus_B1
    b L_addBonus_B2
L_addBonus_B1:
    mov x0, x9
    ldp x29, x30, [sp, #0]
    add sp, sp, #16
    ret
L_addBonus_B2:
    mov x9, #100
    b L_addBonus_B1
L_addBonus_B3:

    .globl _main
    .p2align 2
_main:
    sub sp, sp, #48
    stp x29, x30, [sp, #32]
    add x29, sp, #32
    stp x19, x20, [sp, #0]
    stp x21, x22, [sp, #16]
L_main_B0:
    adrp x0, L_.str.0@PAGE
    add x0, x0, L_.str.0@PAGEOFF
    bl _printLine
    adrp x16, L_.str.1@PAGE
    add x16, x16, L_.str.1@PAGEOFF
    sub sp, sp, #16
    str x16, [sp, #0]
    adrp x0, L_.str.2@PAGE
    add x0, x0, L_.str.2@PAGEOFF
    bl _printf
    add sp, sp, #16
    adrp x0, L_.str.3@PAGE
    add x0, x0, L_.str.3@PAGEOFF
    bl _printf
    sub sp, sp, #32
    str xzr, [sp, #16]
    add x16, sp, #16
    str x16, [sp, #0]
    adrp x0, L_.str.4@PAGE
    add x0, x0, L_.str.4@PAGEOFF
    bl _scanf
    ldr x0, [sp, #16]
    add sp, sp, #32
    mov x19, x0
    adrp x16, L_.str.5@PAGE
    add x16, x16, L_.str.5@PAGEOFF
    sub sp, sp, #16
    str x16, [sp, #0]
    adrp x0, L_.str.2@PAGE
    add x0, x0, L_.str.2@PAGEOFF
    bl _printf
    add sp, sp, #16
    adrp x0, L_.str.3@PAGE
    add x0, x0, L_.str.3@PAGEOFF
    bl _printf
    sub sp, sp, #32
    str xzr, [sp, #16]
    add x16, sp, #16
    str x16, [sp, #0]
    adrp x0, L_.str.4@PAGE
    add x0, x0, L_.str.4@PAGEOFF
    bl _scanf
    ldr x0, [sp, #16]
    add sp, sp, #32
    mov x9, x0
    mov x20, x9
    mov x0, x19
    mov x1, #5
    bl _addBonus
    mov x19, x0
    mov x21, x19
    mov x17, #50
    cmp x19, x17
    cset x9, ge
    mov x22, x9
    adrp x16, L_.str.6@PAGE
    add x16, x16, L_.str.6@PAGEOFF
    sub sp, sp, #16
    str x16, [sp, #0]
    adrp x0, L_.str.2@PAGE
    add x0, x0, L_.str.2@PAGEOFF
    bl _printf
    add sp, sp, #16
    mov x16, x19
    sub sp, sp, #16
    str x16, [sp, #0]
    adrp x0, L_.str.4@PAGE
    add x0, x0, L_.str.4@PAGEOFF
    bl _printf
    add sp, sp, #16
    adrp x0, L_.str.3@PAGE
    add x0, x0, L_.str.3@PAGEOFF
    bl _printf
    mov x17, #85
    cmp x19, x17
    b.lt L_main_B3
    b L_main_B2
L_main_B1:
    bl _printDivider
    mov x17, #65
    cmp x19, x17
    b.ne L_main_B16
    b L_main_B15
L_main_B2:
    mov x17, #75
    cmp x20, x17
    cset x9, ge
    mov x10, x9
    b L_main_B4
L_main_B3:
    mov x10, #0
L_main_B4:
    cmp x10, #0
    b.eq L_main_B6
L_main_B5:
    mov x19, #65
    b L_main_B1
L_main_B6:
    mov x17, #70
    cmp x21, x17
    b.lt L_main_B8
L_main_B7:
    mov x17, #75
    cmp x20, x17
    cset x9, ge
    mov x10, x9
    b L_main_B9
L_main_B8:
    mov x10, #0
L_main_B9:
    cmp x10, #0
    b.eq L_main_B11
L_main_B10:
    mov x19, #66
    b L_main_B1
L_main_B11:
    cmp x22, #0
    b.eq L_main_B13
L_main_B12:
    mov x19, #67
    b L_main_B1
L_main_B13:
    mov x19, #70
    b L_main_B1
L_main_B14:
    mov x0, #0
    ldp x19, x20, [sp, #0]
    ldp x21, x22, [sp, #16]
    ldp x29, x30, [sp, #32]
    add sp, sp, #48
    ret
L_main_B15:
    adrp x16, L_.str.7@PAGE
    add x16, x16, L_.str.7@PAGEOFF
    sub sp, sp, #16
    str x16, [sp, #0]
    adrp x0, L_.str.2@PAGE
    add x0, x0, L_.str.2@PAGEOFF
    bl _printf
    add sp, sp, #16
    adrp x0, L_.str.3@PAGE
    add x0, x0, L_.str.3@PAGEOFF
    bl _printf
    b L_main_B14
L_main_B16:
    mov x17, #66
    cmp x19, x17
    b.ne L_main_B18
L_main_B17:
    adrp x16, L_.str.8@PAGE
    add x16, x16, L_.str.8@PAGEOFF
    sub sp, sp, #16
    str x16, [sp, #0]
    adrp x0, L_.str.2@PAGE
    add x0, x0, L_.str.2@PAGEOFF
    bl _printf
    add sp, sp, #16
    adrp x0, L_.str.3@PAGE
    add x0, x0, L_.str.3@PAGEOFF
    bl _printf
    b L_main_B14
L_main_B18:
    mov x17, #67
    cmp x19, x17
    b.ne L_main_B20
L_main_B19:
    adrp x16, L_.str.9@PAGE
    add x16, x16, L_.str.9@PAGEOFF
    sub sp, sp, #16
    str x16, [sp, #0]
    adrp x0, L_.str.2@PAGE
    add x0, x0, L_.str.2@PAGEOFF
    bl _printf
    add sp, sp, #16
    adrp x0, L_.str.3@PAGE
    add x0, x0, L_.str.3@PAGEOFF
    bl _printf
    b L_main_B14
L_main_B20:
    adrp x16, L_.str.10@PAGE
    add x16, x16, L_.str.10@PAGEOFF
    sub sp, sp, #16
    str x16, [sp, #0]
    adrp x0, L_.str.2@PAGE
    add x0, x0, L_.str.2@PAGEOFF
    bl _printf
    add sp, sp, #16
    mov x16, #50
    sub sp, sp, #16
    str x16, [sp, #0]
    adrp x0, L_.str.4@PAGE
    add x0, x0, L_.str.4@PAGEOFF
    bl _printf
    add sp, sp, #16
    adrp x0, L_.str.3@PAGE
    add x0, x0, L_.str.3@PAGEOFF
    bl _printf
    b L_main_B14
L_main_B21:

    .p2align 2
_printLine:
    sub sp, sp, #32
    stp x29, x30, [sp, #16]
    add x29, sp, #16
    str x0, [sp, #0]
    adrp x0, L_.str.11@PAGE
    add x0, x0, L_.str.11@PAGEOFF
    bl _printf
    ldp x29, x30, [sp, #16]
    add sp, sp, #32
    ret

    .p2align 2
_printDivider:
    sub sp, sp, #16
    stp x29, x30, [sp, #0]
    mov x29, sp
    adrp x0, L_.str.12@PAGE
    add x0, x0, L_.str.12@PAGEOFF
    bl _printf
    ldp x29, x30, [sp, #0]
    add sp, sp, #16
    ret

    .section __TEXT,__cstring,cstring_literals
L_.str.0:
    .asciz "----- Student Grade Analyzer -----"
L_.str.1:
    .asciz "Enter marks (0-100): "
L_.str.2:
    .asciz "%s"
L_.str.3:
    .asciz "\n"
L_.str.4:
    .asciz "%lld"
L_.str.5:
    .asciz "Enter attendance percentage: "
L_.str.6:
    .asciz "Final marks after bonus: "
L_.str.7:
    .asciz "Grade A: Excellent work!"
L_.str.8:
    .asciz "Grade B: Good job, keep it up."
L_.str.9:
    .asciz "Grade C: Passed."
L_.str.10:
    .asciz "Grade F: Failed. You needed at least "
L_.str.11:
    .asciz "%s\n"
L_.str.12:
    .asciz "----------------------------\n"

.subsections_via_symbols
