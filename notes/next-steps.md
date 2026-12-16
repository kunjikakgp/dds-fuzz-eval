# Next steps (not started yet — scoped here so the session doesn't lose them)

Two directions, from kt's own roadmap (P2: "find and fix in robot
middleware"). Neither is attempted in this build; both need real compute
time (minutes, CPU-only — no GPU needed) that this build intentionally
stayed under.

## 1. Point the same shape at real Fast DDS

Question: does a fuzzer that understands RTPS DATA_FRAG structure find
crashes in the real eProsima Fast DDS receive path that the existing
OSS-Fuzz harness (`fuzz_processCDRMsg`) doesn't reach, in a fixed time
budget? Not "find a new CVE" — "measurably better crash-finding /
edge-coverage on this one path than what's already deployed," which is
falsifiable and doesn't need a novel bug to be a real result either way.

Steps, each independently useful if time runs out partway:
1. Build Fast DDS v3.4.0 (pre-CVE-2025-62799 fix) and current `master`,
   both with ASan + `-fsanitize=fuzzer-no-link`, from `eProsima/Fast-DDS`
   (pin Fast-CDR / foonathan_memory per that repo's `.repos` file — a
   version mismatch is the most common build failure here).
2. Confirm `rtps_mini`'s bugs are a faithful simplification: read the real
   `proc_Submsg_DataFrag` and the real fix commit
   (`0c3824ef4991628de5dfba240669dc6172d63b46`), and write down exactly
   where the real mechanism matches this model and where it doesn't —
   this was flagged as needed and not yet done as of the last RCA session.
3. Clone/adapt Fast DDS's existing `fuzz_processCDRMsg` harness as the
   baseline. Write a second harness scoped to DATA_FRAG specifically, with
   a seed corpus/dictionary built from the real submessage layout (field
   names, offsets, valid flag combinations) rather than blind bytes.
4. Run both for an equal, fixed time budget (same CPU, same wall-clock).
   Compare: edges/basic-blocks covered over time, crashes found, whether
   the known-patched CVE is rediscovered on the pre-fix build by either
   harness and how fast.
5. Report the honest result even if it's "no improvement" — that's still
   the real answer to the question, and worth writing up either way
   (this is what the "local conference" framing from the Dec 16 session
   is scoped for).

## 2. AI-patcher comparison

Question: does a prompt/agent given middleware-specific context (the RTPS
field semantics, the fix-commit diff style eProsima actually uses) produce
better patches than a generic "here's a crash, fix it" prompt, on this
task set plus the real-Fast-DDS task set from (1)?

- This repo's `tasks/` + `harness/grade.py` already give a clean, scored
  substrate for this — it doesn't need to wait on (1).
- Buttercup (AIxCC finalist, open-sourced, runs on a laptop) is the
  reference baseline per the Nov 2026 roadmap note; not yet pulled in.
- Metric: bugs found (if extended to a fuzzing+patch loop, not just
  patch-a-known-crash), correct-patch rate, patches that break the
  regression corpus, cost/time per fix.

## Honest open item from the Dec 16 session

The "which fragments/mechanism disagree in the real fix" comparison in
step 2 above was planned once before (18–22 Nov 2026 RCA work) and the
session ended before it was confirmed against the real source with a
debugger, not just the commit message. Worth finishing before claiming any
equivalence between `rtps_mini`'s Bug A and the real CVE-2025-62799
mechanism in anything public (resume, paper, talk).
