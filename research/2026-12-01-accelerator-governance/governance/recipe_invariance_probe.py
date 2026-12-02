#!/usr/bin/env python3
"""Recipe-invariance probe — tests the generalization that the canonical-form
cracks are a property of the `sha256(json.dumps(...))` DEFAULT RECIPE, not of
SharpEdge's specific function.

Two questions:
  A. Is the crack SET (which pairs fork / collide / go unaddressable) the same
     across different json.dumps recipes?  -> if yes, the cracks are inherent.
  B. Do the BYTES / hashes differ across recipes for one identical payload?
     -> if yes, "content-addressed" is per-dialect, not universal.

Also emits the exact SEED PAYLOAD + its serializations + lengths + sha256 so the
cross-system numbers (81 vs 115 bytes, specific hashes) are independently
reproducible off-device. Read-only; hashes in-memory dicts.
"""
from __future__ import annotations

import hashlib
import json
import unicodedata

# The recipes actually found in the codebase, plus two neighbours, as a class.
RECIPES = {
    "sharpedge_compact_ascii":   dict(sort_keys=True, separators=(",", ":"), ensure_ascii=True),
    "indent2_ascii":             dict(sort_keys=True, indent=2),              # droid_operator / team_workflows
    "compact_nonascii":          dict(sort_keys=True, separators=(",", ":"), ensure_ascii=False),
    "sortkeys_off_default":      dict(),                                      # the lazy default
}

NFC = unicodedata.normalize("NFC", "cafe\u0301")
NFD = unicodedata.normalize("NFD", "cafe\u0301")

PAIRS = [
    ("key-order",        {"a": 1, "b": 2},  {"b": 2, "a": 1},  "MATCH"),
    ("int-vs-float",     {"x": 1},          {"x": 1.0},        "MATCH"),
    ("signed-zero",      {"x": 0.0},        {"x": -0.0},       "MATCH"),
    ("nfc-vs-nfd",       {"name": NFC},     {"name": NFD},     "MATCH"),
    ("intkey-vs-strkey", {1: "v"},          {"1": "v"},        "DIFFER"),
    ("tuple-vs-list",    {"x": (1, 2)},     {"x": [1, 2]},     "DIFFER"),
]
BAD = [
    ("nan",       {"x": float("nan")}),
    ("infinity",  {"x": float("inf")}),
    ("set",       {"x": {1, 2}}),
    ("bytes",     {"x": b"\x00"}),
    ("tuple-key", {(1, 2): "v"}),
]


def _reject(tok):  # strict-parser gate: NaN/Infinity are non-standard JSON
    raise ValueError(tok)


def classify_pair(a, b, kw):
    try:
        sa = json.dumps(a, **kw); sb = json.dumps(b, **kw)
    except Exception as exc:
        return f"NONDET({type(exc).__name__})"
    return "MATCH" if sa == sb else "DIFFER"


def classify_bad(p, kw):
    try:
        s = json.dumps(p, **kw)
    except Exception as exc:
        return f"CRASH:{type(exc).__name__}"
    try:
        json.loads(s, parse_constant=_reject)
    except Exception:
        return "INVALID_JSON"
    return "ok"


def main():
    # Question A: crack set per recipe
    print("A. CRACK SET across recipes (does the dialect change WHICH cases break?)\n")
    header = f"{'case':<18}{'truth':<8}" + "".join(r[:22].ljust(23) for r in RECIPES)
    print(header); print("-" * len(header))
    per_recipe_cracks = {r: 0 for r in RECIPES}
    for name, a, b, truth in PAIRS:
        row = f"{name:<18}{truth:<8}"
        for rname, kw in RECIPES.items():
            obs = classify_pair(a, b, kw)
            crack = obs not in (truth, ) and not obs.startswith("NONDET")
            if crack:
                per_recipe_cracks[rname] += 1
            row += (obs + ("*" if crack else "")).ljust(23)
        print(row)
    print()
    for name, _ in [(k, v) for k, v in RECIPES.items()]:
        pass
    print("addressability (same across recipes unless noted):")
    for bname, p in BAD:
        cells = {classify_bad(p, kw) for kw in RECIPES.values()}
        print(f"   {bname:<10} -> {sorted(cells)}")
    print("\ncrack count per recipe:", per_recipe_cracks)

    # Question B: bytes/hash divergence + reproducible seed
    print("\nB. SAME PAYLOAD, bytes + sha256 per recipe (reproducible seed below)\n")
    seed = {"schema": "receipt.v1", "receipt_id": "x", "status": "ok",
            "evidence": ["a", "b"], "n": 3}
    print("   SEED PAYLOAD (copy to reproduce):")
    print("   " + repr(seed) + "\n")
    for rname, kw in RECIPES.items():
        try:
            s = json.dumps(seed, **kw)
        except Exception as exc:
            print(f"   {rname:<24} ERROR {exc}"); continue
        b = s.encode("utf-8")
        print(f"   {rname:<24} {len(b):>3}B  sha256={hashlib.sha256(b).hexdigest()}")
    print("\n   (sharpedge_compact_ascii is SharpEdge's payload_sha256 input;")
    print("    indent2_ascii is droid_operator runtime.py:89 / team_workflows runtime.py:41.)")


if __name__ == "__main__":
    main()
