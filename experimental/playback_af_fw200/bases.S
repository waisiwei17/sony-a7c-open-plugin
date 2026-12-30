/* SMOD v2 resolves these three references via its RLC1 table. */
.syntax unified
.thumb
.text
.macro ref name, value
    .balign 4
    .global \name
    .hidden \name
    .type \name, %object
\name:
    .word \value
    .size \name, 4
.endm
ref pa_fs,   0x12db0000
ref pa_view, 0x116d0000
ref pa_obj,  0x167b0000
.section .note.GNU-stack,"",%progbits
