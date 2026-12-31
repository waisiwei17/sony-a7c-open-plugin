#include <stdint.h>

/* ARM EABI runtime helpers: Cortex-A5 has no hardware integer division. */
static uint64_t divmod64(uint32_t num, uint32_t den, uint32_t *rem)
{
    uint64_t q = 0, r = 0;
    int i;
    if (!den) { if (rem) *rem = 0; return 0; }
    for (i = 0; i < 32; i++) {
        r = (r << 1) | ((num >> 31) & 1u);
        num <<= 1;
        q <<= 1;
        if (r >= den) { r -= den; q |= 1u; }
    }
    if (rem) *rem = (uint32_t)r;
    return q;
}

uint32_t __aeabi_uidiv(uint32_t num, uint32_t den)
{
    return (uint32_t)divmod64(num, den, 0);
}

struct uidiv_ret { uint32_t q, r; };
struct uidiv_ret __aeabi_uidivmod(uint32_t num, uint32_t den)
{
    struct uidiv_ret x;
    x.q = (uint32_t)divmod64(num, den, &x.r);
    return x;
}
