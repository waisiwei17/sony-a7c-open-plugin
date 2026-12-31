/* Kept in a separate translation unit and linked last: __smod_bss is right
 * after .text, so this one PC-relative ADR fits the Thumb-2 +/-4095 range.
 * No absolute pointer or runtime relocation is needed. */
#include <stdint.h>
extern unsigned char __smod_bss[];
__attribute__((visibility("hidden"), noinline))
uint32_t lyra_bss_addr(void)
{
    uint32_t base, delta;
    __asm__ volatile(
        "adr %0, 1f\n"
        "1:\n"
        "movw %1, #:lower16:(__smod_bss - 1b)\n"
        "movt %1, #:upper16:(__smod_bss - 1b)\n"
        : "=&r"(base), "=&r"(delta));
    return base + delta;
}
