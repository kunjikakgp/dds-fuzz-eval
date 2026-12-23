#!/bin/bash
# build_peers.sh <fastdds worktree with build in b/> <outdir>
set -e; A=${A1:-/home/claude/a1}; F=$(realpath $1); O=$2; mkdir -p $O; O=$(realpath $O); C=$A/wt/cyc; T=$F/test/blackbox/types; H=$(dirname $(realpath $0))/peers
export ASAN_OPTIONS=detect_leaks=0; cd $O
if [ ! -x $O/../gap_cyc ]; then
 for i in Msg Keyed; do LD_LIBRARY_PATH=$C/b/lib $C/b/bin/idlc -l $C/b/lib/libcycloneddsidlc.so $H/$i.idl; done
 INC=$(find $C/b/src $C/src/core $C/src/ddsrt $C/src/security/api -type d -name include | sed 's/^/-I/')
 gcc -fsanitize=address,undefined -g1 -O1 -I. $INC $H/peer_cyc.c Msg.c -L$C/b/lib -lddsc -o ../peer_cyc
 gcc -fsanitize=address,undefined -g1 -O1 -I. $INC $H/gap_cyc.c Keyed.c -L$C/b/lib -lddsc -o ../gap_cyc
fi
for pr in "peer_fast UnboundedHelloWorld" "gap_fast KeyedHelloWorld"; do set -- $pr
 g++ -std=c++17 -fsanitize=address -g1 -O1 -I$F/include -I$F/b/include -I$A/inst/include -I$T $H/$1.cpp $T/$2PubSubTypes.cxx $T/$2TypeObjectSupport.cxx -L$F/b/src/cpp -lfastdds -L$A/inst/lib -lfastcdr -Wl,-rpath-link,$A/inst/lib -o $1; done
