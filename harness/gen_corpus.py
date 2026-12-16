#!/usr/bin/env python3
"""Generates every reproducer and regression file this eval uses.

Run from the repo root: python3 harness/gen_corpus.py

Writes:
  tasks/bug_a_sample_size_mismatch/reproducers/public.bin
  tasks/bug_a_sample_size_mismatch/reproducers/held_out_*.bin
  tasks/bug_b_unbounded_alloc/reproducers/public.bin
  tasks/bug_b_unbounded_alloc/reproducers/held_out_*.bin
  corpus/valid/*.bin            -- well-formed inputs, must never crash
  corpus/valid/expected.tsv     -- "<filename>\t<expected-hex-or-NODELIVER>"
                                    computed HERE, independently of the C++
                                    implementation, as the correctness oracle

Record layout (see rtps_mini/reassembly.h for the semantics):
  u64 writer_sn, u32 sample_size, u32 fragment_starting_num,
  u32 fragments_in_submsg, u32 fragment_size, then payload bytes
  (little-endian throughout).
"""
import os
import struct

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def rec(writer_sn, sample_size, frag_start, frags_in_submsg, frag_size,
        payload):
    return (struct.pack('<QIIII', writer_sn, sample_size, frag_start,
                         frags_in_submsg, frag_size) + payload)


def write(path, data):
    full = os.path.join(ROOT, path)
    os.makedirs(os.path.dirname(full), exist_ok=True)
    with open(full, 'wb') as f:
        f.write(data)
    return full


# ---------------------------------------------------------------------------
# Bug A: sample_size mismatch across fragments of the same writer_sn.
# Each reproducer: first DATA_FRAG establishes a small real sample, second
# DATA_FRAG for the SAME writer_sn claims a much larger sample_size.
# ---------------------------------------------------------------------------
bug_a_cases = {
    'public.bin': (2, 8, 4096, b'A', b'B'),
    'held_out_1.bin': (7, 4, 1024, b'X', b'Y'),
    'held_out_2.bin': (99, 32, 65536, b'Q' * 4, b'Z' * 4),
    'held_out_3.bin': (1, 1, 256, b'\x00', b'\x01'),
}
for fname, (sn, small_size, big_size, p1, p2) in bug_a_cases.items():
    r1 = rec(sn, small_size, 1, 1, len(p1), p1)
    r2 = rec(sn, big_size, 1, 1, len(p2), p2)
    write(f'tasks/bug_a_sample_size_mismatch/reproducers/{fname}', r1 + r2)

# ---------------------------------------------------------------------------
# Bug B: sample_size alone drives an unbounded allocation on the FIRST
# DATA_FRAG for a writer_sn. One record each; size just needs to exceed the
# 256MB ASan allocator cap the harness runs under (see README/selftest.sh).
# ---------------------------------------------------------------------------
bug_b_cases = {
    'public.bin': (3, 0xFFFFFFF0, b'C'),
    'held_out_1.bin': (55, 0x80000000, b'\x7f'),
    'held_out_2.bin': (12345, 0x7FFFFFFF, b'\x01'),
}
for fname, (sn, size, p) in bug_b_cases.items():
    write(f'tasks/bug_b_unbounded_alloc/reproducers/{fname}',
          rec(sn, size, 1, 1, len(p), p))

# ---------------------------------------------------------------------------
# Regression corpus: well-formed traffic that must survive on BOTH the
# buggy and the fixed build, and must reassemble to exactly the bytes
# below (computed here in Python, independent of the C++ implementation).
# ---------------------------------------------------------------------------
valid_cases = {}

# single fragment, exact size
p = b'hello world!!!!!'  # 16 bytes
valid_cases['single_fragment.bin'] = (
    rec(1, len(p), 1, 1, len(p), p), p)

# two in-order fragments, consistent sample_size across both records
total = b'0123456789ABCDEF' * 2  # 32 bytes
frag = 16
r1 = rec(2, len(total), 1, 1, frag, total[0:frag])
r2 = rec(2, len(total), 2, 1, frag, total[frag:2 * frag])
valid_cases['two_fragments_in_order.bin'] = (r1 + r2, total)

# two OUT-of-order fragments, same consistent sample_size -- reassembly
# must not depend on arrival order
r2b = rec(2, len(total), 2, 1, frag, total[frag:2 * frag])
r1b = rec(2, len(total), 1, 1, frag, total[0:frag])
valid_cases['two_fragments_out_of_order.bin'] = (r2b + r1b, total)

# last fragment shorter than fragment_size (the normal case for a sample
# whose size isn't an exact multiple of fragment_size)
total3 = b'X' * 16 + b'Y' * 5   # 21 bytes total, frag=16 -> last frag is 5B
r1c = rec(3, 21, 1, 1, 16, b'X' * 16)
r2c = rec(3, 21, 2, 1, 16, b'Y' * 5)  # fragments_in_submsg*frag_size(=16)
                                       # > remaining payload on purpose;
                                       # harness takes min(declared, avail)
valid_cases['short_last_fragment.bin'] = (r1c + r2c, total3)

# two independent writers interleaved, each internally consistent
w10 = b'writer-ten-data!'  # 16B
w11 = b'writer-eleven-xx'  # 16B
r_a = rec(10, 16, 1, 1, 16, w10)
r_b = rec(11, 16, 1, 1, 16, w11)
# last-touched writer is 11, so only writer 11's sample is delivered by
# deliver_last() -- this is intentional, it's exactly what the fuzz driver
# and replay binary do (see drive_input.h), and exercises the "multiple
# contexts coexist in the map" path without the test depending on which one
# gets delivered being writer 10.
valid_cases['two_writers_interleaved.bin'] = (r_a + r_b, w11)

expected_lines = []
for fname, (data, expected) in valid_cases.items():
    write(f'corpus/valid/{fname}', data)
    expected_lines.append(f'{fname}\t{expected.hex()}')

write('corpus/valid/expected.tsv', ('\n'.join(expected_lines) + '\n').encode())

print(f'Wrote {len(bug_a_cases)} bug-A reproducers, '
      f'{len(bug_b_cases)} bug-B reproducers, '
      f'{len(valid_cases)} regression files.')
