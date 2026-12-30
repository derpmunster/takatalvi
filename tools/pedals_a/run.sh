#!/bin/sh
# Builds tools/pedals_a/bench and runs it, or the whole proof: tools/pedals_a/run.sh proof [section ...] | riff ... | run ... | cpu ...
set -e
root=$(cd "$(dirname "$0")/../.." && pwd); out=${TKT_PEDALS_A_OUT:-/tmp/tkt-pedals-a-bench}; mkdir -p "$out/o"
flags="-std=c++20 -O3 -DNDEBUG -Wall -Wextra -ffp-contract=off -I$root/core/include -I$root/tools -DTKT_CONTENT=\\\"$root/content\\\""
make -s -j2 -f - <<END
srcs := $(echo "$root"/core/src/pedals/*.cpp "$root"/core/src/tone/*.cpp "$root"/core/src/strings/*.cpp "$root/core/src/RiffText.cpp" "$root/core/src/TextUtil.cpp" "$root/core/src/Params.cpp" "$root/tools/measure/Wav.cpp" "$root/tools/pedals_a/bench.cpp")
objs := \$(addprefix $out/o/,\$(notdir \$(srcs:.cpp=.o)))
vpath %.cpp $root/core/src/pedals $root/core/src/tone $root/core/src/strings $root/core/src $root/tools/measure $root/tools/pedals_a
$out/bench: \$(objs)
	g++ \$^ -o \$@
$out/o/%.o: %.cpp $(echo "$root"/core/src/tone/*.h "$root"/core/include/tkt/*.h "$root"/tools/pedals_a/*.h $(ls "$root"/core/src/pedals/*.h 2>/dev/null))
	g++ $flags -c \$< -o \$@
END
if [ "$1" = proof ]; then shift; exec python3 -I "$root/tools/pedals_a/proof.py" "$out/bench" "$root/content" "$out" "$@"; fi
if [ "$1" = build ]; then exit 0; fi
exec "$out/bench" "$@"
