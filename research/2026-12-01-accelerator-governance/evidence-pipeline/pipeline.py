"""Local evidence pipeline: hash -> authenticate -> protect, and an independent
verifier that needs NO access to whatever intelligence produced the evidence.

Reuse map:
  - identity/canonicalization  -> vandress (Van Dress Principle + SharpEdge serializer)
  - hash                       -> hashlib.sha256  (libcrypto -> ARMv8 SHA2 instructions)
  - authenticate               -> Ed25519 signature (cryptography/libcrypto)
  - protect (confidentiality + 2nd integrity check) -> AES-256-GCM (ARMv8 AES)
  - entropy for keys/nonces    -> ./hwrng (RNDR hardware DRBG)
  - fail-closed verdict shape  -> mirrors team_workflows _parse_verdict

No cryptographic algorithm is invented; only standard primitives are composed.
The signing key is an EVIDENCE AUTHORITY, deliberately distinct from any model
or provider -- that is what lets verification survive a model-provider change.
"""
from __future__ import annotations

import json
import subprocess
import time
from pathlib import Path

from cryptography.exceptions import InvalidSignature, InvalidTag
from cryptography.hazmat.primitives.asymmetric.ed25519 import (
    Ed25519PrivateKey, Ed25519PublicKey)
from cryptography.hazmat.primitives.ciphers.aead import AESGCM

import vandress

RECEIPT_ENVELOPE_SCHEMA = "evidence.pipeline.sealed_receipt.v1"
_HWRNG = str(Path(__file__).resolve().parent / "hwrng")


def hw_random(n: int) -> bytes:
    """n bytes from the core's RNDR DRBG (no syscall entropy pool)."""
    out = subprocess.run([_HWRNG, str(n)], capture_output=True, check=True).stdout
    if len(out) != n:
        raise RuntimeError("hwrng short read")
    return out


def issue(evidence: dict, provider: str,
          authority_key: Ed25519PrivateKey, aes_key: bytes) -> dict:
    """Hash the evidence to a Van Dress identity, authenticate it with the
    authority key, and seal the envelope. `provider` is recorded but NOT part
    of the identity -- the identity binds to content alone."""
    content_id = vandress.identity(evidence)                      # hash (hw SHA)
    signature = authority_key.sign(bytes.fromhex(content_id))     # authenticate
    envelope = {
        "schema": RECEIPT_ENVELOPE_SCHEMA,
        "evidence": evidence,
        "content_sha256": content_id,
        "signature_hex": signature.hex(),
        "authority_pubkey_hex": authority_key.public_key().public_bytes_raw().hex(),
        "provenance": {
            "provider": provider,                                 # model-agnostic metadata
            "issued_at": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()),
            "nonce_hwrng_hex": hw_random(16).hex(),
        },
    }
    plaintext = json.dumps(envelope, sort_keys=True, separators=(",", ":")).encode()
    nonce = hw_random(12)
    sealed = AESGCM(aes_key).encrypt(nonce, plaintext, None)       # protect
    return {"nonce_hex": nonce.hex(), "sealed_hex": sealed.hex()}


def verify(sealed_obj: dict, aes_key: bytes, trusted_authority_pubkey_hex: str) -> dict:
    """Independent verification. Imports only vandress + cryptography; needs no
    model, no provider, no SharpEdge evaluator. Fail-closed: ALL checks must
    pass. The trusted authority pubkey is supplied out-of-band (the trust root),
    never taken from the envelope on faith."""
    checks: dict[str, bool] = {}

    # protect layer: AEAD tag rejects any ciphertext tamper
    try:
        pt = AESGCM(aes_key).decrypt(
            bytes.fromhex(sealed_obj["nonce_hex"]),
            bytes.fromhex(sealed_obj["sealed_hex"]), None)
        checks["aead_tag"] = True
    except InvalidTag:
        return {"accepted": False, "reason": "aead_tag_failed",
                "checks": {"aead_tag": False}}

    env = json.loads(pt)

    # integrity layer: recompute the Van Dress identity from the evidence
    checks["content_id_matches"] = (
        vandress.identity(env["evidence"]) == env["content_sha256"])

    # authority binding: envelope must name the trusted authority (defeats key-swap)
    checks["authority_is_trusted"] = (
        env.get("authority_pubkey_hex") == trusted_authority_pubkey_hex)

    # authenticate layer: Ed25519 signature over the content id, under the TRUSTED key
    try:
        Ed25519PublicKey.from_public_bytes(
            bytes.fromhex(trusted_authority_pubkey_hex)).verify(
            bytes.fromhex(env["signature_hex"]),
            bytes.fromhex(env["content_sha256"]))
        checks["signature"] = True
    except (InvalidSignature, ValueError):
        checks["signature"] = False

    accepted = all(checks.values())
    return {
        "accepted": bool(accepted),
        "reason": "ok" if accepted else "failed:" + ",".join(
            k for k, v in checks.items() if not v),
        "checks": checks,
        "provider": env.get("provenance", {}).get("provider"),
        "content_sha256": env.get("content_sha256"),
    }
