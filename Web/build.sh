#!/bin/bash
# Usage: JUCE=/path/to/JUCE bash build.sh  (with emsdk activated)
set -euo pipefail
cd "$(dirname "$0")"; B="${BUILD:-build}"; mkdir -p "$B/patched"
# JUCE has no thread priorities for WebAssembly: add them in a patched copy
rm -rf "$B/patched/juce_core"; cp -r "$JUCE/modules/juce_core" "$B/patched/"
sed -i.bak 's/#if JUCE_LINUX || JUCE_BSD/#if JUCE_LINUX || JUCE_BSD || JUCE_WASM/' "$B/patched/juce_core/native/juce_ThreadPriorities_native.h"
F="-O3 -msimd128 -std=c++20 -include emscripten.h -I$B/patched -I$JUCE/modules -DJUCE_GLOBAL_MODULE_SETTINGS_INCLUDED=1 -DNDEBUG=1 -DJUCE_STANDALONE_APPLICATION=1 -DJUCE_USE_CURL=0 -DJUCE_MODULE_AVAILABLE_juce_core=1 -DJUCE_MODULE_AVAILABLE_juce_audio_basics=1 -DJUCE_MODULE_AVAILABLE_juce_audio_formats=1 -w"
for s in $B/patched/juce_core/juce_core.cpp $JUCE/modules/juce_audio_basics/juce_audio_basics.cpp $JUCE/modules/juce_audio_formats/juce_audio_formats.cpp $JUCE/modules/juce_audio_formats/juce_audio_formats_{ogg,vorbis}.c ../Source/Samples.cpp engine.cpp; do
    [ -f "$s" ] || continue
    case "$s" in *.c) CC="emcc ${F/-std=c++20/}" ;; *) CC="em++ $F" ;; esac
    $CC -c "$s" -o "$B/$(basename "${s%.*}").o" & done
wait
em++ "$B"/*.o -O3 -msimd128 --no-entry -sSTANDALONE_WASM -sALLOW_MEMORY_GROWTH=1 -sINITIAL_MEMORY=33554432 -o "$B/engine.wasm"
printf '// engine.cpp compiled to WebAssembly by build.sh\nconst ENGINE = "%s";\n' "$(base64 < "$B/engine.wasm" | tr -d '\n')" > engine.js
