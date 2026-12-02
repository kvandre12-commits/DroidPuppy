# Accelerator Execution Matrix — unprivileged Termux, no root, no runtime replacement

Device: Samsung SM-S931U · Snapdragon 8 Elite (SM8750) · Android 15 kernel 6.6.
All experiments run as the Termux app UID. No root, no ADB, no system
modification. Native probes compiled with `clang --target=aarch64-linux-android37`
and reach vendor silicon by `dlopen()`ing Android system libraries.

## Verdict: what we can actually compute on

| Accelerator | Path tried | Result | Evidence |
|---|---|---|---|
| **Adreno 830 GPU** | `dlopen(/system/lib64/libvulkan.so)` → Vulkan compute | **EXECUTES** | `sgemm_probe.c`, verified FP32 SGEMM |
| CPU (Oryon ×8) | native pthreads | executes (baseline) | `cpu_sgemm_baseline.c` |
| Adreno GPU | OpenCL (`libOpenCL*.so`) | **BLOCKED** | linker namespace rejects vendor lib |
| Hexagon NPU/DSP | QNN HTP + FastRPC (`libcdsprpc.so`) | **BLOCKED (×2)** | namespace block + `/dev/fastrpc-*` EACCES |
| Video HW (Codec2) | `dlopen(libmediandk.so)` AMediaCodecStore | **UNSAFE** | Scudo heap corruption in libc++ dtor |
| Video HW (Codec2) | FFmpeg `h264_mediacodec` | **UNQUALIFIED** | encoder start hangs >45s in Termux UID |

**Only the Adreno GPU (via Vulkan) is a usable general compute accelerator
from unprivileged Termux.** Everything else is either CPU, walled off by the
Android linker namespace / SELinux, or ABI-unsafe to inject into this process.

## The real GPU workload (not enumeration)

`sgemm.comp` + `sgemm_probe.c`: tiled (16×16 shared-memory) single-precision
matrix multiply, C = A·B, 1024×1024×1024 = 2.15 GFLOP per pass. Correctness is
checked on 64 sampled outputs against a double-precision CPU reference.

Measured (warmed), 30 passes per submit:

```
Adreno 830 (Vulkan):  ~57 GFLOP/s   0 failures   max_abs_err 0.0
CPU 8 threads:         20.2 GFLOP/s  0 failures
CPU 1 thread:           9.0 GFLOP/s  0 failures
```

GPU ≈ 2.8× the 8-core CPU on the identical naive algorithm. Both are
unoptimised (host-visible coherent memory, no register blocking / NEON), so
each has large headroom; the point is *verified execution on the silicon*, not
a peak-performance claim.

## Operational constraints discovered (not in any datasheet)

1. **GPU watchdog / TDR.** A single Vulkan submit that runs more than a few
   seconds is killed with `VK_ERROR_DEVICE_LOST` (-4). 200 passes (~9.6s) in one
   submit died; 30 passes (~1.1-1.4s) are safe. Sustained GPU compute **must be
   chunked across submits**. TDR recovery works — later submits succeeded.
2. **Build target lie.** Termux's default `__ANDROID_MIN_SDK_VERSION__` is 24,
   so headers mark API-26/36 symbols "unavailable" though the device exports
   them. Compile these probes with `--target=aarch64-linux-android37`.
3. **C ABI vs C++ facade.** Vulkan's pure C ABI is safe to `dlopen` into a
   Termux libc++ process; `libmediandk`'s C facade over C++ framework objects
   corrupts the Scudo heap on destruction. "Public symbol" ≠ "safe to inject."
4. **Namespace vs device walls are independent.** The NPU is blocked at *both*
   the linker namespace (can't load `libcdsprpc.so`) and the kernel device
   (`/dev/fastrpc-cdsp*` stat/open = EACCES under SELinux). Either alone would
   suffice; both are present. NPU is framework-only (`on_device_intelligence`).

## Files

- `sgemm.comp` / `sgemm.spv` — tiled FP32 SGEMM compute shader.
- `sgemm_probe.c` → `sgemm_probe` — GPU host, correctness + GFLOP/s.
- `cpu_sgemm_baseline.c` → `cpu_sgemm_baseline` — CPU head-to-head.
- `cdsp_dlopen_test.c` / `fastrpc_open_test.c` — NPU double-wall evidence.
- `sgemm-stability.ndjson`, `cpu-sgemm-*.json` — captured results.
