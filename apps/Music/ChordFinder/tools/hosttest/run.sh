#!/bin/bash
# Builds the pages of ChordFinder for the Mac (with the sanitizers), runs the checks and writes the pictures in <dir>
# (default build_fabtouch/chordfinder)
cd "$(dirname "$0")/../../../../.."
OUT="${1:-build_fabtouch/chordfinder}"
M=apps/Music/ChordFinder
mkdir -p "$OUT/obj"
rm -f "$OUT"/obj/*.o "$OUT"/*.txt "$OUT"/*.p?m "$OUT"/hosttest
FLAGS="-std=c++20 -O2 -g -Wall -Wextra -Wno-unknown-pragmas -Wno-missing-field-initializers -fsanitize=address,undefined -fno-sanitize-recover=undefined
       -Icomponents/fabgl/src -I$M/main -Itools/fabtouch/hosttest"
for s in $M/tools/hosttest/main.cpp $M/main/pages.cpp $M/main/views.cpp $M/main/chordtext.cpp $M/main/song.cpp \
         components/fabgl/src/devdrivers/chordrecognizer.cpp $(ls components/fabgl/src/touch/*.cpp | grep -v ftdevice); do
  c++ $FLAGS -c "$s" -o "$OUT/obj/$(basename "$s" .cpp).o" &
done
wait
c++ $FLAGS "$OUT"/obj/*.o -o "$OUT/hosttest" || exit 1
cd "$OUT"
for b in fnk0104 fnk0115 vga; do ./hosttest $b > $b.txt 2>&1 & done
wait
cat *.txt
python3 -c "
import glob
from PIL import Image
for f in glob.glob('*.ppm'): Image.open(f).save(f[:-3] + 'png')"
[ "$(grep -l '^OK$' *.txt | wc -l)" -eq 3 ]
