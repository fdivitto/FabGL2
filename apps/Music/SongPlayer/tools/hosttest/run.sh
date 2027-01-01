#!/bin/bash
# Builds the user interface of SongPlayer and its engine for the Mac (with the sanitizers), runs the checks and writes the
# pictures in <dir> (default build_fabtouch/songplayer)
cd "$(dirname "$0")/../../../../.."
OUT="${1:-build_fabtouch/songplayer}"
M=apps/Music/SongPlayer
mkdir -p "${OUT:?}/obj"
rm -f "${OUT:?}"/obj/*.o "${OUT:?}"/*.txt "${OUT:?}"/*.p?m "${OUT:?}"/hosttest
FLAGS="-std=c++20 -O2 -g -Wall -Wextra -Wno-unknown-pragmas -Wno-missing-field-initializers -Wno-c23-extensions -fsanitize=address,undefined
       -fno-sanitize-recover=undefined -include $M/tools/hosttest/stubs/sd.h -I$M/tools/hosttest/stubs -Icomponents/fabgl/src
       -I$M/main -Itools/fabtouch/hosttest"
for s in $M/tools/hosttest/main.cpp $M/main/pages.cpp $M/main/views.cpp $M/main/engine.cpp $M/main/options.cpp $M/main/songs.cpp \
         components/fabgl/src/devdrivers/{songplayer,samplesynth,soundfont}.cpp $(ls components/fabgl/src/touch/*.cpp | grep -v ftdevice); do
  c++ $FLAGS -c "$s" -o "$OUT/obj/$(basename "$s" .cpp).o" &
done
wait
c++ $FLAGS "$OUT"/obj/*.o -o "$OUT/hosttest" || exit 1
cp $M/main/banks/gm_small.sf2 $M/main/songs/*.mid $M/main/songs/*.mod "$OUT"
cd "$OUT"
for b in fnk0104 fnk0115 vga; do ./hosttest $b > $b.txt 2>&1 & done
wait
cat *.txt
python3 -c "
import glob
from PIL import Image
for f in glob.glob('*.ppm'): Image.open(f).save(f[:-3] + 'png')"
[ "$(grep -l '^OK$' *.txt | wc -l)" -eq 3 ]
