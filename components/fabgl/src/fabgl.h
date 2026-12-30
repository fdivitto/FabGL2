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


/**
 * @file
 *
 * @brief Single include file of the FabGL library.
 *
 * Applications only need to include this file to access all FabGL classes and functions.
 */



/**
 * @page confVGA VGA output schema
 *
 * VGA output can be configured to display 8 or 64 colors.
 * Eight colors require 5 outputs (R, G, B, HSync and VSync), while sixty-four colors require 8 outputs (R0, R1, G0, G1, B0, B1, HSync and VSync).
 *
 * The following is an example of GPIO assignment and of a simple digital-to-analog converter circuit for 64 colors (2 bits per channel, 6 bits per pixel):
 *
 * \image html schema_VGA64.png width=500cm
 *
 * Using the GPIOs above, the VGA controller can be initialized as follows:
 *
 *     VGAController.begin(GPIO_NUM_22, GPIO_NUM_21, GPIO_NUM_19, GPIO_NUM_18, GPIO_NUM_5, GPIO_NUM_4, GPIO_NUM_23, GPIO_NUM_15);
 *
 * Note: do not use GPIO_NUM_2 (connected to the on-board LED on many boards) for VGA signals.
 *
 */



/**
 * @page confPS2 PS/2 ports schema
 *
 * Each PS/2 keyboard or mouse uses two GPIOs (clock and data). Each signal requires a 120 Ohm series resistor and a 2K Ohm pull-up resistor:
 *
 * \image html schema_PS2.png width=500cm
 *
 * Using the GPIOs above, a PS/2 mouse can be initialized as follows:
 *
 *     Mouse.begin(GPIO_NUM_26, GPIO_NUM_27);  // CLK, DAT
 *
 * When both a mouse and a keyboard are connected, initialization must be performed through the PS2Controller:
 *
 *     fabgl::PS2Controller PS2Controller;
 *     fabgl::Keyboard Keyboard;
 *     fabgl::Mouse Mouse;
 *
 *     // port 0 (keyboard) CLK and DAT, port 1 (mouse) CLK and DAT
 *     PS2Controller.begin(GPIO_NUM_33, GPIO_NUM_32, GPIO_NUM_26, GPIO_NUM_27);
 *     // initialize the keyboard on port 0 (GPIO33=CLK, GPIO32=DAT)
 *     Keyboard.begin(true, true, 0);
 *     // initialize the mouse on port 1 (GPIO26=CLK, GPIO27=DAT)
 *     Mouse.begin(1);
 *
 * When using the GPIOs above, mouse and keyboard can be configured more simply with a preset:
 *
 *     fabgl::PS2Controller PS2Controller;
 *     PS2Controller.begin(PS2Preset::KeyboardPort0_MousePort1);
 */



/**
 * @page confAudio Configuring the audio port
 *
 * Audio output uses GPIO 25 and requires a simple low-pass filter and a peak limiter. The following circuit is a working example, which can certainly be improved:
 *
 * \image html schema_audio.png width=500cm
 *
 */




/*!
    \defgroup Enumerations Enumerations
        Enumeration types
*/


#include "fabutils.h"
#include "boards.h"
#include "fabfonts.h"
#include "terminal.h"
#include "displaycontroller.h"
#if FABGL_HAS_VGA
#include "dispdrivers/vgacontroller.h"
#include "dispdrivers/vgatextcontroller.h"
#include "dispdrivers/vga2controller.h"
#include "dispdrivers/vga4controller.h"
#include "dispdrivers/vga8controller.h"
#include "dispdrivers/vga16controller.h"
#include "dispdrivers/vgadirectcontroller.h"
#include "dispdrivers/cvbs16controller.h"
#endif
#if FABGL_HAS_TFT
#include "dispdrivers/tft16controller.h"
#include "dispdrivers/tftcontroller.h"
#include "devdrivers/touchscreen.h"
#include "devdrivers/ft6336.h"
#include "devdrivers/gt911.h"
#endif
#include "dispdrivers/display16.h"
#include "dispdrivers/displaymodes.h"
#if FABGL_HAS_TFT
#include "dispdrivers/monoframeview.h"
#endif
#if FABGL_HAS_TFT && !FABGL_HAS_VGA
#include "dispdrivers/scanlineview.h"
#endif
#include "fabui.h"
#include "uitheme.h"
#include "uicodeeditor.h"
#include "uimenubar.h"
#include "inputbox.h"
#include "comdrivers/ps2controller.h"
#include "comdrivers/tsi2c.h"
#include "devdrivers/keyboard.h"
#include "devdrivers/mouse.h"
#include "devdrivers/gamecontroller.h"
#include "devdrivers/DS3231.h"
#include "comdrivers/serialport.h"   // implemented only when FABGL_HAS_SERIALPORT (ESP32, ESP32-S3)
#include "comdrivers/uartstream.h"
#include "comdrivers/blemidi.h"
#include "comdrivers/blehidhost.h"
#include "scene.h"
#include "collisiondetector.h"
#include "devdrivers/soundgen.h"
#include "devdrivers/drummachine.h"
#include "devdrivers/microphone.h"
#include "devdrivers/chordrecognizer.h"
#include "preferences.h"



using fabgl::Color;
#if FABGL_HAS_VGA
using fabgl::VGAScanStart;
#endif
using fabgl::GlyphOptions;
using fabgl::Scene;
using fabgl::Bitmap;
using fabgl::Sprite;
using fabgl::CollisionDetector;
using fabgl::Point;
using fabgl::Size;
using fabgl::Rect;
using fabgl::MouseDelta;
using fabgl::MouseStatus;
using fabgl::CursorName;
using fabgl::SoundGenerator;
using fabgl::SoundGenMethod;
using fabgl::SineWaveformGenerator;
using fabgl::SquareWaveformGenerator;
using fabgl::NoiseWaveformGenerator;
using fabgl::VICNoiseGenerator;
using fabgl::TriangleWaveformGenerator;
using fabgl::SawtoothWaveformGenerator;
using fabgl::ADSREnvelope;
using fabgl::ResonantLowPassFilter;
using fabgl::SynthWaveform;
using fabgl::SynthVoiceState;
using fabgl::SynthVoice;
using fabgl::PolySynth;
using fabgl::LFOWaveform;
using fabgl::SynthLFO;
using fabgl::ArpMode;
using fabgl::ArpDivision;
using fabgl::SynthArpeggiator;
using fabgl::SamplesGenerator;
using fabgl::DrumSample;
using fabgl::DrumSampleError;
using fabgl::DrumPattern;
using fabgl::DrumMachine;
using fabgl::WaveformGenerator;
using fabgl::SoundEffect;
using fabgl::SoundEffectWave;
using fabgl::SoundEffectSweep;
using fabgl::GameController;
using fabgl::GameControllerMode;
using fabgl::GameControllerKeys;
using fabgl::GameControllerJoystick;
using fabgl::GameControllerMouse;
using fabgl::TermType;
using fabgl::SupportedTerminals;
using fabgl::PS2Preset;
using fabgl::PS2DeviceType;
using fabgl::KbdMode;
using fabgl::VirtualKey;
using fabgl::VirtualKeyItem;
using fabgl::FileBrowser;
using fabgl::ModalWindowState;
using fabgl::Canvas;
using fabgl::PixelFormat;
using fabgl::RGB222;
using fabgl::RGBA2222;
using fabgl::RGB888;
using fabgl::RGBA8888;
using fabgl::FlowControl;
using fabgl::LineEditorSpecialChar;
using fabgl::LineEditor;
using fabgl::TerminalController;
using fabgl::LineEnds;
using fabgl::CharStyle;
using fabgl::TerminalTransition;
using fabgl::SupportedLayouts;
using fabgl::CoreUsage;
using fabgl::InputResult;
using fabgl::InputBox;
using fabgl::Preferences;
using fabgl::UARTStream;


