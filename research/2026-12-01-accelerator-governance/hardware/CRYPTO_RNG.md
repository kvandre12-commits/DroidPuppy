# The fixed-function bank we ignored — hardware RNG + crypto units

All night the accelerator hunt was about *compute* (GPU/NPU/NEON). The same
`cpuinfo` line advertised a second, unrelated class of on-die accelerator we
never looked at: a bank of fixed-function crypto units and a **true hardware
entropy source**, all reachable from unprivileged Termux via single
instructions. `hw_crypto_rng_probe.c` probes it.

## Present (HWCAP), all TRUE

`aes`, `pmull`, `sha1`, `sha2`, `sha512`, `sha3`, `sm3`, `sm4`, `crc32`,
and **`rng` (the `RNDR` system register)**.

## Hardware RNG via `RNDR` — the surprise

A single `mrs x, s3_3_c2_c4_0` returns 64 bits of true hardware entropy from the
core's DRBG, with a success flag in the Z bit — **no syscall, no `/dev/urandom`
(which isn't even accessible here), independent of the kernel entropy pool**
(`entropy_avail` sat at 256 throughout; `/dev/hw_random` absent).

Measured over 2,000,000 reads, unprivileged:
| metric | run 1 | run 2 |
|---|---|---|
| retries (DRBG not ready) | 0 | 0 |
| consecutive repeats | 0 | 0 |
| bit-fraction of ones (ideal 0.5) | **0.50003** | **0.49998** |
| rate | 201 MB/s | 154 MB/s |

Bit balance is essentially perfect; zero retries means the DRBG never stalled;
the rate varies ~25% run-to-run, consistent with the DVFS-governor variance
measured in `SUSTAINED_THERMAL.md`. This is a basic sanity check, **not** a
cryptographic randomness audit (no NIST STS / dieharder run) — but the door to
userspace hardware entropy is open and delivering.

## CRC32 fixed-function unit — verified, with a caught bug

- Correctness: standard CRC-32 of `"123456789"` = **`0xCBF43926`** — matches. 
- Throughput: **4.30 GB/s** (`__crc32d`, 8 bytes/instr).

Evidence hygiene note: the *first* throughput run reported `3441476 GB/s` —
physically impossible. At `-O3` the compiler saw the final CRC value was unused
and **dead-code-eliminated the entire timed loop**, so elapsed ≈ 0. Fixed by
printing the running CRC (`buffer_crc 0x8895BB77`) so the loop cannot be
eliminated; the 4.30 GB/s figure is from the corrected binary. The bogus number
is recorded here precisely so it is not mistaken for a result.

## Why this matters for the map

We now have **two orthogonal accelerator classes** reachable from unprivileged
userspace on this phone: the *compute* path (NEON int8 103 GOPS, GPU 57 GFLOPS)
and this *crypto/entropy* path (hardware DRBG + AES/SHA/SM/CRC fixed function).
The NPU remains the only walled block. The crypto units (`aes`, `sha*`) were
not benchmarked here — only detected and, for CRC32/RNDR, exercised — so that
headroom is noted, not claimed.

Artifacts: `src/hw_crypto_rng_probe.c`, `results/hw-crypto-rng-result.json`.
No novelty claimed; these are measurements of existing silicon.
