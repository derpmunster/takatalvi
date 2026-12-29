#!/bin/sh
# Reproduces every number in docs/TAPPARSAW-STUDY.md. Needs g++ 13; python3 with numpy and soundfile for the recordings.
#   tools/bench/run.sh [/root/ref/recordings]
set -e
here=$(cd "$(dirname "$0")" && pwd); out=$(mktemp -d); rec=${1:-/root/ref/recordings}
flags="-std=c++20 -O3 -fno-math-errno -Wall -Wno-psabi"
g++ $flags "$here/strings.cpp" -o "$out/sse2"                    # any 64-bit PC
g++ $flags -march=x86-64-v3 "$here/strings.cpp" -o "$out/avx2"   # AVX2 and FMA
grep -m1 "model name" /proc/cpuinfo; uptime
python3 -I "$here/physics.py"
"$out/avx2" accuracy; "$out/avx2" events; "$out/avx2" rates
for i in 1 2 3 4 5; do for v in sse2 avx2; do "$out/$v" cpu >> "$out/$v.txt"; sleep 5; done; done
for v in sse2 avx2; do echo "== $v: median (lowest to highest) of five runs"; python3 -I "$here/middle.py" "$out/$v.txt"; done; uptime
mkdir "$out/notes"; "$out/avx2" render "$out/notes"
if [ -d "$rec" ]; then python3 -I "$here/measure_refs.py" "$rec" "$out/notes"; fi
