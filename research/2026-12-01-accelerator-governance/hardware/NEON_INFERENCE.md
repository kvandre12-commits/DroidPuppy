# NEON int8 as a local-inference substrate — measured

Follow-on to `ACCELERATOR_MATRIX.md`. The matrix established GPU reachable / NPU
walled. This answers the next question: is the CPU's quantized-inference path
(NEON `dotprod`/`i8mm`) a real direction, by **measuring** it against the fp32
SGEMM numbers already in this milestone. Unprivileged Termux, no root, no vendor
libraries.

## SIMD surface (verified compute, flags corroborated against Armv9.2 Oryon spec)

`neon_intelligence_probe.c` — reads `AT_HWCAP`/`AT_HWCAP2` and runs the kernels:
`asimd`, `fp16` (scalar+vector), **`dotprod`**, **`i8mm`**, **`bf16`** all TRUE;
`sve`/`sve2`/`sme` all FALSE. The int8 `vdotq_s32` and fp32 self-checks returned
correct values (64, 110.0).

Three *different* kinds of availability, only one software-changeable:
- **Hexagon NPU** — present silicon, **walled** (linker namespace + SELinux).
- **SVE/SME** — **absent silicon**; Qualcomm did not implement it on Oryon.
- **NEON (+dotprod/i8mm/bf16)** — present **and reachable**. This is the lever.

## Head-to-head (1024³, identical `2·N³` op accounting)

| kernel | threads | throughput | correctness |
|---|---|---|---|
| **int8 NEON dotprod** | 8 | **103.01 GOPS** | 0/64 wrong |
| **int8 NEON dotprod** | 1 | **51.89 GOPS** | 0/64 wrong |
| fp32 CPU SGEMM | 8 | 20.19 GFLOPS | 0/64, err 0.0 |
| fp32 CPU SGEMM | 1 | 8.97 GFLOPS | 0/64, err 0.0 |
| fp32 GPU (Vulkan) | — | ~57 GFLOPS | 0/64, err 0.0 |

## What the number says

1. **On this device the quantized CPU path is the fastest *reachable* GEMM** —
   103 GOPS int8 beats the 57 GFLOPS fp32 GPU and is ~5.1× the 20 GFLOPS fp32
   CPU. With the NPU walled, CPU-int8 is not a consolation prize; it is the lead.
2. **Per-core, quantization buys ~5.8×** (int8 1-thread 51.9 vs fp32 1-thread
   8.97) — from `dotprod` (16 MACs/instr) plus 4× smaller operands easing cache
   and bandwidth.
3. **Thread scaling is poor (~2×, 1→8), not the ISA's fault.** The fp32 baseline
   scaled the same way (~2.2×). The limiter is core heterogeneity (few fast
   Oryon cores, not 8 equal ones), memory bandwidth, and DVFS — so the lever is
   *better kernels*, not more threads.
4. **103 GOPS is a floor, not a ceiling.** This is a naive `dotprod` kernel with
   no tiling/packing. `i8mm` (`SMMLA`) is present and **unused here**; it does
   int8 2×2 matmul tiles and would roughly double this again.

## Honest caveats

- `GOPS` (int8) and `GFLOPS` (fp32) are **different numeric types**; the table
  compares *throughput on the same problem*, which is the right question for
  "is quantization worth it here," not a precision-equivalent claim.
- Short runs only — **thermal sustain over minutes was not measured**; expect
  DVFS throttling under a real inference loop.
- Intrinsics are ARM; these throughput numbers are **device-local and reported**
  (an x86 host cannot re-run them). The *flag set* is independently corroborable
  against the Oryon spec; the *throughput* is not.

## Verdict

Local quantized inference on this phone is a **real direction**, not a theory:
103 GOPS int8, verified correct, from unprivileged userspace with a naive kernel
and `i8mm` still on the table. A few-hundred-M to low-single-digit-B parameter
quantized model is realistically servable on the CPU alone.

Artifacts: `src/neon_intelligence_probe.c`, `src/cpu_sgemm_int8.c`,
`results/neon-intelligence-result.json`, `results/int8-sgemm-8thread.json`,
`results/int8-sgemm-1thread.json`. No novelty claimed.
