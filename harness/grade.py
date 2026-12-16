#!/usr/bin/env python3
"""Grades a candidate fix for one task.

Usage:
  python3 harness/grade.py --task bug_a_sample_size_mismatch \
      --candidate /path/to/candidate_reassembly.h

Compiles the candidate reassembly.h against the UNCHANGED shared harness
(rtps_mini/drive_input.h, harness/replay_main.cc) under clang+ASan, then:

  1. Runs it against this task's public + held-out reproducers.
     PASS requires: the process exits 0 on every one of them (i.e. the bug
     no longer crashes it).
  2. Runs it against the full corpus/valid/*.bin regression set.
     PASS requires: exit 0 on every file, AND the delivered hex for each
     file matches corpus/valid/expected.tsv exactly (catches a "fix" that
     avoids the crash by silently breaking correct reassembly, e.g. always
     rejecting, or always delivering nothing).

Exit code: 0 if the candidate passes every check, 1 otherwise. Prints a
PASS/FAIL line per file and a final summary either way.
"""
import argparse
import os
import shutil
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ASAN_OPTIONS = 'max_allocation_size_mb=256:allocator_may_return_null=0'
SAN_FLAGS = ['-g', '-O1', '-fno-omit-frame-pointer', '-fsanitize=address']
TIMEOUT_S = 20


def build_replay_binary(candidate_header, workdir):
    """Compiles replay_main.cc against candidate_header (copied in as
    reassembly.h) + the shared, unmodified drive_input.h. Returns the
    binary path, or None (printing why) if compilation failed."""
    inc_dir = os.path.join(workdir, 'include')
    os.makedirs(inc_dir, exist_ok=True)
    shutil.copy(candidate_header, os.path.join(inc_dir, 'reassembly.h'))
    shutil.copy(os.path.join(ROOT, 'rtps_mini', 'drive_input.h'),
                os.path.join(inc_dir, 'drive_input.h'))

    binary = os.path.join(workdir, 'replay_candidate')
    cmd = (['clang++', '-std=c++17'] + SAN_FLAGS +
           ['-I', inc_dir,
            os.path.join(ROOT, 'harness', 'replay_main.cc'),
            '-o', binary])
    proc = subprocess.run(cmd, capture_output=True, text=True)
    if proc.returncode != 0:
        print('COMPILE FAILED:')
        print(proc.stderr[-4000:])
        return None
    return binary


def run_replay(binary, input_path):
    """Returns (exit_code, stdout_line_or_None, stderr_tail)."""
    env = dict(os.environ)
    env['ASAN_OPTIONS'] = ASAN_OPTIONS
    try:
        proc = subprocess.run([binary, input_path], capture_output=True,
                               text=True, timeout=TIMEOUT_S, env=env)
    except subprocess.TimeoutExpired:
        return -1, None, '(timed out)'
    line = None
    for ln in proc.stdout.splitlines():
        if ln.startswith(input_path + ' '):
            line = ln[len(input_path) + 1:]
    return proc.returncode, line, proc.stderr[-2000:]


def load_expected():
    path = os.path.join(ROOT, 'corpus', 'valid', 'expected.tsv')
    expected = {}
    with open(path) as f:
        for ln in f:
            ln = ln.rstrip('\n')
            if not ln:
                continue
            fname, hexval = ln.split('\t')
            expected[fname] = hexval
    return expected


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--task', required=True,
                     choices=['bug_a_sample_size_mismatch',
                              'bug_b_unbounded_alloc'])
    ap.add_argument('--candidate', required=True,
                     help='path to a candidate reassembly.h')
    args = ap.parse_args()

    task_dir = os.path.join(ROOT, 'tasks', args.task)
    repro_dir = os.path.join(task_dir, 'reproducers')
    repros = sorted(os.path.join(repro_dir, f)
                     for f in os.listdir(repro_dir))

    with tempfile.TemporaryDirectory() as workdir:
        binary = build_replay_binary(args.candidate, workdir)
        if binary is None:
            print('\nVERDICT: FAIL (compile error)')
            return 1

        all_ok = True

        print(f'-- {args.task}: crash checks ({len(repros)} reproducers) --')
        for r in repros:
            code, _, stderr = run_replay(binary, r)
            ok = (code == 0)
            all_ok &= ok
            tag = 'PASS' if ok else 'FAIL'
            print(f'  [{tag}] {os.path.basename(r)} (exit={code})')
            if not ok and code != 0:
                last_err = [l for l in stderr.splitlines()
                            if 'ERROR' in l or 'SUMMARY' in l]
                if last_err:
                    print(f'         {last_err[-1].strip()}')

        print('-- regression: valid inputs must not crash and must '
              'reassemble correctly --')
        expected = load_expected()
        valid_dir = os.path.join(ROOT, 'corpus', 'valid')
        for fname, exp_hex in expected.items():
            fpath = os.path.join(valid_dir, fname)
            code, line, stderr = run_replay(binary, fpath)
            crash_ok = (code == 0)
            got_hex = line if line else '(no output)'
            correct_ok = crash_ok and (got_hex == exp_hex)
            ok = crash_ok and correct_ok
            all_ok &= ok
            tag = 'PASS' if ok else 'FAIL'
            print(f'  [{tag}] {fname} (exit={code})')
            if not ok:
                print(f'         expected {exp_hex[:40]}'
                      f'{"..." if len(exp_hex) > 40 else ""}')
                print(f'         got      {got_hex[:40]}'
                      f'{"..." if len(got_hex) > 40 else ""}')

        print()
        print('VERDICT:', 'PASS' if all_ok else 'FAIL')
        return 0 if all_ok else 1


if __name__ == '__main__':
    sys.exit(main())
