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
 * FabGL Drum: a sample based drum machine in the style of the classic early eighties drum machines
 * (LinnDrum and its modern recreation, the Behringer LM Drum): 16 instruments with level faders, tuning and decay,
 * a 32 step sequencer with three velocities, swing, real time recording with quantization, pattern chaining and
 * song mode, 32 factory patterns and a factory kit. User sounds (WAV files) are loaded from the micro SD card.
 *
 * Keyboard:
 *
 *    1 2 3 4 5 6 7 8   : instruments 1..8 (BASS .. RIDE)       + SHIFT: accent, + CTRL: soft
 *    Q W E R T Y U I   : instruments 9..16 (TOMS .. CABASA)
 *    SPACE             : play / stop
 *    F1                : record on / off
 *    F2                : song mode on / off
 *    F3                : metronome on / off
 *    PGUP / PGDN       : previous / next pattern (while playing: at the end of the current pattern)
 *    LEFT / RIGHT      : steps 1-16 / 17-32
 *    + / -             : tempo
 *    BACKSPACE + pad   : while recording, erases the instrument while the playhead passes
 *    F5 / F6 / F7      : ESP32-S3 TFT only: PADS / GRID / EDIT page
 *
 * Mouse: faders, pads, knobs; grid: click = hit on/off (drag to paint), right click or wheel = velocity,
 * click on the instrument name = select, right click = mute.
 *
 * The sound is produced by fabgl::DrumMachine (16 bit samples, sequencer inside the sound generator). The interface
 * uses the FabGL controls uiFader, uiPad, uiSegmentDisplay, uiStepGrid, uiKnob, uiStepper, uiTileSelector, themed
 * by a uiStyle and a custom 16-color palette.
 */


#include <ctype.h>
#include <string.h>
#include <stdio.h>
#include <sys/stat.h>

#include "fabgl.h"
#include "fabui.h"

#include "kit.h"
#include "patterns.h"


using fabgl::uiStyle;
using fabgl::uiObject;
using fabgl::uiWindow;
using fabgl::iclamp;
using fabgl::imax;


#if FABGL_HAS_VGA
fabgl::VGA16Controller DisplayController;
#else
fabgl::TFT16Controller DisplayController;   // ESP32-S3 (Freenove FNK0104): 480x320 TFT
fabgl::FT6336          Touch;               // touch screen, drives the mouse pointer
#endif
fabgl::PS2Controller   PS2Controller;
#if FABGL_HAS_DAC
SoundGenerator         soundGenerator(KIT_SAMPLE_RATE, GPIO_AUTO, SoundGenMethod::DAC);
#else
SoundGenerator         soundGenerator(KIT_SAMPLE_RATE);   // ESP32-S3: I2S codec (ES8311 on the FNK0104)
#endif
DrumMachine            drums;


// 640x480 on VGA; on the 480x320 TFT the mixer, the step grid and the edit controls are on separate pages
#if FABGL_HAS_VGA
static constexpr int  SCREEN_W        = 640;
static constexpr int  SCREEN_H        = 480;
#else
static constexpr int  SCREEN_W        = 480;
static constexpr int  SCREEN_H        = 320;
#endif
static constexpr bool PAGED           = SCREEN_W < 640;


static constexpr int  INSTRUMENTS     = DrumMachine::INSTRUMENTS;
static constexpr int  PATTERNS        = 64;     // pattern slots (factory patterns in the first ones)
static constexpr int  PAGE_STEPS      = 16;     // steps shown by the grid
static constexpr char SDCARD_PATH[]   = "/sdcard";
static constexpr int  MAX_SAMPLE_LEN  = KIT_SAMPLE_RATE * 4;   // user sounds: at most 4 seconds
static constexpr char PREFS_NAMESPACE[] = "drums";
static constexpr int  PREFS_VERSION   = 1;      // bump when DrumPattern, KitSettings or the song change
static constexpr int  PATH_SIZE       = 96;



////////////////////////////////////////////////////////////////////////////////////////////////////
// Instruments


struct InstrumentDef {
  char const * name;      // grid label and voice panel
  char const * padText;   // pad text (lines separated by \n)
  char const * file;      // file name of the kit folders (<file>.wav)
  uint8_t      choke;     // choke group
  int8_t       level;     // default fader level
};


static const InstrumentDef Instruments[INSTRUMENTS] = {
  { "BASS",     "BASS",          "kick",       0, 90 },
  { "SNARE",    "SNARE",         "snare",      0, 85 },
  { "RIMSHOT",  "RIM",           "rimshot",    0, 70 },
  { "CLAPS",    "CLAPS",         "clap",       0, 75 },
  { "CL HAT",   "CLOSED\nHAT",   "closedhat",  1, 62 },
  { "OP HAT",   "OPEN\nHAT",     "openhat",    1, 62 },
  { "CRASH",    "CRASH",         "crash",      0, 68 },
  { "RIDE",     "RIDE",          "ride",       0, 62 },
  { "TOM HI",   "HI\nTOM",       "tomhi",      0, 75 },
  { "TOM MID",  "MID\nTOM",      "tommid",     0, 75 },
  { "TOM LO",   "LO\nTOM",       "tomlo",      0, 78 },
  { "CONGA HI", "HI\nCONGA",     "congahi",    0, 70 },
  { "CONGA LO", "LO\nCONGA",     "congalo",    0, 70 },
  { "COWBELL",  "COW\nBELL",     "cowbell",    0, 58 },
  { "TAMB",     "TAMB",          "tambourine", 0, 60 },
  { "CABASA",   "CABASA",        "cabasa",     0, 60 },
};


// keys of the pads (labels of the pads, see keyToInstrument())
static const char PadKeys[INSTRUMENTS + 1] = "12345678QWERTYUI";


// mixer settings, saved to NVS
struct KitSettings {
  int8_t   level[INSTRUMENTS];
  int8_t   tune[INSTRUMENTS];    // semitones
  int8_t   decay[INSTRUMENTS];   // 0..100
  uint16_t mute;                 // bit mask
  int8_t   volume;               // master volume (0..100)
  int8_t   metronome;
};


static constexpr int MAX_SONG = DrumMachine::MAX_SONG_STEPS;

struct SongData {
  uint8_t length;
  uint8_t steps[MAX_SONG];       // pattern indexes
};



////////////////////////////////////////////////////////////////////////////////////////////////////
// Theme
//
// The display has 16 colors (VGA16Controller) and every palette slot is reprogrammed with a theme color.
// Canvas colors are RGB888 values that the driver maps to a palette slot through a table built from the
// default palette (setPaletteItem() doesn't rebuild it). So a theme color is selected with the default
// color of its slot: see ink(). Colors are on the VGA grid (0, 85, 170, 255).


enum class Ink {
  Black,        // slot 0 stays black: the mouse pointer uses it
  Maroon,       // wood grain, unlit segments
  Wood,
  Edge,         // lines, empty cells
  Gray,         // pads
  Cream,        // legends
  Red,          // leds
  RedDim,
  Orange,       // accent
  Yellow,
  Green,
  GreenDim,
  Charcoal,     // panel strips
  Steel,
  Silver,
  White,        // slot 15 stays white: the mouse pointer uses it
};


static const RGB888 InkColors[16] = {
  RGB888(  0,   0,   0),   // Black
  RGB888( 85,   0,   0),   // Maroon
  RGB888(170,  85,   0),   // Wood
  RGB888( 85,  85,  85),   // Edge
  RGB888(170, 170, 170),   // Gray
  RGB888(255, 255, 170),   // Cream
  RGB888(255,   0,   0),   // Red
  RGB888(170,   0,   0),   // RedDim
  RGB888(255, 170,   0),   // Orange
  RGB888(255, 255,   0),   // Yellow
  RGB888(  0, 255,   0),   // Green
  RGB888(  0,  85,   0),   // GreenDim
  RGB888( 85,  85,  85),   // Charcoal (same as Edge: panel strips)
  RGB888( 85,  85, 170),   // Steel
  RGB888(255, 255, 255),   // Silver (bevels)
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


static fabgl::FontInfo const * const TinyFont   = &fabgl::FONT_6x8;
static fabgl::FontInfo const * const SmallFont  = &fabgl::FONT_std_12;
static fabgl::FontInfo const * const MediumFont = &fabgl::FONT_std_17;
static fabgl::FontInfo const * const BigFont    = &fabgl::FONT_std_24;


// style classes (last parameter of the control constructors)
enum StyleClass {
  STYLE_NONE,
  STYLE_KNOB,
  STYLE_FADER,
  STYLE_PAD,            // instrument pads
  STYLE_TRANSPORT,      // PLAY, STOP, REC (led at the top)
  STYLE_MODE,           // SONG, METRO (led at the left)
  STYLE_DISPLAY,
  STYLE_GRID,
  STYLE_STEPPER,
  STYLE_TILES,
  STYLE_BUTTON,
  STYLE_VOICE_NAME,
  STYLE_INFO,           // small text on the panel
  STYLE_DIALOG,
  STYLE_DIALOG_LABEL,
  STYLE_EDIT,           // name edit box (focusable)
  STYLE_LIST,           // file browser, song list (focusable)
};


struct DrumStyle : uiStyle {

  void setStyle(uiObject * object, uint32_t styleClassID)
  {
    // keyboard events go to the main frame (it plays the pads), except in the dialogs
    ((uiWindow *) object)->windowProps().focusable = styleClassID == STYLE_EDIT || styleClassID == STYLE_LIST;

    switch (styleClassID) {

      case STYLE_KNOB:
      {
        auto & s = ((uiKnob *) object)->knobStyle();
        s.backgroundColor     = ink(Ink::Black);
        s.labelFont           = TinyFont;
        s.labelColor          = ink(Ink::Cream);
        s.valueFont           = TinyFont;
        s.valueColor          = ink(Ink::Orange);
        s.activeValueColor    = ink(Ink::Yellow);
        s.ringColor           = ink(Ink::Orange);
        s.ringBackgroundColor = ink(Ink::Edge);
        s.bodyColor           = ink(Ink::Edge);
        s.capColor            = ink(Ink::Black);
        s.pointerColor        = ink(Ink::Cream);
        break;
      }

      case STYLE_FADER:
      {
        auto fader = (uiFader *) object;
        auto & s = fader->faderStyle();
        s.backgroundColor    = ink(Ink::Black);
        s.slotColor          = ink(Ink::Edge);
        s.levelColor         = ink(Ink::RedDim);
        s.tickColor          = ink(Ink::Edge);
        s.capColor           = ink(Ink::Black);
        s.capEdgeColor       = ink(Ink::Gray);
        s.capLineColor       = ink(Ink::Cream);
        s.activeCapLineColor = ink(Ink::Orange);
        auto & p = fader->faderProps();
        p.capLength = 12;
        p.capWidth  = 18;
        p.slotWidth = 2;
        p.ticks     = 11;
        break;
      }

      case STYLE_PAD:
      case STYLE_TRANSPORT:
      case STYLE_MODE:
      {
        auto pad = (uiPad *) object;
        auto & s = pad->padStyle();
        s.backgroundColor   = ink(Ink::Black);
        s.padColor          = ink(Ink::Gray);
        s.padBevelColor     = ink(Ink::Silver);
        s.padShadowColor    = ink(Ink::Edge);
        s.mouseOverPadColor = ink(Ink::Cream);
        s.pressedPadColor   = ink(Ink::Orange);
        s.litPadColor       = ink(Ink::Orange);
        s.textFont          = TinyFont;
        s.textColor         = ink(Ink::Black);
        s.pressedTextColor  = ink(Ink::Black);
        s.ledOnColor        = styleClassID == STYLE_TRANSPORT ? ink(Ink::Red) : ink(Ink::Green);
        s.ledOffColor       = styleClassID == STYLE_TRANSPORT ? ink(Ink::Maroon) : ink(Ink::GreenDim);
        s.keyLabelColor     = ink(Ink::Maroon);   // keyboard shortcut
        auto & p = pad->padProps();
        p.led     = styleClassID == STYLE_TRANSPORT ? uiPadLed::Top : (styleClassID == STYLE_MODE ? uiPadLed::Left : uiPadLed::None);
        p.ledSize = 5;
        p.keyLabelPos = styleClassID == STYLE_TRANSPORT ? uiPadKeyLabel::BottomRight : (styleClassID == STYLE_MODE ? uiPadKeyLabel::Right : uiPadKeyLabel::TopRight);
        break;
      }

      case STYLE_DISPLAY:
      {
        auto display = (uiSegmentDisplay *) object;
        auto & s = display->segmentDisplayStyle();
        s.backgroundColor = ink(Ink::Black);
        s.segmentColor    = ink(Ink::Red);
        s.offSegmentColor = ink(Ink::Maroon);
        display->segmentDisplayProps().slant = 2;
        display->windowStyle().borderSize  = 1;
        display->windowStyle().borderColor = ink(Ink::Edge);
        break;
      }

      case STYLE_GRID:
      {
        auto grid = (uiStepGrid *) object;
        auto & s = grid->stepGridStyle();
        s.backgroundColor              = ink(Ink::Black);
        s.cellColors[0]                = ink(Ink::Edge);
        s.cellColors[1]                = ink(Ink::RedDim);
        s.cellColors[2]                = ink(Ink::Red);
        s.cellColors[3]                = ink(Ink::Orange);
        s.groupCellColor               = ink(Ink::Maroon);
        s.disabledCellColor            = ink(Ink::Black);
        s.playheadColor                = ink(Ink::Yellow);
        s.playheadCellColor            = ink(Ink::Gray);
        s.labelFont                    = SmallFont;
        s.labelBackgroundColor         = ink(Ink::Black);
        s.labelColor                   = ink(Ink::Cream);
        s.mutedLabelColor              = ink(Ink::Edge);
        s.mutedMarkColor               = ink(Ink::RedDim);
        s.selectedLabelBackgroundColor = ink(Ink::Edge);
        s.selectedLabelColor           = ink(Ink::Yellow);
        s.activeLabelColor             = ink(Ink::Orange);
        s.headerColor                  = ink(Ink::Edge);
        s.beatHeaderColor              = ink(Ink::Cream);
        s.cursorColor                  = ink(Ink::Yellow);
        auto & p = grid->stepGridProps();
        p.labelWidth   = 66;
        p.cellGap      = 1;
        p.groupSize    = 4;
        p.groupGap     = 4;
        p.levels       = 4;
        p.clickValue   = 2;
        p.headerHeight = 12;
        break;
      }

      case STYLE_STEPPER:
      {
        auto & s = ((uiStepper *) object)->stepperStyle();
        s.backgroundColor                = ink(Ink::Black);
        s.buttonBackgroundColor          = ink(Ink::Gray);
        s.mouseDownButtonBackgroundColor = ink(Ink::Orange);
        s.buttonBorderColor              = ink(Ink::Edge);
        s.arrowColor                     = ink(Ink::Black);
        s.mouseDownArrowColor            = ink(Ink::Black);
        s.textFont                       = SmallFont;
        s.textColor                      = ink(Ink::Orange);
        break;
      }

      case STYLE_TILES:
      {
        auto & s = ((uiTileSelector *) object)->tileSelectorStyle();
        s.backgroundColor         = ink(Ink::Black);
        s.tileBackgroundColor     = ink(Ink::Black);
        s.tileBorderColor         = ink(Ink::Edge);
        s.selectedTileBorderColor = ink(Ink::Orange);
        s.textFont                = TinyFont;
        s.textColor               = ink(Ink::Edge);
        s.selectedTextColor       = ink(Ink::Orange);
        ((uiTileSelector *) object)->tileSelectorProps().tileGap = 3;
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
        s.backgroundColor          = ink(Ink::Black);
        s.mouseOverBackgroundColor = ink(Ink::Edge);
        s.mouseDownBackgroundColor = ink(Ink::Orange);
        s.downBackgroundColor      = ink(Ink::Orange);
        s.textColor                = ink(Ink::Cream);
        s.mouseOverTextColor       = ink(Ink::Yellow);
        s.downTextColor            = ink(Ink::Black);
        s.textFont                 = TinyFont;
        break;
      }

      case STYLE_VOICE_NAME:
      {
        auto & s = ((uiLabel *) object)->labelStyle();
        s.backgroundColor = ink(Ink::Black);
        s.textFont        = MediumFont;
        s.textColor       = ink(Ink::Orange);
        break;
      }

      case STYLE_INFO:
      {
        auto & s = ((uiLabel *) object)->labelStyle();
        s.backgroundColor = ink(Ink::Black);
        s.textFont        = TinyFont;
        s.textColor       = ink(Ink::Gray);
        break;
      }

      case STYLE_DIALOG:
      {
        auto frame = (uiFrame *) object;
        frame->windowStyle().borderColor        = ink(Ink::Orange);
        frame->windowStyle().activeBorderColor  = ink(Ink::Orange);
        frame->windowStyle().focusedBorderColor = ink(Ink::Orange);
        frame->windowStyle().borderSize         = 1;
        auto & s = frame->frameStyle();
        s.backgroundColor            = ink(Ink::Black);
        s.titleBackgroundColor       = ink(Ink::Maroon);
        s.activeTitleBackgroundColor = ink(Ink::Maroon);
        s.titleColor                 = ink(Ink::Cream);
        s.activeTitleColor           = ink(Ink::Cream);
        s.titleFont                  = SmallFont;
        break;
      }

      case STYLE_DIALOG_LABEL:
      {
        auto & s = ((uiStaticLabel *) object)->labelStyle();
        s.backgroundColor = ink(Ink::Black);
        s.textColor       = ink(Ink::Cream);
        s.textFont        = SmallFont;
        break;
      }

      case STYLE_EDIT:
      {
        auto edit = (uiTextEdit *) object;
        edit->windowStyle().borderColor        = ink(Ink::Edge);
        edit->windowStyle().activeBorderColor  = ink(Ink::Edge);
        edit->windowStyle().focusedBorderColor = ink(Ink::Orange);
        edit->windowStyle().borderSize         = 1;
        auto & s = edit->textEditStyle();
        s.backgroundColor          = ink(Ink::Black);
        s.mouseOverBackgroundColor = ink(Ink::Black);
        s.focusedBackgroundColor   = ink(Ink::Black);
        s.textColor                = ink(Ink::Orange);
        s.textFont                 = MediumFont;
        break;
      }

      case STYLE_LIST:
      {
        auto list = (uiCustomListBox *) object;
        list->windowStyle().borderColor        = ink(Ink::Edge);
        list->windowStyle().activeBorderColor  = ink(Ink::Edge);
        list->windowStyle().focusedBorderColor = ink(Ink::Orange);
        list->windowStyle().borderSize         = 1;
        auto & sc = list->scrollableControlStyle();
        sc.scrollBarBackgroundColor          = ink(Ink::Black);
        sc.scrollBarForegroundColor          = ink(Ink::Edge);
        sc.mouseOverScrollBarForegroundColor = ink(Ink::Gray);
        auto & s = list->listBoxStyle();
        s.backgroundColor                = ink(Ink::Black);
        s.focusedBackgroundColor         = ink(Ink::Black);
        s.selectedBackgroundColor        = ink(Ink::Edge);
        s.focusedSelectedBackgroundColor = ink(Ink::RedDim);
        s.textColor                      = ink(Ink::Cream);
        s.selectedTextColor              = ink(Ink::Yellow);
        s.textFont                       = SmallFont;
        s.itemHeight                     = 16;
        break;
      }

      default:
        break;
    }
  }

} drumStyle;



////////////////////////////////////////////////////////////////////////////////////////////////////
// Drawing helpers


enum class Align { Left, Center, Right };

static void drawText(Canvas * cv, fabgl::FontInfo const * font, Ink color, int x, int y, char const * text, Align align = Align::Left, bool bold = false)
{
  int width = cv->textExtent(font, text) + (bold ? strlen(text) : 0);
  if (align == Align::Center)
    x -= width / 2;
  else if (align == Align::Right)
    x -= width;
  cv->setGlyphOptions(GlyphOptions().FillBackground(false).Bold(bold));
  cv->setPenColor(ink(color));
  cv->drawText(font, x, y, text);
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

// wooden end cheek: base color with darker grain lines
static void drawWood(Canvas * cv, int x1, int x2, int y1, int y2)
{
  fillRect(cv, Ink::Wood, Rect(x1, y1, x2, y2));
  cv->setPenColor(ink(Ink::Maroon));
  int w = x2 - x1 + 1;
  for (int k = 0; k < 3; ++k) {
    int base = x1 + 2 + k * (w - 4) / 3;
    int px = base, py = y1;
    for (int y = y1; y <= y2; y += 6) {
      int x = base + ((y * (k + 3) / 11 + k * 7) % 5 == 0 ? 1 : 0) + ((y / 37 + k) % 3 == 0 ? 1 : 0);
      cv->drawLine(px, py, x, y);
      px = x;
      py = y;
    }
  }
  drawLine(cv, Ink::Maroon, x2, y1, x2, y2);
}



////////////////////////////////////////////////////////////////////////////////////////////////////
// Main frame
//
//   +-------------------------------------------------------------------+
//   | FabGL DRUM        [PATTERN][TEMPO][STEP]  TEMPO SWING VOL  PLAY STOP REC |
//   | 16 channel strips: fader + pad                                      |
//   | step grid (16 instruments x 16 steps)                               |
//   | PATTERN  LENGTH  STEPS  METRO SONG  |  VOICE: name, sample, TUNE DECAY |
//   +-------------------------------------------------------------------+


class DrumFrame : public uiFrame {

public:

  DrumFrame(uiWindow * parent)
    : uiFrame(parent, "", Point(0, 0), parent->clientSize())
  {
    frameProps().resizeable        = false;
    frameProps().moveable          = false;
    frameProps().hasCloseButton    = false;
    frameProps().hasMaximizeButton = false;
    frameProps().hasMinimizeButton = false;
    frameStyle().backgroundColor   = ink(Ink::Black);
    windowStyle().borderSize       = 0;

    onPaint = [&]() { paintBackground(); };

    createHeader();
    if (PAGED) {
      // page selector in the header, then the windows of each page
      createScreenTabs();
      beginPage();
      createMixer();
      endPage(SCREEN_PADS);
      beginPage();
      createGrid();
      endPage(SCREEN_GRID);
      beginPage();
      createBottom();
      endPage(SCREEN_EDIT);
      showScreen(SCREEN_PADS);
    } else {
      createMixer();
      createGrid();
      createBottom();
    }

    onTimer   = [&](uiTimerHandle) { update(); };
    onKeyDown = [&](uiKeyEventInfo const & key) { keyDown(key); };
    onKeyUp   = [&](uiKeyEventInfo const & key) { keyUp(key); };
  }

  ~DrumFrame()
  {
    drums.stop();
    for (int i = 0; i < INSTRUMENTS; ++i)
      drums.setSample(i, nullptr);
  }

  // loads patterns, kit settings, song and user sounds (NVS and SD card)
  void init()
  {
    for (int i = 0; i < INSTRUMENTS; ++i) {
      for (int k = 0; k < FACTORY_KITS; ++k)
        m_kitSamples[k][i] = new DrumSample(FactoryKits[k].sounds[i].data, FactoryKits[k].sounds[i].length, KIT_SAMPLE_RATE);
      m_userSamples[i]    = new DrumSample;
      m_samplePaths[i][0] = 0;
      drums.setSample(i, kitSample(i));
      drums.setChokeGroup(i, Instruments[i].choke);
    }

    for (int i = 0; i < PATTERNS; ++i)
      loadFactoryPattern(i);
    m_song.length = sizeof(FactorySong);
    memcpy(m_song.steps, FactorySong, sizeof(FactorySong));

    KitSettings kit;
    defaultKit(kit);

    fabgl::Preferences prefs;
    if (prefs.begin(PREFS_NAMESPACE, true)) {
      if (prefs.getInt("version", 0) == PREFS_VERSION) {
        for (int i = 0; i < PATTERNS; ++i) {
          char key[8];
          snprintf(key, sizeof(key), "p%02d", i);
          DrumPattern pattern;
          if (prefs.getBytes(key, &pattern, sizeof(DrumPattern)) == sizeof(DrumPattern)) {
            pattern.name[DrumPattern::NAME_LENGTH] = 0;
            m_patterns[i] = pattern;
          }
        }
        KitSettings stored;
        if (prefs.getBytes("kit", &stored, sizeof(KitSettings)) == sizeof(KitSettings))
          kit = stored;
        m_kit = iclamp(prefs.getInt("kitno", 0), 0, FACTORY_KITS - 1);
        SongData song;
        if (prefs.getBytes("song", &song, sizeof(SongData)) == sizeof(SongData) && song.length <= MAX_SONG)
          m_song = song;
        for (int i = 0; i < INSTRUMENTS; ++i) {
          char key[8];
          snprintf(key, sizeof(key), "s%02d", i);
          if (prefs.getString(key, m_samplePaths[i], PATH_SIZE) == 0)
            m_samplePaths[i][0] = 0;
        }
      }
      prefs.end();
    }

    applyKit(kit);
    selectKit(m_kit);

    // user sounds assigned in a previous session
    bool anyUser = false;
    for (int i = 0; i < INSTRUMENTS; ++i)
      anyUser |= m_samplePaths[i][0] != 0;
    if (anyUser && mountSDCard(false))
      for (int i = 0; i < INSTRUMENTS; ++i)
        if (m_samplePaths[i][0] && m_userSamples[i]->loadWAV(m_samplePaths[i], KIT_SAMPLE_RATE, MAX_SAMPLE_LEN) == DrumSampleError::None)
          drums.setSample(i, m_userSamples[i]);

    updateSong();
    selectPattern(0, false);
    selectInstrument(0, true);
    updateTransport();
  }


private:

  //// layout ////

  // VGA: everything on one screen. TFT (PAGED): header + one page (PADS, GRID or EDIT) below it
  static constexpr int WOOD_W      = PAGED ? 6 : 10;
  static constexpr int LEFT        = 16;
  static constexpr int STRIP_W     = PAGED ? 56 : 38;    // mixer strip (fader + pad)
  static constexpr int STRIPS_ROW  = PAGED ? 8 : 16;     // strips per row (TFT: two rows)
  static constexpr int STRIP_ROW_H = 126;
  static constexpr int PAD_H       = PAGED ? 40 : 28;
  static constexpr int HEADER_H    = 58;                 // TFT header
  static constexpr int MIXER_Y     = PAGED ? HEADER_H + 4 : 74;
  static constexpr int GRID_Y      = PAGED ? HEADER_H + 2 : 184;
  static constexpr int GRID_H      = PAGED ? SCREEN_H - 4 - GRID_Y : 220;
  static constexpr int BOTTOM_Y    = 412;
  static constexpr int COL2_X      = 248;                // TFT edit page: voice column

  enum { SCREEN_PADS, SCREEN_GRID, SCREEN_EDIT, SCREENS };


  //// header: logo, displays, tempo/swing/volume, transport ////

  void createHeader()
  {
    if (PAGED) {
      m_patternDisplay = new uiSegmentDisplay(this, Point(150, 10), Size(38, 22), 2, true, STYLE_DISPLAY);
      m_tempoDisplay   = new uiSegmentDisplay(this, Point(192, 10), Size(52, 22), 3, true, STYLE_DISPLAY);
      m_stepDisplay    = new uiSegmentDisplay(this, Point(248, 10), Size(38, 22), 2, true, STYLE_DISPLAY);
      m_status         = new uiLabel(this, "", Point(12, 26), Size(132, 9), true, STYLE_INFO);
      createStepsTiles(Point(296, 10), Size(70, 22));
      // pattern selector: visible on every page
      m_patternStepper = new uiStepper(this, Point(150, 36), Size(216, 20), true, STYLE_STEPPER);
      m_patternStepper->onStep = [&](int delta) { selectPattern(m_patternIndex + delta, true); };
      createTransport(374, 4, 30, 52);
      return;
    }

    m_patternDisplay = new uiSegmentDisplay(this, Point(190, 18), Size(46, 32), 2, true, STYLE_DISPLAY);
    m_tempoDisplay   = new uiSegmentDisplay(this, Point(242, 18), Size(64, 32), 3, true, STYLE_DISPLAY);
    m_stepDisplay    = new uiSegmentDisplay(this, Point(312, 18), Size(46, 32), 2, true, STYLE_DISPLAY);
    m_status         = new uiLabel(this, "", Point(190, 55), Size(170, 12), true, STYLE_INFO);

    createKitStepper(Point(20, 50), Size(162, 20));
    createPatternKnobs(368, 2, 54, 52, 66);
    createTransport(534, 10, 28, 46);
  }

  // factory kit
  void createKitStepper(Point pos, Size size)
  {
    m_kitStepper = new uiStepper(this, pos, size, true, STYLE_STEPPER);
    m_kitStepper->onStep = [&](int delta) { selectKit((m_kit + delta + FACTORY_KITS) % FACTORY_KITS); };
  }

  // tempo, swing, volume
  void createPatternKnobs(int x, int y, int spacing, int width, int height)
  {
    // tempo and swing belong to the selected pattern
    m_tempoKnob = addKnob(x, y, "TEMPO", DrumMachine::MIN_TEMPO, DrumMachine::MAX_TEMPO, 120, [&](uiKnob * k) {
      currentPattern().tempo = k->position();
      if (drums.pattern() == &currentPattern())
        drums.setTempo(k->position());
      m_tempoDisplay->setNumber(k->position());
      k->setValueTextFmt("%d", k->position());
    }, width, height);
    m_tempoKnob->knobProps().dragPixels = 240;
    m_swingKnob = addKnob(x + spacing, y, "SWING", 50, 75, 50, [&](uiKnob * k) {
      currentPattern().swing = k->position();
      if (drums.pattern() == &currentPattern())
        drums.setSwing(k->position());
      k->setValueTextFmt("%d%%", k->position());
    }, width, height);
    m_volumeKnob = addKnob(x + 2 * spacing, y, "VOLUME", 0, 100, 80, [&](uiKnob * k) {
      drums.channel().setVolume(k->position() * 127 / 100);
      k->setValueTextFmt("%d", k->position());
    }, width, height);
  }

  // play, stop, record
  void createTransport(int x, int y, int width, int height)
  {
    int step = width + 2;
    m_playPad = new uiPad(this, "PLAY", Point(x, y), Size(width, height), true, STYLE_TRANSPORT);
    m_playPad->onPress = [&]() { play(); };
    m_playPad->setKeyLabel("SPC");
    m_stopPad = new uiPad(this, "STOP", Point(x + step, y), Size(width, height), true, STYLE_TRANSPORT);
    m_stopPad->onPress = [&]() { stop(); };
    m_stopPad->setKeyLabel("SPC");
    m_recPad  = new uiPad(this, "REC", Point(x + 2 * step, y), Size(width, height), true, STYLE_TRANSPORT);
    m_recPad->onPress  = [&]() { setRecord(!m_record); };
    m_recPad->setKeyLabel("F1");
  }

  // steps page selector (1-16, 17-32)
  void createStepsTiles(Point pos, Size size)
  {
    m_pageTiles = new uiTileSelector(this, pos, size, true, STYLE_TILES);
    m_pageTiles->items().append("");
    m_pageTiles->items().append("");
    m_pageTiles->onPaintTile = [&](int index, Rect const & r, bool selected) {
      drawText(m_pageTiles->canvas(), TinyFont, selected ? Ink::Orange : Ink::Edge, (r.X1 + r.X2 + 1) / 2, r.Y1 + (r.height() - 8) / 2, index ? "17+" : "1+", Align::Center);
    };
    m_pageTiles->onChange = [&]() { selectPage(m_pageTiles->selectedItem()); };
    m_pageTiles->selectItem(0);
  }

  // "apply" is called when the value changes
  template <typename Apply>
  uiKnob * addKnob(int x, int y, char const * label, int min, int max, int value, Apply apply, int width = 52, int height = 66)
  {
    auto knob = new uiKnob(this, label, Point(x, y), Size(width, height), true, STYLE_KNOB);
    knob->onChange = [=]() { apply(knob); };
    knob->setup(min, max, value);
    return knob;
  }


  //// mixer: a fader and a pad for each instrument ////

  void createMixer()
  {
    for (int i = 0; i < INSTRUMENTS; ++i) {
      int x = LEFT + (i % STRIPS_ROW) * STRIP_W;
      int y = MIXER_Y + (i / STRIPS_ROW) * STRIP_ROW_H;
      auto fader = new uiFader(this, Point(x + (STRIP_W - 24) / 2, y + 2), Size(24, 72), true, STYLE_FADER);
      fader->onChange = [=]() { drums.setLevel(i, fader->position()); };
      fader->setup(0, 100, Instruments[i].level);
      m_faders[i] = fader;

      auto pad = new uiPad(this, Instruments[i].padText, Point(x + 1, y + 76), Size(STRIP_W - 2, PAD_H), true, STYLE_PAD);
      pad->onPress = [=, this]() {
        selectInstrument(i);
        hit(i, 2);
      };
      char key[2] = { PadKeys[i], 0 };
      pad->setKeyLabel(key);
      m_pads[i] = pad;
    }
  }


  //// step grid ////

  void createGrid()
  {
    m_grid = new uiStepGrid(this, Point(LEFT, GRID_Y), Size(SCREEN_W - 2 * LEFT, GRID_H), INSTRUMENTS, PAGE_STEPS, true, STYLE_GRID);
    for (int i = 0; i < INSTRUMENTS; ++i)
      m_grid->setRowLabel(i, Instruments[i].name);
    m_grid->onCellChange = [&](int row, int column) {
      currentPattern().set(m_page * PAGE_STEPS + column, row, m_grid->cell(row, column));
      setModified();
    };
    m_grid->onLabelClick = [&](int row, int button) {
      if (button == 3)
        setMute(row, !drums.mute(row));
      else {
        selectInstrument(row);
        drums.trigger(row, 2);
      }
    };
  }


  //// bottom: pattern, length, page, modes, voice ////

  void createBottom()
  {
    if (PAGED) {
      createEditPage();
      return;
    }

    int y = BOTTOM_Y + 14;

    // pattern selector and buttons
    m_patternStepper = new uiStepper(this, Point(LEFT, y), Size(190, 22), true, STYLE_STEPPER);
    m_patternStepper->onStep = [&](int delta) { selectPattern(m_patternIndex + delta, true); };
    addButton(LEFT,       y + 28, 46, "SAVE",  [&]() { savePatternDialog(); });
    addButton(LEFT + 48,  y + 28, 46, "CLEAR", [&]() { clearPattern(); });
    addButton(LEFT + 96,  y + 28, 46, "SONG",  [&]() { songDialog(); });
    addButton(LEFT + 144, y + 28, 46, "INIT",  [&]() { initDialog(); });

    // length
    m_lengthStepper = new uiStepper(this, Point(214, y), Size(62, 22), true, STYLE_STEPPER);
    m_lengthStepper->onStep = [&](int delta) { setLength(currentPattern().length + delta); };

    // steps page
    createStepsTiles(Point(282, y), Size(64, 22));

    // modes
    m_metroPad = new uiPad(this, "METRO", Point(214, y + 28), Size(62, 20), true, STYLE_MODE);
    m_metroPad->onPress = [&]() { setMetronome(!drums.metronome()); };
    m_metroPad->setKeyLabel("F3");
    m_songPad  = new uiPad(this, "SONG", Point(282, y + 28), Size(64, 20), true, STYLE_MODE);
    m_songPad->onPress  = [&]() { setSongMode(!m_songMode); };
    m_songPad->setKeyLabel("F2");

    // voice (selected instrument)
    int vx = 364;
    m_voiceName  = new uiLabel(this, "", Point(vx, y - 2), Size(116, 20), true, STYLE_VOICE_NAME);
    m_sampleInfo = new uiLabel(this, "", Point(vx, y + 18), Size(116, 10), true, STYLE_INFO);
    addButton(vx,      y + 32, 56, "LOAD WAV", [&]() { loadDialog(); });
    addButton(vx + 60, y + 32, 56, "KIT SND",  [&]() { restoreFactorySound(m_selected); });
    m_tuneKnob = addKnob(vx + 124, BOTTOM_Y - 2, "TUNE", -12, 12, 0, [&](uiKnob * k) {
      drums.setTune(m_selected, k->position() * 100);
      k->setValueTextFmt("%+d ST", k->position());
    }, 66, 66);
    m_decayKnob = addKnob(vx + 192, BOTTOM_Y - 2, "DECAY", 0, 100, 100, [&](uiKnob * k) {
      drums.setDecay(m_selected, k->position());
      if (k->position() >= 100)
        k->setValueText("FULL");
      else
        k->setValueTextFmt("%d", k->position());
    }, 66, 66);
  }

  // TFT: pattern, kit, tempo/swing/volume (left column), selected voice (right column)
  void createEditPage()
  {
    int const top = HEADER_H + 14;

    // the pattern selector is in the header
    addButton(LEFT,       top, 51, "SAVE",  [&]() { savePatternDialog(); }, 22);
    addButton(LEFT + 55,  top, 51, "CLEAR", [&]() { clearPattern(); }, 22);
    addButton(LEFT + 110, top, 51, "SONG",  [&]() { songDialog(); }, 22);
    addButton(LEFT + 165, top, 51, "INIT",  [&]() { initDialog(); }, 22);

    m_lengthStepper = new uiStepper(this, Point(LEFT, top + 42), Size(62, 22), true, STYLE_STEPPER);
    m_lengthStepper->onStep = [&](int delta) { setLength(currentPattern().length + delta); };
    createKitStepper(Point(LEFT + 68, top + 42), Size(148, 22));

    m_metroPad = new uiPad(this, "METRO", Point(LEFT, top + 74), Size(62, 22), true, STYLE_MODE);
    m_metroPad->onPress = [&]() { setMetronome(!drums.metronome()); };
    m_metroPad->setKeyLabel("F3");
    m_songPad  = new uiPad(this, "SONG", Point(LEFT + 68, top + 74), Size(72, 22), true, STYLE_MODE);
    m_songPad->onPress  = [&]() { setSongMode(!m_songMode); };
    m_songPad->setKeyLabel("F2");

    createPatternKnobs(LEFT, top + 110, 78, 60, 74);

    // voice (selected instrument)
    int const vx = COL2_X;
    m_voiceName  = new uiLabel(this, "", Point(vx, top), Size(216, 20), true, STYLE_VOICE_NAME);
    m_sampleInfo = new uiLabel(this, "", Point(vx, top + 22), Size(216, 10), true, STYLE_INFO);
    addButton(vx,       top + 36, 104, "LOAD WAV", [&]() { loadDialog(); }, 22);
    addButton(vx + 112, top + 36, 104, "KIT SND",  [&]() { restoreFactorySound(m_selected); }, 22);
    // mute: on VGA a right click on the grid label, not available with the touch screen
    m_mutePad = new uiPad(this, "MUTE", Point(vx, top + 64), Size(104, 22), true, STYLE_MODE);
    m_mutePad->onPress = [&]() { setMute(m_selected, !drums.mute(m_selected)); };
    m_tuneKnob = addKnob(vx + 8, top + 100, "TUNE", -12, 12, 0, [&](uiKnob * k) {
      drums.setTune(m_selected, k->position() * 100);
      k->setValueTextFmt("%+d ST", k->position());
    }, 76, 86);
    m_decayKnob = addKnob(vx + 128, top + 100, "DECAY", 0, 100, 100, [&](uiKnob * k) {
      drums.setDecay(m_selected, k->position());
      if (k->position() >= 100)
        k->setValueText("FULL");
      else
        k->setValueTextFmt("%d", k->position());
    }, 76, 86);
  }

  // TFT: PADS, GRID, EDIT
  void createScreenTabs()
  {
    m_screenTiles = new uiTileSelector(this, Point(12, 36), Size(132, 20), true, STYLE_TILES);
    // empty items, names painted in the tiles (item texts would be shown as a caption below the tiles)
    for (int i = 0; i < SCREENS; ++i)
      m_screenTiles->items().append("");
    m_screenTiles->onPaintTile = [&](int index, Rect const & r, bool selected) {
      static char const * const names[SCREENS] = { "PADS", "GRID", "EDIT" };
      drawText(m_screenTiles->canvas(), TinyFont, selected ? Ink::Orange : Ink::Edge, (r.X1 + r.X2 + 1) / 2, r.Y1 + (r.height() - 8) / 2, names[index], Align::Center);
    };
    m_screenTiles->onChange = [&]() { showScreen(m_screenTiles->selectedItem()); };
  }

  // the windows created between beginPage() and endPage() belong to the page
  void beginPage()
  {
    m_pageStart = lastChild();
  }

  void endPage(int screen)
  {
    m_screenCount[screen] = 0;
    for (auto w = m_pageStart ? m_pageStart->next() : firstChild(); w && m_screenCount[screen] < SCREEN_MAX_WINDOWS; w = w->next())
      m_screenWindows[screen][m_screenCount[screen]++] = w;
  }

  void showScreen(int screen)
  {
    m_screen = screen;
    m_screenTiles->selectItem(screen);
    for (int p = 0; p < SCREENS; ++p)
      if (p != screen)
        for (int i = 0; i < m_screenCount[p]; ++i)
          app()->showWindow(m_screenWindows[p][i], false);
    for (int i = 0; i < m_screenCount[screen]; ++i)
      app()->showWindow(m_screenWindows[screen][i], true);
    repaint();
  }

  template <typename Action>
  uiButton * addButton(int x, int y, int width, char const * text, Action action, int height = 18)
  {
    auto button = new uiButton(this, text, Point(x, y), Size(width, height), uiButtonKind::Button, true, STYLE_BUTTON);
    button->onClick = action;
    return button;
  }


  //// background ////

  void paintBackground()
  {
    auto cv = canvas();
    int  W  = SCREEN_W, H = SCREEN_H;

    drawWood(cv, 0, WOOD_W - 1, 0, H - 1);
    drawWood(cv, W - WOOD_W, W - 1, 0, H - 1);

    if (PAGED) {
      paintPagedBackground(cv);
      return;
    }

    // logo
    int x = 20;
    drawText(cv, BigFont, Ink::Cream, x, 8, "FabGL", Align::Left, true);
    x += cv->textExtent(BigFont, "FabGL") + 10;
    drawText(cv, BigFont, Ink::Orange, x, 8, "DRUM", Align::Left, true);
    int logoEnd = x + cv->textExtent(BigFont, "DRUM") + 4;
    fillRect(cv, Ink::Orange, Rect(20, 37, logoEnd, 38));

    // display legends
    drawText(cv, TinyFont, Ink::Cream, 213, 7, "PATTERN", Align::Center);
    drawText(cv, TinyFont, Ink::Cream, 274, 7, "TEMPO",   Align::Center);
    drawText(cv, TinyFont, Ink::Cream, 335, 7, "STEP",    Align::Center);

    // sections
    drawLine(cv, Ink::Edge, LEFT, MIXER_Y - 3, W - LEFT - 1, MIXER_Y - 3);
    for (int i = 1; i < INSTRUMENTS; ++i) {
      int sx = LEFT + i * STRIP_W - 1;
      drawLine(cv, Ink::Maroon, sx, MIXER_Y + 2, sx, MIXER_Y + 72);
    }
    drawLine(cv, Ink::Edge, LEFT, GRID_Y - 4, W - LEFT - 1, GRID_Y - 4);
    drawLine(cv, Ink::Edge, LEFT, BOTTOM_Y - 4, W - LEFT - 1, BOTTOM_Y - 4);

    // bottom legends
    drawText(cv, TinyFont, Ink::Cream, LEFT, BOTTOM_Y + 2, "PATTERN");
    drawText(cv, TinyFont, Ink::Edge,  LEFT + 190, BOTTOM_Y + 2, "PGUP/PGDN", Align::Right);
    drawText(cv, TinyFont, Ink::Cream, 214, BOTTOM_Y + 2, "LENGTH");
    drawText(cv, TinyFont, Ink::Cream, 282, BOTTOM_Y + 2, "STEPS");
    drawLine(cv, Ink::Edge, 355, BOTTOM_Y + 2, 355, H - 6);
  }

  void paintPagedBackground(Canvas * cv)
  {
    int W = SCREEN_W, H = SCREEN_H;

    // logo
    int x = 12;
    drawText(cv, MediumFont, Ink::Cream, x, 4, "FabGL", Align::Left, true);
    x += cv->textExtent(MediumFont, "FabGL") + 6;
    drawText(cv, MediumFont, Ink::Orange, x, 4, "DRUM", Align::Left, true);
    int logoEnd = x + cv->textExtent(MediumFont, "DRUM") + 3;
    fillRect(cv, Ink::Orange, Rect(12, 23, logoEnd, 24));

    // display legends
    drawText(cv, TinyFont, Ink::Cream, 169, 2, "PATTERN", Align::Center);
    drawText(cv, TinyFont, Ink::Cream, 218, 2, "TEMPO",   Align::Center);
    drawText(cv, TinyFont, Ink::Cream, 267, 2, "STEP",    Align::Center);
    drawText(cv, TinyFont, Ink::Cream, 331, 2, "STEPS",   Align::Center);
    drawLine(cv, Ink::Edge, LEFT, HEADER_H - 1, W - LEFT - 1, HEADER_H - 1);

    switch (m_screen) {
      case SCREEN_PADS:
        for (int row = 0; row < INSTRUMENTS / STRIPS_ROW; ++row) {
          int y = MIXER_Y + row * STRIP_ROW_H;
          for (int i = 1; i < STRIPS_ROW; ++i) {
            int sx = LEFT + i * STRIP_W - 1;
            drawLine(cv, Ink::Maroon, sx, y + 2, sx, y + 72);
          }
          if (row > 0)
            drawLine(cv, Ink::Edge, LEFT, y - 5, W - LEFT - 1, y - 5);
        }
        break;
      case SCREEN_EDIT:
      {
        int const top = HEADER_H + 14;
        drawText(cv, TinyFont, Ink::Cream, LEFT, top - 10, "PATTERN");
        drawText(cv, TinyFont, Ink::Cream, LEFT, top + 32, "LENGTH");
        drawText(cv, TinyFont, Ink::Cream, LEFT + 68, top + 32, "KIT");
        drawText(cv, TinyFont, Ink::Edge,  LEFT + 216, top + 32, "F4", Align::Right);
        drawLine(cv, Ink::Edge, COL2_X - 8, top - 10, COL2_X - 8, H - 6);
        drawText(cv, TinyFont, Ink::Cream, COL2_X, top - 10, "VOICE");
        break;
      }
      default:
        break;
    }
  }


  //// patterns ////

  DrumPattern & currentPattern()  { return m_patterns[m_patternIndex]; }

  void loadFactoryPattern(int index)
  {
    auto & p = m_patterns[index];
    p.clear();
    if (index < FACTORY_PATTERNS) {
      auto const & f = FactoryPatterns[index];
      p.setName(f.name);
      p.tempo  = f.tempo;
      p.swing  = f.swing;
      p.length = f.length;
      for (auto row = f.rows; row->instrument >= 0; ++row)
        p.setRow(row->instrument, row->steps);
    } else {
      p.setName("EMPTY");
    }
    m_modified[index] = false;
  }

  // queue: when playing, the pattern starts at the end of the current one
  void selectPattern(int index, bool queue)
  {
    index = (index + PATTERNS) % PATTERNS;
    m_patternIndex = index;
    if (!m_songMode) {
      if (queue && drums.playing())
        drums.queuePattern(&m_patterns[index]);
      else
        drums.setPattern(&m_patterns[index]);
    }
    showPattern();
  }

  // updates the controls showing the selected pattern
  void showPattern()
  {
    auto & p = currentPattern();
    m_tempoKnob->setPosition(p.tempo);
    m_swingKnob->setPosition(p.swing);
    m_tempoDisplay->setNumber(p.tempo);
    updatePatternName();
    m_lengthStepper->setText(lengthText(p.length));
    if (m_page * PAGE_STEPS >= p.length)
      selectPage(0);
    else
      loadGrid();
  }

  static char const * lengthText(int length)
  {
    static char text[8];
    snprintf(text, sizeof(text), "%d", length);
    return text;
  }

  void updatePatternName()
  {
    char text[32];
    snprintf(text, sizeof(text), "%02d %s%s", m_patternIndex + 1, currentPattern().name, m_modified[m_patternIndex] ? " *" : "");
    m_patternStepper->setText(text);
  }

  void setModified()
  {
    if (!m_modified[m_patternIndex]) {
      m_modified[m_patternIndex] = true;
      updatePatternName();
    }
  }

  // copies the visible page of the pattern to the grid
  void loadGrid()
  {
    auto & p = currentPattern();
    // the cells are changed without repaint, then the grid is repainted once
    bool changed = false;
    for (int row = 0; row < INSTRUMENTS; ++row)
      for (int col = 0; col < PAGE_STEPS; ++col) {
        int v = p.get(m_page * PAGE_STEPS + col, row);
        if (v != m_grid->cell(row, col)) {
          m_grid->setCell(row, col, v, false);
          changed = true;
        }
      }
    int active = iclamp(p.length - m_page * PAGE_STEPS, 0, PAGE_STEPS);
    if (active != m_grid->activeColumns()) {
      m_grid->setActiveColumns(active);
      changed = false;   // already repainted
    }
    if (changed)
      m_grid->repaint();
  }

  void selectPage(int page)
  {
    if (page < 0 || page > 1 || page * PAGE_STEPS >= currentPattern().length)
      page = 0;
    bool changed = page != m_page;
    m_page = page;
    m_pageTiles->selectItem(page);
    m_grid->stepGridProps().firstNumber = page * PAGE_STEPS + 1;
    loadGrid();
    if (changed)
      m_grid->repaint();   // header numbers
  }

  void setLength(int length)
  {
    length = iclamp(length, 1, DrumPattern::MAX_STEPS);
    auto & p = currentPattern();
    if (length != p.length) {
      p.length = length;
      m_lengthStepper->setText(lengthText(length));
      setModified();
      selectPage(m_page);
    }
  }

  void clearPattern()
  {
    currentPattern().clearSteps();
    setModified();
    loadGrid();
  }

  void savePatternDialog()
  {
    static constexpr int W = 300, H = 160;
    auto dialog = new uiFrame(app()->rootWindow(), "SAVE PATTERN AND KIT", Point((SCREEN_W - W) / 2, PAGED ? (SCREEN_H - H) / 2 : 140), Size(W, H), false, STYLE_DIALOG);
    dialog->frameProps().resizeable        = false;
    dialog->frameProps().hasMaximizeButton = false;
    dialog->frameProps().hasMinimizeButton = false;

    new uiStaticLabel(dialog, "DESTINATION", Point(14, 28), true, STYLE_DIALOG_LABEL);
    int slot = m_patternIndex;
    auto slotStepper = new uiStepper(dialog, Point(14, 44), Size(W - 28, 24), true, STYLE_STEPPER);
    auto updateSlot = [=, this](int value) {
      char text[32];
      snprintf(text, sizeof(text), "%02d %s", value + 1, m_patterns[value].name);
      slotStepper->setText(text);
    };
    updateSlot(slot);
    slotStepper->onStep = [&, updateSlot](int delta) {
      slot = (slot + delta + PATTERNS) % PATTERNS;
      updateSlot(slot);
    };

    new uiStaticLabel(dialog, "NAME", Point(14, 76), true, STYLE_DIALOG_LABEL);
    auto edit = new uiTextEdit(dialog, currentPattern().name, Point(14, 92), Size(W - 28, 24), true, STYLE_EDIT);

    auto ok = new uiButton(dialog, "SAVE", Point(W - 14 - 140 - 8, H - 30), Size(70, 20), uiButtonKind::Button, true, STYLE_BUTTON);
    ok->onClick = [=]() { dialog->exitModal(1); };
    auto cancel = new uiButton(dialog, "CANCEL", Point(W - 14 - 70, H - 30), Size(70, 20), uiButtonKind::Button, true, STYLE_BUTTON);
    cancel->onClick = [=]() { dialog->exitModal(0); };

    app()->setFocusedWindow(edit);
    if (app()->showModalWindow(dialog) == 1) {
      char name[DrumPattern::NAME_LENGTH + 1] = { };
      int len = 0;
      for (auto c = edit->text(); *c && len < DrumPattern::NAME_LENGTH; ++c)
        name[len++] = toupper(*c);
      while (len > 0 && name[len - 1] == ' ')
        name[--len] = 0;
      savePattern(slot, len ? name : "NONAME");
    }
    app()->destroyWindow(dialog);
    app()->setFocusedWindow(this);
  }

  // saves the current pattern to a slot (a copy when the slot is another one), and the kit settings
  void savePattern(int slot, char const * name)
  {
    DrumPattern pattern = currentPattern();
    pattern.setName(name);
    m_patterns[slot] = pattern;
    fabgl::Preferences prefs;
    if (prefs.begin(PREFS_NAMESPACE)) {
      char key[8];
      snprintf(key, sizeof(key), "p%02d", slot);
      prefs.putBytes(key, &pattern, sizeof(DrumPattern));
      saveKit(prefs);
      prefs.putInt("version", PREFS_VERSION);
      prefs.end();
    }
    m_modified[slot] = false;
    // saved to another slot ("save as"): the source pattern goes back to its stored version
    if (slot != m_patternIndex)
      reloadStoredPattern(m_patternIndex);
    selectPattern(slot, true);
  }

  // the stored version of a pattern (NVS, or factory)
  void reloadStoredPattern(int index)
  {
    loadFactoryPattern(index);
    fabgl::Preferences prefs;
    if (prefs.begin(PREFS_NAMESPACE, true)) {
      char key[8];
      snprintf(key, sizeof(key), "p%02d", index);
      DrumPattern pattern;
      if (prefs.getInt("version", 0) == PREFS_VERSION && prefs.getBytes(key, &pattern, sizeof(DrumPattern)) == sizeof(DrumPattern)) {
        pattern.name[DrumPattern::NAME_LENGTH] = 0;
        m_patterns[index] = pattern;
      }
      prefs.end();
    }
  }

  void initDialog()
  {
    auto r = app()->messageBox("INIT", "Restore factory patterns, song and kit? User data is erased.", "Restore", "Cancel", nullptr, uiMessageBoxIcon::None);
    if (r != uiMessageBoxResult::Button1)
      return;
    stop();
    setSongMode(false);
    fabgl::Preferences prefs;
    if (prefs.begin(PREFS_NAMESPACE)) {
      prefs.clear();
      prefs.end();
    }
    for (int i = 0; i < PATTERNS; ++i)
      loadFactoryPattern(i);
    m_song.length = sizeof(FactorySong);
    memcpy(m_song.steps, FactorySong, sizeof(FactorySong));
    updateSong();
    m_kit = 0;
    for (int i = 0; i < INSTRUMENTS; ++i)
      restoreFactorySound(i, false);
    KitSettings kit;
    defaultKit(kit);
    applyKit(kit);
    selectKit(0);
    selectPattern(0, false);
    selectInstrument(m_selected, true);
  }


  //// kit ////

  void defaultKit(KitSettings & kit)
  {
    for (int i = 0; i < INSTRUMENTS; ++i) {
      kit.level[i] = Instruments[i].level;
      kit.tune[i]  = 0;
      kit.decay[i] = 100;
    }
    kit.mute      = 0;
    kit.volume    = 80;
    kit.metronome = 0;
  }

  void applyKit(KitSettings const & kit)
  {
    for (int i = 0; i < INSTRUMENTS; ++i) {
      m_faders[i]->setPosition(kit.level[i]);
      drums.setLevel(i, kit.level[i]);
      drums.setTune(i, iclamp(kit.tune[i], -12, 12) * 100);
      drums.setDecay(i, kit.decay[i]);
      setMute(i, kit.mute & (1 << i));
    }
    m_volumeKnob->setPosition(kit.volume);
    setMetronome(kit.metronome);
    selectInstrument(m_selected, true);
  }

  void saveKit(fabgl::Preferences & prefs)
  {
    KitSettings kit;
    kit.mute = 0;
    for (int i = 0; i < INSTRUMENTS; ++i) {
      kit.level[i] = drums.level(i);
      kit.tune[i]  = drums.tune(i) / 100;
      kit.decay[i] = drums.decay(i);
      if (drums.mute(i))
        kit.mute |= 1 << i;
    }
    kit.volume    = m_volumeKnob->position();
    kit.metronome = drums.metronome();
    prefs.putBytes("kit", &kit, sizeof(KitSettings));
    prefs.putInt("kitno", m_kit);
    for (int i = 0; i < INSTRUMENTS; ++i) {
      char key[8];
      snprintf(key, sizeof(key), "s%02d", i);
      prefs.putString(key, m_samplePaths[i]);
    }
  }

  // force: refresh the voice controls even when the instrument is already selected
  void selectInstrument(int index, bool force = false)
  {
    if (index == m_selected && !force)
      return;
    m_selected = index;
    m_grid->selectRow(index);
    m_voiceName->setText(Instruments[index].name);
    if (m_mutePad)
      m_mutePad->setLed(drums.mute(index));
    m_tuneKnob->setPosition(drums.tune(index) / 100);
    m_decayKnob->setPosition(drums.decay(index));
    // the knobs don't call onChange when the position doesn't change: refresh the texts
    m_tuneKnob->setValueTextFmt("%+d ST", m_tuneKnob->position());
    if (m_decayKnob->position() >= 100)
      m_decayKnob->setValueText("FULL");
    else
      m_decayKnob->setValueTextFmt("%d", m_decayKnob->position());
    updateSampleInfo();
  }

  void updateSampleInfo()
  {
    auto sample = drums.sample(m_selected);
    char text[40];
    if (sample && sample == m_userSamples[m_selected]) {
      // file name without the path
      auto name = strrchr(m_samplePaths[m_selected], '/');
      snprintf(text, sizeof(text), "%.12s %dMS", name ? name + 1 : m_samplePaths[m_selected], sample->durationMS());
    } else
      snprintf(text, sizeof(text), "%s %dMS", FactoryKits[m_kit].name, sample ? sample->durationMS() : 0);
    for (auto c = text; *c; ++c)
      *c = toupper(*c);
    m_sampleInfo->setText(text);
  }

  void setMute(int instrument, bool value)
  {
    drums.setMute(instrument, value);
    m_grid->setRowMuted(instrument, value);
    if (m_mutePad && instrument == m_selected)
      m_mutePad->setLed(value);
  }

  void restoreFactorySound(int instrument, bool saveSettings = true)
  {
    drums.setSample(instrument, kitSample(instrument));
    m_userSamples[instrument]->clear();
    m_samplePaths[instrument][0] = 0;
    if (saveSettings)
      saveKitSettings();
    if (instrument == m_selected)
      updateSampleInfo();
  }

  DrumSample * kitSample(int instrument)
  {
    return m_kitSamples[m_kit][instrument];
  }

  // selects a factory kit: the instruments with a user sound keep it (KIT SND restores the kit sound)
  void selectKit(int index)
  {
    m_kit = index;
    for (int i = 0; i < INSTRUMENTS; ++i)
      if (drums.sample(i) != m_userSamples[i])
        drums.setSample(i, kitSample(i));
    char text[24];
    snprintf(text, sizeof(text), "KIT %d %s", m_kit + 1, FactoryKits[m_kit].name);
    m_kitStepper->setText(text);
    updateSampleInfo();
  }

  void saveKitSettings()
  {
    fabgl::Preferences prefs;
    if (prefs.begin(PREFS_NAMESPACE)) {
      saveKit(prefs);
      prefs.putInt("version", PREFS_VERSION);
      prefs.end();
    }
  }


  //// user sounds (SD card) ////

  bool mountSDCard(bool showError)
  {
    if (!m_sdMounted)
      m_sdMounted = FileBrowser::mountSDCard(false, SDCARD_PATH, 8);
    if (!m_sdMounted && showError)
      app()->messageBox("SD CARD", "SD card not found", "OK", nullptr, nullptr, uiMessageBoxIcon::None);
    return m_sdMounted;
  }

  static char const * errorText(DrumSampleError error)
  {
    switch (error) {
      case DrumSampleError::OpenFailed:    return "Cannot open the file";
      case DrumSampleError::InvalidFormat: return "Not a valid WAV file";
      case DrumSampleError::Unsupported:   return "Unsupported WAV encoding";
      case DrumSampleError::OutOfMemory:   return "Not enough memory";
      case DrumSampleError::ReadError:     return "Read error";
      default:                             return "";
    }
  }

  // loads a WAV file in the user sound of an instrument
  DrumSampleError loadSound(int instrument, char const * path)
  {
    // the instrument plays the kit sound while its user sound is replaced
    drums.setSample(instrument, kitSample(instrument));
    auto result = m_userSamples[instrument]->loadWAV(path, KIT_SAMPLE_RATE, MAX_SAMPLE_LEN);
    if (result == DrumSampleError::None) {
      drums.setSample(instrument, m_userSamples[instrument]);
      strlcpy(m_samplePaths[instrument], path, PATH_SIZE);
    } else
      m_samplePaths[instrument][0] = 0;
    return result;
  }

  static bool isWAV(char const * name)
  {
    int len = strlen(name);
    return len > 4 && strcasecmp(name + len - 4, ".wav") == 0;
  }

  // file browser: a WAV file for the selected instrument, or a folder with a whole kit (<instrument file>.wav)
  void loadDialog()
  {
    if (!mountSDCard(true))
      return;

    static constexpr int W = 400, H = 300;
    char title[40];
    snprintf(title, sizeof(title), "LOAD SOUND: %s", Instruments[m_selected].name);
    auto dialog = new uiFrame(app()->rootWindow(), title, Point((SCREEN_W - W) / 2, PAGED ? (SCREEN_H - H) / 2 : 90), Size(W, H), false, STYLE_DIALOG);
    dialog->frameProps().resizeable        = false;
    dialog->frameProps().hasMaximizeButton = false;
    dialog->frameProps().hasMinimizeButton = false;

    auto browser = new uiFileBrowser(dialog, Point(10, 28), Size(W - 20, H - 92), true, STYLE_LIST);
    browser->setDirectory(m_lastDir[0] ? m_lastDir : SDCARD_PATH);
    if (!browser->content().directory() || strncmp(browser->directory(), SDCARD_PATH, strlen(SDCARD_PATH)))
      browser->setDirectory(SDCARD_PATH);

    new uiStaticLabel(dialog, "KIT FOLDER FILES: KICK.WAV, SNARE.WAV, ...", Point(10, H - 56), true, STYLE_DIALOG_LABEL);

    auto loadFile = new uiButton(dialog, "LOAD SOUND", Point(10, H - 32), Size(110, 22), uiButtonKind::Button, true, STYLE_BUTTON);
    loadFile->onClick = [=]() { dialog->exitModal(1); };
    auto loadKit = new uiButton(dialog, "LOAD FOLDER AS KIT", Point(126, H - 32), Size(150, 22), uiButtonKind::Button, true, STYLE_BUTTON);
    loadKit->onClick = [=]() { dialog->exitModal(2); };
    auto cancel = new uiButton(dialog, "CANCEL", Point(W - 10 - 80, H - 32), Size(80, 22), uiButtonKind::Button, true, STYLE_BUTTON);
    cancel->onClick = [=]() { dialog->exitModal(0); };
    browser->onDblClick = [=]() {
      if (!browser->isDirectory() && isWAV(browser->filename()))
        dialog->exitModal(1);
    };

    app()->setFocusedWindow(browser);
    int result = app()->showModalWindow(dialog);

    char dir[PATH_SIZE];
    strlcpy(dir, browser->directory(), sizeof(dir));
    char file[PATH_SIZE * 2] = { };
    if (browser->filename() && !browser->isDirectory())
      snprintf(file, sizeof(file), "%s/%s", dir, browser->filename());
    strlcpy(m_lastDir, dir, sizeof(m_lastDir));
    app()->destroyWindow(dialog);
    app()->setFocusedWindow(this);

    if (result == 1) {
      if (!file[0] || !isWAV(file)) {
        app()->messageBox("LOAD SOUND", "Select a WAV file", "OK", nullptr, nullptr, uiMessageBoxIcon::None);
        return;
      }
      auto error = loadSound(m_selected, file);
      if (error != DrumSampleError::None)
        app()->messageBox("LOAD SOUND", errorText(error), "OK", nullptr, nullptr, uiMessageBoxIcon::None);
      saveKitSettings();
      updateSampleInfo();
      drums.trigger(m_selected, 2);
    } else if (result == 2) {
      int loaded = 0;
      DrumSampleError lastError = DrumSampleError::None;
      for (int i = 0; i < INSTRUMENTS; ++i) {
        char path[PATH_SIZE + 16];
        snprintf(path, sizeof(path), "%s/%s.wav", dir, Instruments[i].file);
        struct stat st;
        if (stat(path, &st) != 0)
          continue;
        auto error = loadSound(i, path);
        if (error == DrumSampleError::None)
          ++loaded;
        else
          lastError = error;
      }
      saveKitSettings();
      updateSampleInfo();
      char msg[80];
      if (lastError != DrumSampleError::None)
        snprintf(msg, sizeof(msg), "%d sounds loaded. Some files failed: %s", loaded, errorText(lastError));
      else
        snprintf(msg, sizeof(msg), "%d sounds loaded", loaded);
      app()->messageBox("LOAD KIT", msg, "OK", nullptr, nullptr, uiMessageBoxIcon::None);
    }
  }


  //// song ////

  void updateSong()
  {
    DrumPattern * list[MAX_SONG];
    for (int i = 0; i < m_song.length; ++i)
      list[i] = &m_patterns[m_song.steps[i] % PATTERNS];
    drums.setSong(list, m_song.length, true);
  }

  void songDialog()
  {
    static constexpr int W = 340, H = PAGED ? SCREEN_H - 8 : 320;
    auto dialog = new uiFrame(app()->rootWindow(), "SONG", Point((SCREEN_W - W) / 2, PAGED ? 4 : 80), Size(W, H), false, STYLE_DIALOG);
    dialog->frameProps().resizeable        = false;
    dialog->frameProps().hasMaximizeButton = false;
    dialog->frameProps().hasMinimizeButton = false;

    SongData song = m_song;
    auto list = new uiListBox(dialog, Point(10, 28), Size(200, H - 72), true, STYLE_LIST);

    auto refresh = [=, this, &song](int select) {
      list->items().clear();
      for (int i = 0; i < song.length; ++i)
        list->items().appendFmt("%02d  %02d %s", i + 1, song.steps[i] + 1, m_patterns[song.steps[i] % PATTERNS].name);
      list->items().append("--  END");
      list->selectItem(iclamp(select, 0, song.length));
      list->repaint();
    };
    refresh(0);

    int bx = 220, bw = W - bx - 10;
    new uiStaticLabel(dialog, "PATTERN", Point(bx, 28), true, STYLE_DIALOG_LABEL);
    int pattern = m_patternIndex;
    auto patternStepper = new uiStepper(dialog, Point(bx, 44), Size(bw, 22), true, STYLE_STEPPER);
    auto updatePattern = [=, this, &pattern]() {
      char text[32];
      snprintf(text, sizeof(text), "%02d %s", pattern + 1, m_patterns[pattern].name);
      patternStepper->setText(text);
    };
    updatePattern();
    patternStepper->onStep = [&, updatePattern](int delta) {
      pattern = (pattern + delta + PATTERNS) % PATTERNS;
      updatePattern();
    };

    auto insert = new uiButton(dialog, "INSERT", Point(bx, 74), Size(bw, 20), uiButtonKind::Button, true, STYLE_BUTTON);
    insert->onClick = [&, refresh]() {
      int pos = imax(0, list->firstSelectedItem());
      if (song.length < MAX_SONG) {
        memmove(song.steps + pos + 1, song.steps + pos, song.length - pos);
        song.steps[pos] = pattern;
        ++song.length;
        refresh(pos + 1);
      }
    };
    auto replace = new uiButton(dialog, "REPLACE", Point(bx, 98), Size(bw, 20), uiButtonKind::Button, true, STYLE_BUTTON);
    replace->onClick = [&, refresh]() {
      int pos = list->firstSelectedItem();
      if (pos >= 0 && pos < song.length) {
        song.steps[pos] = pattern;
        refresh(pos);
      }
    };
    auto remove = new uiButton(dialog, "DELETE", Point(bx, 122), Size(bw, 20), uiButtonKind::Button, true, STYLE_BUTTON);
    remove->onClick = [&, refresh]() {
      int pos = list->firstSelectedItem();
      if (pos >= 0 && pos < song.length) {
        memmove(song.steps + pos, song.steps + pos + 1, song.length - pos - 1);
        --song.length;
        refresh(pos);
      }
    };
    auto clear = new uiButton(dialog, "CLEAR ALL", Point(bx, 146), Size(bw, 20), uiButtonKind::Button, true, STYLE_BUTTON);
    clear->onClick = [&, refresh]() {
      song.length = 0;
      refresh(0);
    };

    auto ok = new uiButton(dialog, "OK", Point(W - 10 - 140 - 8, H - 32), Size(70, 22), uiButtonKind::Button, true, STYLE_BUTTON);
    ok->onClick = [=]() { dialog->exitModal(1); };
    auto cancel = new uiButton(dialog, "CANCEL", Point(W - 10 - 70, H - 32), Size(70, 22), uiButtonKind::Button, true, STYLE_BUTTON);
    cancel->onClick = [=]() { dialog->exitModal(0); };

    app()->setFocusedWindow(list);
    if (app()->showModalWindow(dialog) == 1) {
      bool wasSong = drums.playingSong();
      if (wasSong)
        stop();
      m_song = song;
      updateSong();
      fabgl::Preferences prefs;
      if (prefs.begin(PREFS_NAMESPACE)) {
        prefs.putBytes("song", &m_song, sizeof(SongData));
        prefs.putInt("version", PREFS_VERSION);
        prefs.end();
      }
      if (m_song.length == 0)
        setSongMode(false);
    }
    app()->destroyWindow(dialog);
    app()->setFocusedWindow(this);
  }


  //// transport ////

  void play()
  {
    drums.setErase(0);
    if (m_songMode && m_song.length > 0)
      drums.playSong(0);
    else {
      drums.setPattern(&currentPattern());
      drums.play();
    }
    updateTransport();
  }

  void stop()
  {
    drums.stop();
    drums.setPattern(&currentPattern());
    m_grid->setPlayhead(-1);
    updateTransport();
  }

  void setRecord(bool value)
  {
    m_record = value;
    if (!value)
      drums.setErase(m_eraseMask = 0);
    updateTransport();
  }

  void setSongMode(bool value)
  {
    if (value && m_song.length == 0)
      value = false;
    if (value != m_songMode) {
      bool wasPlaying = drums.playing();
      if (wasPlaying)
        stop();
      m_songMode = value;
      if (!value)
        drums.setPattern(&currentPattern());
    }
    updateTransport();
  }

  void setMetronome(bool value)
  {
    drums.setMetronome(value);
    m_metroPad->setLed(value);
  }

  void updateTransport()
  {
    m_playPad->setLed(drums.playing());
    m_recPad->setLed(m_record);
    m_songPad->setLed(m_songMode);
  }

  // plays an instrument (recorded when recording and playing)
  void hit(int instrument, int velocity)
  {
    if (m_record && drums.playing()) {
      int step = drums.recordHit(instrument, velocity);
      if (step >= 0 && drums.pattern() == &currentPattern()) {
        setModified();
        if (step / PAGE_STEPS == m_page)
          m_grid->setCell(instrument, step % PAGE_STEPS, velocity);
      }
    } else
      drums.trigger(instrument, velocity);
  }


  //// keyboard ////

  // pads keys: 1..8 and Q..I
  static int keyToInstrument(VirtualKey vk)
  {
    using namespace fabgl;
    switch (vk) {
      case VK_1:                 return 0;
      case VK_2:                 return 1;
      case VK_3:                 return 2;
      case VK_4:                 return 3;
      case VK_5:                 return 4;
      case VK_6:                 return 5;
      case VK_7:                 return 6;
      case VK_8:                 return 7;
      case VK_q: case VK_Q:      return 8;
      case VK_w: case VK_W:      return 9;
      case VK_e: case VK_E:      return 10;
      case VK_r: case VK_R:      return 11;
      case VK_t: case VK_T:      return 12;
      case VK_y: case VK_Y:      return 13;
      case VK_u: case VK_U:      return 14;
      case VK_i: case VK_I:      return 15;
      default:                   return -1;
    }
  }

  void keyDown(uiKeyEventInfo const & key)
  {
    int instrument = keyToInstrument(key.VK);
    if (instrument >= 0) {
      if (m_padKeys & (1 << instrument))
        return;   // auto repeat
      m_padKeys |= 1 << instrument;
      if (m_eraseKey && m_record && drums.playing()) {
        m_eraseMask |= 1 << instrument;
        drums.setErase(m_eraseMask);
      } else {
        selectInstrument(instrument);
        hit(instrument, key.SHIFT ? 3 : (key.CTRL ? 1 : 2));
      }
      m_pads[instrument]->setLit(true);
      return;
    }
    switch (key.VK) {
      case fabgl::VK_SPACE:
        if (drums.playing())
          stop();
        else
          play();
        break;
      case fabgl::VK_F1:
        setRecord(!m_record);
        break;
      case fabgl::VK_F2:
        setSongMode(!m_songMode);
        break;
      case fabgl::VK_F3:
        setMetronome(!drums.metronome());
        break;
      case fabgl::VK_F4:
        selectKit((m_kit + 1) % FACTORY_KITS);
        break;
      case fabgl::VK_PAGEUP:
        selectPattern(m_patternIndex - 1, true);
        break;
      case fabgl::VK_PAGEDOWN:
        selectPattern(m_patternIndex + 1, true);
        break;
      case fabgl::VK_LEFT:
        selectPage(0);
        break;
      case fabgl::VK_RIGHT:
        selectPage(1);
        break;
      case fabgl::VK_PLUS:
      case fabgl::VK_KP_PLUS:
        m_tempoKnob->setPosition(m_tempoKnob->position() + 1);
        break;
      case fabgl::VK_MINUS:
      case fabgl::VK_KP_MINUS:
        m_tempoKnob->setPosition(m_tempoKnob->position() - 1);
        break;
      case fabgl::VK_BACKSPACE:
        m_eraseKey = true;
        break;
      case fabgl::VK_F5:
      case fabgl::VK_F6:
      case fabgl::VK_F7:
        if (PAGED)
          showScreen(key.VK == fabgl::VK_F5 ? SCREEN_PADS : (key.VK == fabgl::VK_F6 ? SCREEN_GRID : SCREEN_EDIT));
        break;
      default:
        break;
    }
  }

  void keyUp(uiKeyEventInfo const & key)
  {
    int instrument = keyToInstrument(key.VK);
    if (instrument >= 0) {
      m_padKeys &= ~(1 << instrument);
      if (m_eraseMask & (1 << instrument)) {
        m_eraseMask &= ~(1 << instrument);
        drums.setErase(m_eraseMask);
      }
      m_pads[instrument]->setLit(false);
    } else if (key.VK == fabgl::VK_BACKSPACE) {
      m_eraseKey = false;
      drums.setErase(m_eraseMask = 0);
    }
  }


  //// periodic update (40 ms) ////

  void update()
  {
    // song mode: the selected pattern follows the song
    auto playing = drums.pattern();
    if (drums.playingSong() && playing && playing != &currentPattern()) {
      m_patternIndex = playing - m_patterns;
      showPattern();
    }
    // pattern mode: a queued pattern has started
    if (!m_songMode && drums.playing() && playing && playing != &currentPattern() && !drums.queuedPattern()) {
      m_patternIndex = playing - m_patterns;
      showPattern();
    }
    if (!drums.playing() && m_playPad->led())
      updateTransport();   // the song ended

    // playhead and step display
    int step = drums.step();
    bool visible = step >= 0 && playing == &currentPattern() && step / PAGE_STEPS == m_page;
    m_grid->setPlayhead(visible ? step % PAGE_STEPS : -1);
    if (step >= 0)
      m_stepDisplay->setNumber(step + 1);
    else
      m_stepDisplay->setText("--");
    m_patternDisplay->setNumber((playing ? playing - m_patterns : m_patternIndex) + 1, true);
    if (playing)
      m_tempoDisplay->setNumber(playing->tempo);

    // status line
    char status[40] = "";
    if (drums.playingSong())
      snprintf(status, sizeof(status), "SONG %02d/%02d", drums.songPosition() + 1, m_song.length);
    else if (drums.queuedPattern())
      snprintf(status, sizeof(status), "NEXT %02d", (int) (drums.queuedPattern() - m_patterns) + 1);
    else if (m_songMode)
      snprintf(status, sizeof(status), "SONG MODE %d PATTERNS", m_song.length);
    if (m_record)
      strlcat(status, status[0] ? "  REC" : "REC", sizeof(status));
    if (m_eraseMask)
      strlcat(status, " ERASE", sizeof(status));
    if (strcmp(status, m_status->text()))
      m_status->setText(status);

    // pads and grid labels flash when an instrument plays
    for (int i = 0; i < INSTRUMENTS; ++i) {
      uint8_t count = drums.hitCount(i);
      if (count != m_hitCount[i]) {
        m_hitCount[i] = count;
        m_flash[i]    = 3;   // 120 ms
      } else if (m_flash[i] > 0)
        --m_flash[i];
      bool lit = m_flash[i] > 0;
      m_grid->setRowActive(i, lit);
      if (!(m_padKeys & (1 << i)) && !m_pads[i]->pressed())
        m_pads[i]->setLit(lit);
    }

    // recording (and erasing) changes the pattern inside the sound generator: refresh the grid
    if (m_record && playing == &currentPattern()) {
      auto & p = currentPattern();
      bool changed = false;
      for (int row = 0; row < INSTRUMENTS; ++row)
        for (int col = 0; col < PAGE_STEPS; ++col) {
          int v = p.get(m_page * PAGE_STEPS + col, row);
          if (v != m_grid->cell(row, col)) {
            m_grid->setCell(row, col, v);
            changed = true;
          }
        }
      if (changed)
        setModified();
    }
  }


  uiSegmentDisplay * m_patternDisplay;
  uiSegmentDisplay * m_tempoDisplay;
  uiSegmentDisplay * m_stepDisplay;
  uiLabel *          m_status;
  uiKnob *           m_tempoKnob;
  uiKnob *           m_swingKnob;
  uiKnob *           m_volumeKnob;
  uiKnob *           m_tuneKnob;
  uiKnob *           m_decayKnob;
  uiPad *            m_playPad;
  uiPad *            m_stopPad;
  uiPad *            m_recPad;
  uiPad *            m_metroPad;
  uiPad *            m_songPad;
  uiFader *          m_faders[INSTRUMENTS];
  uiPad *            m_pads[INSTRUMENTS];
  uiStepGrid *       m_grid;
  uiStepper *        m_patternStepper;
  uiStepper *        m_lengthStepper;
  uiTileSelector *   m_pageTiles;
  uiLabel *          m_voiceName;
  uiLabel *          m_sampleInfo;

  DrumPattern        m_patterns[PATTERNS];
  bool               m_modified[PATTERNS] = { };
  int                m_patternIndex = 0;
  int                m_page         = 0;
  int                m_selected     = 0;
  bool               m_record       = false;
  bool               m_songMode     = false;
  SongData           m_song         = { };
  DrumSample *       m_kitSamples[FACTORY_KITS][INSTRUMENTS];
  int                m_kit          = 0;      // selected factory kit
  uiStepper *        m_kitStepper;
  DrumSample *       m_userSamples[INSTRUMENTS];
  char               m_samplePaths[INSTRUMENTS][PATH_SIZE];
  char               m_lastDir[PATH_SIZE] = "";
  bool               m_sdMounted    = false;
  uint8_t            m_hitCount[INSTRUMENTS] = { };
  uint8_t            m_flash[INSTRUMENTS]    = { };
  uint32_t           m_padKeys      = 0;    // pad keys held down
  bool               m_eraseKey     = false;
  uint32_t           m_eraseMask    = 0;

  // TFT pages
  static constexpr int SCREEN_MAX_WINDOWS = 40;
  uiPad *            m_mutePad      = nullptr;
  uiTileSelector *   m_screenTiles  = nullptr;
  uiWindow *         m_pageStart    = nullptr;
  uiWindow *         m_screenWindows[SCREENS][SCREEN_MAX_WINDOWS];
  int                m_screenCount[SCREENS] = { };
  int                m_screen       = SCREEN_PADS;
};



////////////////////////////////////////////////////////////////////////////////////////////////////
// Application


class DrumApp : public uiApp {

  void init()
  {
    soundGenerator.setVolume(127);       // full scale
    #if FABGL_HAS_DAC
    soundGenerator.setOversampling(16);  // DAC at 352.8 kHz with noise shaping: 16 bit resolution on the 8 bit DAC
    #endif
    drums.begin(&soundGenerator);

    setStyle(&drumStyle);
    auto & dlg = appProps().dialogStyleClasses;   // message boxes
    dlg.frame    = STYLE_DIALOG;
    dlg.label    = STYLE_DIALOG_LABEL;
    dlg.button   = STYLE_BUTTON;
    dlg.textEdit = STYLE_EDIT;

    auto frame = new DrumFrame(rootWindow());
    frame->init();
    showWindow(frame, true);
    setActiveWindow(frame);
    setFocusedWindow(frame);

    setTimer(frame, 40);   // playhead, displays, pads activity
  }

} app;


extern "C" void app_main()
{
  PS2Controller.begin(PS2Preset::KeyboardPort0_MousePort1, KbdMode::GenerateVirtualKeys);

  DisplayController.begin();
  #if FABGL_HAS_VGA
  DisplayController.setResolution(VGA_640x480_60Hz);
  #else
  DisplayController.setResolution(TFT_480x320);
  #endif
  setupPalette();

  #if !FABGL_HAS_VGA
  // the touch screen moves the mouse pointer and presses the left button
  if (Touch.begin()) {
    Touch.setTransform(&DisplayController);
    Touch.attachMouse(PS2Controller.mouse());
  }
  #endif

  // adjust this to center screen in your monitor
  //DisplayController.moveScreen(20, -2);

  while (true)
    app.run(&DisplayController);
}
