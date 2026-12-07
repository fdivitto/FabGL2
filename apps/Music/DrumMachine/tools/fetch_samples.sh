#!/bin/sh
# Downloads the Virtuosity Drums samples used by make_kit.py (recorded kits: ACOUSTIC, TR-909 cymbals, LM-1, LM-2, DMX)
# Source: https://github.com/sfzinstruments/virtuosity_drums (Versilian Studios, Karoryfer Samples), license CC0 1.0
# 31 files, about 12 MB.
#
# Usage: tools/fetch_samples.sh <directory>
#        python3 tools/make_kit.py --samples <directory>
set -e
DEST="${1:?usage: fetch_samples.sh <directory>}"
BASE=https://raw.githubusercontent.com/sfzinstruments/virtuosity_drums/master
mkdir -p "$DEST"
for f in LICENSE README.md \
  Samples/kickmic/kick/kickmic_kick_snon_vl3_rr1.flac \
  Samples/oh/kick/oh_kick_snon_vl3_rr1.flac \
  Samples/room/kick/room_kick_snon_vl3_rr1.flac \
  Samples/snaremic/snare/snaremic_snare_center_vl29.flac \
  Samples/oh/snare/oh_snare_center_vl29.flac \
  Samples/room/snare/room_snare_center_vl29.flac \
  Samples/snaremic/snare/snaremic_snare_crossstick_vl13.flac \
  Samples/oh/snare/oh_snare_crossstick_vl13.flac \
  Samples/room/snare/room_snare_crossstick_vl13.flac \
  Samples/snaremic/snare/snaremic_snare_rimshot_vl10.flac \
  Samples/oh/snare/oh_snare_rimshot_vl10.flac \
  Samples/room/snare/room_snare_rimshot_vl10.flac \
  Samples/oh/htom/oh_htom_center_vl13.flac \
  Samples/mid/htom/mid_htom_center_vl13.flac \
  Samples/oh/ltom/oh_ltom_center_vl13.flac \
  Samples/mid/ltom/mid_ltom_center_vl13.flac \
  Samples/oh/hh/oh_hh_closed_vl3_rr1.flac \
  Samples/mid/hh/mid_hh_closed_vl3_rr1.flac \
  Samples/oh/hh/oh_hh_open_vl3_rr1.flac \
  Samples/mid/hh/mid_hh_open_vl3_rr1.flac \
  Samples/oh/crash/oh_crash_crash_vl3_rr1.flac \
  Samples/mid/crash/mid_crash_crash_vl3_rr1.flac \
  Samples/oh/ride/oh_ride_ride_vl3_rr1.flac \
  Samples/mid/ride/mid_ride_ride_vl3_rr1.flac \
  Samples/perc/close/conga/Conga_22_HitN_101_127_rr1_Close.wav \
  Samples/perc/close/tumba/Tumba_24_HitN_101_127_rr1_Close.wav \
  Samples/perc/close/cowbell/Cowbell1_Normal_v3_rr1_Close.wav \
  Samples/perc/close/tambourine/Tamb1_Shake_rr10_Close.wav \
  Samples/perc/close/cabasa/Cabasa1_Rub_v2_rr1_Close.wav \
  Samples/perc/close/claves/Claves1_Hit_v3_rr1_Close.wav \
  Samples/perc/close/shaker/LShaker_Shake1D_rr1_Close.wav
do
  if [ ! -f "$DEST/$f" ]; then
    mkdir -p "$DEST/$(dirname "$f")"
    echo "$f"
    curl -sfL -o "$DEST/$f" "$BASE/$f"
  fi
done
echo "done: $DEST"
