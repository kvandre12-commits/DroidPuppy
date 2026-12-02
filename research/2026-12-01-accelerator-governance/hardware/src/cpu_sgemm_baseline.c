// CPU FP32 SGEMM baseline for head-to-head against the Adreno GPU probe.
// Multi-threaded (pthreads), ikj loop order for cache friendliness, same
// deterministic fill and the same sampled correctness check as sgemm_probe.c.
#include <math.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>

enum { M = 1024, N = 1024, K = 1024 };
static float A[M * K], B[K * N], C[M * N];

static float gen_a(uint32_t r, uint32_t k) { return (float)(((r * 131u + k * 17u) % 13u)) * 0.125f - 0.75f; }
static float gen_b(uint32_t k, uint32_t c) { return (float)(((k * 7u + c * 29u) % 11u)) * 0.0625f - 0.3125f; }

typedef struct { int r0, r1; } Range;
static void *worker(void *arg) {
    Range *rg = arg;
    for (int i = rg->r0; i < rg->r1; ++i) {
        float *Ci = &C[(size_t)i * N];
        for (int n = 0; n < N; ++n) Ci[n] = 0.0f;
        const float *Ai = &A[(size_t)i * K];
        for (int k = 0; k < K; ++k) {
            float a = Ai[k];
            const float *Bk = &B[(size_t)k * N];
            for (int n = 0; n < N; ++n) Ci[n] += a * Bk[n];
        }
    }
    return NULL;
}

int main(int argc, char **argv) {
    int threads = argc > 1 ? atoi(argv[1]) : (int)sysconf(_SC_NPROCESSORS_ONLN);
    if (threads < 1) threads = 1;
    if (threads > 64) threads = 64;
    for (uint32_t r = 0; r < M; ++r) for (uint32_t k = 0; k < K; ++k) A[r * K + k] = gen_a(r, k);
    for (uint32_t k = 0; k < K; ++k) for (uint32_t c = 0; c < N; ++c) B[k * N + c] = gen_b(k, c);

    pthread_t th[64];
    Range rg[64];
    int chunk = (M + threads - 1) / threads;
    struct timespec t0, t1;
    clock_gettime(CLOCK_MONOTONIC, &t0);
    for (int t = 0; t < threads; ++t) {
        rg[t].r0 = t * chunk;
        rg[t].r1 = (t + 1) * chunk < M ? (t + 1) * chunk : M;
        pthread_create(&th[t], NULL, worker, &rg[t]);
    }
    for (int t = 0; t < threads; ++t) pthread_join(th[t], NULL);
    clock_gettime(CLOCK_MONOTONIC, &t1);
    double elapsed = (double)(t1.tv_sec - t0.tv_sec) + (double)(t1.tv_nsec - t0.tv_nsec) / 1e9;

    uint32_t sr[8] = {0, 1, 17, 128, 511, 512, 777, 1023};
    uint32_t sc[8] = {0, 3, 64, 200, 511, 512, 900, 1023};
    uint32_t checks = 0, failures = 0; double maxerr = 0.0;
    for (int i = 0; i < 8; ++i) for (int j = 0; j < 8; ++j) {
        uint32_t r = sr[i], c = sc[j]; double ref = 0.0;
        for (uint32_t k = 0; k < K; ++k) ref += (double)gen_a(r, k) * (double)gen_b(k, c);
        double err = fabs((double)C[r * N + c] - ref);
        if (err > maxerr) maxerr = err; ++checks;
        if (err > 1e-2) ++failures;
    }
    double flop = 2.0 * M * N * K;
    printf("{\"device\":\"CPU\",\"op\":\"sgemm_fp32\",\"threads\":%d,\"M\":%d,\"N\":%d,\"K\":%d,"
           "\"elapsed_s\":%.6f,\"gflops\":%.2f,\"checks\":%u,\"failures\":%u,\"max_abs_err\":%.6e}\n",
           threads, M, N, K, elapsed, (flop / elapsed) / 1e9, checks, failures, maxerr);
    return failures ? 2 : 0;
}
