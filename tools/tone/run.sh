#!/bin/sh
# Builds tools/tone/bench and runs it, or the whole proof: tools/tone/run.sh proof | riff ... | run ... | cpu ...
# While the strings in this tree are the placeholder, the ones of branch `strings` are used, from a copy outside the tree.
set -e
root=$(cd "$(dirname "$0")/../.." && pwd); out=${TKT_TONE_OUT:-/tmp/tkt-tone-bench}; mkdir -p "$out/o"
strings=$root/core/src/strings
if grep -q PlaceholderString "$strings/Models.cpp"; then
    rm -rf "$out/src"; mkdir -p "$out/src"
    git -C "$root" archive strings core/src/strings | tar -x -C "$out/src"
    strings=$out/src/core/src/strings
fi
flags="-std=c++20 -O3 -DNDEBUG -Wall -Wextra -ffp-contract=off -I$root/core/include -I$root/tools"
make -s -j2 -f - <<EOF
srcs := $(echo "$root"/core/src/tone/*.cpp "$strings"/*.cpp "$root/core/src/RiffText.cpp" "$root/core/src/TextUtil.cpp" "$root/core/src/Params.cpp" "$root/tools/measure/Wav.cpp" "$root/tools/tone/bench.cpp")
objs := \$(addprefix $out/o/,\$(notdir \$(srcs:.cpp=.o)))
vpath %.cpp $root/core/src/tone $strings $root/core/src $root/tools/measure $root/tools/tone
$out/bench: \$(objs)
	g++ \$^ -o \$@
$out/o/%.o: %.cpp $(echo "$root"/core/src/tone/*.h "$root"/core/include/tkt/*.h "$root/tools/pedals_a/Play.h")
	g++ $flags -c \$< -o \$@
EOF
if [ "$1" = proof ]; then shift; exec python3 -I "$root/tools/tone/proof.py" "$out/bench" "$out" "$@"; fi
exec "$out/bench" "$@"
