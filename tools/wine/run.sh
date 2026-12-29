#!/bin/bash
# Builds the Windows versions of the native FL Studio plugins on Linux and runs them in the stand-in FL
# Studio under Wine. For quick work on the shell and the window: Microsoft's compiler and a real Windows,
# in CI, have the last word.
#
#   tools/wine/run.sh /path/to/JUCE [more arguments for tkt_fl_host, such as "window"]
#
# Needs: apt-get install wine64 mingw-w64 xvfb, and python3-venv. The compiler is zig's clang, because JUCE no
# longer supports MinGW and MinGW's own headers lack parts of Direct2D. A patched copy of JUCE goes to the
# cache, never into a product:
#   - a few names that zig's Windows headers do not have;
#   - JUCE's software renderer, and a timer in place of the screen's vertical blank, because Wine has no
#     DirectComposition and no WaitForVBlank.
set -euo pipefail
here=$(cd "$(dirname "$0")/../.." && pwd)
juce_source=${1:?path to a JUCE clone at the pinned commit}
shift
cache=${TKT_WINE_CACHE:-$HOME/.cache/takatalvi-wine}
mkdir -p "$cache"

if [ ! -x "$cache/venv/bin/python3" ]; then
    python3 -m venv "$cache/venv"
    "$cache/venv/bin/pip" -q install ziglang==0.17.1
fi
zig=$(ls "$cache"/venv/lib/python*/site-packages/ziglang/zig)

juce=$cache/JUCE
if [ ! -e "$juce/patched" ]; then
    rm -rf "$juce"
    cp -a "$juce_source" "$juce"
    (
        cd "$juce/modules"
        sed -i 's/#error "MinGW is not supported.*/#define JUCE_64BIT 1/' juce_core/system/juce_TargetPlatform.h
        sed -i 's/D2D1_SATURATION_PROP_SATURATION/0/' juce_graphics/native/juce_Direct2DImage_windows.cpp
        sed -i 's/FAILED (factory->CreateCustomRenderingParams/FAILED (static_cast<IDWriteFactory*> (factory)->CreateCustomRenderingParams/' juce_graphics/native/juce_Direct2DGraphicsContext_windows.cpp
        sed -i 's/return CaretPosition_BeginningOfLine/return 2/; s/return CaretPosition_EndOfLine/return 1/; s/return CaretPosition_Unknown/return 0/' juce_gui_basics/native/accessibility/juce_UIATextProvider_windows.h
        sed -i 's/__uuidof (device)/__uuidof (IDXGIDevice)/' juce_gui_basics/native/juce_Direct2DHwndContext_windows.cpp juce_graphics/native/juce_DirectX_windows.cpp
        sed -i 's/__uuidof (surface)/__uuidof (IDXGISurface)/' juce_gui_basics/native/juce_Direct2DHwndContext_windows.cpp
        sed -i 's/^        setCurrentRenderingEngine (engine);/        setCurrentRenderingEngine (0);/' juce_gui_basics/native/juce_Windowing_windows.cpp
        sed -i 's/if (output->WaitForVBlank() == S_OK)/if (::Sleep (16), true)/' juce_gui_basics/native/juce_VBlank_windows.cpp
    )
    touch "$juce/patched"
fi

options="-target x86_64-windows-gnu -w -D_WIN32_WINNT=0x0A00 -DWINVER=0x0A00 -DNTDDI_VERSION=0x0A00000B -D__callback= '-DNS_E_NO_MORE_SAMPLES=((HRESULT)0xC00D0BCFL)'"
for tool in cc c++; do printf '#!/bin/bash\nexec "%s" %s %s "$@"\n' "$zig" "$tool" "$options" > "$cache/$tool"; done
for tool in ar ranlib; do printf '#!/bin/bash\nexec "%s" %s "$@"\n' "$zig" "$tool" > "$cache/$tool"; done
chmod +x "$cache"/{cc,c++,ar,ranlib}

cat > "$cache/toolchain.cmake" <<END
set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_SYSTEM_PROCESSOR x86_64)
set(CMAKE_C_COMPILER $cache/cc)
set(CMAKE_CXX_COMPILER $cache/c++)
set(CMAKE_RC_COMPILER x86_64-w64-mingw32-windres)
set(CMAKE_AR $cache/ar)
set(CMAKE_RANLIB $cache/ranlib)
set(CMAKE_CXX_STANDARD_LIBRARIES "-lwinmm -lshlwapi -lversion -lws2_32 -lwininet -lole32 -loleaut32 -luuid -lcomctl32 -lcomdlg32 -lshell32 -lgdi32 -luser32 -ladvapi32 -limm32 -ld2d1 -ldwrite -ldxgi -ld3d11 -ldcomp -luxtheme -ldwmapi -lrpcrt4 -luiautomationcore -lsetupapi -lkernel32 -ldxguid -lwindowscodecs -lpsapi -lshcore -ldbghelp" CACHE STRING "" FORCE)
END

build=$cache/build
cmake -G Ninja -S "$here" -B "$build" -DCMAKE_TOOLCHAIN_FILE="$cache/toolchain.cmake" -DFETCHCONTENT_SOURCE_DIR_JUCE="$juce" > "$cache/configure.log"
cmake --build "$build" -j"${JOBS:-3}" --target Takatalvi_FL TakatalviFX_FL tkt_fl_host

mkdir -p "$cache/home" "$cache/run"
cp "$build/tests/tkt_fl_host.exe" "$build/plugins/fl/Release/Takatalvi/Takatalvi_x64.dll" "$build/plugins/fl/Release/Takatalvi FX/Takatalvi FX_x64.dll" "$cache/run/"
cd "$cache/run"
export cache
play() # in a clean environment: a preloaded library breaks Wine
{
    xvfb-run -a -s "-screen 0 1400x1000x24" bash -c 'exec env -i PATH=/usr/bin:/bin DISPLAY="$DISPLAY" XAUTHORITY="${XAUTHORITY:-}" HOME="$cache/home" WINEPREFIX="$cache/prefix" \
        WINEDEBUG=-all WINEDLLOVERRIDES="mscoree,mshtml=" wine tkt_fl_host.exe "$@"' _ "$@"
}
status=0
play Takatalvi_x64.dll generator . "$@" || status=1
play "Takatalvi FX_x64.dll" effect . "$@" || status=1
exit $status
