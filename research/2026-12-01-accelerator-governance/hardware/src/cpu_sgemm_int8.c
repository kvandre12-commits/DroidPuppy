// int8 NEON dotprod GEMM, 1024^3, head-to-head with the fp32 SGEMM baselines.
// C[i,j] = sum_k A[i,k]*Bt[j,k]  (B pre-transposed so both operands stream
// contiguously). int8*int8 -> int32 accumulate via vdotq_s32. Op accounting is
// identical to the fp32 benchmark (2*N^3) so GOPS lands on the same scale as
// the earlier GFLOPS. Unprivileged; pthreads over rows. Verifies 64 sampled
// outputs against a scalar int32 reference (must be bit-exact).
#include <arm_neon.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define N 1024
static int8_t *A, *Bt;
static int32_t *C;

static inline int8_t fa(int i, int k) { return (int8_t)(((i * 131 + k * 17) % 7) - 3); }
static inline int8_t fb(int j, int k) { return (int8_t)(((j * 91 + k * 13) % 5) - 2); }

typedef struct { int r0, r1; } Range;

__attribute__((target("dotprod")))
static void *worker(void *arg) {
    Range *r = (Range *)arg;
    for (int i = r->r0; i < r->r1; ++i) {
        const int8_t *ai = A + (size_t)i * N;
        for (int j = 0; j < N; ++j) {
            const int8_t *bj = Bt + (size_t)j * N;
            int32x4_t acc = vdupq_n_s32(0);
            for (int k = 0; k < N; k += 16)
                acc = vdotq_s32(acc, vld1q_s8(ai + k), vld1q_s8(bj + k));
            C[(size_t)i * N + j] = vaddvq_s32(acc);
        }
    }
    return NULL;
}

static double now(void) {
    struct timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec + ts.tv_nsec * 1e-9;
}

static void run(int threads) {
    pthread_t th[64]; Range rg[64];
    int per = (N + threads - 1) / threads, r0 = 0;
    for (int t = 0; t < threads; ++t) {
        rg[t].r0 = r0; rg[t].r1 = r0 + per < N ? r0 + per : N; r0 = rg[t].r1;
        pthread_create(&th[t], NULL, worker, &rg[t]);
    }
    for (int t = 0; t < threads; ++t) pthread_join(th[t], NULL);
}

int main(int argc, char **argv) {
    int threads = argc > 1 ? atoi(argv[1]) : 8;
    int iters = argc > 2 ? atoi(argv[2]) : 20;
    A = malloc((size_t)N * N); Bt = malloc((size_t)N * N);
    C = malloc((size_t)N * N * sizeof(int32_t));
    for (int i = 0; i < N; ++i) for (int k = 0; k < N; ++k) A[(size_t)i*N+k] = fa(i, k);
    for (int j = 0; j < N; ++j) for (int k = 0; k < N; ++k) Bt[(size_t)j*N+k] = fb(j, k);

    run(threads); // warm-up (also populates C for the correctness check)

    // correctness: 64 sampled cells vs scalar int32 reference
    int fails = 0;
    for (int s = 0; s < 64; ++s) {
        int i = (s * 131 + 7) % N, j = (s * 911 + 13) % N;
        int32_t ref = 0;
        for (int k = 0; k < N; ++k) ref += (int32_t)fa(i, k) * fb(j, k);
        if (ref != C[(size_t)i * N + j]) fails++;
    }

    double t0 = now();
    for (int it = 0; it < iters; ++it) run(threads);
    double sec = now() - t0;
    double gop = 2.0 * (double)N * N * N * iters / 1e9;

    printf("{\"kernel\":\"neon_int8_dotprod\",\"N\":%d,\"threads\":%d,\"iters\":%d,"
           "\"seconds\":%.4f,\"GOPS\":%.2f,\"checks\":64,\"failures\":%d}\n",
           N, threads, iters, sec, gop / sec, fails);
    return 0;
}
