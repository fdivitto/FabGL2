/*
  Created by Fabrizio Di Vittorio (fdivitto2013@gmail.com) - <http://www.fabgl.com>
  Copyright (c) 2019-2026 Fabrizio Di Vittorio.
  All rights reserved.


* Please contact fdivitto2013@gmail.com if you need a commercial license.


* This library and related software is available under GPL v3.

  FabGL is free software: you can redistribute it and/or modify
  it under the terms of the GNU General Public License as published by
  the Free Software Foundation, either version 3 of the License, or
  (at your option) any later version.

  FabGL is distributed in the hope that it will be useful,
  but WITHOUT ANY WARRANTY; without even the implied warranty of
  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
  GNU General Public License for more details.

  You should have received a copy of the GNU General Public License
  along with FabGL.  If not, see <http://www.gnu.org/licenses/>.
 */


#pragma once


// Factory patterns and factory song
//
// One string per instrument, one character per 1/16 step: '.' = no hit, '-' = soft, 'x' = normal, 'X' = accent.
// Swing (50 = straight .. 75) delays the even 1/16 notes. The shuffles are programmed in 1/8 notes at half tempo.


// instruments (rows of the grid, order of the factory kit)
enum Inst : int8_t {
  BD,     // bass drum
  SD,     // snare
  RIM,    // rimshot
  CLP,    // claps
  CH,     // closed hi-hat
  OH,     // open hi-hat
  CRS,    // crash
  RDE,    // ride
  TH,     // high tom
  TM,     // mid tom
  TL,     // low tom
  CGH,    // high conga
  CGL,    // low conga
  COW,    // cowbell
  TMB,    // tambourine
  CAB,    // cabasa
};


struct FactoryRow {
  int8_t       instrument;   // -1 = end of the rows
  char const * steps;
};


struct FactoryPattern {
  char const * name;
  uint16_t     tempo;
  uint8_t      swing;
  uint8_t      length;
  FactoryRow   rows[9];
};


static const FactoryPattern FactoryPatterns[] = {

  { "ROCK 1", 112, 50, 16, {
    { BD,  "X.......X.X....." },
    { SD,  "....X.......X..." },
    { CH,  "X.x.X.x.X.x.X.x." },
    { -1, nullptr } } },

  { "ROCK 2", 124, 50, 16, {
    { BD,  "X.....x.X.x....." },
    { SD,  "....X.......X..." },
    { CH,  "X.x.X.x.X.x.X..." },
    { OH,  "..............x." },
    { -1, nullptr } } },

  { "ROCK RIDE", 116, 50, 16, {
    { BD,  "X.......X.x....." },
    { SD,  "....X.......X..." },
    { RDE, "X.x.X.x.X.x.X.x." },
    { CH,  "....x.......x..." },
    { -1, nullptr } } },

  { "HARD ROCK", 140, 50, 16, {
    { BD,  "X.X.....X.X.x..." },
    { SD,  "....X.......X..." },
    { CRS, "X..............." },
    { RDE, "..x.x.x.x.x.x.x." },
    { -1, nullptr } } },

  { "ROCK FILL", 112, 50, 16, {
    { BD,  "X.......X......." },
    { SD,  "....X..........." },
    { CH,  "x.x.x.x........." },
    { TH,  "........X.x....." },
    { TM,  "............X.x." },
    { TL,  "..............xX" },
    { -1, nullptr } } },

  { "POP 1", 108, 50, 16, {
    { BD,  "X......xX......." },
    { SD,  "....X.......X..." },
    { CLP, "....x.......x..." },
    { CH,  "X-x-X-x-X-x-X-x-" },
    { -1, nullptr } } },

  { "POP 2", 96, 50, 16, {
    { BD,  "X..x..x.X......." },
    { SD,  "....X.......X..." },
    { CH,  "x.x.x.x.x.x.x.x." },
    { TMB, "....x.......x..." },
    { -1, nullptr } } },

  { "BALLAD", 72, 50, 16, {
    { BD,  "X.......x.x....." },
    { RIM, "....X.......X..." },
    { CH,  "x.x.x.x.x.x.x.x." },
    { CAB, "-x-x-x-x-x-x-x-x" },
    { -1, nullptr } } },

  { "DISCO 1", 120, 50, 16, {
    { BD,  "X...X...X...X..." },
    { SD,  "....X.......X..." },
    { CLP, "....x.......x..." },
    { CH,  "x...x...x...x..." },
    { OH,  "..x...x...x...x." },
    { -1, nullptr } } },

  { "DISCO 2", 124, 50, 16, {
    { BD,  "X...X...X...X..." },
    { SD,  "....X.......X..x" },
    { CH,  "xx..xx..xx..xx.." },
    { OH,  "..x...x...x...x." },
    { CGH, "..x..x....x..x.." },
    { CGL, "x......x........" },
    { TMB, "....x.......x..." },
    { -1, nullptr } } },

  { "FUNK 1", 100, 54, 16, {
    { BD,  "X..x..X...X..x.." },
    { SD,  "....X..-.x..X..-" },
    { CH,  "x-x-x-x-x-x-x-x-" },
    { -1, nullptr } } },

  { "FUNK 2", 96, 56, 16, {
    { BD,  "X.x...x..xX....." },
    { SD,  "....X..-.-..X.-." },
    { CH,  "x.x.x.x.x.x.x..." },
    { OH,  "..............x." },
    { -1, nullptr } } },

  { "FUNK 3", 102, 58, 16, {
    { BD,  "X.X...X...X..X.." },
    { SD,  "....X..-.-.-X..-" },
    { CH,  "xxxxxxxxxxxxxx.x" },
    { OH,  "..............x." },
    { -1, nullptr } } },

  { "NEW WAVE", 136, 50, 16, {
    { BD,  "X...X...X...X..." },
    { SD,  "....X.......X..." },
    { CH,  "X-x-X-x-X-x-X-x-" },
    { TL,  ".............x.x" },
    { -1, nullptr } } },

  { "SYNTH POP", 116, 50, 16, {
    { BD,  "X.....x...x....." },
    { SD,  "....X.......X..." },
    { CLP, "....X.......X..." },
    { CH,  "..x...x...x...x." },
    { TMB, "-.-.-.-.-.-.-.-." },
    { -1, nullptr } } },

  { "ELECTRO", 110, 50, 16, {
    { BD,  "X.....X...X..X.." },
    { SD,  "....X.......X..." },
    { CLP, "....x.......x..." },
    { CH,  "x-x-x-x-x-x-x-x-" },
    { COW, "..........x..x.." },
    { -1, nullptr } } },

  { "HIP HOP 1", 92, 58, 16, {
    { BD,  "X.......X.X....." },
    { SD,  "....X.......X..." },
    { CH,  "x.x.x.x.x.x.x.x." },
    { OH,  "..............x." },
    { -1, nullptr } } },

  { "HIP HOP 2", 86, 62, 16, {
    { BD,  "X..x......X.x..." },
    { SD,  "....X.......X..." },
    { CLP, "....x.......x..." },
    { CH,  "xxxxxxxxxxxxxxxx" },
    { RIM, ".......x......x." },
    { -1, nullptr } } },

  { "R&B", 94, 58, 16, {
    { BD,  "X..x..x.....x..." },
    { SD,  "....X.......X..." },
    { CH,  "xxx.xxx.xxx.xxx." },
    { OH,  "...x...x...x...x" },
    { RIM, "..........-....." },
    { -1, nullptr } } },

  { "SHUFFLE", 62, 66, 16, {
    { BD,  "X...X...X...X..." },
    { SD,  "..X...X...X...X." },
    { CH,  "XxXxXxXxXxXxXxXx" },
    { -1, nullptr } } },

  { "BLUES", 48, 66, 16, {
    { BD,  "X...x...X...x..." },
    { SD,  "..X...X...X...X." },
    { RDE, "X-x-X-x-X-x-X-x-" },
    { CH,  "..x...x...x...x." },
    { -1, nullptr } } },

  { "REGGAE", 76, 58, 16, {
    { BD,  "........X......." },
    { RIM, "........X......." },
    { CH,  "x.x.x.x.x.x.x.x." },
    { OH,  "......x.......x." },
    { -1, nullptr } } },

  { "BOSSA NOVA", 130, 50, 32, {
    { BD,  "X..xX..xX..xX..xX..xX..xX..xX..x" },
    { RIM, "X..X..X...X..X....X..X...X..X..." },
    { CAB, "x-x-x-x-x-x-x-x-x-x-x-x-x-x-x-x-" },
    { -1, nullptr } } },

  { "SAMBA", 100, 50, 16, {
    { BD,  "X..xX..xX..xX..x" },
    { RIM, "x.x..x.x.x..x.x." },
    { TMB, "xxXxxxXxxxXxxxXx" },
    { CGL, "......x.......x." },
    { -1, nullptr } } },

  { "SALSA", 100, 50, 16, {
    { BD,  "......x.......x." },
    { RIM, "X..X..X...X.X..." },
    { COW, "X...x...X...x..." },
    { CGH, "....X.......X..." },
    { CGL, "......x.......xx" },
    { CAB, "x-x-x-x-x-x-x-x-" },
    { -1, nullptr } } },

  { "CHA CHA", 116, 50, 16, {
    { BD,  "X.......X......." },
    { COW, "X...x...X...x..." },
    { RIM, "..x...x...x..x.." },
    { CGH, "....x.......x..." },
    { CGL, "..........x.x..." },
    { CAB, "x-x-x-x-x-x-x-x-" },
    { -1, nullptr } } },

  { "LATIN PERC", 104, 54, 16, {
    { CGH, "x..x..x.x..x..x." },
    { CGL, "..x.......x.x..." },
    { COW, "X...x...X...x..." },
    { TMB, "-x-x-x-x-x-x-x-x" },
    { CAB, "x...x...x...x..." },
    { BD,  "X.......X......." },
    { -1, nullptr } } },

  { "MOTOWN", 120, 50, 16, {
    { BD,  "X.......X.x....." },
    { SD,  "X...X...X...X..." },
    { TMB, "....X.......X..." },
    { CH,  "x.x.x.x.x.x.x.x." },
    { -1, nullptr } } },

  { "MARCH", 112, 50, 16, {
    { BD,  "X.......X......." },
    { SD,  "X.xxX.xxX.xxX.x." },
    { CRS, "X..............." },
    { -1, nullptr } } },

  { "DANCE", 124, 50, 16, {
    { BD,  "X...X...X...X..." },
    { CLP, "....X.......X..." },
    { CH,  "x..-x..-x..-x..-" },
    { OH,  "..X...X...X...X." },
    { TMB, "....x.......x..." },
    { -1, nullptr } } },

  { "TOM FILL", 112, 50, 16, {
    { BD,  "X..............." },
    { CRS, "X..............." },
    { TH,  "..XxXx.........." },
    { TM,  "......XxXx......" },
    { TL,  "..........XxXxXX" },
    { -1, nullptr } } },

  { "SNARE ROLL", 112, 50, 16, {
    { BD,  "X.......X...X.X." },
    { SD,  "-.-.x.x.xxxxXXXX" },
    { -1, nullptr } } },
};


static constexpr int FACTORY_PATTERNS = sizeof(FactoryPatterns) / sizeof(FactoryPatterns[0]);


// factory song: pattern indexes
static const uint8_t FactorySong[] = { 0, 0, 0, 4, 1, 1, 1, 30, 2, 2, 2, 31 };
