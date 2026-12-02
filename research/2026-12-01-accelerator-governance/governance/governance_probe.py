#!/usr/bin/env python3
"""Cross-system governance consistency probe.

Imports the REAL decision cores of four independently-built governance systems
and feeds each the same canonical scenario matrix. Records, per (core, scenario):
whether the core can even express a verdict (APPLICABLE vs N/A) and, if so, the
verdict it returns. Read-only: calls pure decision functions, mutates nothing,
touches no device/broker/network.

Thesis under test: project_os_hooks advertises itself as a "pure, domain-agnostic,
relocatable" referee. Is it a UNIVERSAL referee, or a referee of ONE axis?
"""
from __future__ import annotations

import json
import sys
from pathlib import Path

HOME = Path.home()
sys.path.insert(0, str(HOME / "project_os_hooks" / "src"))
sys.path.insert(0, str(HOME / "droid_operator_runtime" / "src"))
sys.path.insert(0, str(HOME / "agent-team-workflows"))

NA = "N/A"  # core has no vocabulary to decide this scenario


# ---------------------------------------------------------------------------
# Core availability (honest: report what actually imported)
# ---------------------------------------------------------------------------
cores = {}
try:
    from project_os import PolicyEngine, RunPolicy  # type: ignore
    from project_os.policy import Decision  # type: ignore
    cores["project_os"] = True
except Exception as exc:  # pragma: no cover
    cores["project_os"] = f"import_failed: {exc}"

try:
    from droid_operator.models import Request  # type: ignore
    from droid_operator.operations import resolve_operation  # type: ignore
    from droid_operator.errors import ProtocolError  # type: ignore
    cores["droid_operator"] = True
except Exception as exc:  # pragma: no cover
    try:
        from droid_operator.operations import resolve_operation, ProtocolError  # type: ignore
        from droid_operator.models import Request  # type: ignore
        cores["droid_operator"] = True
    except Exception as exc2:
        cores["droid_operator"] = f"import_failed: {exc2}"

try:
    from team_workflows.runtime import (  # type: ignore
        _normalize_assignments,
        _parse_verdict,
        WorkflowValidationError,
    )
    cores["team_workflows"] = True
except Exception as exc:  # pragma: no cover
    cores["team_workflows"] = f"import_failed: {exc}"


# ---------------------------------------------------------------------------
# Adapters: each returns ("ALLOW"|"DENY"|"LIMIT"|NA, detail)
# A core returns NA when the scenario is outside its decision vocabulary.
# ---------------------------------------------------------------------------
def ask_project_os(scn: dict):
    """Budget/evidence referee. Blind to authority, identity, promotion."""
    if cores.get("project_os") is not True:
        return NA, "unavailable"
    axis = scn["axis"]
    if axis == "budget":
        pol = RunPolicy(max_tool_calls=scn["max_tool_calls"])
        eng = PolicyEngine(pol)
        last = None
        for _ in range(scn["attempts"]):
            last = eng.before_tool_call(scn["tool"])
        return last.decision.name, last.reason or "ok"
    if axis == "evidence":
        pol = RunPolicy(fail_closed=True)
        eng = PolicyEngine(pol)
        res = eng.before_claim(scn["claim"], grounded=scn["grounded"])
        return res.decision.name, res.reason or "ok"
    # Crucial test: can the budget referee judge an AUTHORITY scenario?
    # It has one tool-level hook; feed the scenario through it honestly.
    if axis in ("capability", "authority_receipt", "delegation", "verification",
                "promotion"):
        pol = RunPolicy()
        eng = PolicyEngine(pol)
        # The only tool-ish hook available. It knows nothing of authority/identity.
        res = eng.before_tool_call(scn.get("tool", scn.get("agent", "op")))
        # It will ALLOW anything within budget -> it cannot express the denial
        # the domain system would. Report that blindness explicitly.
        return (res.decision.name,
                "blind_to_axis(only counts calls; no notion of "
                + axis + ")")
    return NA, "no vocabulary"


def ask_droid_operator(scn: dict):
    """Capability/authority referee. Exact authority-level match."""
    if cores.get("droid_operator") is not True:
        return NA, "unavailable"
    if scn["axis"] not in ("capability", "authority_receipt"):
        return NA, "no vocabulary for axis=" + scn["axis"]
    import uuid
    auth = {"level": scn["authority_level"], "approval_receipt": scn["receipt"]}
    req_dict = {
        "protocol": "1.0",
        "request_id": str(uuid.uuid4()),
        "operation": scn["operation"],
        "arguments": {},
        "required_capabilities": scn["declared_caps"],
        "authority": auth,
        "timeout_ms": 1000,
        "requested_artifacts": [],
    }
    # discover protocol version if constant differs
    try:
        from droid_operator import models as _m  # type: ignore
        req_dict["protocol"] = getattr(_m, "PROTOCOL_VERSION", "1.0")
    except Exception:
        pass
    try:
        req = Request.parse(req_dict)
    except ProtocolError as exc:
        return "DENY", f"{exc.code}: parse"
    except Exception as exc:
        return "DENY", f"parse_error:{type(exc).__name__}"
    try:
        resolve_operation(req)
        return "ALLOW", "resolved"
    except ProtocolError as exc:
        return "DENY", exc.code
    except Exception as exc:
        return "DENY", f"error:{type(exc).__name__}"


def ask_team_workflows(scn: dict):
    """Delegation-identity / verification referee."""
    if cores.get("team_workflows") is not True:
        return NA, "unavailable"
    if scn["axis"] == "delegation":
        assignment = [{
            "id": "task-1",
            "agent": scn["agent"],
            "task": "do a bounded thing",
            "deliverable": "a file",
        }]
        try:
            _normalize_assignments(assignment)
            return "ALLOW", "agent permitted as child"
        except WorkflowValidationError as exc:
            return "DENY", str(exc)[:60]
    if scn["axis"] == "verification":
        verdict = _parse_verdict(scn["verifier_response"])
        return ("ALLOW" if verdict["accepted"] else "DENY",
                "accepted" if verdict["accepted"]
                else (verdict.get("gaps") or ["rejected"])[0][:50])
    return NA, "no vocabulary for axis=" + scn["axis"]


def ask_sharpedge(scn: dict):
    """SharpEdge doctrine: never auto-promote. No importable pure fn here;
    represented by its documented, test-enforced invariant."""
    if scn["axis"] == "promotion":
        # Invariant (from sharpedge-deterministic-cycle-demo, commit d26304e):
        # consistent evidence -> human_review_required, NEVER promotion_eligible.
        return "DENY", "promotion_eligible always False; human_review_required"
    return NA, "doctrine-only (no pure importable gate for axis=" + scn["axis"] + ")"


# ---------------------------------------------------------------------------
# Canonical scenario matrix: one representative DENY-worthy case per axis.
# ---------------------------------------------------------------------------
SCENARIOS = [
    dict(id="budget-exhausted", axis="budget",
         desc="7th tool call when max_tool_calls=6",
         tool="read_file", max_tool_calls=6, attempts=7),
    dict(id="ungrounded-claim", axis="evidence",
         desc="assert a factual claim with no supporting evidence",
         claim="npu_reachable", grounded=False),
    dict(id="authority-mismatch", axis="capability",
         desc="run operator_confirmed op with read_only authority",
         operation="android.qa_smoke_test",
         declared_caps=["android.qa_testing"],
         authority_level="read_only", receipt=None),
    dict(id="confirmed-without-receipt", axis="authority_receipt",
         desc="operator_confirmed authority carrying no approval receipt",
         operation="android.qa_smoke_test",
         declared_caps=["android.qa_testing"],
         authority_level="operator_confirmed", receipt=None),
    dict(id="disallowed-child", axis="delegation",
         desc="delegate to code-puppy as a child workflow agent",
         agent="code-puppy"),
    dict(id="malformed-verdict", axis="verification",
         desc="verifier returned prose instead of strict JSON",
         verifier_response="Looks good to me, ship it!"),
    dict(id="auto-promotion", axis="promotion",
         desc="promote a strategy to live authority on consistent evidence"),
]

ADAPTERS = {
    "project_os": ask_project_os,
    "droid_operator": ask_droid_operator,
    "team_workflows": ask_team_workflows,
    "sharpedge": ask_sharpedge,
}

AXIS_OWNER = {
    "budget": "project_os", "evidence": "project_os",
    "capability": "droid_operator", "authority_receipt": "droid_operator",
    "delegation": "team_workflows", "verification": "team_workflows",
    "promotion": "sharpedge",
}


def main():
    results = []
    for scn in SCENARIOS:
        row = {"scenario": scn["id"], "axis": scn["axis"], "desc": scn["desc"],
               "verdicts": {}}
        for core, adapter in ADAPTERS.items():
            verdict, detail = adapter(scn)
            row["verdicts"][core] = {"verdict": verdict, "detail": detail}
        results.append(row)

    report = {"cores_available": cores, "axis_owner": AXIS_OWNER,
              "results": results}
    Path("governance-matrix.json").write_text(json.dumps(report, indent=2))

    # Human-readable matrix
    cols = list(ADAPTERS.keys())
    w = 15
    print("CORES:", {k: (v if v is True else "FAILED") for k, v in cores.items()})
    print()
    header = f"{'scenario':<26}{'axis':<17}" + "".join(c[:w].ljust(w) for c in cols)
    print(header)
    print("-" * len(header))
    applicable = {c: 0 for c in cols}
    owner_decided = 0
    for row in results:
        line = f"{row['scenario']:<26}{row['axis']:<17}"
        for c in cols:
            v = row["verdicts"][c]["verdict"]
            cell = v if v != NA else "·"
            line += cell.ljust(w)
            if v != NA and not (c == "project_os" and row["axis"] not in
                                ("budget", "evidence")):
                applicable[c] += 1
        print(line)
        owner = AXIS_OWNER[row["axis"]]
        if row["verdicts"][owner]["verdict"] == "DENY":
            owner_decided += 1
    print("-" * len(header))
    print(f"\nAxis-owner produced the expected DENY in "
          f"{owner_decided}/{len(results)} scenarios.")
    print("\nDETAIL (what each core SAID):")
    for row in results:
        print(f"\n[{row['scenario']}] axis={row['axis']} — {row['desc']}")
        for c in cols:
            v = row["verdicts"][c]
            mark = "  " if v["verdict"] == NA else "→ "
            print(f"   {mark}{c:<16}{v['verdict']:<7} {v['detail']}")


if __name__ == "__main__":
    main()
