#!/bin/bash
# Builds the user interface of the Synth and the synthesizer for the Mac (with the sanitizers), runs the checks and writes the
# pictures in <dir> (default build_fabtouch/synth)
cd "$(dirname "$0")/../../../../.."
OUT="${1:-build_fabtouch/synth}"
M=apps/Music/Synth
E=Extras/FabGLEmulator/hal/include
mkdir -p "$OUT/obj"
rm -f "${OUT:?}"/obj/*.o "${OUT:?}"/*.txt "${OUT:?}"/*.p?m "${OUT:?}"/hosttest
SAN="-O2 -g -fsanitize=address,undefined -fno-sanitize-recover=undefined"
FLAGS="-std=c++20 $SAN -Wall -Wextra -Wno-unknown-pragmas -Wno-missing-field-initializers -Wno-unused-parameter -DFABGL_EMULATED=1 -include $E/emu_compat.h
       -isystem $E -isystem components/fabgl/src -I$M/main -Itools/fabtouch/hosttest"
for s in $M/tools/hosttest/main.cpp $M/tools/hosttest/stubs.cpp $M/main/pages.cpp $M/main/views.cpp $M/main/player.cpp \
         components/fabgl/src/devdrivers/soundgen.cpp $(ls components/fabgl/src/touch/*.cpp | grep -v ftdevice); do
  c++ $FLAGS -c "$s" -o "$OUT/obj/$(basename "$s" .cpp).o" &
done
cc -c $M/tools/hosttest/stubs.c -o "$OUT/obj/stubs_c.o"
wait
c++ $SAN "$OUT"/obj/*.o -o "$OUT/hosttest" || exit 1
cd "$OUT"
for b in fnk0104 fnk0115 vga vgasmall; do ./hosttest $b > $b.txt 2>&1 & done
wait
cat *.txt
python3 -c "
import glob
from PIL import Image
for f in glob.glob('*.ppm'): Image.open(f).save(f[:-3] + 'png')"
[ "$(grep -l '^OK$' *.txt | wc -l)" -eq 4 ]
