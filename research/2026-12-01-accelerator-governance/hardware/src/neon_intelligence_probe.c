// Probes the CPU's ML-relevant SIMD surface and proves it computes.
// Unprivileged: reads AT_HWCAP/AT_HWCAP2, runs an fp32 NEON dot (baseline
// asimd), and an int8 dot-product (vdotq_s32) IFF the dotprod cap is present.
#include <arm_neon.h>
#include <stdint.h>
#include <stdio.h>
#include <sys/auxv.h>

#ifndef HWCAP_ASIMD
#define HWCAP_ASIMD    (1 << 1)
#endif
#ifndef HWCAP_FPHP
#define HWCAP_FPHP     (1 << 9)
#endif
#ifndef HWCAP_ASIMDHP
#define HWCAP_ASIMDHP  (1 << 10)
#endif
#ifndef HWCAP_ASIMDDP
#define HWCAP_ASIMDDP  (1 << 20)
#endif
#ifndef HWCAP_SVE
#define HWCAP_SVE      (1 << 22)
#endif
#ifndef HWCAP2_SVE2
#define HWCAP2_SVE2    (1 << 1)
#endif
#ifndef HWCAP2_I8MM
#define HWCAP2_I8MM    (1 << 13)
#endif
#ifndef HWCAP2_BF16
#define HWCAP2_BF16    (1 << 14)
#endif
#ifndef HWCAP2_SME
#define HWCAP2_SME     (1 << 23)
#endif

static float neon_dot_f32(const float *a, const float *b, int n) {
    float32x4_t acc = vdupq_n_f32(0.0f);
    int i = 0;
    for (; i + 4 <= n; i += 4)
        acc = vfmaq_f32(acc, vld1q_f32(a + i), vld1q_f32(b + i));
    float s = vaddvq_f32(acc);
    for (; i < n; ++i) s += a[i] * b[i];
    return s;
}

__attribute__((target("dotprod")))
static int32_t neon_dot_i8(const int8_t *a, const int8_t *b, int n) {
    int32x4_t acc = vdupq_n_s32(0);
    int i = 0;
    for (; i + 16 <= n; i += 16)
        acc = vdotq_s32(acc, vld1q_s8(a + i), vld1q_s8(b + i));
    int32_t s = vaddvq_s32(acc);
    for (; i < n; ++i) s += (int32_t)a[i] * b[i];
    return s;
}

int main(void) {
    unsigned long h1 = getauxval(AT_HWCAP), h2 = getauxval(AT_HWCAP2);
    printf("{\n");
    printf("  \"asimd_neon\": %s,\n", (h1 & HWCAP_ASIMD) ? "true" : "false");
    printf("  \"fp16_scalar(fphp)\": %s,\n", (h1 & HWCAP_FPHP) ? "true" : "false");
    printf("  \"fp16_vector(asimdhp)\": %s,\n", (h1 & HWCAP_ASIMDHP) ? "true" : "false");
    printf("  \"dotprod(asimddp)\": %s,\n", (h1 & HWCAP_ASIMDDP) ? "true" : "false");
    printf("  \"i8mm\": %s,\n", (h2 & HWCAP2_I8MM) ? "true" : "false");
    printf("  \"bf16\": %s,\n", (h2 & HWCAP2_BF16) ? "true" : "false");
    printf("  \"sve\": %s,\n", (h1 & HWCAP_SVE) ? "true" : "false");
    printf("  \"sve2\": %s,\n", (h2 & HWCAP2_SVE2) ? "true" : "false");
    printf("  \"sme\": %s,\n", (h2 & HWCAP2_SME) ? "true" : "false");

    float a[10], b[10];
    for (int i = 0; i < 10; ++i) { a[i] = i + 1; b[i] = 2.0f; }
    printf("  \"neon_f32_dot_check\": %.1f,\n", neon_dot_f32(a, b, 10)); // expect 110.0

    if (h1 & HWCAP_ASIMDDP) {
        int8_t x[32], y[32];
        for (int i = 0; i < 32; ++i) { x[i] = 1; y[i] = 2; }
        printf("  \"neon_i8_dotprod_check\": %d,\n", neon_dot_i8(x, y, 32)); // expect 64
        printf("  \"quantized_inference_primitive\": \"usable\"\n");
    } else {
        printf("  \"quantized_inference_primitive\": \"dotprod_absent\"\n");
    }
    printf("}\n");
    return 0;
}
