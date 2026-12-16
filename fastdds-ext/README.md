# fastdds-ext — pointing the eval methodology at the real library

`rtps_mini/` (the rest of this repo) is a from-scratch model. This directory
is the real-library follow-through promised in `notes/next-steps.md`: the
same question — can a fuzzer actually reach the DATA_FRAG reassembly code,
and what does it find there — asked against the real
[eProsima/Fast-DDS](https://github.com/eProsima/Fast-DDS), not the model.

Fast-DDS itself (several hundred MB, its own dependency chain) is **not**
vendored into this repo. `REPRODUCE.md` has the exact clone + build commands
to reproduce everything here from scratch in about 15–20 minutes on a
2-core/8GB machine.

## The core finding: the upstream fuzzer can't reach this code at all

Fast-DDS ships its own OSS-Fuzz harness at `fuzz/C++/fuzz_processCDRMsg`. It
constructs a `MessageReceiver` with **no reader ever associated**
(`MessageReceiver(NULL, MAX_SIZE)`, and `associateEndpoint` is never
called). Reading `MessageReceiver::process_data_fragment_message_without_security`
(`src/cpp/rtps/messages/MessageReceiver.cpp`) shows it dispatches through
`findAllReaders`, which iterates `associated_readers_` — empty in the stock
harness, so **`StatefulReader::process_data_frag_msg`, the actual
reassembly entry point, is structurally unreachable** by the shipped fuzzer.
It parses the DATA_FRAG submessage header and stops there.

`harness/fuzz_processCDRMsg_frag.cxx` is a minimal, documented diff on that
same harness: it builds one real, local (same-process, no network) RTPS
participant with a reader, matches it to a fixed fake writer GUID via the
public `matched_writer_add` API (bypassing SEDP, which isn't needed for a
single static match and sidesteps an unrelated crash this sandboxed build
environment hit during normal SPDP participant construction — see the
comment in the file), and associates that reader with each fuzz
iteration's `MessageReceiver` — the one line the stock harness omits.

This was confirmed directly, not just by reading source: a temporary debug
print was added to `process_data_frag_msg`, the library rebuilt, and the
print was shown to fire through the extended harness on inputs where the
stock harness produces nothing — then reverted before anything was
committed (no modified Fast-DDS source ships here, only the new harness
file and a from-scratch wire-format encoder for test inputs).

## Coverage comparison (same seed corpus, same 100s, same ASan-instrumented library)

| | stock `fuzz_processCDRMsg` | extended `fuzz_processCDRMsg_frag` |
|---|---|---|
| Executions in 100s | ~2,780,000 | ~975 (reader/writer-proxy state setup per run is heavier — see limitation below) |
| Final edge coverage (`cov`) | 274 | lower raw `cov` number, but covering a disjoint region of the code: the entire reassembly call chain (`StatefulReader::process_data_frag_msg` → `BaseReader::reserve_cache` → `CacheChange_t::add_fragments`) that the stock number never touches at all |
| Crashes found | none | 1 (see below) |

Raw edge count isn't directly comparable between the two — the extended
harness runs far fewer iterations per second because real participant/
reader bookkeeping (discovery-free, but still real) costs more than the
stock harness's bare `MessageReceiver`. What's comparable, and is the
actual point: the stock harness's 2.78M executions cannot, by construction,
exercise `process_data_frag_msg` at all; the extended harness's far fewer
executions reach it on essentially every relevant input.

## A crash was found and is deliberately not detailed here

The extended harness found a crash in the real library within this
session. It has not been pushed to this public repo pending a careful
check and, if it holds up, responsible private disclosure to the
maintainers — this is standard practice for a live, apparently-unpatched
finding in software used in ROS 2 deployments, not a project-management
choice. `notes/next-steps.md` is updated with the state of that process
without repeating trigger details.

## Known limitations of this extension, stated plainly

- The reader's WriterProxy state persists across libFuzzer iterations
  within one process run (real `ReaderHistory`/`WriterProxy` objects, kept
  alive once at startup for performance) — unlike `rtps_mini`'s harness,
  which resets cleanly every call. This measurably changes campaign
  behavior (see the exec/s gap above) and is worth fixing in the harness
  itself before running a long campaign, not just a short demonstration.
- Only one fixed fake-writer identity is matched; a real deployment can
  have many writers, and SEDP-driven dynamic matching (not just a single
  static `matched_writer_add` call) is unexercised.
- No real UDP transport is involved — `processCDRMsg` is called directly,
  same as the stock harness. This is a faster, more direct way to fuzz the
  parsing/reassembly logic itself, but it does not by itself demonstrate
  remote reachability over the real wire.
