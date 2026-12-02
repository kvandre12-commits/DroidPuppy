// Minimal hardware-entropy source: emit N bytes from the core's RNDR DRBG to
// stdout. Composes the native entropy axis (discovered in CRYPTO_RNG.md) into
// the evidence pipeline. Guarded by HWCAP2_RNG; retries on the rare not-ready.
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/auxv.h>
#ifndef HWCAP2_RNG
#define HWCAP2_RNG (1 << 16)
#endif
static inline int rndr64(uint64_t *o){
    uint64_t v, ok;
    __asm__ volatile("mrs %0, s3_3_c2_c4_0\n\tcset %1, ne" : "=r"(v), "=r"(ok) : : "cc");
    *o = v; return (int)ok;
}
int main(int argc, char **argv){
    if(!(getauxval(AT_HWCAP2) & HWCAP2_RNG)){ fprintf(stderr, "RNDR absent\n"); return 2; }
    long n = argc > 1 ? atol(argv[1]) : 32; uint64_t v;
    while(n > 0){ if(!rndr64(&v)) continue; int w = n < 8 ? (int)n : 8;
        fwrite(&v, 1, w, stdout); n -= w; }
    return 0;
}
