# Governance Consistency Probe — Findings

**Date:** 2026-12-01
**Method:** `governance_probe.py` imports the *real* decision cores of four
independently-built governance systems and feeds each the same 7-scenario
matrix (one DENY-worthy case per governance axis). Pure functions only;
no device, broker, network, or filesystem mutation beyond writing this report.

## Cores exercised (all imported live, no stubs)

| system | importable pure gate | governance axis |
|---|---|---|
| `project_os_hooks` | `PolicyEngine.before_tool_call / before_claim` | **budget + evidence** (how much / is it grounded) |
| `droid_operator_runtime` | `resolve_operation`, `Authority.parse` | **capability + authority tier** (what may run, at exactly which level) |
| `agent-team-workflows` | `_normalize_assignments`, `_parse_verdict` | **delegation identity + verification** (who may act, did a verifier accept) |
| `SharpEdge` | doctrine only (no importable pure gate) | **promotion** (may this become truth/live action) |

## The matrix

```
scenario                  axis             project_os  droid_operator team_workflows sharpedge
budget-exhausted          budget           DENY        ·              ·              ·
ungrounded-claim          evidence         DENY        ·              ·              ·
authority-mismatch        capability       ALLOW       DENY           ·              ·
confirmed-without-receipt authority_receipt ALLOW      DENY           ·              ·
disallowed-child          delegation       ALLOW       ·              DENY           ·
malformed-verdict         verification     ALLOW       ·              DENY           ·
auto-promotion            promotion        ALLOW       ·              ·              DENY
```
`·` = the core has **no vocabulary** for that axis (returns N/A / raises nothing).

**Axis-owner produced the expected DENY in 7/7 scenarios.**

## What this proves

1. **There is no single constitution.** The matrix is block-diagonal: each
   governance axis is adjudicated by exactly one core, and each core is mute
   off its own axis. Four systems that share the vocabulary "authority /
   receipt / deny / fail-closed" are in fact deciding four disjoint questions.
   They cannot *agree* or *disagree* — they never evaluate the same thing.

2. **The "universal referee" claim is false as commonly read, true only
   narrowly.** `project_os_hooks` advertises itself as a "pure, domain-agnostic,
   relocatable" referee. It is domain-agnostic *within the resource/evidence
   domain* — and only there. On all five foreign-axis scenarios it returns
   **ALLOW**, not N/A.

3. **project_os fails OPEN on foreign axes; the others fail SAFE.** This is the
   sharp, load-bearing finding. `droid_operator` and `team_workflows` decline
   (N/A) when a scenario is outside their competence. `project_os`, if wired as
   "the referee" around a tool call, actively green-lights an authority
   violation — because to a budget-counter, running `android.qa_smoke_test`
   with `read_only` authority is just "one tool call, under budget → ALLOW."
   The denial that *should* happen lives in a different core entirely.

   > Methodological note: project_os's ALLOW is routed through its only
   > tool-level hook (`before_tool_call`). That is the honest model of "what
   > happens if you make project_os the sole referee," which is exactly the
   > integration its README invites. It is not project_os claiming the action
   > is safe; it is project_os having nothing to say and defaulting to permit.

## Consequence for the architecture

A genuinely unified referee cannot be any one of these cores. It must be a
**dispatcher** that routes each decision to the core owning that axis, and —
critically — **fails closed when no core claims an axis**, rather than
inheriting project_os's permit-by-default behavior. The four cores compose
by *union of denials*, never by substitution. That dispatcher does not exist
yet; this probe is the map of what it would have to cover.
