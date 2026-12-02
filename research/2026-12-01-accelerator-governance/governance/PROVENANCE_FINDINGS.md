# Provenance Plane — Receipt Archaeology & Canonical-Form Cracks

Follow-on to the governance-consistency probe. Where that mapped the *decision*
plane, this maps the *evidence/provenance* plane across the same systems.
Read-only: source reads plus one adversarial hashing probe over in-memory dicts.
No system was modified.

## Part 1 — Receipt archaeology (source reads)

At least four systems emit a thing called a "receipt." They embody four
mutually-incompatible theories of identity and integrity:

| system | receipt identity | integrity guarantee | source |
|---|---|---|---|
| `project_os_hooks` `RunReceipt` | none (no id/timestamp) | none — in-memory budget/evidence tally | `receipt.py` |
| `team_workflows` checkpoint | file path + task ids | atomic write only | `runtime.py::_atomic_json` |
| `droid_operator` receipt | random `uuid4` | partial — `request_sha256` hashes the *request*, not the record | `runtime.py::_write_receipt` |
| `SharpEdge` evaluation receipt | **content-addressed** `payload_sha256` | full — id *is* the hash; same inputs→same id | `alpha_swarm/contracts.py` |

`droid_operator.Authority.approval_receipt` is a fifth meaning: an opaque
**credential string**, not a record, required iff `level == operator_confirmed`.

The identity models are mutually exclusive by construction — a random UUID can
never equal a content hash can never equal "nothing." **No system can verify
another's receipt; there is no cross-system `verify(receipt)`.** The architecture
has provenance everywhere and *portable* provenance nowhere. SharpEdge's
`payload_sha256` is the only self-verifying primitive and is the obvious
candidate for a unified ledger — which Part 2 stress-tests.

## Part 2 — Is `payload_sha256` actually canonical? (adversarial probe)

`serialization_probe.py` imports the **real**
`scripts.alpha_swarm.contracts.payload_sha256`
(`json.dumps(sort_keys=True, separators=(",",":"), ensure_ascii=True)`) and
attacks it. Results in `serialization-probe.json`.

### Cross-system: the systems don't even agree on bytes

One identical payload, two recipes actually used in the codebase:
- SharpEdge compact → 81 bytes, sha `7ffe23e7…`
- `indent=2` (droid_operator receipt + team_workflows checkpoint, verbatim) →
  115 bytes, sha `f003294e…`

**Same payload, different hash.** Content-addressing is content-addressed only
*within a single recipe*. A unified ledger must mandate one serializer first.

### Soundness: 5 cracks in the "canonical" form

| case | semantically | observed | consequence |
|---|---|---|---|
| `int` vs `float` (`1` vs `1.0`) | equal | **DIFFER** | silent **fork** — same number, two ids |
| signed zero (`0.0` vs `-0.0`) | equal | **DIFFER** | silent fork |
| unicode `NFC` vs `NFD` ("café") | identical on screen | **DIFFER** | silent fork — any renormalizing hop re-ids the receipt |
| int key `1` vs str key `"1"` | different dicts | **COLLIDE** | silent **collision** — two payloads, one id |
| `tuple` vs `list` (`(1,2)` vs `[1,2]`) | different types | **COLLIDE** | type erasure → collision |

So the id both **forks** (equal things → different ids) and **merges**
(different things → same id). Only key-ordering and `bool`-vs-`int` behaved.

### Addressability: 5/5 adversarial payloads cannot be hashed at all

- `NaN`, `Infinity` → produce `{"x":NaN}` / `{"x":Infinity}`: **invalid JSON**,
  not reparseable by a strict parser — the id is computed over a non-JSON string.
- `set`, `bytes`, tuple-as-key → **`TypeError`** (crash). Notably `project_os`'s
  `RunReceipt` stores raw `set`s (`required_evidence`/`observed_evidence`); a
  naive hash of its state would crash — it survives only because `to_dict()`
  pre-sorts the sets to lists. The provenance layer would have to normalize this.

## Conclusion

The "missing primitive" from the receipt-archaeology finding is real but has a
**cracked foundation**. `payload_sha256` is a sound identity *only* for the
narrow payload space SharpEdge itself produces (JSON primitives, NFC text, no
int/float ambiguity, no signed zero). As a *universal* provenance id it silently
forks, silently collides, and refuses whole classes of input.

A trustworthy portable ledger therefore needs, before any hashing:
1. one mandated serializer (kill the compact-vs-`indent=2` split);
2. a typed value model that distinguishes `int`/`float`, forbids `-0.0`
   drift, and rejects or canonicalizes `tuple`/`list` and `set`;
3. Unicode NFC normalization of all strings and keys;
4. rejection of `NaN`/`Infinity` (fail closed, not emit invalid JSON).

None of this is exotic — it is exactly the hardening that separates
"a hash that usually works" from "a canonical identity." It is not built.
No novelty is claimed; this is an internal robustness finding about existing code.
