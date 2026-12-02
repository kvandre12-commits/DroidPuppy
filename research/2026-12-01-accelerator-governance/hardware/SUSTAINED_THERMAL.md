# Sustained int8 throughput under thermal load — measured

Follow-on to `NEON_INFERENCE.md`, which measured a *cold* 103 GOPS and flagged
the open question: does it hold under a real (multi-minute) inference loop, or
does DVFS throttle it? `sustained_int8_probe.c` ran the 1024³ int8 dotprod GEMM
continuously for **300 s, 8 threads**, sampling per-10 s-window GOPS alongside
both CPU clusters' hottest thermal zones (68 zones on-device; `cpu-0-*` = perf
cluster, `cpu-1-*` = other cluster). 29 windows captured (run auto-backgrounded
one window early). Unprivileged; no core pinning.

## The prediction was wrong, and that's the finding

I expected a monotonic thermal decay. Instead:

- **5-minute mean ≈ 100 GOPS** — statistically indistinguishable from the cold
  103 (~97%). **The int8 path does not thermally collapse over 5 minutes.**
- **But throughput is wildly non-deterministic:** windows ranged **49 → 177
  GOPS** (3.6×), CV ≈ 30%. The first 10 s window (177 GOPS) ran *faster* than
  the cold 0.4 s benchmark — boost clock the short bench never caught.
- **Mild downward drift:** first-half mean (t≤150 s) ≈ 121 GOPS vs second-half
  (t≥160 s) ≈ 78 GOPS — a real ~35% sag, buried under the oscillation.

## The limiter is NOT junction temperature

| | observed |
|---|---|
| perf-cluster (`cpu-0`) window-max | 52.3 – **74.2** °C |
| other cluster (`cpu-1`) window-max | 47.1 – 69.9 °C |
| typical AP throttle trip | ~95 – 110 °C |

Temperature **never approached a thermal trip**, and it rose and fell *in phase*
with GOPS (heat follows work — positive correlation). If a junction-temperature
cliff were the limiter, hot windows would precede GOPS drops; they don't. So at
5 minutes the binding constraint is the **DVFS governor / scheduler / power
(PMIC current) budget on a shared, non-realtime Android system** — background
activity, frequency hunting, core migration — not exhausted thermal headroom.

## Consequences

1. **Local quantized inference is viable sustained** — ~100 GOPS average over
   5 min, no collapse. The cold number was not a mirage.
2. **You cannot count on *stable* throughput.** Plan for a noisy band (≈50–175
   GOPS here), not a fixed rate — real-time token-rate guarantees are unsafe.
3. **The variance is partly recoverable, and the thermal ceiling is not yet the
   wall.** Headroom remained (~74 °C peak), so core affinity to the prime
   cores, raised scheduling priority, and Android's sustained-performance mode
   are the obvious next levers — none used here.

## Caveats

- **5 minutes only.** Longer runs or higher ambient could still find a thermal
  wall; this rules out a *fast* cliff, not all throttling.
- **No core pinning / priority / sustained-perf mode** — defaults on a shared
  phone, so some variance is other apps, not the kernel.
- The trip sensor the governor actually acts on may not be among the zones read;
  "temperature stayed low" means *the CPU-cluster zones* stayed low.
- Throughput is **device-local and reported** (ARM intrinsics; an x86 host
  cannot re-run). The per-window curve is the evidence; see
  `results/int8-sustained.ndjson`. No novelty claimed.
