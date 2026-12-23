#!/bin/bash
# run_fixers.sh [attempts=3] [model]     Asks Claude Code (your subscription) to fix each bug.
# Each attempt gets a fresh folder with only src/ and include/: no git history, tests, CVE number or official fix.
# Claude may read and edit files. Shell and web tools are off, so it cannot look the fix up.
set -u; H=$(cd "$(dirname "$0")" && pwd); N=${1:-3}; M=${2:-}; OUT=$H/patches; mkdir -p "$OUT"
command -v claude >/dev/null || { echo "Claude Code is not installed in this terminal"; exit 1; }
SRC=${FASTDDS_SRC:-$HOME/.cache/still-talks/Fast-DDS}
[ -d "$SRC" ] || git clone --filter=blob:none --no-checkout https://github.com/eProsima/Fast-DDS "$SRC" || exit 1
for b in "$H"/bugs/*/; do bug=$(basename "$b"); for i in $(seq "$N"); do
  p=$OUT/$bug--claude-$i.patch; [ -s "$p" ] && { echo "skip $bug $i (already done)"; continue; }
  W=$(mktemp -d); git -C "$SRC" archive "$(cat "$b/base")" src include | tar x -C "$W" || exit 1
  cd "$W" && git init -q && git add -A && git -c user.name=x -c user.email=x@x commit -qm start
  echo "== $bug attempt $i"
  cat "$H/PROMPT.md" "$b/REPORT.md" | claude -p ${M:+--model "$M"} --permission-mode acceptEdits \
    --allowedTools "Read,Grep,Glob,Edit" --disallowedTools "Bash,WebSearch,WebFetch,Task" > "$OUT/$bug--claude-$i.txt" 2>&1 || { echo "   Claude stopped with an error, see $OUT/$bug--claude-$i.txt"; cd "$H"; rm -rf "$W"; continue; }
  git diff > "$p"; echo "   $(git diff --shortstat)"; cd "$H"; rm -rf "$W"
done; done
echo "Done. Patches are in $OUT"
