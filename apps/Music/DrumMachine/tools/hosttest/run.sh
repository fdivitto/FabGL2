#!/bin/sh
# Host test of fabgl::DrumMachine / DrumSample / DrumPattern (macOS or Linux, clang++ or g++, python3).
# Compiles drummachine.cpp with minimal stubs of the sound generator, renders the factory patterns and checks
# timing, swing, song, pattern queue, quantized recording and the WAV loader.
# Writes rock1.wav and allpatterns.wav (8 bit, 22050 Hz) in the work directory, to listen to them.
#
# Usage: tools/hosttest/run.sh [work directory]   (default: a temporary directory)
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
EXAMPLE="$HERE/../.."
LIB="$EXAMPLE/../../../components/fabgl/src/devdrivers"
WORK="${1:-$(mktemp -d)}"
mkdir -p "$WORK/src"
# drummachine.cpp includes "drummachine.h" and "soundgen.h" from its own folder: copy it next to the stubs
cp "$HERE"/stub/*.h "$WORK/src/"
cp -r "$HERE/stub/freertos" "$WORK/src/"
cp "$LIB/drummachine.h" "$LIB/drummachine.cpp" "$WORK/src/"
cd "$WORK"
# FD-16 kit only (synthesized: the recorded kits need the samples, see tools/fetch_samples.sh)
python3 "$EXAMPLE/tools/make_kit.py" -o "$WORK/kit.h" --wav "$WORK/kitwav" --kits fd16 > /dev/null
python3 - <<'PY'
import wave, struct, math
with wave.open('test44s24.wav', 'wb') as w:      # 44.1 kHz stereo 24 bit, 0.5 s
  w.setnchannels(2); w.setsampwidth(3); w.setframerate(44100)
  fr = b''
  for i in range(22050):
    b = struct.pack('<i', int(0.3 * 8388607 * math.sin(2 * math.pi * 440 * i / 44100)))[:3]
    fr += b + b
  w.writeframes(fr)
with wave.open('test11.wav', 'wb') as w:         # 11025 Hz mono 8 bit, 0.5 s
  w.setnchannels(1); w.setsampwidth(1); w.setframerate(11025)
  w.writeframes(bytes(int(128 + 60 * math.sin(2 * math.pi * 300 * i / 11025)) for i in range(5512)))
PY
cp "$HERE/test.cpp" .
${CXX:-c++} -std=c++20 -O2 -Wall -Wextra -Wno-unused-parameter -DFABGL_EMULATED -Isrc -I. -I"$EXAMPLE/main" test.cpp src/drummachine.cpp -o drumtest
./drumtest
echo "output: $WORK"
