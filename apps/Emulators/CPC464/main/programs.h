// Programs included in the emulator (tape images). File made by tools/make_programs.py: do not edit
#pragma once

#include <stdint.h>

#include "programs/redplanet.h"
#include "programs/sorcerers.h"
#include "programs/redsea.h"
#include "programs/wrathmcpc.h"
#include "programs/diagnostics.h"
#include "programs/colours.h"
#include "programs/sombrero.h"
#include "programs/kaleidoscope.h"
#include "programs/mandelbrot.h"
#include "programs/tunnel.h"
#include "programs/sounds.h"
#include "programs/musicbox.h"
#include "programs/piano.h"
#include "programs/clock.h"
#include "programs/snake.h"
#include "programs/breakout.h"
#include "programs/landing.h"


namespace cpc {


struct IncludedProgram {
  char const *    title;
  char const *    author;
  char const *    description;
  char const *    keys;        // shown before running
  bool            joystick;    // to be played with the cursor keys used as joystick
  uint8_t const * tape;        // CDT
  int             size;
};


static const IncludedProgram IncludedPrograms[] = {
  { "Red Planet", "Salva Cantero", "arcade adventure in a space base",
    "O, P: move   Q: jump   A: action   SPACE: shoot", false, program_redplanet, 27199 },
  { "Sorcerers", "Salva Cantero", "duel of potions, for one or two players",
    "Player 1: W, A, S, D   Player 2: 5, 1, 2, 3   H: pause", false, program_sorcerers, 51478 },
  { "Red Sea", "Gameroid", "pirates, sea and cannonballs: a shooter",
    "O, P: move   Q, A: gun   SPACE: shoot", false, program_redsea, 27973 },
  { "The Wrath of the MCPC", "LambdaMikel", "light cycles against the computer",
    "Cursor keys: steer   SPACE: teleport", true, program_wrathmcpc, 34393 },
  { "Amstrad Diagnostics", "Noel Llopis", "tests of the RAM, ROM, keyboard and joystick",
    "", false, program_diagnostics, 16401 },
  { "Colours", "Fabrizio Di Vittorio", "the 27 colours of the CPC, sixteen at a time",
    "", false, program_colours, 1348 },
  { "Sombrero", "Fabrizio Di Vittorio", "a surface drawn with hidden lines (some minutes)",
    "", false, program_sombrero, 1090 },
  { "Kaleidoscope", "Fabrizio Di Vittorio", "coloured patterns with four axes of symmetry",
    "", false, program_kaleidoscope, 1348 },
  { "Mandelbrot", "Fabrizio Di Vittorio", "the fractal in 16 colours (it takes some minutes)",
    "", false, program_mandelbrot, 1348 },
  { "Tunnel", "Fabrizio Di Vittorio", "movement made only with the INK command",
    "", false, program_tunnel, 1090 },
  { "Sound Effects", "Fabrizio Di Vittorio", "volume and tone envelopes of the sound chip",
    "Keys 1 to 9: the effects", false, program_sounds, 1606 },
  { "Music Box", "Fabrizio Di Vittorio", "the Ode to Joy with three voices",
    "", false, program_musicbox, 1864 },
  { "Piano", "Fabrizio Di Vittorio", "play with the keyboard, two octaves",
    "White keys Z..M and Q..U, black keys above them", false, program_piano, 1864 },
  { "Clock", "Fabrizio Di Vittorio", "an analogue clock driven by the timer interrupts",
    "", false, program_clock, 1606 },
  { "Snake", "Fabrizio Di Vittorio", "eat the apples, don't bite yourself",
    "Cursor keys or joystick", false, program_snake, 2944 },
  { "Breakout", "Fabrizio Di Vittorio", "knock down the coloured wall",
    "Cursor keys or joystick, SPACE or fire to serve", false, program_breakout, 2944 },
  { "Moon Landing", "Fabrizio Di Vittorio", "land gently before the fuel ends",
    "Cursor keys or joystick: up = engine, left, right", false, program_landing, 2380 },
};

static constexpr int IncludedProgramsCount = sizeof(IncludedPrograms) / sizeof(IncludedProgram);


}   // namespace cpc
