# Verdict — Local quantized inference on this phone is legitimate

A standalone receipt for the accelerator thread. Every number below is in this
milestone's artifacts with a bit-exact or thermal-logged provenance; nothing
here is asserted beyond what was measured on-device from unprivileged Termux
(no root, no vendor libraries).

## The claim

**A phone CPU can serve real quantized-model inference. On the Snapdragon 8
Elite (Armv9.2 Oryon) it is the *fastest reachable* path, and it holds under
sustained load.**

## The evidence

| finding | number | artifact |
|---|---|---|
| int8 NEON `dotprod` GEMM, cold | **103 GOPS** (0/64 wrong) | `cpu_sgemm_int8.c`, `int8-sgemm-8thread.json` |
| fp32 GPU (Vulkan) SGEMM | ~57 GFLOPS | `ACCELERATOR_MATRIX.md` |
| fp32 CPU SGEMM | 20 GFLOPS | `cpu-sgemm-result.json` |
| int8 sustained, 5 min full load | **mean ~100 GOPS (~97% of cold)** | `int8-sustained.ndjson`, `SUSTAINED_THERMAL.md` |
| ML ISA present | dotprod + i8mm + bf16 + fp16 | `neon-intelligence-result.json` |

## What makes it legitimate (not hype)

1. **Fastest reachable substrate.** int8 CPU (103) > fp32 GPU (57) > fp32 CPU
   (20). The NPU is walled; the CPU vector path wins anyway.
2. **No thermal collapse.** 5-minute sustained mean ≈ cold; CPU clusters stayed
   52–74 °C, far from any throttle trip. The 5-min limiter is the DVFS
   governor, not heat.
3. **Verified correct, not just fast.** Every GEMM checked 64 cells against a
   scalar reference: 0 failures, int8 exact.
4. **Headroom unused.** `i8mm` (`SMMLA`) is present and untouched here, so 103
   GOPS is a floor.

## The honest limits (so the receipt can be trusted)

- `GOPS` (int8) ≠ `GFLOPS` (fp32) in precision; the comparison is throughput on
  one problem, the right question for "is quantization worth it here."
- Throughput is a **noisy band** (≈50–175 GOPS/window), not a fixed rate — no
  real-time token-rate guarantee.
- 5-minute sustain rules out a *fast* thermal cliff, not a slow one.
- Numbers are **device-local and reported** (ARM intrinsics; an x86 host
  corroborates the ISA flags against the Oryon spec, not the throughput).

## Bottom line

The capability is real and measured. We are **not** building a runtime — this
milestone exists to record that the door is open and the hallway is fast enough
to walk. No novelty is claimed beyond "we measured the existing silicon."
