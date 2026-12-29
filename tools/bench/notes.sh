#!/bin/sh
# Builds tools/bench/notes against the build folder's libraries and runs it: tools/bench/notes.sh table | wav <dir>
set -e
root=$(cd "$(dirname "$0")/../.." && pwd); b=${TKT_BUILD:-$root/build}
cmake --build "$b" --target tkt_tools -j2 > /tmp/notes_build.txt 2>&1 || { cat /tmp/notes_build.txt; exit 1; }
g++ -std=c++20 -O2 -I"$root/core/include" -I"$root/tools" "$root/tools/bench/notes.cpp" "$(find "$b" -name libtkt_tools.a)" "$(find "$b" -name libtakatalvi_core.a)" -o "$b/notes"
"$b/notes" "$@"
