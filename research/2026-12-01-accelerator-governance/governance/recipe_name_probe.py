#!/usr/bin/env python3
"""The ambiguity recurses: one English recipe NAME -> many byte streams.

Mike's disclosure: he read "sort_keys off" as (compact, unsorted) and got
81 B / 80ced6c4; I meant (plain defaults) and got 91 B / 4daf0160. Same phrase,
two hashes, both correct readings. This probe enumerates defensible
interpretations of the shorthand "JSON with sort_keys off" over the SAME seed and
shows the phrase under-determines the bytes -- the exact fork/collision disease,
now operating on the NAME of the recipe rather than on a value inside it.

Read-only; in-memory dict.
"""
from __future__ import annotations

import hashlib
import json

SEED = {"schema": "receipt.v1", "receipt_id": "x", "status": "ok",
        "evidence": ["a", "b"], "n": 3}

# Each is a defensible reading of the SAME four English words: "sort_keys off".
READINGS = {
    "plain json.dumps defaults":            dict(),
    "compact separators, unsorted":         dict(separators=(",", ":")),
    "compact, unsorted, ensure_ascii=False": dict(separators=(",", ":"), ensure_ascii=False),
    "indent=2, unsorted":                   dict(indent=2),
}

# For contrast: the phrase WITH sort_keys on is also underspecified.
READINGS_SORTED = {
    "compact + sort_keys (SharpEdge)":      dict(separators=(",", ":"), sort_keys=True),
    "defaults + sort_keys":                 dict(sort_keys=True),
}


def row(name, kw):
    b = json.dumps(SEED, **kw).encode("utf-8")
    return name, len(b), hashlib.sha256(b).hexdigest()


def main():
    print('ONE PHRASE: "JSON with sort_keys off" — defensible readings:\n')
    hashes = set()
    for name, kw in READINGS.items():
        n, ln, hx = row(name, kw)
        tag = ""
        if hx.startswith("80ced6c4"):
            tag = "  <- Mike's first-pass reading"
        if hx.startswith("4daf0160"):
            tag = "  <- Puppy's intended reading"
        hashes.add(hx)
        print(f"   {name:<38} {ln:>3}B  {hx[:8]}…{tag}")
    print(f'\n   => the 4-word phrase expands to {len(hashes)} distinct ids '
          f'over ONE payload.\n')

    print('Contrast — "sort_keys ON" is ALSO underspecified:')
    sorted_hashes = set()
    for name, kw in READINGS_SORTED.items():
        n, ln, hx = row(name, kw)
        sorted_hashes.add(hx)
        print(f"   {name:<38} {ln:>3}B  {hx[:8]}…")
    print(f"   => {len(sorted_hashes)} distinct ids.\n")

    print("LAW (scale-invariant): a provenance id is only as pinned as the LEAST")
    print("pinned layer beneath it — value model, then recipe flags, then the")
    print("recipe's own NAME. Shorthand is where provenance silently forks.")


if __name__ == "__main__":
    main()
