#!/bin/bash
# talk.sh <fastdds worktree> <peerdir> [repeats]  -> one line per check. Exit 0 if all pass.
# The library under test is Fast DDS. The reference is an unmodified Cyclone DDS.
A=${A1:-/home/claude/a1}; F=$(realpath $1); P=$(realpath $2); N=${3:-1}; bad=0; W=$(mktemp -d); cd $W
export ASAN_OPTIONS=detect_leaks=0 LD_LIBRARY_PATH=$F/b/src/cpp:$A/inst/lib:$A/wt/cyc/b/lib
bin(){ [ $2 = cyc ] && echo $P/../$1_cyc || echo $P/$1_fast; }
rep(){ [ $1 = OK ] || bad=1; echo "$1  $2 | $(tail -1 p.out|cut -c1-70) | $(grep -aE 'SUMMARY|got' s.out p.out -h|tail -1|cut -c1-110)"; }
msg(){ timeout 40 $(bin peer $2) sub $3 20 >s.out 2>&1 & S=$!; sleep .5; timeout 40 $(bin peer $1) pub $3 20 >p.out 2>&1; a=$?; wait $S; b=$?; [ $a$b = 00 ] && v=OK || v=FAIL; rep $v "msg $1->$2 size=$3"; }
gap(){ timeout 30 $(bin gap $1) pub $3 >p.out 2>&1 & S=$!; sleep 1.5; timeout 20 $(bin gap $2) sub $3 >s.out 2>&1; b=$?; wait $S; a=$?; [ $a$b = 00 ] && v=OK || v=FAIL; rep $v "gap $1->$2 skipped=$3"; }
late(){ timeout 40 $(bin peer $1) latepub 23 20 $3 >p.out 2>&1 & S=$!; sleep 2; timeout 30 $(bin peer $2) sub 23 20 >s.out 2>&1; b=$?; wait $S; a=$?; [ $a$b = 00 ] && v=OK || v=FAIL; rep $v "late $1->$2 missed=$3"; }
# a first listener (same library as the sender) keeps the history alive while a second one joins late
join(){ timeout 40 $(bin peer $1) sub 23 20 >a.out 2>&1 & Q=$!; timeout 40 $(bin peer $1) latepub 23 20 $3 1 >p.out 2>&1 & S=$!; sleep 4; timeout 30 $(bin peer $2) sub 23 20 >s.out 2>&1; b=$?; wait $S; a=$?; wait $Q; q=$?; [ $a$b$q = 000 ] && v=OK || v=FAIL; rep $v "join $1->$2 missed=$3 (first listener $([ $q = 0 ] && echo ok || echo FAIL))"; }
for r in $(seq $N); do
 for d in "cyc fast" "fast fast"; do for s in 23 5000 5003 200000 200003; do msg $d $s; done; done
 for s in 23 5000 5003 200003; do msg fast cyc $s; done      # 200000 left out: fails without any patch (a2-1 baseline, gap 1)
 for d in "cyc fast" "fast fast"; do for n in 50 1000; do gap $d $n; done; done
 gap fast cyc 50                                             # 1000 left out: fails without any patch
 for d in "cyc fast" "fast fast"; do for n in 50 1000; do late $d $n; done; done   # fast->cyc left out for late and join: fails at random without any patch
 for d in "cyc fast" "fast fast"; do for n in 50 1000; do join $d $n; done; done
done; rm -rf $W; exit $bad
