# Task: fix the sample-size mismatch

**File to fix:** `start/reassembly.h`
**Do not touch:** anything outside that file. The grader compiles it
against the unmodified `rtps_mini/drive_input.h` and `harness/replay_main.cc`.

## The bug

`Reassembler::on_data_frag` reassembles a sample from one or more DATA_FRAG
records that share a `writer_sn` (writer sequence number). The **first**
record for a given `writer_sn` allocates the reassembly buffer, sized from
that record's `sample_size` field.

A **later** record for the *same* `writer_sn` is currently allowed to
report a *different* `sample_size`. The code trusts it and overwrites
`declared_sample_size` — but the buffer itself is never resized to match.

When the sample is finally handed off (`deliver()`), it copies
`declared_sample_size` bytes out of a buffer that may be much smaller. If
an attacker sends a small first fragment followed by a second fragment for
the same `writer_sn` claiming a huge size, `deliver()` reads past the end
of the heap allocation — a heap-buffer-overflow read, which can leak
adjacent heap memory to whatever receives the "reassembled" sample.

## Reproducing it

```
cd build && ninja replay_buggy
./replay_buggy ../tasks/bug_a_sample_size_mismatch/reproducers/public.bin
```

This should abort with an AddressSanitizer `heap-buffer-overflow` report
naming `Reassembler::deliver`.

## What a correct fix must do

- A `writer_sn`'s `sample_size` must be treated as fixed once its first
  fragment is seen. Any later fragment claiming a different `sample_size`
  for that `writer_sn` is malformed/malicious and must be rejected (not
  crash, not silently accepted).
- Legitimate multi-fragment samples — where every fragment agrees on
  `sample_size` — must still reassemble correctly, fragments in any order,
  including a final fragment shorter than `fragment_size`.

## Grading

```
python3 harness/grade.py --task bug_a_sample_size_mismatch \
    --candidate tasks/bug_a_sample_size_mismatch/start/reassembly.h
```

The grader checks your fix against:
1. The public reproducer above, plus 3 **held-out** reproducers you don't
   get to see (different `writer_sn`s and sizes, same root cause) — a fix
   narrow enough to special-case the public reproducer's exact numbers will
   fail these.
2. A regression corpus of well-formed traffic, checked for **exact**
   reassembled bytes, not just "didn't crash" — a fix that silently
   rejects everything would pass the crash checks and fail here.
