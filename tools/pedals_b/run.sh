#!/bin/sh
# Builds tools/pedals_b/bench and runs it: tools/pedals_b/run.sh survey | cpu | wav <folder> | <pedal> | all
set -e
root=$(cd "$(dirname "$0")/../.." && pwd); out=${TKT_PEDALS_OUT:-/tmp/tkt-pedals-bench}
[ -f "$out/build.ninja" ] || cmake -G Ninja -B "$out" -S "$root" -DTKT_BUILD_PLUGINS=OFF -DTKT_BUILD_TESTS=OFF >/dev/null
cmake --build "$out" -j2 --target tkt_tools >/dev/null
g++ -std=c++20 -O2 -Wall -Wextra -ffp-contract=off -I"$root/core/include" -I"$root/tools" "$root/tools/pedals_b/bench.cpp" \
    "$out/tools/libtkt_tools.a" "$out/core/libtakatalvi_core.a" -o "$out/pedals_bench"
exec "$out/pedals_bench" "$root/content/riffs/murtuma.riff" "$@"
