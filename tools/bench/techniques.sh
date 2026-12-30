#!/bin/sh
# Builds tools/bench/techniques against the build folder's libraries and runs it with the words given: levels | cost | one ...
set -e
root=$(cd "$(dirname "$0")/../.." && pwd); b=${TKT_BUILD:-$root/build}; log=$(mktemp)
cmake --build "$b" --target tkt_tools -j2 > "$log" 2>&1 || { cat "$log"; exit 1; }
g++ -std=c++20 -O2 -Wall -Wextra -I"$root/core/include" -I"$root/tools" "$root/tools/bench/techniques.cpp" "$(find "$b" -name libtkt_tools.a)" "$(find "$b" -name libtakatalvi_core.a)" -o "$b/techniques"
"$b/techniques" "$@"
