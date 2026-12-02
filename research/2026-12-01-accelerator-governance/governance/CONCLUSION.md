# Conclusion — The Seam Is Where the Contracts Aren't

One night, three planes, and a capstone that arrived by accident.

## The arc

| plane | probe | finding |
|---|---|---|
| **decisions** | `governance_probe.py` | four governance cores, four disjoint axes; no single constitution; `project_os` fails *open* off-axis while others fail *safe* |
| **receipts** | `PROVENANCE_FINDINGS.md` | four systems, four mutually-incompatible receipt identity/integrity models; no cross-system `verify()` |
| **serialization** | `serialization_probe.py`, `recipe_invariance_probe.py` | the one self-verifying primitive (`sha256(json.dumps(...))`) forks on equal values, collides on distinct ones, and refuses whole input classes — recipe-invariantly; `sort_keys=True` closes one door of six |

## The capstone (`recipe_name_probe.py`)

While reproducing the byte counts, two careful parties referred to the same
recipe by the shorthand **"sort_keys off"** and computed **different hashes**
— `80ced6c4` (read as compact+unsorted) vs `4daf0160` (read as plain defaults).
Both readings are correct. The phrase expands to **3 distinct ids over one
payload**; even "sort_keys *on*" expands to 2.

This is not a new bug. It is the *same* fork/collision disease, recursed one
level up — from the values inside a payload, to the flags of a serializer, to
the **English name of the recipe itself.** The ambiguity is scale-invariant.

## The law

> A provenance id is only as pinned as the **least pinned layer beneath it** —
> value model, then serializer flags, then the recipe's own name. Shorthand is
> where provenance silently forks.

## The through-line for the whole architecture

Each core examined tonight is clean at its own job. Nothing here is a defect
report against any one system. The repeated failure is always at the **seam**:
the place where one system's quiet assumptions (its axis of authority, its id
model, its payload shape, the words it uses to name a transform) stop being
shared with the next system.

The composition isn't missing a *capability*. It's missing a **contract** —
written down in one place where the parts would be forced to agree:

1. one mandated serializer (kill the compact-vs-`indent=2`-vs-name split);
2. a typed value model (distinguish int/float, forbid `-0.0` drift,
   canonicalize tuple/list/set, reject bytes);
3. Unicode NFC normalization of every string and key;
4. fail closed on `NaN`/`Infinity` instead of emitting invalid JSON;
5. reference recipes by a complete spec, never by shorthand.

None of it is exotic. All of it is unbuilt. That gap — not any hardware wall or
missing feature — is the real frontier these systems share.

*All findings are read-only observations about existing code. No novelty is
claimed and nothing was modified. Numbers independently reproduced from the seed
payload `{"schema":"receipt.v1","receipt_id":"x","status":"ok","evidence":["a","b"],"n":3}`.*
