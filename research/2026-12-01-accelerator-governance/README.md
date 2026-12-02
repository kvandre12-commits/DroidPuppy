# Research Milestone — Accelerator Reachability & Governance Consistency (2026-12-01)

Reproducible record of two exploratory experiments run on-device from an
**unprivileged Termux userspace (no root)**. This is a research snapshot, not a
product change. It modifies no baselines, ships no runtime code, and is intended
to live only on its research branch.

- **Device under test:** Samsung SM-S931U, Qualcomm SM8750 (Snapdragon 8 Elite),
  Android 15, ARM64, Termux unprivileged UID, bootloader locked, Verified Boot green.
- **Scope:** what compute accelerators an unprivileged process can actually reach,
  and whether the project's several governance cores form a consistent whole.
- **Non-goals:** no privilege escalation, no exploit, no claim of novelty, no
  change to `main` or to any protected baseline.

> **Reproducibility caveat.** The hardware results are specific to this SoC,
> this Android build, and the toolchain versions present in Termux at capture
> time. They are offered as a captured observation with exact methods, not as a
> portable benchmark. The governance experiment is fully deterministic and
> portable (pure Python, standard library).

---

## Experiment A — Accelerator reachability from unprivileged Termux

**Question:** which of the SoC's compute engines can an unprivileged process
actually run a real workload on, and which are walled off?

**Method:** small native probes compiled with
`clang --target=aarch64-linux-android37` that `dlopen()` Android/vendor system
libraries and attempt real work. Sources in `hardware/src/`, captured results in
`hardware/results/`, one-page verdict in `hardware/ACCELERATOR_MATRIX.md`.

### Positive finding (what works)

- **GPU (Adreno) via Vulkan compute is reachable and usable.** A tiled 16×16
  FP32 SGEMM (1024³) `dlopen`ing `/system/lib64/libvulkan.so` ran correctly:
  warm throughput ~57 GFLOPS across chunked 30-iteration submits,
  **0/64 sampled outputs wrong, max abs error 0.0** (bit-exact; generators use
  power-of-two fractions). A pthreads CPU baseline on the same algorithm/check:
  ~20 GFLOPS (8 threads), ~9 GFLOPS (1 thread). See
  `results/cpu-sgemm-result.json`, `results/cpu-sgemm-1thread.json`,
  `results/sgemm-stability.ndjson`.

### Negative findings (what is walled off — recorded as evidence)

- **NPU / Hexagon DSP (QNN HTP) is unreachable, two independent walls:**
  - `src/cdsp_dlopen_test.c`: `dlopen` of `libcdsprpc.so` / `libQnnHtp.so` is
    **blocked by the linker namespace** ("not accessible for the namespace").
  - `src/fastrpc_open_test.c`: `open()` on `/dev/fastrpc-cdsp*` returns
    **EACCES** under SELinux.
  - Conclusion: Hexagon is framework-only from this UID.
- **Hardware video codec injection is unsafe from this UID:**
  `src/android_codec_probe.cpp` (`dlopen(libmediandk.so)`) corrupts the Scudo
  heap in a libc++ destructor — a C facade over C++ framework state is not safe
  to inject this way. (Raw strace was 792 KB and is intentionally omitted.)
- **GPU watchdog (TDR):** a single ~9.6 s GPU submit triggers
  `VK_ERROR_DEVICE_LOST`; sustained GPU compute must be chunked across submits.

### Sensor sub-experiment — access vs. enumeration (the honest correction)

An earlier draft over-claimed that the phone's fused/classifier sensors were a
"free always-on inference backend." `src/sensor_access_probe.c` tests this
properly by attempting `ASensorEventQueue_enableSensor()` on **all 43** sensors
and recording accept/reject (`results/sensor-access-result.json`):

- **25 accepted, 18 rejected.** The split is namespace-shaped: standard AOSP
  `android.sensor.*` types are accepted; **every** proprietary
  `com.samsung.sensor.*` classifier (drop, car-crash, pocket-mode, back-tap,
  call-gesture, …) is **rejected (`rc=-22`)**.
- Only **3** channels were observed actually streaming (pressure, accelerometer,
  gravity; `results/sensor-gravity.json`, `results/sensor-accelerometer.json`).
  5 accepted sensors are trigger-only and were **not** shown to fire.

**Explicitly withdrawn claims (not supported by the data):**
1. *Which processor performed sensor fusion* — not recoverable from unprivileged
   userspace. `vendor="QTI"` is a provenance label, not an execution-location
   measurement.
2. *Which fusion algorithm was used* — closed firmware; only an input→output
   transfer function is observable.
3. *That the gravity-vs-accelerometer magnitude difference (9.807 vs 9.780) is a
   "measure of computation"* — a scalar delta between two non-simultaneous output
   streams is neither computational work nor proof of derivation.

The only supported sensor claim: **an unprivileged process can obtain fused
sensor *observations* for the AOSP sensor set; the Samsung classifier namespace
is not accessible to this UID.**

---

## Experiment B — Governance consistency across four independent cores

**Question:** the project contains several independently-built "deny-by-default,
emit-a-receipt" governance systems. Do they form one consistent constitution?

**Method:** `governance/governance_probe.py` imports the **real** pure decision
functions of four systems and feeds each the same 7-scenario matrix (one
DENY-worthy case per governance axis). Read-only; pure functions only. Output in
`governance/governance-matrix.json`, analysis in `governance/FINDINGS.md`.

The four cores and the axis each actually governs:

| system | axis it decides |
|---|---|
| `project_os_hooks` | resource **budget + evidence** |
| `droid_operator_runtime` | **capability + authority tier** (exact match) |
| `agent-team-workflows` | **delegation identity + verification** |
| `SharpEdge` (doctrine) | **promotion** (never auto-promote) |

### Findings

- The verdict matrix is **block-diagonal**: each axis is decided by exactly one
  "owner" core (which produced the expected DENY in **7/7** scenarios), and each
  core is **mute (N/A)** off its own axis. The systems share vocabulary
  ("authority", "receipt", "deny", "fail-closed") but decide **disjoint**
  questions — they can neither agree nor disagree because they never evaluate the
  same thing. There is **no single constitution**.
- `project_os_hooks`' self-description as a "pure, domain-agnostic, relocatable"
  referee holds **only within the budget/evidence axis**.
- **Sharpest result:** on foreign axes `project_os_hooks` **fails open** (returns
  ALLOW when wired as the tool-call referee — to a budget-counter an authority
  violation is just "one call, under budget"), whereas `droid_operator` and
  `team_workflows` **fail safe** (decline / raise). A genuinely unified referee
  must therefore be a **dispatcher** that routes each decision to its axis-owner
  and **fails closed when no core claims an axis**; the cores compose by *union of
  denials*, never by substitution. That dispatcher does not exist today.

> This is an observation about existing code, not a proposal to change it, and
> not a claim that any single finding is novel.

---

## Reproduction

### Experiment B (deterministic, portable)
```bash
cd research/2026-12-01-accelerator-governance/governance
# requires the four source repos checked out as siblings of $HOME:
#   project_os_hooks/, droid_operator_runtime/, agent-team-workflows/
python governance_probe.py          # prints matrix, writes governance-matrix.json
```
The probe reports core availability honestly; a missing repo yields `N/A`
("unavailable") rather than a fabricated verdict.

### Experiment A (device- and toolchain-specific)
```bash
cd research/2026-12-01-accelerator-governance/hardware/src
# GPU SGEMM (needs glslangValidator + clang NDK target in Termux):
glslangValidator -V sgemm.comp -o sgemm.spv
clang --target=aarch64-linux-android37 -O2 sgemm_probe.c -ldl -o sgemm_probe && ./sgemm_probe
# CPU baseline:
clang --target=aarch64-linux-android37 -O2 cpu_sgemm_baseline.c -lpthread -o cpu && ./cpu
# Negative probes (expected to fail — that is the finding):
clang --target=aarch64-linux-android37 -O2 cdsp_dlopen_test.c  -ldl -o cdsp  && ./cdsp
clang --target=aarch64-linux-android37 -O2 fastrpc_open_test.c      -o frp   && ./frp
# Sensor access census:
clang --target=aarch64-linux-android37 -O2 sensor_access_probe.c -ldl -o sap && ./sap
```

## Integrity

`SHA256SUMS` in this directory hashes every source and result file. Verify with:
```bash
cd research/2026-12-01-accelerator-governance && sha256sum -c SHA256SUMS
```

## Limitations (summary)

- Hardware numbers are single-device, single-build, single-toolchain snapshots.
- "Accepted" sensor subscriptions were not all confirmed to emit events;
  trigger-only sensors need physical stimulus not performed here.
- Governance matrix models `project_os_hooks` on foreign axes via its only
  tool-level hook; that is the honest model of using it as the sole referee, and
  is stated as such rather than hidden.
- No finding here is claimed to be novel or externally significant; this is an
  internal, reproducible record of what was observed.
