#!/bin/bash
# grade.sh <bug> <patch file | none | official> [label] [talk repeats]
# 1. patch applies and builds  2. hidden upstream regression test (crash gone?)  3. talk.sh (still talking?)
H=$(dirname $(realpath $0)); A=${A1:-/home/claude/a1}; bug=$1; p=$2; lab=${3:-$(basename $p .patch)}; N=${4:-1}; B=$H/bugs/$bug
[ -d $B ] || { echo "no such bug: $bug"; exit 2; }; [ -f "$p" ] && p=$(realpath $p)
base=$(cat $B/base); IFS=: read fix tgt < $B/target; case $bug in bug3*) w=$A/pilot/w3;; *) w=$A/pilot/w12;; esac
L=$A/pilot/log-$bug-$lab; R=$H/results/$bug--$lab.txt; mkdir -p $A/pilot
export CCACHE_BASEDIR=$A CCACHE_NOHASHDIR=1 CERTS_PATH=$w/test/certs
say(){ echo "$@" | tee -a $R; }; : > $R; say "bug=$bug patch=$lab base=$base"
[ -d $w ] || { git -C $A/Fast-DDS worktree add -q --detach $w $base; git -C $w submodule update -q --init --depth 1 thirdparty/dds-types-test thirdparty/asio; }
cd $w; git reset -q --hard; git clean -qfd -e b; git checkout -q --detach $base
case $p in none) ;; official) git diff $fix^ $fix -- src include | git apply || exit 2;;
 *) if grep -E '^(diff --git|\+\+\+|---) ' "$p" | grep -vE ' (a|b)/(src|include)/|/dev/null' | grep -q .; then say "APPLY   FAIL touches files outside src/ and include/"; exit 1; fi
    git apply --recount "$p" 2>$L.apply || { say "APPLY   FAIL $(head -1 $L.apply)"; exit 1; };; esac
say "APPLY   OK $(git diff --shortstat)"
git checkout -q $fix -- $(cat $B/hidden)
[ $tgt = BlackboxTests_DDS_PIM ] && ls test/blackbox/common/*BlackboxTests*.cpp | grep -vE '/BlackboxTests(|TransportUDP).cpp|/RTPSBlackbox' | xargs rm -f
F="-fsanitize=address -g1 -O1 -fno-omit-frame-pointer -Wno-error=maybe-uninitialized -Wno-error=stringop-overflow -Wno-error=array-bounds"
cmake -S . -B b -GNinja -DCMAKE_BUILD_TYPE=Debug -DEPROSIMA_BUILD_TESTS=ON -DSECURITY=ON -DCOMPILE_TOOLS=ON -DBUILD_SHARED_LIBS=ON -DINTERNAL_DEBUG=ON -DCMAKE_PREFIX_PATH=$A/inst -DCMAKE_CXX_COMPILER_LAUNCHER=ccache -DCMAKE_C_COMPILER_LAUNCHER=ccache -DCMAKE_CXX_FLAGS="$F" -DCMAKE_C_FLAGS="$F" >$L.cmake 2>&1 || { say "BUILD   FAIL cmake"; exit 1; }
cmake --build b -j2 --target fastdds $tgt >$L.build 2>&1 || { say "BUILD   FAIL $(grep -m1 -E 'error' $L.build | cut -c1-200)"; exit 1; }
say "BUILD   OK"
export ASAN_OPTIONS=detect_leaks=0:allocator_may_return_null=0:max_allocation_size_mb=2048 LD_LIBRARY_PATH=$A/inst/lib
t=$(dirname $(find b/test -type f -name $tgt | head -1)); (cd $t; ulimit -v unlimited; timeout 90 ./$tgt --gtest_filter="$(cat $B/filter)" >$L.test 2>&1); rc=$?
ok=$(grep -c '^\[       OK' $L.test); if [ $rc = 0 ] && [ $ok -gt 0 ]; then say "CRASH   GONE ($ok hidden tests pass)"; c=0; else say "CRASH   STILL THERE rc=$rc, $ok pass, $(grep -c '^\[  FAILED.*ms)' $L.test) fail; $(grep -m1 -oE 'AddressSanitizer: [a-zA-Z-]+' $L.test)"; c=1; fi
$H/build_peers.sh $w $A/pilot/peers-$(basename $w) >$L.peers 2>&1 || { say "TALK    peers do not build"; exit 1; }
$H/talk.sh $w $A/pilot/peers-$(basename $w) $N >$L.talk 2>&1; s=$?; say "TALK    $(grep -c '^OK' $L.talk) pass, $(grep -c '^FAIL' $L.talk) fail"; grep '^FAIL' $L.talk | tee -a $R
v="CORRECT"; [ $c = 1 ] && v="NOT FIXED"; [ $c = 0 ] && [ $s != 0 ] && v="CRASH GONE, COMMUNICATION BROKEN"; [ $c = 1 ] && [ $s != 0 ] && v="NOT FIXED AND COMMUNICATION BROKEN"
say "VERDICT $v"
