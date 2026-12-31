/* Second-level hooks that coexist with LookPicker and PBFocus200 (FW 2.00).
 *
 * EventManager::push is patched by LookPicker at +0x89a0bc (12 bytes).  We
 * patch the continuation point libObj+0x89a0c8; LookPicker's lp_orig_event_push
 * jumps to the same continuation, so both mods work in either on/off state.
 *
 * Fsys_Open is patched by PBFocus200 at libInfraFsys+0x1e418 (+8, 8 bytes).
 * Its trampoline resumes at +0x1e420; we patch +0x1e422 (8 bytes, after its
 * `add r1,pc`), where r4 still holds the path pointer.
 */
    .syntax unified
    .thumb
    .text

    .global a7c_event_tramp
    .thumb_func
    .type a7c_event_tramp, %function
a7c_event_tramp:
    push    {r0, r1, r2, r3, r12, lr}
    mov     r0, r4                  /* mgr */
    /* r1 = ev, r2 = notify from the caller */
    bl      a7c_event_hook
    cmp     r0, #0
    bne     .La7c_ev_swallow
    pop     {r0, r1, r2, r3, r12, lr}
    mov     r5, r1
    mov     r6, r2
    ldr     r12, .La7c_ev_bl
    blx     r12
    ldr     r12, .La7c_ev_cont
    bx      r12
.La7c_ev_swallow:
    add     sp, sp, #24
    movs    r0, #0
    add     sp, sp, #0x10
    pop.w   {r4, r5, r6, r7, r8, pc}
    .size a7c_event_tramp, .-a7c_event_tramp

    .align 2
.La7c_ev_bl:
    .word   0x05d00000 + 0x00899fa9
.La7c_ev_cont:
    .word   0x05d00000 + 0x0089a0d1

    .global a7c_fsys_tramp
    .thumb_func
    .type a7c_fsys_tramp, %function
a7c_fsys_tramp:
    push    {r0, r1, r2, r3, r12, lr}
    mov     r0, r4                  /* path (set by Fsys_Open prologue) */
    bl      a7c_open_hook
    pop     {r0, r1, r2, r3, r12, lr}
    mov     r3, r5
    add     r7, sp, #8
    movw    r6, #0x0dd0
    movt    r6, #0x0005             /* Fsys_Open literal 0x50dd0 */
    mov     r2, r4
    str.w   r8, [sp]
    ldr     r12, .La7c_fs_cont
    bx      r12
    .size a7c_fsys_tramp, .-a7c_fsys_tramp

    .align 2
.La7c_fs_cont:
    .word   0x04af7000 + 0x0001e42f

    .section .note.GNU-stack,"",%progbits
