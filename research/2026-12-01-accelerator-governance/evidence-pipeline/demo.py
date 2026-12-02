"""Smallest working demonstration + measurement of the local evidence pipeline.

Scenarios:
  1. happy path                 -> ACCEPT
  2. model-provider change       -> ACCEPT  (same evidence, different provider,
                                             same authority key; identity identical)
  3. tamper evidence, re-seal    -> REJECT  (self-consistent tamper caught by signature)
  4. flip one ciphertext byte    -> REJECT  (AEAD tag; the protect layer)
  5. wrong/untrusted authority   -> REJECT  (key-swap defeated)

Then measures hash / sign / verify / seal throughput to show the native crypto
units carry the pipeline. Writes results JSON + scenarios NDJSON.
"""
from __future__ import annotations

import copy
import json
import sys
import time
from pathlib import Path

from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PrivateKey
from cryptography.hazmat.primitives.ciphers.aead import AESGCM

import pipeline
import vandress

sys.path.insert(0, str(Path.home() / "sharpedge-deterministic-cycle-demo"))
from scripts.alpha_swarm.contracts import RECEIPT_SCHEMA, payload_sha256


def real_sharpedge_receipt() -> dict:
    """A SharpEdge evaluation_receipt.v1-shaped research receipt. Identity-bearing
    fields (candidate_sha256, manifest_sha256) are produced by SharpEdge's OWN
    payload_sha256; the receipt is an honest 'abstained' (stand_down) record."""
    candidate = {
        "slot_id": "2026-12-01-SPY-0", "symbol": "SPY", "decision": "stand_down",
        "rationale": "insufficient edge after costs", "risk_cap_dollars": 0.0,
    }
    return {
        "schema": RECEIPT_SCHEMA,
        "run_id": "sharpedge-2026-12-01-research",
        "manifest_sha256": payload_sha256({"locked": "baseline-manifest-2026-12-01"}),
        "evaluator_source_sha256": payload_sha256({"evaluator": "frozen-phase1"}),
        "slot_id": candidate["slot_id"], "session_date": "2026-12-01", "symbol": "SPY",
        "candidate_sha256": payload_sha256(candidate),
        "status": "abstained", "decision": "stand_down", "vehicle": None,
        "net_pnl_dollars": 0.0, "costs_dollars": 0.0, "max_loss_dollars": None,
        "utility": 0.0, "paper_only": True, "authoritative": False,
        "execution_permitted": False, "label_available_ts": "2026-12-02T14:30:00Z",
    }


def main():
    out_dir = Path(__file__).resolve().parent
    # trust roots (NOT models): one evidence-authority key, one sealing key.
    authority = Ed25519PrivateKey.generate()
    pub_hex = authority.public_key().public_bytes_raw().hex()
    attacker = Ed25519PrivateKey.generate()
    aes_key = pipeline.hw_random(32)   # 256-bit key from the hardware DRBG

    evidence = real_sharpedge_receipt()
    scenarios = []

    # 1. happy
    s1 = pipeline.issue(evidence, "sharpedge/model-A", authority, aes_key)
    v1 = pipeline.verify(s1, aes_key, pub_hex)
    scenarios.append({"scenario": "happy_path", "expect": "ACCEPT", **v1})

    # 2. provider change (same evidence, same authority, different provider)
    s2 = pipeline.issue(evidence, "other-vendor/model-B", authority, aes_key)
    v2 = pipeline.verify(s2, aes_key, pub_hex)
    id_stable = (v1["content_sha256"] == v2["content_sha256"])
    scenarios.append({"scenario": "provider_change", "expect": "ACCEPT",
                      "identity_unchanged_across_providers": id_stable, **v2})

    # 3. tamper evidence then re-seal (attacker has sealing key, not authority key)
    tampered = copy.deepcopy(evidence)
    tampered["net_pnl_dollars"] = 999999.0          # forge a profit
    env = {"schema": pipeline.RECEIPT_ENVELOPE_SCHEMA, "evidence": tampered,
           "content_sha256": vandress.identity(tampered),   # self-consistent id
           "signature_hex": s1 and None, "authority_pubkey_hex": pub_hex,
           "provenance": {"provider": "sharpedge/model-A"}}
    # attacker cannot forge the authority signature; reuse the OLD signature
    import cryptography.hazmat.primitives.ciphers.aead as _a
    orig_pt = AESGCM(aes_key).decrypt(bytes.fromhex(s1["nonce_hex"]),
                                      bytes.fromhex(s1["sealed_hex"]), None)
    orig_env = json.loads(orig_pt)
    env["signature_hex"] = orig_env["signature_hex"]        # stale signature
    pt = json.dumps(env, sort_keys=True, separators=(",", ":")).encode()
    nonce = pipeline.hw_random(12)
    s3 = {"nonce_hex": nonce.hex(),
          "sealed_hex": AESGCM(aes_key).encrypt(nonce, pt, None).hex()}
    v3 = pipeline.verify(s3, aes_key, pub_hex)
    scenarios.append({"scenario": "tamper_evidence_reseal", "expect": "REJECT", **v3})

    # 4. flip one ciphertext byte
    b = bytearray.fromhex(s1["sealed_hex"]); b[10] ^= 0x01
    s4 = {"nonce_hex": s1["nonce_hex"], "sealed_hex": b.hex()}
    v4 = pipeline.verify(s4, aes_key, pub_hex)
    scenarios.append({"scenario": "ciphertext_bitflip", "expect": "REJECT", **v4})

    # 5. verify under an untrusted authority pubkey
    v5 = pipeline.verify(s1, aes_key, attacker.public_key().public_bytes_raw().hex())
    scenarios.append({"scenario": "wrong_authority", "expect": "REJECT", **v5})

    # ---- measurements: do the native crypto units carry it? ----
    import hashlib
    buf = bytes(256 * 1024 * 1024)
    t = time.perf_counter(); hashlib.sha256(buf).hexdigest()
    sha_gbs = len(buf) / (time.perf_counter() - t) / 1e9

    gbuf = bytes(64 * 1024 * 1024); g = AESGCM(aes_key); nn = pipeline.hw_random(12)
    t = time.perf_counter(); ct = g.encrypt(nn, gbuf, None)
    aes_seal_gbs = len(gbuf) / (time.perf_counter() - t) / 1e9
    t = time.perf_counter(); g.decrypt(nn, ct, None)
    aes_open_gbs = len(gbuf) / (time.perf_counter() - t) / 1e9

    msg = bytes.fromhex(v1["content_sha256"]); Niter = 3000
    t = time.perf_counter()
    for _ in range(Niter): sig = authority.sign(msg)
    sign_us = (time.perf_counter() - t) / Niter * 1e6
    pk = authority.public_key()
    t = time.perf_counter()
    for _ in range(Niter): pk.verify(sig, msg)
    verify_us = (time.perf_counter() - t) / Niter * 1e6

    t = time.perf_counter()
    e2e = pipeline.verify(pipeline.issue(evidence, "sharpedge/model-A", authority, aes_key),
                          aes_key, pub_hex)
    e2e_ms = (time.perf_counter() - t) * 1e3

    results = {
        "evidence_schema": evidence["schema"],
        "evidence_vandress_id": v1["content_sha256"],
        "scenarios_pass": all(
            (s["accepted"] == (s["expect"] == "ACCEPT")) for s in scenarios),
        "identity_stable_across_providers": id_stable,
        "measurements": {
            "sha256_GB_per_s": round(sha_gbs, 2),
            "aes256gcm_seal_GB_per_s": round(aes_seal_gbs, 2),
            "aes256gcm_open_GB_per_s": round(aes_open_gbs, 2),
            "ed25519_sign_us": round(sign_us, 2),
            "ed25519_verify_us": round(verify_us, 2),
            "end_to_end_issue_verify_ms": round(e2e_ms, 3),
            "_note": "sw-only ARM SHA-256 ~0.3-0.6 GB/s; >1.5 implies ARMv8 SHA2 engaged",
        },
    }
    (out_dir / "evidence-pipeline-result.json").write_text(json.dumps(results, indent=2))
    with (out_dir / "evidence-pipeline-scenarios.ndjson").open("w") as f:
        for s in scenarios:
            f.write(json.dumps(s) + "\n")

    print(json.dumps(results, indent=2))
    print("\nscenarios:")
    for s in scenarios:
        got = "ACCEPT" if s["accepted"] else "REJECT"
        ok = "OK " if got == s["expect"] else "!! "
        print(f"  {ok}{s['scenario']:<24} expect={s['expect']:<7} got={got:<7} "
              f"reason={s.get('reason')}")


if __name__ == "__main__":
    main()
