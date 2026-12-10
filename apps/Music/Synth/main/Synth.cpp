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


/*
 * FabGL Synth: a polyphonic synthesizer played with the PS/2 keyboard (or the mouse).
 *
 * Keyboard layout (like most music trackers):
 *
 *      W   E       T   Y   U       O   P       ]/+
 *    A   S   D   F   G   H   J   K   L   ;/ò  '/à
 *    C   D   E   F   G   A   B   C   D   E    F
 *
 *    Z / X          : octave down / up
 *    1 .. 5         : select waveform
 *    PGUP / PGDN    : previous / next preset
 *    F1             : arpeggiator on / off
 *    F2             : arpeggiator latch on / off
 *
 * It is also a Bluetooth LE MIDI device ("FabGL Synth", fabgl::BLEMIDI): a BLE-MIDI central (an iPad, a Mac, a
 * CME WIDI adapter connected to a MIDI keyboard...) plays it on any channel.
 *
 * The sound is produced by fabgl::PolySynth: each note is played by a voice (an oscillator followed by a
 * resonant low-pass filter, shaped by an ADSR envelope; a second ADSR envelope moves the filter cutoff; an LFO
 * modulates cutoff and amplitude). The arpeggiator plays the held notes one at a time (up, down, up-down, random or
 * as played, over 1-4 octaves), with a latch that keeps the last notes playing after the keys are released.
 * The interface uses the FabGL synth controls (uiKnob, uiToggleSwitch,
 * uiLevelBar, uiLedBar, uiStepper, uiTileSelector, uiGraph, uiPianoKeyboard), themed by a uiStyle and a custom
 * 16-color palette.
 *
 * 64 presets (presets.h: classic synthesizer sounds, arpeggiator settings included) can be edited and saved to the
 * NVS flash partition.
 */


#include <math.h>
#include <ctype.h>
#include <atomic>

#include "esp_log.h"
#include "esp_heap_caps.h"

#include "fabgl.h"
#include "fabui.h"

#include "presets.h"


using fabgl::uiStyle;
using fabgl::uiObject;
using fabgl::uiWindow;
using fabgl::uiEvent;


fabgl::Display16Controller DisplayController;   // VGA (ESP32) or 480x320 TFT (ESP32-S3)
fabgl::PS2Controller   PS2Controller;
SoundGenerator         soundGenerator;
PolySynth              synth;
fabgl::BLEMIDI         midi;


#if FABGL_HAS_VGA
// Bluetooth needs about 80 KB of internal RAM: in internal RAM the frame buffer has 400 lines (128 KB) instead of 480.
// The video mode stays 640x480 (square pixels), the screen is centered with black bands at the top and at the bottom.
// With PSRAM (sdkconfig.defaults.esp32) the frame buffer goes there and has all the 480 lines (taller piano).
static constexpr int SCREEN_W = 640;
static int           SCREEN_H = 400;
#else
// TFT 480x320: the panels are shown two at a time (pages selected in the header), the piano is always visible
static constexpr int SCREEN_W = 480;
static constexpr int SCREEN_H = 320;
#endif

// true when the panels are split into pages (small displays)
static constexpr bool PAGED = SCREEN_W < 640;



////////////////////////////////////////////////////////////////////////////////////////////////////
// Theme
//
// The display has 16 colors (VGA16Controller) and every palette slot is reprogrammed with a theme color.
// Canvas colors are RGB888 values that the driver maps to a palette slot through a table built from the
// default palette (setPaletteItem() doesn't rebuild it). So a theme color is selected with the default
// color of its slot: see ink().


enum class Ink {
  Background,   // slot 0 stays black: the mouse pointer uses it
  Panel,
  Edge,
  Fill,
  Shadow,
  Text,
  Dim,
  Amber,
  DimAmber,
  Cyan,
  Grid,
  Led,
  DimLed,
  Accent,
  KeyShade,
  White,        // slot 15 stays white: the mouse pointer uses it
};


static const RGB888 InkColors[16] = {
  RGB888(  0,   0,   0),   // Background
  RGB888(  0,   0,  85),   // Panel
  RGB888(  0,  85, 170),   // Edge
  RGB888(  0,   0, 170),   // Fill
  RGB888( 85,  85,  85),   // Shadow
  RGB888(170, 170, 255),   // Text
  RGB888( 85,  85, 170),   // Dim
  RGB888(255, 170,   0),   // Amber
  RGB888(170,  85,   0),   // DimAmber
  RGB888(  0, 255, 255),   // Cyan
  RGB888(  0,  85,  85),   // Grid
  RGB888(  0, 255,  85),   // Led
  RGB888(  0,  85,   0),   // DimLed
  RGB888(255,   0, 170),   // Accent
  RGB888(170, 170, 170),   // KeyShade
  RGB888(255, 255, 255),   // White
};


static RGB888 ink(Ink value)
{
  return RGB888((Color) value);
}


static void setupPalette()
{
  for (int i = 0; i < 16; ++i)
    DisplayController.setPaletteItem(i, InkColors[i]);
}


static fabgl::FontInfo const * const SmallFont  = &fabgl::FONT_std_12;
static fabgl::FontInfo const * const MediumFont = &fabgl::FONT_std_17;
static fabgl::FontInfo const * const BigFont    = &fabgl::FONT_std_24;
static fabgl::FontInfo const * const TinyFont   = &fabgl::FONT_6x8;


// style classes (last parameter of the control constructors)
enum StyleClass {
  STYLE_NONE,
  STYLE_KNOB,
  STYLE_SWITCH,
  STYLE_LEVELBAR,
  STYLE_LEDBAR,
  STYLE_STEPPER,
  STYLE_TILES,
  STYLE_GRAPH,
  STYLE_PIANO,
  STYLE_WAVE_NAME,      // label on a panel
  STYLE_PRESET,         // preset selector (stepper with the preset number and name)
  STYLE_BUTTON,
  STYLE_DIALOG,         // save dialog frame
  STYLE_DIALOG_LABEL,
  STYLE_EDIT,           // preset name edit box (the only focusable control)
  STYLE_ARP_VALUE,      // value of an arpeggiator level bar (tempo, gate)
};


struct SynthStyle : uiStyle {

  void setStyle(uiObject * object, uint32_t styleClassID)
  {
    // keyboard events go to the main frame (it plays the notes), except in the edit box of the save dialog
    ((uiWindow *) object)->windowProps().focusable = styleClassID == STYLE_EDIT;

    switch (styleClassID) {

      case STYLE_KNOB:
      {
        auto & s = ((uiKnob *) object)->knobStyle();
        s.backgroundColor     = ink(Ink::Panel);
        s.labelFont           = SmallFont;
        s.labelColor          = ink(Ink::Text);
        s.valueFont           = SmallFont;
        s.valueColor          = ink(Ink::Amber);
        s.activeValueColor    = ink(Ink::White);
        s.ringColor           = ink(Ink::Amber);
        s.ringBackgroundColor = ink(Ink::Shadow);
        s.bodyColor           = ink(Ink::Shadow);
        s.capColor            = ink(Ink::Background);
        s.pointerColor        = ink(Ink::White);
        break;
      }

      case STYLE_SWITCH:
      {
        auto & s = ((uiToggleSwitch *) object)->toggleSwitchStyle();
        s.backgroundColor = ink(Ink::Panel);
        s.onColor         = ink(Ink::Amber);
        s.offColor        = ink(Ink::Shadow);
        s.thumbColor      = ink(Ink::White);
        s.textFont        = SmallFont;
        s.onTextColor     = ink(Ink::Amber);
        s.offTextColor    = ink(Ink::Dim);
        break;
      }

      case STYLE_LEVELBAR:
      {
        auto & s = ((uiLevelBar *) object)->levelBarStyle();
        s.backgroundColor = ink(Ink::Panel);
        s.lowColor        = ink(Ink::Led);
        s.lowOffColor     = ink(Ink::DimLed);
        s.highColor       = ink(Ink::Amber);
        s.highOffColor    = ink(Ink::DimAmber);
        s.textFont        = MediumFont;
        s.textColor       = ink(Ink::Amber);
        break;
      }

      case STYLE_LEDBAR:
      {
        auto & s = ((uiLedBar *) object)->ledBarStyle();
        s.backgroundColor = ink(Ink::Background);
        s.ledColors[0]    = ink(Ink::DimLed);     // idle
        s.ledColors[1]    = ink(Ink::Led);        // playing
        s.ledColors[2]    = ink(Ink::DimAmber);   // releasing
        break;
      }

      case STYLE_STEPPER:
      case STYLE_PRESET:
      {
        auto & s = ((uiStepper *) object)->stepperStyle();
        s.backgroundColor                = ink(Ink::Panel);
        s.buttonBackgroundColor          = ink(Ink::Background);
        s.mouseDownButtonBackgroundColor = ink(Ink::Amber);
        s.buttonBorderColor              = ink(Ink::Edge);
        s.arrowColor                     = ink(Ink::Text);
        s.mouseDownArrowColor            = ink(Ink::Background);
        s.textFont                       = styleClassID == STYLE_PRESET ? MediumFont : BigFont;
        s.textColor                      = ink(Ink::Amber);
        break;
      }

      case STYLE_BUTTON:
      {
        auto button = (uiButton *) object;
        button->windowStyle().borderColor        = ink(Ink::Edge);
        button->windowStyle().activeBorderColor  = ink(Ink::Edge);
        button->windowStyle().focusedBorderColor = ink(Ink::Edge);
        button->windowStyle().borderSize         = 1;
        auto & s = button->buttonStyle();
        s.backgroundColor          = ink(Ink::Background);
        s.mouseOverBackgroundColor = ink(Ink::Panel);
        s.mouseDownBackgroundColor = ink(Ink::Amber);
        s.downBackgroundColor      = ink(Ink::Amber);
        s.textColor                = ink(Ink::Text);
        s.mouseOverTextColor       = ink(Ink::Amber);
        s.downTextColor            = ink(Ink::Background);
        s.textFont                 = SmallFont;
        break;
      }

      case STYLE_DIALOG:
      {
        auto frame = (uiFrame *) object;
        frame->windowStyle().borderColor        = ink(Ink::Amber);
        frame->windowStyle().activeBorderColor  = ink(Ink::Amber);
        frame->windowStyle().focusedBorderColor = ink(Ink::Amber);
        frame->windowStyle().borderSize         = 1;
        auto & s = frame->frameStyle();
        s.backgroundColor            = ink(Ink::Panel);
        s.titleBackgroundColor       = ink(Ink::Background);
        s.activeTitleBackgroundColor = ink(Ink::Background);
        s.titleColor                 = ink(Ink::Amber);
        s.activeTitleColor           = ink(Ink::Amber);
        s.titleFont                  = SmallFont;
        break;
      }

      case STYLE_DIALOG_LABEL:
      {
        auto & s = ((uiStaticLabel *) object)->labelStyle();
        s.backgroundColor = ink(Ink::Panel);
        s.textColor       = ink(Ink::Text);
        s.textFont        = SmallFont;
        break;
      }

      case STYLE_EDIT:
      {
        auto edit = (uiTextEdit *) object;
        edit->windowStyle().borderColor        = ink(Ink::Edge);
        edit->windowStyle().activeBorderColor  = ink(Ink::Edge);
        edit->windowStyle().focusedBorderColor = ink(Ink::Amber);
        edit->windowStyle().borderSize         = 1;
        auto & s = edit->textEditStyle();
        s.backgroundColor          = ink(Ink::Background);
        s.mouseOverBackgroundColor = ink(Ink::Background);
        s.focusedBackgroundColor   = ink(Ink::Background);
        s.textColor                = ink(Ink::Amber);
        s.textFont                 = MediumFont;
        break;
      }

      case STYLE_TILES:
      {
        auto & s = ((uiTileSelector *) object)->tileSelectorStyle();
        s.backgroundColor         = ink(Ink::Panel);
        s.tileBackgroundColor     = ink(Ink::Background);
        s.tileBorderColor         = ink(Ink::Edge);
        s.selectedTileBorderColor = ink(Ink::Amber);
        s.textFont                = SmallFont;
        s.textColor               = ink(Ink::Dim);
        s.selectedTextColor       = ink(Ink::Amber);
        break;
      }

      case STYLE_GRAPH:
      {
        auto graph = (uiGraph *) object;
        graph->windowStyle().borderColor = ink(Ink::Edge);
        auto & s = graph->graphStyle();
        s.backgroundColor = ink(Ink::Background);
        s.gridColor       = ink(Ink::Grid);
        s.lineColor       = ink(Ink::Cyan);
        s.fillColor       = ink(Ink::Fill);
        break;
      }

      case STYLE_PIANO:
      {
        auto & s = ((uiPianoKeyboard *) object)->pianoKeyboardStyle();
        s.backgroundColor      = ink(Ink::Background);
        s.topLineColor         = ink(Ink::DimAmber);
        s.whiteKeyColor        = ink(Ink::White);
        s.whiteKeyFrontColor   = ink(Ink::KeyShade);
        s.blackKeyColor        = ink(Ink::Background);
        s.blackKeyBevelColor   = ink(Ink::Shadow);
        s.pressedKeyColor      = ink(Ink::Amber);
        s.pressedKeyFrontColor = ink(Ink::DimAmber);
        s.textFont             = SmallFont;
        s.labelColor           = ink(Ink::Dim);
        s.blackLabelColor      = ink(Ink::KeyShade);
        s.noteNameColor        = ink(Ink::KeyShade);
        s.cNoteNameColor       = ink(Ink::Fill);
        s.pressedTextColor     = ink(Ink::Background);
        break;
      }

      case STYLE_ARP_VALUE:
      {
        auto & s = ((uiLabel *) object)->labelStyle();
        s.backgroundColor = ink(Ink::Panel);
        s.textFont        = SmallFont;
        s.textColor       = ink(Ink::Amber);
        s.textAlign       = uiHAlign::Right;
        break;
      }

      case STYLE_WAVE_NAME:
      {
        auto & s = ((uiLabel *) object)->labelStyle();
        s.backgroundColor = ink(Ink::Panel);
        s.textFont        = MediumFont;
        s.textColor       = ink(Ink::Amber);
        s.textAlign       = uiHAlign::Center;
        break;
      }

      default:
        break;
    }
  }

} synthStyle;



////////////////////////////////////////////////////////////////////////////////////////////////////
// Drawing helpers (main frame background, graph overlays)


// text drawn with Canvas::drawTextAligned()
using Align = fabgl::TextAlign;

// x is the left side, the center or the right side of the text, depending on "align"
static void drawText(Canvas * cv, fabgl::FontInfo const * font, Ink color, int x, int y, char const * text, Align align = Align::Left, bool bold = false)
{
  cv->setPenColor(ink(color));
  cv->drawTextAligned(font, x, y, text, align, bold);
}

static void fillRect(Canvas * cv, Ink color, Rect const & rect)
{
  cv->setBrushColor(ink(color));
  cv->fillRectangle(rect);
}

static void drawLine(Canvas * cv, Ink color, int x1, int y1, int x2, int y2)
{
  cv->setPenColor(ink(color));
  cv->drawLine(x1, y1, x2, y2);
}

// a panel with rounded corners, a title and an optional note on the right
static void drawPanel(Canvas * cv, Rect const & r, char const * title, char const * note = nullptr)
{
  fillRect(cv, Ink::Panel, r);
  cv->setPenColor(ink(Ink::Edge));
  cv->drawRectangle(r);
  cv->setPenColor(ink(Ink::Background));
  cv->setPixel(r.X1, r.Y1);
  cv->setPixel(r.X2, r.Y1);
  cv->setPixel(r.X1, r.Y2);
  cv->setPixel(r.X2, r.Y2);
  if (title) {
    fillRect(cv, Ink::Amber, Rect(r.X1 + 8, r.Y1 + 9, r.X1 + 11, r.Y1 + 12));
    drawText(cv, SmallFont, Ink::Text, r.X1 + 17, r.Y1 + 5, title, Align::Left, true);
  }
  if (note)
    drawText(cv, SmallFont, Ink::Dim, r.X2 - 8, r.Y1 + 5, note, Align::Right);
}



////////////////////////////////////////////////////////////////////////////////////////////////////
// PS/2 keyboard mapping


// virtual key -> keyboard index (semitones from the leftmost C), -1 = not a note key
static int keyToIndex(VirtualKey vk)
{
  using namespace fabgl;
  switch (vk) {
    case VK_a: case VK_A:                   return 0;   // C
    case VK_w: case VK_W:                   return 1;   // C#
    case VK_s: case VK_S:                   return 2;   // D
    case VK_e: case VK_E:                   return 3;   // D#
    case VK_d: case VK_D:                   return 4;   // E
    case VK_f: case VK_F:                   return 5;   // F
    case VK_t: case VK_T:                   return 6;   // F#
    case VK_g: case VK_G:                   return 7;   // G
    case VK_y: case VK_Y:                   return 8;   // G#
    case VK_h: case VK_H:                   return 9;   // A
    case VK_u: case VK_U:                   return 10;  // A#
    case VK_j: case VK_J:                   return 11;  // B
    case VK_k: case VK_K:                   return 12;  // C
    case VK_o: case VK_O:                   return 13;  // C#
    case VK_l: case VK_L:                   return 14;  // D
    case VK_p: case VK_P:                   return 15;  // D#
    case VK_SEMICOLON: case VK_COLON:       return 16;  // E  (US layout)
    case VK_GRAVE_o:                        return 16;  // E  (IT layout)
    case VK_QUOTE: case VK_QUOTEDBL:        return 17;  // F  (US layout)
    case VK_GRAVE_a:                        return 17;  // F  (IT layout)
    case VK_RIGHTBRACKET:                   return 18;  // F# (US layout)
    case VK_PLUS:                           return 18;  // F# (IT layout)
    default:                                return -1;
  }
}


static constexpr int PIANO_KEYS = 25;   // two octaves plus the final C

// labels drawn on the on-screen keys
static char const * KeyLabels[PIANO_KEYS] = {
  "A", "W", "S", "E", "D", "F", "T", "G", "Y", "H", "U", "J",
  "K", "O", "L", "P", ";", "'", "]",
  nullptr, nullptr, nullptr, nullptr, nullptr, nullptr,
};



////////////////////////////////////////////////////////////////////////////////////////////////////
// Main frame
//
//   +--------------------------------------------------------------+
//   | FabGL SYNTH  8-VOICE POLYPHONIC SYNTHESIZER    VOICES ######## |  header
//   | [OSCILLATOR/LFO  ] [ENVELOPE        ] [LOW-PASS FILTER     ] |  panels: graph + controls
//   | [PRESET  SAVE/RESET  |  OCTAVE  |  MASTER VOLUME            ] |  strip
//   | [ARP LATCH MODE OCT / TEMPO RATE GATE                       ] |  arpeggiator
//   | [ piano keyboard                                            ] |
//   +--------------------------------------------------------------+


class SynthFrame : public uiFrame {

public:

  SynthFrame(uiWindow * parent)
    : uiFrame(parent, "", Point(0, 0), parent->clientSize())
  {
    frameProps().resizeable        = false;
    frameProps().moveable          = false;
    frameProps().hasCloseButton    = false;
    frameProps().hasMaximizeButton = false;
    frameProps().hasMinimizeButton = false;
    frameStyle().backgroundColor   = ink(Ink::Background);
    windowStyle().borderSize       = 0;

    onPaint = [&]() { paintBackground(); };

    // voices activity
    int ledsW = synth.voicesCount() * (PAGED ? 12 : 16) - 4;
    m_voiceLeds = new uiLedBar(this, Point(SCREEN_W - 16 - ledsW, HEADER_LEDS_Y), Size(ledsW, 8), synth.voicesCount(), true, STYLE_LEDBAR);

    // MIDI connection, left of "VOICES" (no "VOICES" label on small displays)
    int voicesLabelX = PAGED ? m_voiceLeds->pos().X + 10 : m_voiceLeds->pos().X - 8 - boldTextExtent(SmallFont, "VOICES");
    m_midiLed = new uiLedBar(this, Point(voicesLabelX - 20 - 12, HEADER_LEDS_Y), Size(12, 8), 1, true, STYLE_LEDBAR);

    onTimer = [&](uiTimerHandle) {
      updateVoiceLeds();
      m_midiLed->setLed(0, midi.connected() ? 1 : 0);
      updatePresetModified();
      // the filter graph follows the cutoff and resonance knobs at most every timer tick: dragging a knob produces
      // many changes, each graph repaint is hundreds of primitives (the drawing would lag behind the knob)
      if (m_filterGraphPending)
        updateFilterGraph();
    };


#if !FABGL_HAS_VGA
    {
      // page selector in the header, then the windows of each page
      m_pageTiles = new uiTileSelector(this, Point(PAGE_TILES_X, 4), Size(PAGE_TILES_W, 18), true, STYLE_TILES);
      m_pageTiles->tileSelectorStyle().backgroundColor = ink(Ink::Background);
      // empty items, names painted in the tiles (item texts would be shown as a caption below the tiles)
      for (int i = 0; i < PAGES; ++i)
        m_pageTiles->items().append("");
      m_pageTiles->onPaintTile = [&](int index, Rect const & r, bool selected) {
        drawText(m_pageTiles->canvas(), SmallFont, selected ? Ink::Amber : Ink::Dim, (r.X1 + r.X2) / 2, r.Y1 + (r.height() - SmallFont->height) / 2, PageNames[index], Align::Center, true);
      };
      m_pages = new uiPageSet(this);
      m_pages->beginPage();
      createOscillatorPanel(panelRect(0));
      createEnvelopePanel(panelRect(1));
      m_pages->endPage();
      m_pages->beginPage();
      createFilterPanel(panelRect(2));
      createStrip(stripRect());
      m_pages->endPage();
      m_pages->beginPage();
      createArpeggiator(arpRect());
      m_pages->endPage();
      m_pages->setSelector(m_pageTiles);
      // page 0: OSC or LFO controls
      m_pages->onPageChange = [&](int page) { if (page == 0) selectOscillatorPage(m_oscSelector->selectedItem()); };
    }
#else
    createOscillatorPanel(panelRect(0));
    createEnvelopePanel(panelRect(1));
    createFilterPanel(panelRect(2));
    createStrip(stripRect());
    createArpeggiator(arpRect());
#endif

    // on screen keyboard
    m_piano = new uiPianoKeyboard(this, Point(12, PIANO_Y), Size(SCREEN_W - 24, SCREEN_H - (PAGED ? 4 : 8) - PIANO_Y), PIANO_KEYS, true, STYLE_PIANO);
    m_piano->setKeyLabels(KeyLabels);
#if !FABGL_HAS_VGA
    m_pages->showPage(0);
#endif
    // MIDI notes are played by processMIDI(): the keys it presses only show them. A key released by the piano
    // itself (octave change) doesn't stop a note still held on the MIDI keyboard
    m_piano->onNoteOn  = [&](int note) { if (!m_midiInput) synth.noteOn(note); };
    m_piano->onNoteOff = [&](int note) { if (!m_midiInput && !m_midiNotes[note]) synth.noteOff(note); };
    updateOctave();

    // PS/2 keyboard
    onKeyDown = [&](uiKeyEventInfo const & key) {
      int index = keyToIndex(key.VK);
      if (index >= 0) {
        m_piano->press(index, uiPianoKeyboard::KeyboardSource);
        return;
      }
      switch (key.VK) {
        case fabgl::VK_z: case fabgl::VK_Z:
          changeOctave(-1);
          break;
        case fabgl::VK_x: case fabgl::VK_X:
          changeOctave(+1);
          break;
        case fabgl::VK_1: case fabgl::VK_2: case fabgl::VK_3: case fabgl::VK_4: case fabgl::VK_5:
          selectWaveform(key.VK - fabgl::VK_1);
          break;
        case fabgl::VK_PAGEUP:
          selectPreset(m_presetIndex - 1);
          break;
        case fabgl::VK_PAGEDOWN:
          selectPreset(m_presetIndex + 1);
          break;
        case fabgl::VK_F1:
          enableArpeggiator(!synth.arpeggiator().enabled());
          break;
        case fabgl::VK_F2:
          setArpLatch(!synth.arpeggiator().latch());
          break;
        default:
          break;
      }
    };

    onKeyUp = [&](uiKeyEventInfo const & key) {
      int index = keyToIndex(key.VK);
      if (index >= 0)
        m_piano->release(index, uiPianoKeyboard::KeyboardSource);
    };
  }

  // UIEVT_USER code posted when BLE-MIDI messages are waiting (see SynthApp::init())
  static constexpr uint32_t EVENT_MIDI = 1;

  // set by the Bluetooth task when it posts EVENT_MIDI, cleared before the messages are read
  static std::atomic<bool> midiEventPending;

  // UIEVT_USER code posted by the touch task for the fingers that play the piano (see SynthApp::init()).
  // data = packTouch(): bit 31 = finger up, bit 30 = finger slot, bits 12..23 = X, bits 0..11 = Y (screen)
  static constexpr uint32_t EVENT_TOUCH = 2;

  static uint32_t packTouch(bool up, int finger, int x, int y)
  {
    return (up ? 0x80000000 : 0) | (finger ? 0x40000000 : 0) | ((x & 0xfff) << 12) | (y & 0xfff);
  }

  void processEvent(uiEvent * event)
  {
    if (event->id == fabgl::UIEVT_USER && event->params.user.code == EVENT_MIDI)
      processMIDI();
    else if (event->id == fabgl::UIEVT_USER && event->params.user.code == EVENT_TOUCH)
      processTouch(event->params.user.data);
    else
      uiFrame::processEvent(event);
  }

  // screen rectangle of the on screen keyboard: fingers that touch it play notes (multitouch)
  fabgl::Rect pianoScreenRect() { return m_piano->rect(fabgl::uiOrigin::Screen); }

private:

  //// MIDI input ////

  // key press source of the notes received from MIDI (the piano uses bit 0 for the mouse, bit 1 for the keyboard)
  static constexpr uint8_t MIDISource = 4;

  // Plays the received messages (any channel): note on/off, all notes off (controllers 120 and 123). Runs in the
  // application task like the PS/2 keyboard and the mouse, so the synth is driven by one task only
  void processMIDI()
  {
    midiEventPending = false;
    fabgl::MIDIMessage msg;
    while (midi.getMessage(&msg)) {
      switch (msg.status & 0xF0) {
        case 0x90:
          if (msg.data2) {
            midiNoteOn(msg.data1);
            break;
          }
          [[fallthrough]];   // velocity 0 = note off
        case 0x80:
          midiNoteOff(msg.data1);
          break;
        case 0xB0:
          if (msg.data1 == 120 || msg.data1 == 123)
            for (int note = 0; note < 128; ++note)
              midiNoteOff(note);
          break;
        default:
          break;
      }
    }
  }

  //// touch screen ////

  // a finger that touched the piano: presses the key under it, slides to other keys, releases it when lifted
  void processTouch(uint32_t data)
  {
    int finger = (data >> 30) & 1;
    if (data & 0x80000000)
      m_piano->touchRelease(finger);
    else
      m_piano->touchPress(finger, (data >> 12) & 0xfff, data & 0xfff);
  }

  void midiNoteOn(int note)
  {
    if (note > 127 || m_midiNotes[note])
      return;
    m_midiNotes[note] = true;
    synth.noteOn(note);
    // shows the note when it is on the piano
    m_midiInput = true;
    m_piano->press(note - m_piano->baseNote(), MIDISource);
    m_midiInput = false;
  }

  void midiNoteOff(int note)
  {
    if (note > 127 || !m_midiNotes[note])
      return;
    m_midiNotes[note] = false;
    synth.noteOff(note);
    m_midiInput = true;
    m_piano->release(note - m_piano->baseNote(), MIDISource);
    m_midiInput = false;
  }


#if FABGL_HAS_VGA
  // layout (640x400): header, panels, strip, arpeggiator, piano
  static constexpr int HEADER_LINE_Y = 36;                        // line below the logo
  static constexpr int HEADER_LEDS_Y = 15;
  static constexpr int PANEL_Y = 42;
  static constexpr int PANEL_W = 204;
  static constexpr int PANEL_H = 166;
  static constexpr int GRAPH_H = 52;
  static constexpr int PanelCols[3] = { 8, 218, 428 };
  static constexpr int StripCols[3] = { 18, 350, 504 };
  static constexpr int STRIP_Y = PANEL_Y + PANEL_H + 5;
  static constexpr int STRIP_H = 48;
  static constexpr int STRIP_CTRL_H = 26;
  static constexpr int ARP_Y   = STRIP_Y + STRIP_H + 5;
  static constexpr int ARP_H   = 58;
  static constexpr int PIANO_Y = ARP_Y + ARP_H + 6;
  static constexpr int ARP_CTRL_H  = 20;
  static constexpr int ARP_ROW_GAP = 6;

  static Rect panelRect(int index)          { return Rect(PanelCols[index], PANEL_Y, PanelCols[index] + PANEL_W - 1, PANEL_Y + PANEL_H - 1); }
  static Rect stripRect()                   { return Rect(8, STRIP_Y, 631, STRIP_Y + STRIP_H - 1); }
  static Rect arpRect()                     { return Rect(8, ARP_Y, 631, ARP_Y + ARP_H - 1); }
  static int  arpFirstRowY()                { return ARP_Y + 6; }
#else
  // layout (480x320): header with the page selector, one page (two panels or the arpeggiator), piano.
  //   page 0: oscillator/LFO + envelope, page 1: filter + presets/octave/volume, page 2: arpeggiator
  static constexpr int HEADER_LINE_Y = 26;
  static constexpr int HEADER_LEDS_Y = 9;
  static constexpr int PANEL_Y = 32;
  static constexpr int PANEL_W = 228;
  static constexpr int PANEL_H = 166;
  static constexpr int GRAPH_H = 52;
  static constexpr int PanelCols[3] = { 8, 244, 8 };
  static constexpr int STRIP_CTRL_H = 26;
  static constexpr int PIANO_Y = PANEL_Y + PANEL_H + 6;
  static constexpr int ARP_CTRL_H  = 24;
  static constexpr int ARP_ROW_GAP = 10;
  static constexpr int PAGE_TILES_X = 130;
  static constexpr int PAGE_TILES_W = 186;
  static constexpr int PAGES = 3;
  static constexpr char const * PageNames[PAGES] = { "OSC/ENV", "FILTER", "ARP" };

  static Rect panelRect(int index)          { return Rect(PanelCols[index], PANEL_Y, PanelCols[index] + PANEL_W - 1, PANEL_Y + PANEL_H - 1); }
  static Rect stripRect()                   { return Rect(244, PANEL_Y, 244 + PANEL_W - 1, PANEL_Y + PANEL_H - 1); }   // presets panel
  static Rect arpRect()                     { return Rect(8, PANEL_Y, SCREEN_W - 9, PANEL_Y + PANEL_H - 1); }
  static int  arpFirstRowY()                { return PANEL_Y + 26; }
#endif
  static int  controlsY()                   { return PANEL_Y + 24 + GRAPH_H + 6; }

  // width of a text drawn by drawText() in bold
  int boldTextExtent(fabgl::FontInfo const * font, char const * text) { return canvas()->textExtent(font, text, true); }

  uiGraph * addGraph(Rect const & panel)
  {
    return new uiGraph(this, Point(panel.X1 + 8, panel.Y1 + 24), Size(PANEL_W - 16, GRAPH_H), true, STYLE_GRAPH);
  }

  // a knob in the controls area of a panel. "apply" is called when the value changes
  template <typename Apply>
  uiKnob * addKnob(int x, int width, char const * label, int min, int max, int value, Apply apply)
  {
    auto knob = new uiKnob(this, label, Point(x, controlsY()), Size(width, 76), true, STYLE_KNOB);
    knob->onChange = [=]() { apply(knob); };
    knob->setup(min, max, value);
    return knob;
  }


  //// oscillator ////

  void createOscillatorPanel(Rect const & panel)
  {
    m_waveGraph = addGraph(panel);
    m_waveGraph->setRange(-127, 127);

    m_waveTiles = new uiTileSelector(this, Point(panel.X1 + 8, controlsY()), Size(PANEL_W - 16, 46), true, STYLE_TILES);
    for (int i = 0; i < 5; ++i)
      m_waveTiles->items().appendFmt("%d", i + 1);
    m_waveTiles->onPaintTile = [&](int index, Rect const & r, bool selected) { paintWaveIcon(index, r, selected); };
    m_waveTiles->onChange    = [&]() { selectWaveform(m_waveTiles->selectedItem()); };

    m_waveName = new uiLabel(this, "", Point(panel.X1 + 8, controlsY() + 50), Size(PANEL_W - 16, 22), true, STYLE_WAVE_NAME);

    selectWaveform((int) synth.waveform());

    createLFOPage(panel);

    // the panel shows the oscillator (OSC) or the LFO
    m_oscSelector = new uiTileSelector(this, Point(panel.X2 - 8 - 92, panel.Y1 + 4), Size(92, 16), true, STYLE_TILES);
    m_oscSelector->items().append("");
    m_oscSelector->items().append("");
    m_oscSelector->onPaintTile = [&](int index, Rect const & r, bool selected) {
      drawText(m_oscSelector->canvas(), SmallFont, selected ? Ink::Amber : Ink::Dim, (r.X1 + r.X2) / 2, r.Y1 + 2, index ? "LFO" : "OSC", Align::Center, true);
    };
    m_oscSelector->onChange = [&]() { selectOscillatorPage(m_oscSelector->selectedItem()); };
    selectOscillatorPage(0);
  }

  // 0 = oscillator, 1 = LFO
  void selectOscillatorPage(int index)
  {
    bool lfo = index == 1;
    m_oscSelector->selectItem(index);
    uiWindow * oscPage[] = { m_waveGraph, m_waveTiles, m_waveName };
    uiWindow * lfoPage[] = { m_lfoTiles, m_lfoGraph, m_lfoKnobs[0], m_lfoKnobs[1], m_lfoKnobs[2] };
    for (auto w : oscPage)
      app()->showWindow(w, !lfo);
    for (auto w : lfoPage)
      app()->showWindow(w, lfo);
  }


  //// LFO (second page of the oscillator panel) ////

  void createLFOPage(Rect const & panel)
  {
    static constexpr int TILES_H = 20;

    // LFO waveform tiles and shape, in the graph area
    m_lfoTiles = new uiTileSelector(this, Point(panel.X1 + 8, panel.Y1 + 24), Size(PANEL_W - 16, TILES_H), true, STYLE_TILES);
    for (int i = 0; i < 5; ++i)
      m_lfoTiles->items().append("");
    m_lfoTiles->onPaintTile = [&](int index, Rect const & r, bool selected) { paintLFOIcon(index, r, selected); };
    m_lfoTiles->onChange    = [&]() { selectLFOWaveform(m_lfoTiles->selectedItem()); };

    m_lfoGraph = new uiGraph(this, Point(panel.X1 + 8, panel.Y1 + 24 + TILES_H + 4), Size(PANEL_W - 16, GRAPH_H - TILES_H - 4), true, STYLE_GRAPH);
    m_lfoGraph->setRange(-127, 127);
    m_lfoGraph->onPaint = [&](Rect const & plot) {
      drawText(m_lfoGraph->canvas(), TinyFont, Ink::Dim, plot.X2 - 2, plot.Y1 + 2, SynthLFO::waveformName(synth.lfo().waveform()), Align::Right);
    };

    // rate (logarithmic scale), cutoff and amplitude modulation depths
    int kw = (PANEL_W - 16) / 3, kx = panel.X1 + 8;
    m_lfoKnobs[0] = addKnob(kx, kw, "RATE", 0, 100, 60, [&](uiKnob * k) {
      synth.lfo().setRate(SynthLFO::rateFromPosition(k->position()));
      int r10 = (int) lroundf(synth.lfo().rate() * 10);
      k->setValueTextFmt("%d.%d Hz", r10 / 10, r10 % 10);
    });
    m_lfoKnobs[1] = addKnob(kx + kw, kw, "CUTOFF", 0, 100, 0, [&](uiKnob * k) {
      synth.lfo().setCutoffDepth(k->position());
      k->setValueTextFmt("%d %%", k->position());
    });
    m_lfoKnobs[2] = addKnob(kx + kw * 2, kw, "AMP", 0, 100, 0, [&](uiKnob * k) {
      synth.lfo().setAmpDepth(k->position());
      k->setValueTextFmt("%d %%", k->position());
    });

    selectLFOWaveform((int) synth.lfo().waveform());
  }

  void paintLFOIcon(int index, Rect const & r, bool selected)
  {
    auto cv  = m_lfoTiles->canvas();
    int  x1  = r.X1 + 5, x2 = r.X2 - 5, cy = (r.Y1 + r.Y2) / 2, amp = 7;
    int  px  = x1, py = cy - SynthLFO::waveformShape((LFOWaveform) index, 0) * amp / 127;
    cv->setPenColor(ink(selected ? Ink::Amber : Ink::Text));
    for (int x = x1 + 1; x <= x2; ++x) {
      int y = cy - SynthLFO::waveformShape((LFOWaveform) index, (x - x1) * 255 / (x2 - x1)) * amp / 127;
      cv->drawLine(px, py, x, y);
      px = x;
      py = y;
    }
  }

  void selectLFOWaveform(int index)
  {
    if (index < 0 || index > (int) LFOWaveform::Random)
      return;
    if (index == (int) synth.lfo().waveform() && index == m_lfoTiles->selectedItem())
      return;   // nothing changes: no repaint
    auto waveform = (LFOWaveform) index;
    synth.lfo().setWaveform(waveform);
    m_lfoTiles->selectItem(index);
    // two cycles
    int count = m_lfoGraph->plotRect().width();
    int16_t values[count];
    for (int i = 0; i < count; ++i)
      values[i] = SynthLFO::waveformShape(waveform, i * 512 / count);
    m_lfoGraph->setValues(values, count);
  }

  // one cycle of the waveform inside a tile
  void paintWaveIcon(int index, Rect const & r, bool selected)
  {
    auto cv  = m_waveTiles->canvas();
    int  x1  = r.X1 + 5, x2 = r.X2 - 5, cy = (r.Y1 + r.Y2) / 2, amp = 7;
    int  px  = x1, py = cy - SynthVoice::waveformShape((SynthWaveform) index, 0) * amp / 127;
    cv->setPenColor(ink(selected ? Ink::Amber : Ink::Text));
    for (int x = x1 + 1; x <= x2; ++x) {
      int y = cy - SynthVoice::waveformShape((SynthWaveform) index, (x - x1) * 255 / (x2 - x1)) * amp / 127;
      cv->drawLine(px, py, x, y);
      px = x;
      py = y;
    }
  }

  void selectWaveform(int index)
  {
    if (index < 0 || index > (int) SynthWaveform::Sawtooth)
      return;
    if (index == (int) synth.waveform() && index == m_waveTiles->selectedItem())
      return;   // nothing changes: no repaint
    auto waveform = (SynthWaveform) index;
    synth.setWaveform(waveform);
    m_waveTiles->selectItem(index);
    m_waveName->setText(SynthVoice::waveformName(waveform));
    // two cycles
    int count = m_waveGraph->plotRect().width();
    int16_t values[count];
    for (int i = 0; i < count; ++i)
      values[i] = SynthVoice::waveformShape(waveform, i * 512 / count);
    m_waveGraph->setValues(values, count);
  }


  //// envelope ////

  void createEnvelopePanel(Rect const & panel)
  {
    m_envGraph = addGraph(panel);
    m_envGraph->setRange(0, 100);
    m_envGraph->graphProps().fillArea   = true;
    m_envGraph->graphProps().hGridLines = 0;
    m_envGraph->graphProps().vGridLines = 0;
    m_envGraph->onPaintBackground = [&](Rect const & plot) { paintEnvelopeBackground(plot); };
    m_envGraph->onPaint           = [&](Rect const & plot) { paintEnvelopeOverlay(plot); };

    // the knobs edit the selected envelope: amplitude (AMP) or filter cutoff (FILTER)
    m_envSelector = new uiTileSelector(this, Point(panel.X2 - 8 - 92, panel.Y1 + 4), Size(92, 16), true, STYLE_TILES);
    m_envSelector->items().append("");
    m_envSelector->items().append("");
    m_envSelector->onPaintTile = [&](int index, Rect const & r, bool selected) {
      drawText(m_envSelector->canvas(), SmallFont, selected ? Ink::Amber : Ink::Dim, (r.X1 + r.X2) / 2, r.Y1 + 2, index ? "FILTER" : "AMP", Align::Center, true);
    };
    m_envSelector->onChange = [&]() { selectEnvelope(m_envSelector->selectedItem()); };

    int kw = (PANEL_W - 16) / 4, kx = panel.X1 + 8;
    m_envKnobs[0] = addKnob(kx + kw * 0, kw, "ATTACK",  0, 1000,  10, [&](uiKnob * k) { currentEnvelope().setAttack(k->position());  k->setValueTextFmt("%d ms", k->position()); updateEnvelopeGraph(); });
    m_envKnobs[1] = addKnob(kx + kw * 1, kw, "DECAY",   0, 1000, 200, [&](uiKnob * k) { currentEnvelope().setDecay(k->position());   k->setValueTextFmt("%d ms", k->position()); updateEnvelopeGraph(); });
    m_envKnobs[2] = addKnob(kx + kw * 2, kw, "SUSTAIN", 0, 100,   70, [&](uiKnob * k) { currentEnvelope().setSustain(k->position()); k->setValueTextFmt("%d %%", k->position()); updateEnvelopeGraph(); });
    m_envKnobs[3] = addKnob(kx + kw * 3, kw, "RELEASE", 0, 2000, 300, [&](uiKnob * k) { currentEnvelope().setRelease(k->position()); k->setValueTextFmt("%d ms", k->position()); updateEnvelopeGraph(); });

    selectEnvelope(0);
  }

  ADSREnvelope & currentEnvelope() { return m_editFilterEnvelope ? synth.filterEnvelope() : synth.envelope(); }

  // 0 = amplitude envelope, 1 = filter envelope
  void selectEnvelope(int index)
  {
    m_editFilterEnvelope = index == 1;
    m_envSelector->selectItem(index);
    auto & env = currentEnvelope();
    int values[4] = { env.attack(), env.decay(), env.sustain(), env.release() };
    for (int i = 0; i < 4; ++i) {
      m_envKnobs[i]->setPosition(values[i]);
      m_envKnobs[i]->onChange();     // value text, also when the position doesn't change
    }
    updateEnvelopeGraph();
  }

  // envelope shape on a fixed time scale: the shape changes as the times change
  void updateEnvelopeGraph()
  {
    if (m_batchUpdate) {
      m_envGraphDirty = true;
      return;
    }
    static constexpr int SUSTAIN_W = 30;     // width of the sustain segment
    static constexpr int MAX_MS    = 4000;   // max attack + decay + release

    auto & env = currentEnvelope();
    int w      = m_envGraph->plotRect().width();
    int avail  = w - 1 - SUSTAIN_W;
    int a      = env.attack()  * avail / MAX_MS;
    int d      = env.decay()   * avail / MAX_MS;
    int r      = env.release() * avail / MAX_MS;

    // vertices: x (0..w-1) and level (0..100)
    m_envX[0] = 0;          m_envY[0] = 0;
    m_envX[1] = a;          m_envY[1] = 100;
    m_envX[2] = a + d;      m_envY[2] = env.sustain();
    m_envX[3] = w - 1 - r;  m_envY[3] = env.sustain();
    m_envX[4] = w - 1;      m_envY[4] = 0;

    int16_t values[w];
    for (int x = 0, seg = 0; x < w; ++x) {
      while (seg < 3 && x > m_envX[seg + 1])
        ++seg;
      int x1 = m_envX[seg], x2 = m_envX[seg + 1];
      values[x] = x2 > x1 ? m_envY[seg] + (m_envY[seg + 1] - m_envY[seg]) * (x - x1) / (x2 - x1) : m_envY[seg + 1];
    }
    m_envGraph->setValues(values, w);
  }

  void paintEnvelopeBackground(Rect const & plot)
  {
    auto cv = m_envGraph->canvas();
    for (int i = 1; i < 4; ++i)
      drawLine(cv, Ink::Grid, plot.X1 + m_envX[i], plot.Y1, plot.X1 + m_envX[i], plot.Y2);
  }

  void paintEnvelopeOverlay(Rect const & plot)
  {
    static char const * names[4] = { "A", "D", "S", "R" };
    auto cv = m_envGraph->canvas();
    for (int i = 1; i < 4; ++i) {
      int x = plot.X1 + m_envX[i], y = m_envGraph->valueToY(m_envY[i]);
      fillRect(cv, Ink::Amber, Rect(x - 1, y - 1, x + 1, y + 1));
    }
    for (int i = 0; i < 4; ++i)
      if (m_envX[i + 1] - m_envX[i] >= 8)
        drawText(cv, TinyFont, Ink::Dim, plot.X1 + (m_envX[i] + m_envX[i + 1]) / 2 + 1, plot.Y2 - 9, names[i], Align::Center);
  }


  //// filter ////

  static constexpr float MIN_FREQ = 20.0f;
  static constexpr float MAX_FREQ = 8000.0f;
  static constexpr int   MAX_DB10 = 240;     // dB * 10
  static constexpr int   MIN_DB10 = -360;

  void createFilterPanel(Rect const & panel)
  {
    m_filterGraph = addGraph(panel);
    m_filterGraph->setRange(MIN_DB10, MAX_DB10);
    m_filterGraph->graphProps().fillArea   = true;
    m_filterGraph->graphProps().hGridLines = 0;
    m_filterGraph->graphProps().vGridLines = 0;
    m_filterGraph->onPaintBackground = [&](Rect const & plot) { paintFilterBackground(plot); };
    m_filterGraph->onPaint           = [&](Rect const & plot) { paintFilterOverlay(plot); };

    // knobs 0..100 (cutoff on a logarithmic scale)
    int kw = (PANEL_W - 16) / 3, kx = panel.X1 + 8;
    m_cutoffKnob = addKnob(kx, kw, "CUTOFF", 0, 100, 70, [&](uiKnob * k) {
      synth.filter().setCutoff(ResonantLowPassFilter::cutoffFromPosition(k->position()));
      k->setValueTextFmt("%d Hz", synth.filter().cutoff());
      m_filterGraphPending = true;
    });
    m_resonanceKnob = addKnob(kx + kw, kw, "RESONANCE", 0, 100, 50, [&](uiKnob * k) {
      synth.filter().setResonance(ResonantLowPassFilter::resonanceFromPosition(k->position()));
      k->setValueTextFmt("%d %%", k->position());
      m_filterGraphPending = true;
    });
    // how much the filter envelope moves the cutoff (100% = the whole range, about 7 octaves)
    m_envAmountKnob = addKnob(kx + kw * 2, kw, "ENV AMT", -100, 100, 40, [&](uiKnob * k) {
      synth.filter().setEnvelopeAmount(k->position());
      k->setValueTextFmt("%+d %%", k->position());
    });

    m_filterSwitch = new uiToggleSwitch(this, Point(panel.X2 - 8 - 64, panel.Y1 + 4), Size(64, 16), synth.filter().enabled(), true, STYLE_SWITCH);
    m_filterSwitch->onChange = [&]() { enableFilter(m_filterSwitch->checked()); };
  }

  void enableFilter(bool value)
  {
    if (value == synth.filter().enabled() && value == m_filterSwitch->checked())
      return;   // nothing changes: no repaint
    synth.filter().setEnabled(value);
    m_filterSwitch->setChecked(value);
    updateFilterGraph();
  }

  int freqToX(Rect const & plot, float freq) { return plot.X1 + (int) lroundf(logf(freq / MIN_FREQ) / logf(MAX_FREQ / MIN_FREQ) * (plot.width() - 1)); }

  // response in dB * 10 for each column of the plot area
  void updateFilterGraph()
  {
    m_filterGraphPending = false;
    if (m_batchUpdate) {
      m_filterGraphDirty = true;
      return;
    }
    auto & filter = synth.filter();
    if (!filter.enabled()) {
      m_filterGraph->setValues(nullptr, 0);
      return;
    }
    int w = m_filterGraph->plotRect().width();
    int16_t values[w];
    for (int x = 0; x < w; ++x) {
      float freq = MIN_FREQ * powf(MAX_FREQ / MIN_FREQ, (float) x / (w - 1));
      values[x] = fabgl::iclamp((int) lroundf(filter.responseDB(freq) * 10), MIN_DB10, MAX_DB10);
    }
    m_filterGraph->setValues(values, w);
  }

  // grid (100 Hz, 1 KHz, 0 dB) and cutoff marker
  void paintFilterBackground(Rect const & plot)
  {
    auto cv  = m_filterGraph->canvas();
    int x100 = freqToX(plot, 100), x1k = freqToX(plot, 1000), y0 = m_filterGraph->valueToY(0);
    drawLine(cv, Ink::Grid, x100, plot.Y1, x100, plot.Y2);
    drawLine(cv, Ink::Grid, x1k, plot.Y1, x1k, plot.Y2);
    drawLine(cv, Ink::Grid, plot.X1, y0, plot.X2, y0);
    if (synth.filter().enabled()) {
      int xc = freqToX(plot, synth.filter().cutoff());
      drawLine(cv, Ink::DimAmber, xc, plot.Y1, xc, plot.Y2);
    }
  }

  void paintFilterOverlay(Rect const & plot)
  {
    auto cv  = m_filterGraph->canvas();
    int x100 = freqToX(plot, 100), x1k = freqToX(plot, 1000);
    drawText(cv, TinyFont, Ink::Dim, x100 + 3, plot.Y2 - 8, "100");
    drawText(cv, TinyFont, Ink::Dim, x1k + 3, plot.Y2 - 8, "1K");
    if (!synth.filter().enabled()) {
      int y0 = m_filterGraph->valueToY(0);
      drawLine(cv, Ink::Shadow, plot.X1, y0, plot.X2, y0);
      drawText(cv, SmallFont, Ink::Dim, (plot.X1 + plot.X2) / 2, plot.Y1 + 4, "BYPASS", Align::Center, true);
    }
  }


  //// strip: presets, octave, master volume ////

  static constexpr int PRESET_W = 200;   // preset stepper (SAVE and RESET on its right)

  void createStrip(Rect const & strip)
  {
#if !FABGL_HAS_VGA
    // presets panel (page 1): preset, SAVE / RESET, octave, master volume
    int x = strip.X1 + 8, w = PANEL_W - 16;

    m_presetStepper = new uiStepper(this, Point(x, strip.Y1 + 22), Size(w, STRIP_CTRL_H), true, STYLE_PRESET);
    m_presetStepper->onStep = [&](int delta) { selectPreset(m_presetIndex + delta); };

    auto save = new uiButton(this, "SAVE", Point(x, strip.Y1 + 54), Size((w - 6) / 2, 24), uiButtonKind::Button, true, STYLE_BUTTON);
    save->onClick = [&]() { savePresetDialog(); };

    auto reset = new uiButton(this, "RESET", Point(x + (w + 6) / 2, strip.Y1 + 54), Size((w - 6) / 2, 24), uiButtonKind::Button, true, STYLE_BUTTON);
    reset->onClick = [&]() { applyPreset(FactoryPresets[m_presetIndex]); };

    m_octave = new uiStepper(this, Point(x + 80, strip.Y1 + 88), Size(w - 80, 24), true, STYLE_STEPPER);
    m_octave->onStep = [&](int delta) { changeOctave(delta); };

    auto volume = new uiLevelBar(this, Point(x, strip.Y1 + 138), Size(w, 20), true, STYLE_LEVELBAR);
    volume->setRange(0, 127);
    volume->onChange = [=]() { soundGenerator.setVolume(volume->position()); };
    volume->setPosition(100);
#else
    int y = strip.Y1 + 17;

    m_presetStepper = new uiStepper(this, Point(StripCols[0], y), Size(PRESET_W, STRIP_CTRL_H), true, STYLE_PRESET);
    m_presetStepper->onStep = [&](int delta) { selectPreset(m_presetIndex + delta); };

    auto save = new uiButton(this, "SAVE", Point(StripCols[0] + PRESET_W + 6, y), Size(44, STRIP_CTRL_H), uiButtonKind::Button, true, STYLE_BUTTON);
    save->onClick = [&]() { savePresetDialog(); };

    auto reset = new uiButton(this, "RESET", Point(StripCols[0] + PRESET_W + 54, y), Size(44, STRIP_CTRL_H), uiButtonKind::Button, true, STYLE_BUTTON);
    reset->onClick = [&]() { applyPreset(FactoryPresets[m_presetIndex]); };

    m_octave = new uiStepper(this, Point(StripCols[1], y), Size(134, STRIP_CTRL_H), true, STYLE_STEPPER);
    m_octave->onStep = [&](int delta) { changeOctave(delta); };

    auto volume = new uiLevelBar(this, Point(StripCols[2], y + 3), Size(strip.X2 - 10 - StripCols[2], 20), true, STYLE_LEVELBAR);
    volume->setRange(0, 127);
    volume->onChange = [=]() { soundGenerator.setVolume(volume->position()); };
    volume->setPosition(100);
#endif
  }


  //// arpeggiator ////

  // Two rows of controls, each one preceded by its label (painted by paintBackground()):
  //   ARP [switch]  LATCH [switch]  MODE [UP DOWN UP/DN RAND ORDER]  OCT [1 2 3 4]
  //   TEMPO [bar] value  RATE [1/4 1/8 1/8T 1/16 1/16T 1/32]  GATE [bar] value
  // A control is placed after its label: position(row, label, width) returns its left side and advances the row

  struct ArpLabel {
    char const * text;
    int          x;
    int          y;
  };

  static constexpr int ARP_LABELS    = 7;
  static constexpr int ARP_LABEL_GAP = 6;    // between a label and its control
  static constexpr int ARP_GROUP_GAP = 14;   // between a control and the next label

  int arpRowY(int row)                      { return arpFirstRowY() + row * (ARP_CTRL_H + ARP_ROW_GAP); }

  // adds the label of a group, returns the left side of its control
  int arpLabel(int & x, int row, char const * text)
  {
    m_arpLabels[m_arpLabelsCount++] = { text, x, arpRowY(row) + (ARP_CTRL_H - SmallFont->height) / 2 };
    x += canvas()->textExtent(SmallFont, text, true) + ARP_LABEL_GAP;   // bold text
    return x;
  }

  // a text tile (the tiles of mode, octaves and rate)
  static void paintTextTile(uiTileSelector * tiles, Rect const & r, bool selected, char const * text)
  {
    drawText(tiles->canvas(), SmallFont, selected ? Ink::Amber : Ink::Dim, (r.X1 + r.X2) / 2, r.Y1 + (r.height() - SmallFont->height) / 2, text, Align::Center);
  }

  uiTileSelector * addArpTiles(int x, int row, int count, int tileWidth)
  {
    auto tiles = new uiTileSelector(this, Point(x, arpRowY(row)), Size(count * tileWidth + (count - 1) * 4, ARP_CTRL_H), true, STYLE_TILES);
    for (int i = 0; i < count; ++i)
      tiles->items().append("");
    return tiles;
  }

  // a level bar followed by its value label
  uiLevelBar * addArpBar(int & x, int row, int width, int valueWidth, int min, int max, uiLabel * & valueLabel)
  {
    auto bar = new uiLevelBar(this, Point(x, arpRowY(row)), Size(width, ARP_CTRL_H), true, STYLE_LEVELBAR);
    bar->levelBarProps().showPercentage = false;
    bar->levelBarProps().segments       = 12;
    bar->levelBarProps().highSegments   = 0;
    bar->setRange(min, max);
    valueLabel = new uiLabel(this, "", Point(x + width + 2, arpRowY(row)), Size(valueWidth, ARP_CTRL_H), true, STYLE_ARP_VALUE);
    x += width + 2 + valueWidth + ARP_GROUP_GAP;
    return bar;
  }

  void createArpeggiator(Rect const & r)
  {
    static char const * modeNames[] = { "UP", "DOWN", "UP/DN", "RAND", "ORDER" };
    static char const * octNames[]  = { "1", "2", "3", "4" };

    auto & arp = synth.arpeggiator();

    // rows (VGA): 0 = ARP LATCH MODE OCT, 1 = TEMPO RATE GATE
    // rows (TFT): 0 = ARP LATCH, 1 = MODE OCT, 2 = TEMPO GATE, 3 = RATE
    const int modeRow  = PAGED ? 1 : 0;
    const int tempoRow = 1 + (PAGED ? 1 : 0);
    const int rateRow  = PAGED ? 3 : 1;

    // first row
    int x = r.X1 + 10;

    m_arpSwitch = new uiToggleSwitch(this, Point(arpLabel(x, 0, "ARP"), arpRowY(0) + (ARP_CTRL_H - 16) / 2), Size(48, 16), arp.enabled(), true, STYLE_SWITCH);
    m_arpSwitch->onChange = [&]() { enableArpeggiator(m_arpSwitch->checked()); };
    x += 48 + ARP_GROUP_GAP;

    m_latchSwitch = new uiToggleSwitch(this, Point(arpLabel(x, 0, "LATCH"), arpRowY(0) + (ARP_CTRL_H - 16) / 2), Size(48, 16), arp.latch(), true, STYLE_SWITCH);
    m_latchSwitch->onChange = [&]() { setArpLatch(m_latchSwitch->checked()); };
    x += 48 + ARP_GROUP_GAP;

    if (PAGED)
      x = r.X1 + 10;
    m_arpModeTiles = addArpTiles(arpLabel(x, modeRow, "MODE"), modeRow, 5, 42);
    m_arpModeTiles->onPaintTile = [&](int index, Rect const & r, bool selected) { paintTextTile(m_arpModeTiles, r, selected, modeNames[index]); };
    m_arpModeTiles->onChange    = [&]() { synth.arpeggiator().setMode((ArpMode) m_arpModeTiles->selectedItem()); };
    x += m_arpModeTiles->size().width + ARP_GROUP_GAP;

    m_arpOctTiles = addArpTiles(arpLabel(x, modeRow, "OCT"), modeRow, SynthArpeggiator::MAX_OCTAVES, PAGED ? 26 : 20);
    m_arpOctTiles->onPaintTile = [&](int index, Rect const & r, bool selected) { paintTextTile(m_arpOctTiles, r, selected, octNames[index]); };
    m_arpOctTiles->onChange    = [&]() { synth.arpeggiator().setOctaves(m_arpOctTiles->selectedItem() + 1); };

    // second row
    x = r.X1 + 10;

    arpLabel(x, tempoRow, "TEMPO");
    m_arpTempo = addArpBar(x, tempoRow, PAGED ? 120 : 90, 50, SynthArpeggiator::MIN_TEMPO, SynthArpeggiator::MAX_TEMPO, m_arpTempoValue);
    m_arpTempo->onChange = [&]() {
      synth.arpeggiator().setTempo(m_arpTempo->position());
      m_arpTempoValue->setTextFmt("%d BPM", synth.arpeggiator().tempo());
    };

    // RATE: after TEMPO on VGA, on its own row on TFT (GATE goes after TEMPO)
    int gateX = x;
    if (PAGED)
      x = r.X1 + 10;
    m_arpRateTiles = addArpTiles(arpLabel(x, rateRow, "RATE"), rateRow, 6, PAGED ? 44 : 34);
    m_arpRateTiles->onPaintTile = [&](int index, Rect const & r, bool selected) {
      paintTextTile(m_arpRateTiles, r, selected, SynthArpeggiator::divisionName((ArpDivision) index));
    };
    m_arpRateTiles->onChange = [&]() { synth.arpeggiator().setDivision((ArpDivision) m_arpRateTiles->selectedItem()); };
    x += m_arpRateTiles->size().width + ARP_GROUP_GAP;

    if (PAGED)
      x = gateX;
    arpLabel(x, tempoRow, "GATE");
    m_arpGate = addArpBar(x, tempoRow, PAGED ? 90 : 56, 34, SynthArpeggiator::MIN_GATE, 100, m_arpGateValue);
    m_arpGate->onChange = [&]() {
      synth.arpeggiator().setGate(m_arpGate->position());
      m_arpGateValue->setTextFmt("%d %%", synth.arpeggiator().gate());
    };

    PresetArp defaults;
    applyArp(defaults);
  }

  void enableArpeggiator(bool value)
  {
    if (value == synth.arpeggiator().enabled() && value == m_arpSwitch->checked())
      return;   // nothing changes: no repaint
    synth.arpeggiator().setEnabled(value);
    m_arpSwitch->setChecked(value);
  }

  void setArpLatch(bool value)
  {
    if (value == synth.arpeggiator().latch() && value == m_latchSwitch->checked())
      return;   // nothing changes: no repaint
    synth.arpeggiator().setLatch(value);
    m_latchSwitch->setChecked(value);
  }

  // selects a tile (its onChange applies the value): no repaint when already selected
  static void selectTile(uiTileSelector * tiles, int index)
  {
    if (tiles->selectedItem() != index) {
      tiles->selectItem(index);
      tiles->onChange();
    }
  }

  // sets a level bar (its onChange applies the value and updates the value label)
  static void setBar(uiLevelBar * bar, int value)
  {
    if (bar->position() != value)
      bar->setPosition(value);
    else
      bar->onChange();   // value label, also when the position doesn't change (first time)
  }

  // arpeggiator controls (and so the synth) from a preset
  void applyArp(PresetArp const & a)
  {
    selectTile(m_arpModeTiles, fabgl::iclamp(a.mode, 0, (int) ArpMode::AsPlayed));
    selectTile(m_arpOctTiles, fabgl::iclamp(a.octaves, 1, SynthArpeggiator::MAX_OCTAVES) - 1);
    selectTile(m_arpRateTiles, fabgl::iclamp(a.division, 0, (int) ArpDivision::ThirtySecond));
    setBar(m_arpTempo, fabgl::iclamp(a.tempo, SynthArpeggiator::MIN_TEMPO, SynthArpeggiator::MAX_TEMPO));
    setBar(m_arpGate, fabgl::iclamp(a.gate, SynthArpeggiator::MIN_GATE, 100));
    setArpLatch(a.latch);
    enableArpeggiator(a.on);
  }

  void captureArp(PresetArp & a)
  {
    auto & arp = synth.arpeggiator();
    a.on       = arp.enabled();
    a.mode     = (uint8_t) arp.mode();
    a.octaves  = arp.octaves();
    a.tempo    = arp.tempo();
    a.division = (uint8_t) arp.division();
    a.gate     = arp.gate();
    a.latch    = arp.latch();
  }


  //// presets ////

  static constexpr char const * PREFS_NAMESPACE = "synth";
  static constexpr int          PREFS_VERSION   = 2;     // change it when the Preset layout changes (2: arpeggiator)

public:

  // factory presets, replaced by the ones saved to NVS. Starts with preset 01
  void loadPresets()
  {
    // version 1 presets have no arpeggiator settings (they get the defaults: off)
    m_presetBank.acceptVersion(1, PRESET_V1_SIZE);
    m_presetBank.onLoad = [&](int index, int version) {
      if (version == 1)
        m_presets[index].arp = PresetArp();
      m_presets[index].name[PRESET_NAME_SIZE - 1] = 0;
    };
    m_presetBank.load();
    m_presetIndex = -1;
    selectPreset(0);
  }

private:

  // loads a preset in the controls (the current changes, if any, are lost)
  void selectPreset(int index)
  {
    m_presetIndex = (index + PRESETS_COUNT) % PRESETS_COUNT;
    applyPreset(m_presets[m_presetIndex]);
  }

  // Sets the controls (and so the synth) to the preset sound.
  // Only the controls whose value changes are updated, and the graphs are recalculated once at the end: many
  // repaints would take several frames, showing the controls erased and redrawn (flickering).
  void applyPreset(Preset const & p)
  {
    synth.allNotesOff();
    m_batchUpdate = true;

    selectWaveform(p.wave);

    auto & env = synth.envelope();
    env.setAttack(p.attack);
    env.setDecay(p.decay);
    env.setSustain(p.sustain);
    env.setRelease(p.release);
    auto & fenv = synth.filterEnvelope();
    fenv.setAttack(p.fAttack);
    fenv.setDecay(p.fDecay);
    fenv.setSustain(p.fSustain);
    fenv.setRelease(p.fRelease);
    auto & shown = currentEnvelope();
    setKnob(m_envKnobs[0], shown.attack());
    setKnob(m_envKnobs[1], shown.decay());
    setKnob(m_envKnobs[2], shown.sustain());
    setKnob(m_envKnobs[3], shown.release());
    updateEnvelopeGraph();

    enableFilter(p.filterOn);
    setKnob(m_cutoffKnob, p.cutoff);
    setKnob(m_resonanceKnob, p.resonance);
    setKnob(m_envAmountKnob, p.envAmount);

    selectLFOWaveform(p.lfoWave);
    setKnob(m_lfoKnobs[0], p.lfoRate);
    setKnob(m_lfoKnobs[1], p.lfoCutoff);
    setKnob(m_lfoKnobs[2], p.lfoAmp);

    applyArp(p.arp);

    m_batchUpdate = false;
    if (m_envGraphDirty)
      updateEnvelopeGraph();
    if (m_filterGraphDirty)
      updateFilterGraph();
    m_envGraphDirty = m_filterGraphDirty = false;

    m_presetModified = -1;   // updatePresetModified() updates the text
    updatePresetModified();
  }

  // Sets a knob (its onChange applies the value). Knobs and synth parameters are always in sync: a knob already
  // at the value needs nothing (no repaint)
  static void setKnob(uiKnob * knob, int value)
  {
    if (knob->position() != value)
      knob->setPosition(value);
  }

  // the current sound, from the controls
  void capturePreset(Preset & p)
  {
    p = Preset();
    strlcpy(p.name, m_presets[m_presetIndex].name, PRESET_NAME_SIZE);
    p.wave      = (uint8_t) synth.waveform();
    auto & env  = synth.envelope();
    p.attack    = env.attack();
    p.decay     = env.decay();
    p.sustain   = env.sustain();
    p.release   = env.release();
    auto & fenv = synth.filterEnvelope();
    p.fAttack   = fenv.attack();
    p.fDecay    = fenv.decay();
    p.fSustain  = fenv.sustain();
    p.fRelease  = fenv.release();
    p.filterOn  = synth.filter().enabled();
    p.cutoff    = m_cutoffKnob->position();
    p.resonance = m_resonanceKnob->position();
    p.envAmount = m_envAmountKnob->position();
    p.lfoWave   = (uint8_t) synth.lfo().waveform();
    p.lfoRate   = m_lfoKnobs[0]->position();
    p.lfoCutoff = m_lfoKnobs[1]->position();
    p.lfoAmp    = m_lfoKnobs[2]->position();
    captureArp(p.arp);
  }

  // shows "NN NAME", with "*" when the sound differs from the stored preset
  void updatePresetModified()
  {
    Preset current;
    capturePreset(current);
    int modified = current.sameSound(m_presets[m_presetIndex]) ? 0 : 1;
    if (modified != m_presetModified) {
      m_presetModified = modified;
      char text[32];
      snprintf(text, sizeof(text), "%02d %s%s", m_presetIndex + 1, m_presets[m_presetIndex].name, modified ? " *" : "");
      m_presetStepper->setText(text);
    }
  }

  void savePresetDialog()
  {
    static constexpr int W = 300, H = 160;
    auto dialog = new uiFrame(app()->rootWindow(), "SAVE PRESET", Point((SCREEN_W - W) / 2, (SCREEN_H - H) / 2), Size(W, H), false, STYLE_DIALOG);
    dialog->frameProps().resizeable        = false;
    dialog->frameProps().hasMaximizeButton = false;
    dialog->frameProps().hasMinimizeButton = false;

    // destination
    new uiStaticLabel(dialog, "DESTINATION", Point(14, 28), true, STYLE_DIALOG_LABEL);
    int slot = m_presetIndex;
    auto slotStepper = new uiStepper(dialog, Point(14, 44), Size(W - 28, 30), true, STYLE_PRESET);
    auto updateSlot = [=, this](int value) {
      char text[32];
      snprintf(text, sizeof(text), "%02d %s", value + 1, m_presets[value].name);
      slotStepper->setText(text);
    };
    updateSlot(slot);
    slotStepper->onStep = [&, updateSlot](int delta) {
      slot = (slot + delta + PRESETS_COUNT) % PRESETS_COUNT;
      updateSlot(slot);
    };

    // name
    new uiStaticLabel(dialog, "NAME", Point(14, 82), true, STYLE_DIALOG_LABEL);
    auto edit = new uiTextEdit(dialog, m_presets[m_presetIndex].name, Point(14, 98), Size(W - 28, 24), true, STYLE_EDIT);

    auto ok = new uiButton(dialog, "SAVE", Point(W - 14 - 140 - 8, H - 30), Size(70, 20), uiButtonKind::Button, true, STYLE_BUTTON);
    ok->onClick = [=]() { dialog->exitModal(1); };
    auto cancel = new uiButton(dialog, "CANCEL", Point(W - 14 - 70, H - 30), Size(70, 20), uiButtonKind::Button, true, STYLE_BUTTON);
    cancel->onClick = [=]() { dialog->exitModal(0); };

    app()->setFocusedWindow(edit);
    if (app()->showModalWindow(dialog) == 1) {
      // name: upper case, at most 16 characters, "NONAME" when empty
      char name[PRESET_NAME_SIZE] = { };
      int len = 0;
      for (auto c = edit->text(); *c && len < PRESET_NAME_SIZE - 1; ++c)
        name[len++] = toupper(*c);
      while (len > 0 && name[len - 1] == ' ')
        name[--len] = 0;
      savePreset(slot, len ? name : "NONAME");
    }
    app()->destroyWindow(dialog);
    app()->setFocusedWindow(this);
  }

  // saves the current sound to a preset slot (NVS) and selects it
  void savePreset(int slot, char const * name)
  {
    Preset preset;
    capturePreset(preset);
    strlcpy(preset.name, name, PRESET_NAME_SIZE);
    m_presets[slot] = preset;
    m_presetBank.save(slot);
    selectPreset(slot);
  }


  //// main frame ////

  void paintBackground()
  {
    auto cv = canvas();

    // header: logo, tagline, MIDI connection, voices
    auto logoFont = PAGED ? MediumFont : BigFont;
    int x = 16, logoY = PAGED ? 3 : 6;
    drawText(cv, logoFont, Ink::Text, x, logoY, "FabGL", Align::Left, true);
    x += cv->textExtent(logoFont, "FabGL") + (PAGED ? 8 : 14);
    drawText(cv, logoFont, Ink::Amber, x, logoY, "SYNTH", Align::Left, true);
    int logoEnd = x + cv->textExtent(logoFont, "SYNTH") + 5;
    int textY   = HEADER_LEDS_Y - 2;
    int midiX   = m_midiLed->pos().X - 6;
    drawText(cv, SmallFont, Ink::Dim, midiX, textY, "MIDI", Align::Right, true);
    if (!PAGED) {
      drawText(cv, SmallFont, Ink::Dim, m_voiceLeds->pos().X - 8, textY, "VOICES", Align::Right, true);
      char const * tagline = "8-VOICE POLYPHONIC SYNTHESIZER";
      if (logoEnd + 14 + cv->textExtent(SmallFont, tagline) > midiX - boldTextExtent(SmallFont, "MIDI") - 16)
        tagline = "POLYPHONIC SYNTHESIZER";
      drawText(cv, SmallFont, Ink::Dim, logoEnd + 14, textY + 2, tagline);
    }
    drawLine(cv, Ink::Edge, 8, HEADER_LINE_Y, SCREEN_W - 9, HEADER_LINE_Y);
    fillRect(cv, Ink::Amber, Rect(16, HEADER_LINE_Y - 1, logoEnd, HEADER_LINE_Y + 1));

#if !FABGL_HAS_VGA
    // the panels of the current page
    if (m_pages->currentPage() == 0) {
      drawPanel(cv, panelRect(0), "OSCILLATOR");
      drawPanel(cv, panelRect(1), "ENVELOPE");
    } else if (m_pages->currentPage() == 1) {
      drawPanel(cv, panelRect(2), "LOW-PASS");
      Rect r = stripRect();
      drawPanel(cv, r, "PRESET", "PGUP/PGDN");
      drawText(cv, SmallFont, Ink::Text, r.X1 + 8, r.Y1 + 94, "OCTAVE", Align::Left, true);
      drawText(cv, SmallFont, Ink::Dim,  r.X1 + 8, r.Y1 + 108 - 2, "Z / X", Align::Left);
      drawText(cv, SmallFont, Ink::Text, r.X1 + 8, r.Y1 + 122, "MASTER VOLUME", Align::Left, true);
    } else {
      drawPanel(cv, arpRect(), "ARPEGGIATOR", "F1 ARP  F2 LATCH");
      for (int i = 0; i < m_arpLabelsCount; ++i)
        drawText(cv, SmallFont, Ink::Text, m_arpLabels[i].x, m_arpLabels[i].y, m_arpLabels[i].text, Align::Left, true);
    }
#else
    // panels
    drawPanel(cv, panelRect(0), "OSCILLATOR");
    drawPanel(cv, panelRect(1), "ENVELOPE");
    drawPanel(cv, panelRect(2), "LOW-PASS");

    // strip
    Rect r = stripRect();
    drawPanel(cv, r, nullptr);
    drawText(cv, SmallFont, Ink::Text, StripCols[0], r.Y1 + 3, "PRESET", Align::Left, true);
    drawText(cv, SmallFont, Ink::Dim,  StripCols[0] + PRESET_W + 98, r.Y1 + 3, "PGUP / PGDN", Align::Right);
    drawText(cv, SmallFont, Ink::Text, StripCols[1], r.Y1 + 3, "OCTAVE", Align::Left, true);
    drawText(cv, SmallFont, Ink::Dim,  StripCols[1] + 134, r.Y1 + 3, "Z / X", Align::Right);
    drawText(cv, SmallFont, Ink::Text, StripCols[2], r.Y1 + 3, "MASTER VOLUME", Align::Left, true);
    for (int i = 1; i < 3; ++i)
      drawLine(cv, Ink::Edge, StripCols[i] - 10, r.Y1 + 6, StripCols[i] - 10, r.Y2 - 6);

    // arpeggiator
    drawPanel(cv, arpRect(), nullptr);
    for (int i = 0; i < m_arpLabelsCount; ++i)
      drawText(cv, SmallFont, Ink::Text, m_arpLabels[i].x, m_arpLabels[i].y, m_arpLabels[i].text, Align::Left, true);
#endif
  }

#if !FABGL_HAS_VGA
  //// pages (small displays) ////

  uiTileSelector *  m_pageTiles;
  uiPageSet *       m_pages;
#endif

  void updateVoiceLeds()
  {
    for (int i = 0; i < synth.voicesCount(); ++i) {
      auto state = synth.voice(i).state();
      m_voiceLeds->setLed(i, state == SynthVoiceState::Idle ? 0 : (state == SynthVoiceState::Release ? 2 : 1));
    }
  }

  void changeOctave(int delta)
  {
    int base = m_piano->baseNote() + delta * 12;
    // leftmost C from C1 (MIDI 24) to C6 (MIDI 84): the rightmost key reaches C8
    if (base >= 24 && base <= 84) {
      m_piano->setBaseNote(base);
      updateOctave();
    }
  }

  void updateOctave()
  {
    char str[8];
    m_octave->setText(fabgl::midiNoteName(m_piano->baseNote(), str, sizeof(str)));
  }

  uiPianoKeyboard * m_piano;
  uiLedBar *        m_midiLed;
  bool              m_midiNotes[128] = { };   // notes held on the MIDI keyboard
  bool              m_midiInput = false;      // the piano is showing a MIDI note: its callbacks don't play
  uiTileSelector *  m_waveTiles;
  uiLabel *         m_waveName;
  uiGraph *         m_waveGraph;
  uiTileSelector *  m_oscSelector;
  uiTileSelector *  m_lfoTiles;
  uiGraph *         m_lfoGraph;
  uiKnob *          m_lfoKnobs[3];
  uiGraph *         m_envGraph;
  uiTileSelector *  m_envSelector;
  uiKnob *          m_envKnobs[4];
  bool              m_editFilterEnvelope = false;
  uiGraph *         m_filterGraph;
  uiLedBar *        m_voiceLeds;
  uiStepper *       m_octave;
  uiStepper *       m_presetStepper;
  uiKnob *          m_cutoffKnob;
  uiKnob *          m_resonanceKnob;
  uiKnob *          m_envAmountKnob;
  uiToggleSwitch *  m_filterSwitch;
  uiToggleSwitch *  m_arpSwitch;
  uiToggleSwitch *  m_latchSwitch;
  uiTileSelector *  m_arpModeTiles;
  uiTileSelector *  m_arpOctTiles;
  uiTileSelector *  m_arpRateTiles;
  uiLevelBar *      m_arpTempo;
  uiLevelBar *      m_arpGate;
  uiLabel *         m_arpTempoValue;
  uiLabel *         m_arpGateValue;
  ArpLabel          m_arpLabels[ARP_LABELS];
  int               m_arpLabelsCount = 0;
  Preset            m_presets[PRESETS_COUNT];
  fabgl::PresetBank m_presetBank { PREFS_NAMESPACE, PREFS_VERSION, m_presets, sizeof(Preset), PRESETS_COUNT, FactoryPresets };
  int               m_presetIndex    = 0;
  int               m_presetModified = -1;   // -1 = unknown
  bool              m_batchUpdate    = false;
  bool              m_envGraphDirty  = false;
  bool              m_filterGraphDirty = false;
  bool              m_filterGraphPending = false;   // cutoff or resonance changed: graph updated by the timer
  int               m_envX[5] = { };   // envelope vertices (plot area coordinates)
  int               m_envY[5] = { };   // envelope levels (0..100)
};


std::atomic<bool> SynthFrame::midiEventPending { false };



////////////////////////////////////////////////////////////////////////////////////////////////////
// Application


class SynthApp : public uiApp {

  void init()
  {
    // DAC at 16 * 16 KHz with noise shaping: the 16 bit mix of PolySynth keeps its resolution on the 8 bit DAC
    soundGenerator.setOversampling(16);
    synth.begin(&soundGenerator);

    setStyle(&synthStyle);

    // a repainted knob (erase + redraw) is never shown half drawn: the drawing waits for the whole repaint
    appProps().holdDrawingWhilePainting = true;

    auto frame = new SynthFrame(rootWindow());
    frame->loadPresets();
    showWindow(frame, true);
    setActiveWindow(frame);
    setFocusedWindow(frame);

    setTimer(frame, 40);   // voices activity leds

    // BLE-MIDI: the Bluetooth task wakes the application with an event, the frame reads the messages.
    // Started once (run() is called again only if the application quits)
    midi.onMessages = [this, frame]() {
      if (!SynthFrame::midiEventPending.exchange(true)) {
        uiEvent evt(frame, fabgl::UIEVT_USER);
        evt.params.user.code = SynthFrame::EVENT_MIDI;
        if (!postEvent(&evt))
          SynthFrame::midiEventPending = false;   // queue full: the next message posts again
      }
    };
#if FABGL_DISPLAY16_IS_TFT
    // touch screen: the fingers that touch the piano play it (two notes at once), the GUI gets only the other
    // finger through the mouse (it can turn a knob while a note is held). The touch task posts the piano fingers
    if (auto touch = fabgl::touchScreen()) {
      fabgl::Rect piano = frame->pianoScreenRect();
      touch->onTouch = [this, frame, piano](fabgl::TouchEvent & e) {
        if (e.type == fabgl::TouchEventType::Down)
          e.claim = piano.contains(e.X, e.Y);
        if (e.claim) {
          uiEvent evt(frame, fabgl::UIEVT_USER);
          evt.params.user.code = SynthFrame::EVENT_TOUCH;
          evt.params.user.data = SynthFrame::packTouch(e.type == fabgl::TouchEventType::Up, e.finger, e.X, e.Y);
          // a lost move is harmless, a lost down/up is not (stuck note): retry while the queue is full
          for (int i = 0; !postEvent(&evt) && e.type != fabgl::TouchEventType::Move && i < 50; ++i)
            vTaskDelay(pdMS_TO_TICKS(2));
        }
      };
    }
#endif

    static bool midiStarted = false;
    if (!midiStarted)
      midiStarted = midi.begin("FabGL Synth");

    ESP_LOGI("Synth", "free internal RAM %u bytes (largest block %u)", heap_caps_get_free_size(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL),
             heap_caps_get_largest_free_block(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL));
  }

} app;


extern "C" void app_main()
{
#if FABGL_HAS_VGA
  // the internal RAM reserved for classic Bluetooth (BLE-MIDI doesn't use it) goes to the frame buffer
  fabgl::BLEMIDI::releaseClassicBTMemory();
#endif

  PS2Controller.begin(PS2Preset::KeyboardPort0_MousePort1, KbdMode::GenerateVirtualKeys);

  // default queue (1024 primitives, 11 bytes each): uiGraph draws a whole graph in about 100-300 primitives
  fabgl::BitmappedDisplayController::queueSize = 1024;

#if FABGL_HAS_VGA
  if (heap_caps_get_free_size(MALLOC_CAP_SPIRAM) > 256 * 1024) {
    DisplayController.setFrameBufferCaps(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    SCREEN_H = 480;
  }
#endif
  fabgl::beginDisplay16(&DisplayController, VGA_640x480_60Hz, SCREEN_W, SCREEN_H);
  // touch screen (TFT boards): plays the piano and moves the controls
  fabgl::beginTouchScreen(&DisplayController);
  if (DisplayController.getViewPortHeight() < SCREEN_H)
    ESP_LOGW("Synth", "not enough memory: the frame buffer has %d of %d lines", DisplayController.getViewPortHeight(), SCREEN_H);
  setupPalette();

  // adjust this to center screen in your monitor
  //DisplayController.moveScreen(20, -2);

  while (true)
    app.run(&DisplayController);
}
