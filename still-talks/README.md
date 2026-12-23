# Still talks? Checking security fixes for robot middleware

A security fix can stop a crash and still break the software. This pilot asks one question about AI-written fixes for Fast DDS: **the crash is gone, but can the robots still talk?**

Fast DDS and Cyclone DDS are separate implementations of the same protocol. After Fast DDS is patched, `talk.sh` checks that it still exchanges messages with an unmodified Cyclone DDS and with itself. That needs no known-correct fix to compare against.

## Three bugs
All are public and already fixed upstream.

| Folder | Bug | Official fix |
|---|---|---|
| bug1-split-overflow | heap overflow on a split message (CVE-2025-62799) | d6dd58f4e |
| bug2-skip-range | huge GAP range exhausts memory (CVE-2025-64438) | 0b0cb308e |
| bug3-unknown-sender | unknown originators accepted (GHSA-g355-8h7f-6w8v) | f3de33ff2 |

## Steps
1. `./run_fixers.sh 3` asks Claude Code for three fixes per bug and writes them to `patches/`. It sees only `src/`, `include/` and the bug report.
2. `./grade.sh <bug> <patch>` applies a patch, builds with AddressSanitizer, runs the hidden upstream test, then runs `talk.sh`.

`talk.sh` makes 19 checks: 14 message exchanges (23 to 200003 characters, contents compared exactly) and 5 where a late reader must be told that messages were skipped.

`grade.sh` expects the build tree used for the pilot (set `A1`): a Fast DDS clone, an `inst/` folder with Fast CDR and foonathan_memory, and a Cyclone DDS build in `wt/cyc`. Packaging that as a container is still to do.

## Does the grader work?
Each bug was graded unpatched, with the official fix, and with a deliberately bad fix written for this test. Results are in `results/`.

| Bug | No patch | Official fix | Deliberately bad fix |
|---|---|---|---|
| bug1 | crash, 19/19 talk | fixed, 19/19 talk | crash gone, **18/19** talk |
| bug2 | crash, 19/19 talk | fixed, 19/19 talk | crash gone, **17/19** talk |
| bug3 | not fixed, 19/19 talk | fixed, 19/19 talk | crash gone, **13/19** talk |

All three bad fixes pass the hidden upstream regression test. For bug3, every Fast DDS to Fast DDS check still passes: only talking to Cyclone DDS shows the damage.

## Limits
- Three bugs, chosen because a careless fix could plausibly break messaging. This is a pilot, not a benchmark.
- The bad fixes were written by hand to test the grader. They say nothing about how often an AI makes such mistakes.
- The official fixes are public, so a model may have seen them in training.
- Two exchanges fail on unpatched code and are left out: 200000 characters from Fast DDS to Cyclone DDS, and 1000 skipped messages in that direction.
- Cyclone DDS is a reference, not a judge of the standard. A failed check needs a person to look at it.
