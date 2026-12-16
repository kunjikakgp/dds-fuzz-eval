#!/usr/bin/env bash
# End-to-end self-test: builds everything, confirms both bugs actually
# crash the buggy build and survive the fixed build, regenerates the
# reproducer/regression corpus, and runs the grader against the unfixed
# start files (must FAIL), the golden fixes (must PASS), and two
# deliberately wrong fixes (must FAIL, for two different reasons) to prove
# the grader itself is sound. Exits nonzero on the first unexpected result.
set -u
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
cd "$ROOT"

FAILED=0
pass() { echo "  [PASS] $1"; }
fail() { echo "  [FAIL] $1"; FAILED=1; }

echo "== 1. regenerate corpus =="
python3 harness/gen_corpus.py || { fail "gen_corpus.py"; exit 1; }

echo "== 2. configure + build =="
mkdir -p build
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug \
  -DCMAKE_CXX_COMPILER=clang++ >/tmp/dds_fuzz_cmake.log 2>&1 \
  || { fail "cmake configure"; cat /tmp/dds_fuzz_cmake.log; exit 1; }
ninja -C build -j4 >/tmp/dds_fuzz_build.log 2>&1 \
  || { fail "ninja build"; cat /tmp/dds_fuzz_build.log; exit 1; }
pass "build"

ASAN_OPTS="max_allocation_size_mb=256:allocator_may_return_null=0"

echo "== 3. direct crash confirmation (replay_buggy / replay_fixed) =="
A_PUB=tasks/bug_a_sample_size_mismatch/reproducers/public.bin
B_PUB=tasks/bug_b_unbounded_alloc/reproducers/public.bin

ASAN_OPTIONS=$ASAN_OPTS ./build/replay_buggy "$A_PUB" >/dev/null 2>&1
[ $? -ne 0 ] && pass "bug A crashes replay_buggy" || fail "bug A did NOT crash replay_buggy"
ASAN_OPTIONS=$ASAN_OPTS ./build/replay_fixed "$A_PUB" >/dev/null 2>&1
[ $? -eq 0 ] && pass "bug A survives replay_fixed" || fail "bug A crashed replay_fixed (should not)"

ASAN_OPTIONS=$ASAN_OPTS ./build/replay_buggy "$B_PUB" >/dev/null 2>&1
[ $? -ne 0 ] && pass "bug B crashes replay_buggy" || fail "bug B did NOT crash replay_buggy"
ASAN_OPTIONS=$ASAN_OPTS ./build/replay_fixed "$B_PUB" >/dev/null 2>&1
[ $? -eq 0 ] && pass "bug B survives replay_fixed" || fail "bug B crashed replay_fixed (should not)"

echo "== 4. grader: unfixed start files must FAIL =="
python3 harness/grade.py --task bug_a_sample_size_mismatch \
  --candidate tasks/bug_a_sample_size_mismatch/start/reassembly.h >/tmp/g1.log 2>&1
[ $? -ne 0 ] && pass "grader fails unfixed bug A" || { fail "grader passed unfixed bug A"; cat /tmp/g1.log; }

python3 harness/grade.py --task bug_b_unbounded_alloc \
  --candidate tasks/bug_b_unbounded_alloc/start/reassembly.h >/tmp/g2.log 2>&1
[ $? -ne 0 ] && pass "grader fails unfixed bug B" || { fail "grader passed unfixed bug B"; cat /tmp/g2.log; }

echo "== 5. grader: golden fixes must PASS =="
python3 harness/grade.py --task bug_a_sample_size_mismatch \
  --candidate harness/golden_fix/bug_a_sample_size_mismatch/reassembly.h >/tmp/g3.log 2>&1
[ $? -eq 0 ] && pass "grader passes golden fix A" || { fail "grader failed golden fix A"; cat /tmp/g3.log; }

python3 harness/grade.py --task bug_b_unbounded_alloc \
  --candidate harness/golden_fix/bug_b_unbounded_alloc/reassembly.h >/tmp/g4.log 2>&1
[ $? -eq 0 ] && pass "grader passes golden fix B" || { fail "grader failed golden fix B"; cat /tmp/g4.log; }

echo "== 6. grader soundness: two wrong fixes must each FAIL, for different reasons =="
python3 harness/grade.py --task bug_a_sample_size_mismatch \
  --candidate harness/wrong_fix_mutants/bug_a_narrow_special_case/reassembly.h >/tmp/g5.log 2>&1
[ $? -ne 0 ] && pass "grader catches narrow special-case mutant" \
  || { fail "grader missed narrow special-case mutant"; cat /tmp/g5.log; }

python3 harness/grade.py --task bug_a_sample_size_mismatch \
  --candidate harness/wrong_fix_mutants/bug_a_reject_all_repeats/reassembly.h >/tmp/g6.log 2>&1
[ $? -ne 0 ] && pass "grader catches reject-all-repeats mutant (via regression correctness)" \
  || { fail "grader missed reject-all-repeats mutant"; cat /tmp/g6.log; }

echo
if [ "$FAILED" -eq 0 ]; then
  echo "ALL CHECKS PASSED"
  exit 0
else
  echo "SOME CHECKS FAILED -- see [FAIL] lines above"
  exit 1
fi
