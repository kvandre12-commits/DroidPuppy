# Local Evidence Pipeline — the three axes compose

A smallest-working demonstration that tonight's three threads compose into one
local pipeline that can **hash, authenticate, and protect** a real research
receipt, and let an **independent process verify it with no access to whatever
intelligence produced it**. Unprivileged Termux; no invented cryptography; no
new dependencies (all primitives were already installed).

## The Van Dress Provenance Principle

> A provenance identity is only as trustworthy as the **least-pinned layer
> beneath it**. Therefore canonicalize *completely* before hashing — one
> mandated serializer, typed values, NFC-normalized text, no non-finite
> numbers, no ambiguous key types — and let the identity **be** the content
> hash of that fully pinned canonical form.

Derived tonight from the serialization probes (`../governance/CONCLUSION.md`),
which showed the fork/collision cracks live in the *value model*, not the
formatter. `vandress.py` implements it by reusing SharpEdge's `canonical_json`
as the one serializer and pinning the value model on top.

## Architecture reuse (nothing new invented)

| need | reused from | how |
|---|---|---|
| deterministic identity | SharpEdge `canonical_json` + Van Dress principle | `vandress.identity()` |
| hash | `hashlib.sha256` → libcrypto → **ARMv8 SHA2** | content id |
| authenticate | `cryptography` **Ed25519** signature | over the content id |
| protect | `cryptography` **AES-256-GCM** → **ARMv8 AES** | seals the envelope |
| entropy | **RNDR** hardware DRBG (`CRYPTO_RNG.md`) | `./hwrng` → keys & nonces |
| fail-closed verdict | `team_workflows` `_parse_verdict` shape | all-checks-must-pass |
| sealed envelope | `droid_operator` receipt envelope idea | typed, atomic |

The signing key is an **evidence authority**, deliberately separate from any
model or provider. That separation is exactly what makes verification survive a
model-provider change.

## Result (from `demo.py`, real `evaluation_receipt.v1`)

Evidence id (Van Dress): `511502767c84e82ac1ec457308d1e64f6ec219707cabddf23280be3507b3ac37`

| scenario | expect | got | why |
|---|---|---|---|
| happy path | ACCEPT | ACCEPT | all layers pass |
| **model-provider change** | ACCEPT | **ACCEPT** | identity binds to content, not provider — **id identical across providers** |
| tamper evidence + re-seal | REJECT | REJECT | `signature` — attacker can't forge the authority key even with a self-consistent id |
| flip one ciphertext byte | REJECT | REJECT | `aead_tag` — the protect layer |
| untrusted authority | REJECT | REJECT | `authority_is_trusted` + `signature` — key-swap defeated |

**Two independent tamper-rejection mechanisms** (Ed25519 signature *and* the
AES-GCM tag), and a **provably model-agnostic identity**.

## Measurements

| | value | reading |
|---|---|---|
| SHA-256 throughput | **1.55 GB/s** | > 1.5 ⇒ consistent with ARMv8 SHA2 engaged (sw-only ~0.3–0.6) |
| AES-256-GCM seal / open | 1.21 / 1.17 GB/s | consistent with ARMv8 AES engaged |
| Ed25519 sign / verify | 70.5 / 163 µs | — |
| end-to-end issue+verify | **12.4 ms** | whole pipeline per receipt |

## Honest limits

- SHA/AES throughput is **consistent with** hardware acceleration, not proof the
  instruction retired; libcrypto selects it via `getauxval`, and the rate rules
  out a software-only path.
- The AES-GCM key is shared **verification material** (like the pubkey);
  "independent of the model" means no LLM/agent is needed to verify, not that
  verification needs zero secrets.
- The receipt is `evaluation_receipt.v1`-shaped with identity fields from
  SharpEdge's real `payload_sha256`; it was not emitted through a full locked
  manifest pipeline (kept minimal on purpose).
- Keys are ephemeral per run; randomness passed only a basic sanity check, not a
  cryptographic audit. This is a demonstration, not a product. No novelty claimed.
