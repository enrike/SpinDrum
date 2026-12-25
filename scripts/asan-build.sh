#!/bin/bash
# ixi audio — build the tests with AddressSanitizer + UndefinedBehaviorSanitizer and run them (Linux, needs xvfb
# and openbox). From the guide (templates/scripts/asan-build.sh, written for GrainBox), with SpinDrum's targets.
# Usage: scripts/asan-build.sh [build dir]      (default: build-asan; a first build takes a while)
# Any ASan / UBSan report stops the test binary with an error, so "ALL OK" from every test is the goal.
#
# JUCE 9.0.6's LV2 *host* (used only by the host test, not by the plugin) reads an uninitialised bool
# (juce_LV2PluginFormat.cpp, ConfiguredEditorComponent::resizingSelf) when it opens an LV2 editor: the host test's
# copy of juce_audio_processors.cpp is compiled again without the bool check, the plugin keeps every check.
set -e
SRC=$(cd "$(dirname "$0")/.." && pwd)
BUILD=${1:-build-asan}
# The only C files are JUCE's bundled third-party libraries: libjpeg shifts negative values left (harmless), reached when a test
# reads or writes a JPG. They are built without UBSan's shift check; every C++ file keeps it.
F="-fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=undefined"
cmake -S "$SRC" -B "$BUILD" -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DCMAKE_INTERPROCEDURAL_OPTIMIZATION=OFF \
      -DCMAKE_CXX_FLAGS="$F -O1" -DCMAKE_C_FLAGS="$F -fno-sanitize=shift" -DCMAKE_EXE_LINKER_FLAGS="$F" -DCMAKE_SHARED_LINKER_FLAGS="$F" \
      -DCMAKE_MODULE_LINKER_FLAGS="$F" $CMAKE_ARGS
cmake --build "$BUILD" --target spindrum_engine_tests spindrum_plugin_tests spindrum_host_tests
cd "$BUILD"
HOST=spindrum_host_tests_artefacts/RelWithDebInfo/spindrum_host_tests
eval "$(ninja -t commands $HOST | grep -E '^/usr/bin/c\+\+ .*spindrum_host_tests.dir.*juce_audio_processors\.cpp\.o ' | head -1) -fno-sanitize=bool"
eval "$(ninja -t commands $HOST | tail -1)"
export UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1 ASAN_OPTIONS=detect_leaks=1
for r in 44100 48000 96000; do ./spindrum_engine_tests $r | tail -1; done
"$SRC"/scripts/run-gui-tests.sh ./spindrum_plugin_tests_artefacts/RelWithDebInfo/spindrum_plugin_tests | tail -1
"$SRC"/scripts/run-gui-tests.sh ./$HOST SpinDrum_artefacts/RelWithDebInfo/VST3/SpinDrum.vst3 \
    SpinDrum_artefacts/RelWithDebInfo/LV2/SpinDrum.lv2 | tail -1
