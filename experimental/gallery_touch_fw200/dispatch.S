/* ILCE-7C 2.00. Replay the displaced dispatcher prologue with the relocated
 * member-function table. The original tail selects direct vs virtual calls.
 * In particular both of Menu Touch Full's mouse handlers remain downstream. */
#include "firmware.h"
.syntax unified
.thumb
.text
.balign 4
.global gt_original
.hidden gt_original
.thumb_func
.type gt_original, %function
gt_original:
    push    {r4, r5, r7, lr}
    mov     r7, sp
    ldr     r4, [r1, #16]
    ldr     r3, gt_handlers
    add.w   r2, r3, r4, lsl #3
    ldr     r2, [r2, #4]
    ldr.w   pc, gt_resume
.size gt_original, .-gt_original

/* The physical-key worker has prepared a 24-byte record at fp+56. Observe
 * the calibrated touch only. Its queue ID, mask, timeout and payload are
 * preserved, including when a different input device reaches this site. */
.balign 4
.global gt_input
.hidden gt_input
.thumb_func
.type gt_input, %function
gt_input:
    str     r3, [sp]
    ldr     r0, [r7, #56]
    movs    r1, #1
    movt    r1, #0x0600
    cmp     r0, r1
    bne     1f
    push    {r4, lr}
    add.w   r0, r7, #56
    bl      gt_capture
    pop     {r4, lr}
1:
    mov     r0, r5
    ldr     r3, [r7, #12]
    add.w   r2, r7, #56
    movw    r1, #0x804c
    movt    r1, #0x007a
    str     r3, [sp, #4]
    movs    r3, #24
    ldr.w   pc, gt_input_resume
.size gt_input, .-gt_input

.macro resolved_word name, value=0
    .balign 4
    .global \name
    .hidden \name
    .type \name, %object
\name:
    .word \value
    .size \name, 4
.endm
/* These are literals for RLC1. Every word must resolve before activation. */
resolved_word gt_handlers, (GT_REF_OBJ + GT_MOUSE_HANDLERS)
resolved_word gt_resume, (GT_REF_OBJ + GT_DISPATCH + 17)
resolved_word gt_obj, GT_REF_OBJ
resolved_word gt_view, GT_REF_VIEW
resolved_word gt_input_resume, (GT_REF_OBJ + GT_CALIBRATED + 17)
.section .note.GNU-stack,"",%progbits
