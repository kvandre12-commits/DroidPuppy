#!/usr/bin/env python3
"""Adversarial canonical-serialization probe.

The receipt-archaeology finding proposed SharpEdge's content-addressed
`payload_sha256` as the primitive a *portable* provenance ledger would need.
That proposal is only sound if the canonical form is actually canonical. This
probe stress-tests the REAL `sharpedge...contracts.payload_sha256` on two fronts:

  1. CROSS-SYSTEM: do the systems even emit the same bytes for one payload?
     SharpEdge: json.dumps(sort_keys=True, separators=(",",":"), ensure_ascii=True)
     droid_operator receipt + team_workflows checkpoint (verbatim in their code):
                 json.dumps(..., sort_keys=True, indent=2)
  2. SOUNDNESS: semantically-equal payloads that hash DIFFERENTLY (silent fork),
     semantically-DIFFERENT payloads that hash the SAME (collision), and payloads
     the serializer cannot address at all (crash / invalid JSON).

Read-only: hashes in-memory dicts, writes one results file. No system mutated.
"""
from __future__ import annotations

import hashlib
import json
import sys
import unicodedata
from pathlib import Path

sys.path.insert(0, str(Path.home() / "sharpedge-deterministic-cycle-demo"))

# --- real SharpEdge canonical form -----------------------------------------
try:
    from scripts.alpha_swarm.contracts import canonical_json, payload_sha256
    SHARPEDGE = "imported (scripts.alpha_swarm.contracts)"
except Exception as exc:  # pragma: no cover
    SHARPEDGE = f"replicated (import failed: {exc})"
    def canonical_json(payload):
        return json.dumps(payload, sort_keys=True, separators=(",", ":"),
                          ensure_ascii=True)
    def payload_sha256(payload):
        return hashlib.sha256(canonical_json(payload).encode("utf-8")).hexdigest()


# droid_operator (_write_receipt) + team_workflows (_atomic_json) recipe, verbatim
def recipe_indent2(payload) -> str:
    return json.dumps(payload, sort_keys=True, indent=2)


def h(s: str) -> str:
    return hashlib.sha256(s.encode("utf-8")).hexdigest()


def try_hash(payload):
    """Return ('ok', sha) or ('CRASH', exc) or ('INVALID_JSON', output)."""
    try:
        s = canonical_json(payload)
    except Exception as exc:
        return "CRASH", f"{type(exc).__name__}: {exc}"
    # Is the produced string actually valid, reparseable JSON?
    try:
        json.loads(s, parse_constant=_reject_constant)
    except Exception:
        return "INVALID_JSON", s
    return "ok", hashlib.sha256(s.encode("utf-8")).hexdigest()


def _reject_constant(tok):
    raise ValueError(f"non-standard JSON constant: {tok}")


# ---------------------------------------------------------------------------
NFC = unicodedata.normalize("NFC", "cafe\u0301")   # 'café' composed  -> 'caf\xe9'
NFD = unicodedata.normalize("NFD", "cafe\u0301")   # 'café' decomposed -> 'cafe\u0301'

SOUNDNESS = [
    dict(id="key-order-control", why="sorted keys should neutralize order",
         a={"a": 1, "b": 2}, b={"b": 2, "a": 1}, expect="MATCH"),
    dict(id="int-vs-float", why="1 and 1.0 are numerically equal",
         a={"x": 1}, b={"x": 1.0}, expect="MATCH"),
    dict(id="signed-zero", why="0.0 == -0.0 numerically",
         a={"x": 0.0}, b={"x": -0.0}, expect="MATCH"),
    dict(id="unicode-nfc-vs-nfd", why="'café' composed vs decomposed look identical",
         a={"name": NFC}, b={"name": NFD}, expect="MATCH"),
    dict(id="int-key-vs-str-key", why="distinct Python dicts (int 1 vs str '1')",
         a={1: "v"}, b={"1": "v"}, expect="DIFFER"),
    dict(id="tuple-vs-list", why="distinct Python types, same elements",
         a={"x": [1, 2]}, b={"x": (1, 2)}, expect="DIFFER"),
    dict(id="bool-vs-int", why="Python True == 1, but JSON true != 1",
         a={"x": True}, b={"x": 1}, expect="DIFFER"),
]

ADDRESSABILITY = [
    dict(id="nan", payload={"x": float("nan")}),
    dict(id="infinity", payload={"x": float("inf")}),
    dict(id="set-value", payload={"x": {1, 2, 3}}),          # project_os raw sets
    dict(id="bytes-value", payload={"x": b"\x00\x01"}),
    dict(id="tuple-key", payload={(1, 2): "v"}),
]


def main():
    report = {"sharpedge_source": SHARPEDGE, "cross_system": {},
              "soundness": [], "addressability": []}

    # 1. cross-system byte agreement
    sample = {"schema": "receipt.v1", "receipt_id": "x", "status": "ok",
              "evidence": ["a", "b"], "n": 3}
    a_bytes = canonical_json(sample)
    b_bytes = recipe_indent2(sample)
    report["cross_system"] = {
        "sharpedge_len": len(a_bytes), "sharpedge_sha": h(a_bytes),
        "indent2_len": len(b_bytes), "indent2_sha": h(b_bytes),
        "same_bytes": a_bytes == b_bytes,
        "same_sha": h(a_bytes) == h(b_bytes),
    }

    # 2. soundness pairs
    for c in SOUNDNESS:
        sa, sb = try_hash(c["a"]), try_hash(c["b"])
        if sa[0] != "ok" or sb[0] != "ok":
            observed = f"NONDETERMINABLE({sa[0]}/{sb[0]})"
        else:
            observed = "MATCH" if sa[1] == sb[1] else "DIFFER"
        verdict = "as-expected" if observed == c["expect"] else "*** CRACK ***"
        report["soundness"].append(
            {"id": c["id"], "why": c["why"], "expect": c["expect"],
             "observed": observed, "verdict": verdict,
             "a": repr(c["a"]), "b": repr(c["b"])})

    # 3. addressability
    for c in ADDRESSABILITY:
        status, detail = try_hash(c["payload"])
        report["addressability"].append(
            {"id": c["id"], "payload": repr(c["payload"]),
             "status": status, "detail": str(detail)[:120]})

    Path("serialization-probe.json").write_text(json.dumps(report, indent=2))

    # readable
    print(f"SharpEdge canonical form: {SHARPEDGE}\n")
    cs = report["cross_system"]
    print("1. CROSS-SYSTEM byte agreement for ONE identical payload:")
    print(f"   SharpEdge compact : len={cs['sharpedge_len']:>3}  sha={cs['sharpedge_sha'][:16]}…")
    print(f"   indent=2 recipe   : len={cs['indent2_len']:>3}  sha={cs['indent2_sha'][:16]}…")
    print(f"   -> same bytes? {cs['same_bytes']}   same hash? {cs['same_sha']}")
    print("   (droid_operator & team_workflows write indent=2; SharpEdge compact.)\n")

    print("2. SOUNDNESS — do semantically-equal payloads share one id?")
    for r in report["soundness"]:
        flag = "   " if r["verdict"] == "as-expected" else " ! "
        print(f"{flag}{r['id']:<22} expect={r['expect']:<7} observed={r['observed']:<22} {r['verdict']}")
        print(f'      {r["a"]}  vs  {r["b"]}   — {r["why"]}')
    print()
    print("3. ADDRESSABILITY — can the canonical form even hash these?")
    for r in report["addressability"]:
        print(f"   {r['id']:<14} {r['status']:<13} {r['payload']}")
        if r["status"] != "ok":
            print(f"      -> {r['detail']}")

    cracks = [r for r in report["soundness"] if r["verdict"] != "as-expected"]
    bad = [r for r in report["addressability"] if r["status"] != "ok"]
    print(f"\nSUMMARY: {len(cracks)} canonical-form crack(s), "
          f"{len(bad)}/{len(ADDRESSABILITY)} payloads unaddressable.")


if __name__ == "__main__":
    main()
