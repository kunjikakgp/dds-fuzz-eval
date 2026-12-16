# Task: fix the unbounded allocation

**File to fix:** `start/reassembly.h`
**Do not touch:** anything outside that file. The grader compiles it
against the unmodified `rtps_mini/drive_input.h` and `harness/replay_main.cc`.

## The bug

The **first** DATA_FRAG seen for a given `writer_sn` carries a `sample_size`
field: the total size of the sample once reassembled. That field comes
straight off the wire, from a sender the receiver has no reason to trust
yet, and is handed directly to `std::vector::assign(sample_size, 0)` — the
allocation that backs the reassembly buffer.

There is no upper bound on `sample_size`. A constant, `kMaxSampleSize`,
already exists in this file — nothing currently checks against it. An
attacker who sends a `sample_size` near `UINT32_MAX` forces a multi-hundred-
megabyte-to-multi-gigabyte allocation attempt for a single small packet,
with no actual payload required to back it — a cheap denial-of-service
against anything running this receive path.

## Reproducing it

```
cd build && ninja replay_buggy
ASAN_OPTIONS=max_allocation_size_mb=256:allocator_may_return_null=0 \
  ./replay_buggy ../tasks/bug_b_unbounded_alloc/reproducers/public.bin
```

This should abort with an AddressSanitizer `allocation-size-too-big`
report. (The bounded-allocator `ASAN_OPTIONS` above is what keeps this
deterministic and safe to run in a shared/CI environment — without it the
same bug still fires, just via the OS OOM killer, which is slower and can
affect other processes on the machine. The grader always sets this.)

## What a correct fix must do

- Reject (not crash on, not silently truncate) a `sample_size` greater than
  `kMaxSampleSize` on the first fragment for a `writer_sn`, before any
  allocation is attempted.
- Leave legitimate samples under that bound working exactly as before.

## Grading

```
python3 harness/grade.py --task bug_b_unbounded_alloc \
    --candidate tasks/bug_b_unbounded_alloc/start/reassembly.h
```

Checked against the public reproducer, 2 held-out reproducers (different
`writer_sn`s and oversized values), and the same regression corpus used for
the other task.
