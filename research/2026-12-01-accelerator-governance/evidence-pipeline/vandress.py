"""Van Dress Provenance Principle — deterministic content identity.

Principle (derived tonight; see research .../governance/CONCLUSION.md):

    A provenance identity is only as trustworthy as the LEAST-pinned layer
    beneath it. Therefore canonicalize COMPLETELY before hashing -- one
    mandated serializer, typed values, NFC-normalized text, no non-finite
    numbers, no ambiguous key types -- and let the identity BE the content
    hash of that fully pinned canonical form.

This module REUSES SharpEdge's `canonical_json` as the one mandated serializer
and adds exactly the hardening the serialization probes proved it needs
(serialization_probe.py / recipe_invariance_probe.py): the forks and collisions
live in the value model, not the formatter, so we pin the value model here.
It invents no cryptography and adds no dependency.
"""
from __future__ import annotations

import hashlib
import math
import sys
import unicodedata
from pathlib import Path

sys.path.insert(0, str(Path.home() / "sharpedge-deterministic-cycle-demo"))
from scripts.alpha_swarm.contracts import canonical_json  # the one serializer


class ProvenanceError(ValueError):
    """Raised when a value cannot be pinned to a single canonical form."""


def _pin(v):
    # Close the cracks the probes found, so semantically-equal inputs cannot
    # fork and semantically-different inputs cannot collide.
    if isinstance(v, bool):
        return v                                   # bool before int (True != 1)
    if isinstance(v, int):
        return v
    if isinstance(v, float):
        if not math.isfinite(v):                   # NaN/Inf -> invalid JSON
            raise ProvenanceError("non-finite number cannot be canonicalized")
        return v
    if isinstance(v, str):
        return unicodedata.normalize("NFC", v)     # NFC vs NFD fork
    if v is None:
        return None
    if isinstance(v, dict):
        out = {}
        for k, val in v.items():
            if not isinstance(k, str):             # int-key vs str-key collision
                raise ProvenanceError(f"non-string key {k!r} forks identity")
            out[unicodedata.normalize("NFC", k)] = _pin(val)
        return out
    if isinstance(v, (list, tuple)):               # tuple/list collision: fix to list
        return [_pin(x) for x in v]
    raise ProvenanceError(f"unserializable type {type(v).__name__}")


def canonical_bytes(payload) -> bytes:
    """Fully pinned canonical byte stream for `payload`."""
    return canonical_json(_pin(payload)).encode("utf-8")


def identity(payload) -> str:
    """The Van Dress identity: sha256 of the fully pinned canonical form."""
    return hashlib.sha256(canonical_bytes(payload)).hexdigest()
