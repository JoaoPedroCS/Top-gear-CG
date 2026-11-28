/*
 * Compact replacement for libgcc's __udivdi3 (~1.8 KiB on RV32I).
 *
 * The only caller in this game is the Riscplay audio SDK (note duration:
 * 15000000 * units / bpm), whose operands always fit in 32 bits. This version
 * stays correct for ANY operands: 32-bit fast path, plain long division
 * otherwise. Being a project object, it takes precedence over -lgcc, so the
 * SDK itself is untouched and the Studio build links the same code.
 */
#include <stdint.h>

#if defined(__riscv) || defined(UDIV64_TEST)
#ifdef UDIV64_TEST
#define __udivdi3 tg_udivdi3
#endif

uint64_t __udivdi3(uint64_t n, uint64_t d);

uint64_t __udivdi3(uint64_t n, uint64_t d) {
    if (!(uint32_t)(n >> 32) && !(uint32_t)(d >> 32)) {
        return (uint32_t)d ? (uint32_t)n / (uint32_t)d : 0;
    }
    if (!d) return 0;
    uint64_t q = 0, r = 0;
    for (int i = 0; i < 64; i++) {
        uint32_t carry = (uint32_t)(r >> 63);
        r = (r << 1) | (n >> 63);
        n <<= 1;
        q <<= 1;
        if (carry || r >= d) {
            r -= d;
            q |= 1u;
        }
    }
    return q;
}
#endif
