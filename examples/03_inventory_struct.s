; Citu Compiler — Apple Silicon (macOS AArch64 / Mach-O) Assembly
; source: 03_inventory_struct.citu
; peephole: 0 redundant loads eliminated, 0 load-to-mov rewrites, 0 redundant moves eliminated, 4 fallthrough branches removed, 0 no-op arith removed
    .section __TEXT,__text,regular,pure_instructions

    .globl _calculateTotal
    .p2align 2
_calculateTotal:
    sub sp, sp, #16
    stp x29, x30, [sp, #0]
    add x29, sp, #0
    fmov x9, d0
    mov x10, x0
L_calculateTotal_B0:
    fmov d0, x9
    scvtf d1, x10
    fmul d0, d0, d1
    fmov x11, d0
    adrp x17, L_.flt.0@PAGE
    ldr x17, [x17, L_.flt.0@PAGEOFF]
    fmov d0, x11
    fmov d1, x17
    fmul d0, d0, d1
    fmov x9, d0
    fmov d0, x11
    fmov d1, x9
    fadd d0, d0, d1
    fmov x10, d0
    fmov d0, x10
    ldp x29, x30, [sp, #0]
    add sp, sp, #16
    ret
L_calculateTotal_B1:

    .globl _main
    .p2align 2
_main:
    sub sp, sp, #64
    stp x29, x30, [sp, #48]
    add x29, sp, #48
    stp x19, x20, [sp, #32]
L_main_B0:
    mov x17, #101
    str w17, [sp, #0]
    adrp x17, L_.flt.1@PAGE
    ldr x17, [x17, L_.flt.1@PAGEOFF]
    fmov d0, x17
    fcvt s0, d0
    str s0, [sp, #4]
    mov x17, #4
    str w17, [sp, #8]
    mov x17, #1
    strb w17, [sp, #12]
    mov x17, #102
    str w17, [sp, #16]
    adrp x17, L_.flt.2@PAGE
    ldr x17, [x17, L_.flt.2@PAGEOFF]
    fmov d0, x17
    fcvt s0, d0
    str s0, [sp, #20]
    mov x17, #0
    str w17, [sp, #24]
    mov x17, #0
    strb w17, [sp, #28]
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
    ldrsw x9, [sp, #0]
    mov x16, x9
    sub sp, sp, #16
    str x16, [sp, #0]
    adrp x0, L_.str.3@PAGE
    add x0, x0, L_.str.3@PAGEOFF
    bl _printf
    add sp, sp, #16
    adrp x16, L_.str.4@PAGE
    add x16, x16, L_.str.4@PAGEOFF
    sub sp, sp, #16
    str x16, [sp, #0]
    adrp x0, L_.str.2@PAGE
    add x0, x0, L_.str.2@PAGEOFF
    bl _printf
    add sp, sp, #16
    ldr s0, [sp, #4]
    fcvt d0, s0
    fmov x9, d0
    mov x16, x9
    sub sp, sp, #16
    str x16, [sp, #0]
    adrp x0, L_.str.5@PAGE
    add x0, x0, L_.str.5@PAGEOFF
    bl _printf
    add sp, sp, #16
    adrp x0, L_.str.6@PAGE
    add x0, x0, L_.str.6@PAGEOFF
    bl _printf
    adrp x16, L_.str.7@PAGE
    add x16, x16, L_.str.7@PAGEOFF
    sub sp, sp, #16
    str x16, [sp, #0]
    adrp x0, L_.str.2@PAGE
    add x0, x0, L_.str.2@PAGEOFF
    bl _printf
    add sp, sp, #16
    ldrsw x9, [sp, #16]
    mov x16, x9
    sub sp, sp, #16
    str x16, [sp, #0]
    adrp x0, L_.str.3@PAGE
    add x0, x0, L_.str.3@PAGEOFF
    bl _printf
    add sp, sp, #16
    adrp x16, L_.str.4@PAGE
    add x16, x16, L_.str.4@PAGEOFF
    sub sp, sp, #16
    str x16, [sp, #0]
    adrp x0, L_.str.2@PAGE
    add x0, x0, L_.str.2@PAGEOFF
    bl _printf
    add sp, sp, #16
    ldr s0, [sp, #20]
    fcvt d0, s0
    fmov x9, d0
    mov x16, x9
    sub sp, sp, #16
    str x16, [sp, #0]
    adrp x0, L_.str.5@PAGE
    add x0, x0, L_.str.5@PAGEOFF
    bl _printf
    add sp, sp, #16
    adrp x0, L_.str.6@PAGE
    add x0, x0, L_.str.6@PAGEOFF
    bl _printf
    bl _printDivider
    adrp x16, L_.str.8@PAGE
    add x16, x16, L_.str.8@PAGEOFF
    sub sp, sp, #16
    str x16, [sp, #0]
    adrp x0, L_.str.2@PAGE
    add x0, x0, L_.str.2@PAGEOFF
    bl _printf
    add sp, sp, #16
    adrp x0, L_.str.6@PAGE
    add x0, x0, L_.str.6@PAGEOFF
    bl _printf
    sub sp, sp, #32
    str xzr, [sp, #16]
    add x16, sp, #16
    str x16, [sp, #0]
    adrp x0, L_.str.3@PAGE
    add x0, x0, L_.str.3@PAGEOFF
    bl _scanf
    ldr x0, [sp, #16]
    add sp, sp, #32
    mov x9, x0
    mov x19, x9
    ldrb w9, [sp, #12]
    cmp x9, #0
    cset x10, eq
    cmp x10, #0
    b.eq L_main_B3
    b L_main_B2
L_main_B1:
    ldrb w9, [sp, #28]
    cmp x9, #0
    b.ne L_main_B12
    b L_main_B11
L_main_B2:
    adrp x16, L_.str.9@PAGE
    add x16, x16, L_.str.9@PAGEOFF
    sub sp, sp, #16
    str x16, [sp, #0]
    adrp x0, L_.str.2@PAGE
    add x0, x0, L_.str.2@PAGEOFF
    bl _printf
    add sp, sp, #16
    adrp x0, L_.str.6@PAGE
    add x0, x0, L_.str.6@PAGEOFF
    bl _printf
    b L_main_B1
L_main_B3:
    mov x17, #0
    cmp x19, x17
    b.gt L_main_B5
L_main_B4:
    adrp x16, L_.str.10@PAGE
    add x16, x16, L_.str.10@PAGEOFF
    sub sp, sp, #16
    str x16, [sp, #0]
    adrp x0, L_.str.2@PAGE
    add x0, x0, L_.str.2@PAGEOFF
    bl _printf
    add sp, sp, #16
    adrp x0, L_.str.6@PAGE
    add x0, x0, L_.str.6@PAGEOFF
    bl _printf
    b L_main_B1
L_main_B5:
    ldrsw x9, [sp, #8]
    cmp x19, x9
    b.le L_main_B7
L_main_B6:
    adrp x16, L_.str.11@PAGE
    add x16, x16, L_.str.11@PAGEOFF
    sub sp, sp, #16
    str x16, [sp, #0]
    adrp x0, L_.str.2@PAGE
    add x0, x0, L_.str.2@PAGEOFF
    bl _printf
    add sp, sp, #16
    ldrsw x9, [sp, #8]
    mov x16, x9
    sub sp, sp, #16
    str x16, [sp, #0]
    adrp x0, L_.str.3@PAGE
    add x0, x0, L_.str.3@PAGEOFF
    bl _printf
    add sp, sp, #16
    adrp x16, L_.str.12@PAGE
    add x16, x16, L_.str.12@PAGEOFF
    sub sp, sp, #16
    str x16, [sp, #0]
    adrp x0, L_.str.2@PAGE
    add x0, x0, L_.str.2@PAGEOFF
    bl _printf
    add sp, sp, #16
    adrp x0, L_.str.6@PAGE
    add x0, x0, L_.str.6@PAGEOFF
    bl _printf
    b L_main_B1
L_main_B7:
    ldr s0, [sp, #4]
    fcvt d0, s0
    fmov x9, d0
    fmov d0, x9
    mov x0, x19
    bl _calculateTotal
    fmov x9, d0
    mov x20, x9
    ldrsw x9, [sp, #8]
    sub x10, x9, x19
    str w10, [sp, #8]
    ldrsw x9, [sp, #8]
    mov x17, #0
    cmp x9, x17
    b.ne L_main_B8
    b L_main_B9
L_main_B8:
    adrp x16, L_.str.13@PAGE
    add x16, x16, L_.str.13@PAGEOFF
    sub sp, sp, #16
    str x16, [sp, #0]
    adrp x0, L_.str.2@PAGE
    add x0, x0, L_.str.2@PAGEOFF
    bl _printf
    add sp, sp, #16
    mov x16, x20
    sub sp, sp, #16
    str x16, [sp, #0]
    adrp x0, L_.str.5@PAGE
    add x0, x0, L_.str.5@PAGEOFF
    bl _printf
    add sp, sp, #16
    adrp x0, L_.str.6@PAGE
    add x0, x0, L_.str.6@PAGEOFF
    bl _printf
    adrp x16, L_.str.14@PAGE
    add x16, x16, L_.str.14@PAGEOFF
    sub sp, sp, #16
    str x16, [sp, #0]
    adrp x0, L_.str.2@PAGE
    add x0, x0, L_.str.2@PAGEOFF
    bl _printf
    add sp, sp, #16
    ldrsw x9, [sp, #8]
    mov x16, x9
    sub sp, sp, #16
    str x16, [sp, #0]
    adrp x0, L_.str.3@PAGE
    add x0, x0, L_.str.3@PAGEOFF
    bl _printf
    add sp, sp, #16
    adrp x0, L_.str.6@PAGE
    add x0, x0, L_.str.6@PAGEOFF
    bl _printf
    b L_main_B1
L_main_B9:
    mov x17, #0
    strb w17, [sp, #12]
    b L_main_B8
L_main_B10:
    mov x0, #0
    ldp x19, x20, [sp, #32]
    ldp x29, x30, [sp, #48]
    add sp, sp, #64
    ret
L_main_B11:
    ldrsw x9, [sp, #24]
    mov x17, #0
    cmp x9, x17
    cset x10, gt
    mov x9, x10
    b L_main_B13
L_main_B12:
    mov x9, #1
L_main_B13:
    cmp x9, #0
    b.eq L_main_B15
L_main_B14:
    adrp x16, L_.str.15@PAGE
    add x16, x16, L_.str.15@PAGEOFF
    sub sp, sp, #16
    str x16, [sp, #0]
    adrp x0, L_.str.2@PAGE
    add x0, x0, L_.str.2@PAGEOFF
    bl _printf
    add sp, sp, #16
    adrp x0, L_.str.6@PAGE
    add x0, x0, L_.str.6@PAGEOFF
    bl _printf
    b L_main_B10
L_main_B15:
    adrp x16, L_.str.16@PAGE
    add x16, x16, L_.str.16@PAGEOFF
    sub sp, sp, #16
    str x16, [sp, #0]
    adrp x0, L_.str.2@PAGE
    add x0, x0, L_.str.2@PAGEOFF
    bl _printf
    add sp, sp, #16
    adrp x0, L_.str.6@PAGE
    add x0, x0, L_.str.6@PAGEOFF
    bl _printf
    b L_main_B10
L_main_B16:

    .p2align 2
_printLine:
    sub sp, sp, #32
    stp x29, x30, [sp, #16]
    add x29, sp, #16
    str x0, [sp, #0]
    adrp x0, L_.str.17@PAGE
    add x0, x0, L_.str.17@PAGEOFF
    bl _printf
    ldp x29, x30, [sp, #16]
    add sp, sp, #32
    ret

    .p2align 2
_printDivider:
    sub sp, sp, #16
    stp x29, x30, [sp, #0]
    mov x29, sp
    adrp x0, L_.str.18@PAGE
    add x0, x0, L_.str.18@PAGEOFF
    bl _printf
    ldp x29, x30, [sp, #0]
    add sp, sp, #16
    ret

    .section __TEXT,__const
    .p2align 3
L_.flt.0:
    .double 0.17000000000000001
L_.flt.1:
    .double 85000
L_.flt.2:
    .double 1500.5

    .section __TEXT,__cstring,cstring_literals
L_.str.0:
    .asciz "----- Inventory -----"
L_.str.1:
    .asciz "Laptop #"
L_.str.2:
    .asciz "%s"
L_.str.3:
    .asciz "%lld"
L_.str.4:
    .asciz " costs "
L_.str.5:
    .asciz "%g"
L_.str.6:
    .asciz "\n"
L_.str.7:
    .asciz "Mouse #"
L_.str.8:
    .asciz "How many laptops do you want? "
L_.str.9:
    .asciz "Sorry, laptops are out of stock."
L_.str.10:
    .asciz "Quantity must be at least 1."
L_.str.11:
    .asciz "Only "
L_.str.12:
    .asciz " laptops are available."
L_.str.13:
    .asciz "Total bill (incl. tax): "
L_.str.14:
    .asciz "Laptops left in stock: "
L_.str.15:
    .asciz "Mice are available too."
L_.str.16:
    .asciz "Mice: restocking soon."
L_.str.17:
    .asciz "%s\n"
L_.str.18:
    .asciz "----------------------------\n"

.subsections_via_symbols
