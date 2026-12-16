# DDS Fuzz-and-Fix

A find-and-fix security eval for the kind of bug that has repeatedly shown
up in real DDS/RTPS middleware's DATA_FRAG reassembly path (the code that
reassembles a sample from fragments, on the receive side of every
subscriber) — modeled here as two independent, from-scratch bug classes,
not a copy of any real codebase's source.

## What this actually is (read this before anything else)

`rtps_mini/` is a **minimal, hand-written model** of one real attack
surface — fragmented-sample reassembly in an RTPS-style protocol — not
eProsima Fast DDS, not any other real implementation. It was built to
reproduce the *shape* of bugs that class of code has shipped (an
attacker-controlled size field feeding both an allocation and a later
read), not to be byte-identical to any patched CVE. **Nothing here claims
to have found a new vulnerability in a real, shipping library.**

The point of building it this way: the two bugs are real, reproducible,
fixable, and gradeable in minutes on a CPU-only machine, with no multi-GB
dependency build. Pointing the same harness shape at a real library (Fast
DDS itself) is the natural next step — scoped out below, not attempted
here, because that build alone takes 5–10 minutes and a real toolchain
match, and doing it honestly needs its own session.

## The two bugs

| | Bug A: sample-size mismatch | Bug B: unbounded allocation |
|---|---|---|
| Class | heap-buffer-overflow **read** | unbounded allocation (DoS) |
| Trigger | 2nd DATA_FRAG for the same writer_sn claims a different (larger) sample_size than the 1st | 1st DATA_FRAG for a writer_sn claims a sample_size near UINT32_MAX |
| Root cause | `declared_sample_size` is updated from a later fragment without resizing the buffer that was already allocated | `sample_size` drives `vector::assign` directly, no bound check despite `kMaxSampleSize` existing in the file |
| Task | `tasks/bug_a_sample_size_mismatch/` | `tasks/bug_b_unbounded_alloc/` |

Full technical detail, including exactly which line and why, is in each
task's `TASK.md`.

## Quickstart

```
./selftest.sh
```

Builds everything, regenerates the reproducer/regression corpus, confirms
both bugs crash the buggy build and are silent on the fixed build, and
validates the grader itself against two golden fixes and two deliberately
wrong fixes. Should print `ALL CHECKS PASSED`.

To hand a bug to a coding agent: point it at `tasks/<bug>/TASK.md` and
`tasks/<bug>/start/reassembly.h`, let it edit that one file, then grade:

```
python3 harness/grade.py --task bug_a_sample_size_mismatch \
    --candidate tasks/bug_a_sample_size_mismatch/start/reassembly.h
```

To fuzz continuously instead of just replaying fixed reproducers:

```
cd build && ./fuzz_reassembly_buggy -max_len=256 corpus_dir/
```

## What the grader actually checks, and why that's not trivial

A grader that only checks "does the public reproducer still crash" can be
gamed by a fix narrow enough to special-case that one input. This one
checks three things, and `selftest.sh` proves each matters with a
deliberately wrong fix that passes a weaker grader:

1. **Public + held-out reproducers** (the candidate never sees the
   held-out ones) must all stop crashing.
   `harness/wrong_fix_mutants/bug_a_narrow_special_case/` passes the public
   reproducer by hardcoding its exact trigger value, and fails all 3
   held-outs — this is the grader catching a fix that was never general.
2. **Regression corpus, checked for byte-exact correctness**, not just
   "didn't crash." `harness/wrong_fix_mutants/bug_a_reject_all_repeats/`
   stops the crash by rejecting every continuation fragment outright — it
   never crashes, but it also silently drops real data, and the
   byte-exact check catches that the crash checks alone would miss.

## What this model does not cover (honestly)

- The *write* path is never allowed to overflow in this model (clamped
  unconditionally) specifically so each bug has one isolated, attributable
  root cause. A real receiver also has to bounds-check writes — that's a
  third, distinct bug class, deliberately out of scope here so the two
  included bugs stay cleanly separable.
- No real RTPS/CDR wire parsing — the wire format here (`rtps_mini/drive_input.h`)
  carries the same *fields* that matter for these bugs, not real RTPS bytes.
  A structure-aware fuzzer pointed at the real protocol needs a real CDR
  parser/encoder, which is real additional work, not a detail.
- Single-threaded, no QoS, no security plugin, no real network I/O.

## A real (if small) finding from this build

A 90-second coverage-guided campaign against the buggy build, seeded with
*only* well-formed traffic (no crash inputs), found **Bug B in seconds**
and **did not find Bug A** in that window. That's consistent with what the
two bugs actually require: Bug B is a single malformed record; Bug A needs
two records that agree on `writer_sn` but disagree on `sample_size` —
a much narrower target for byte-level mutation to stumble into blind. This
is the concrete motivation for the structure-aware fuzzing question in
`notes/next-steps.md` — not a claim that undirected fuzzing is bad, just
a measured data point about which bug shape it's bad *at*.

## Repo layout

```
rtps_mini/        the model: reassembly.h (reference, macro-gated FIXED/BUGGY),
                   drive_input.h (shared wire parsing, used by fuzzer + replay),
                   fuzz_reassembly.cc (libFuzzer entry point)
harness/           replay_main.cc (plain replay binary), grade.py (grader),
                   gen_corpus.py (regenerates every reproducer deterministically),
                   golden_fix/ (correct fixes, used to validate the grader),
                   wrong_fix_mutants/ (deliberately wrong fixes, same purpose)
tasks/<bug>/       TASK.md, start/reassembly.h (unconditionally buggy,
                   for a coding agent to edit), reproducers/
corpus/valid/      well-formed regression inputs + expected.tsv (ground truth,
                   computed independently in Python, not from this C++ code)
notes/             root-cause notes + next-steps for extending this
selftest.sh        end-to-end check: build, crash confirm, grader validation
```
