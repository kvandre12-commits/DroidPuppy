// The fixed-function bank we ignored: hardware RNG (RNDR) + crypto instructions,
// all reachable from unprivileged userspace via single instructions.
//  (1) RNDR: read true hardware entropy direct from the core, no /dev/urandom,
//      no syscall. Check the success flag, sanity-test the bits, measure rate.
//  (2) CRC32 fixed-function unit: verify against a known vector, measure GB/s.
#include <arm_acle.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/auxv.h>
#include <time.h>

#ifndef HWCAP2_RNG
#define HWCAP2_RNG (1 << 16)
#endif

static double now(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return t.tv_sec+t.tv_nsec*1e-9;}

// Read RNDR (system reg s3_3_c2_c4_0). Returns 1 on success, 0 if the DRBG
// couldn't deliver this cycle (Z flag set). Raw mrs encoding works regardless
// of -march, so guard execution with HWCAP2_RNG to avoid SIGILL.
static inline int rndr64(uint64_t *o){
    uint64_t v, ok;
    __asm__ volatile("mrs %0, s3_3_c2_c4_0\n\tcset %1, ne\n"
                     : "=r"(v), "=r"(ok) : : "cc");
    *o = v; return (int)ok;
}

static int popcnt64(uint64_t x){ return __builtin_popcountll(x); }

int main(void){
    unsigned long h1=getauxval(AT_HWCAP), h2=getauxval(AT_HWCAP2);
    printf("{\n  \"crypto_units\": {\n");
    printf("    \"aes\": %s, \"pmull\": %s, \"sha1\": %s, \"sha2\": %s,\n",
           (h1&(1<<3))?"true":"false",(h1&(1<<4))?"true":"false",
           (h1&(1<<5))?"true":"false",(h1&(1<<6))?"true":"false");
    printf("    \"sha512\": %s, \"sha3\": %s, \"sm3\": %s, \"sm4\": %s, \"crc32\": %s,\n",
           (h1&(1<<21))?"true":"false",(h1&(1<<17))?"true":"false",
           (h1&(1<<18))?"true":"false",(h1&(1<<19))?"true":"false",(h1&(1<<7))?"true":"false");
    printf("    \"rng(RNDR)\": %s\n  },\n", (h2&HWCAP2_RNG)?"true":"false");

    // (1) hardware RNG
    if (h2 & HWCAP2_RNG){
        uint64_t a=0,b=0; rndr64(&a); rndr64(&b);
        // sanity over a batch: bit balance, repeats, failure rate
        const long K=2000000; long fails=0, repeats=0, bits=0; uint64_t prev=0, x;
        double t0=now();
        for(long i=0;i<K;++i){
            int ok=rndr64(&x);
            if(!ok){fails++; i--; if(fails>K){break;} continue;}
            bits+=popcnt64(x);
            if(i>0 && x==prev) repeats++;
            prev=x;
        }
        double sec=now()-t0;
        double bitfrac=(double)bits/((double)K*64.0);
        printf("  \"hw_rng\": {\n");
        printf("    \"first_two_differ\": %s,\n", (a!=b)?"true":"false");
        printf("    \"samples\": %ld, \"retries\": %ld, \"consecutive_repeats\": %ld,\n",K,fails,repeats);
        printf("    \"bit_fraction_ones\": %.5f,  \"//\": \"ideal 0.50000\",\n", bitfrac);
        printf("    \"rate_Mvals_per_s\": %.1f, \"rate_MB_per_s\": %.1f\n",
               K/sec/1e6, K*8.0/sec/1e6);
        printf("  },\n");
    } else {
        printf("  \"hw_rng\": \"RNDR absent\",\n");
    }

    // (2) CRC32 fixed-function: correctness vector then throughput
    // standard CRC-32 (zlib) of "123456789" == 0xCBF43926
    {
        const char *s="123456789"; uint32_t c=0xFFFFFFFFu;
        for(const char *p=s;*p;++p) c=__crc32b(c,(uint8_t)*p);
        uint32_t check=~c;
        size_t BYTES=512ull*1024*1024; uint8_t *buf=malloc(1<<20);
        for(int i=0;i<(1<<20);++i) buf[i]=(uint8_t)(i*31+7);
        uint32_t crc=0xFFFFFFFFu; double t0=now(); size_t done=0;
        while(done<BYTES){
            const uint64_t *q=(const uint64_t*)buf;
            for(int i=0;i<(1<<20)/8;++i) crc=__crc32d(crc,q[i]);
            done+=(1<<20);
        }
        double sec=now()-t0; free(buf);
        printf("  \"crc32\": {\n");
        printf("    \"vector_123456789\": \"0x%08X\", \"expected\": \"0xCBF43926\", \"correct\": %s,\n",
               check, (check==0xCBF43926u)?"true":"false");
        // print the running crc so -O3 cannot dead-code-eliminate the timed loop
        printf("    \"buffer_crc\": \"0x%08X\", \"throughput_GB_per_s\": %.2f\n  }\n",
               crc, (double)BYTES/sec/1e9);
    }
    printf("}\n");
    return 0;
}
