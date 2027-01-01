#!/bin/sh
# Builds FabTouch for the Mac (with the sanitizers), runs the checks and writes the pictures in <dir> (default build_fabtouch)
set -e
cd "$(dirname "$0")/../../.."
OUT="${1:-build_fabtouch}"
mkdir -p "$OUT"
FLAGS="-std=c++20 -O2 -g -Wall -Wextra -Wno-unknown-pragmas -fsanitize=address,undefined -fno-sanitize-recover=undefined
       -Icomponents/fabgl/src -Iapps/LibraryFeatures/TouchUI/main"
# the sources at the same time
mkdir -p "$OUT/obj"
rm -f "$OUT"/obj/*.o
for s in tools/fabtouch/hosttest/main.cpp $(ls components/fabgl/src/touch/*.cpp | grep -v ftdevice); do
  c++ $FLAGS -c "$s" -o "$OUT/obj/$(basename "$s" .cpp).o" &
done
wait
c++ $FLAGS "$OUT"/obj/*.o -o "$OUT/hosttest"
cd "$OUT"
rm -f part_*.txt
./hosttest features > part_0.txt 2>&1 &
for b in fnk0104 vga fnk0115; do
  for p in pages random; do ./hosttest $b $p > part_$b.$p.txt 2>&1 & done
done
wait
cat part_*.txt
python3 -c "
import glob
from concurrent.futures import ThreadPoolExecutor
from PIL import Image
def convert(f): Image.open(f).save(f[:-3] + 'png')
with ThreadPoolExecutor() as e: list(e.map(convert, glob.glob('*.ppm')))"
[ "$(grep -l '^OK$' part_*.txt | wc -l)" -eq 7 ]
