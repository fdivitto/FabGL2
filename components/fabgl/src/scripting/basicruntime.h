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
 * @brief This file contains fabgl::BasicRuntime, the FabBASIC commands for the display, the keyboard, the mouse,
 *        the sound, the sprites, the files and the network
 */


#include <string.h>

#include "fabbasic.h"
#include "fabutils.h"
#include "displaycontroller.h"
#include "canvas.h"
#include "dispdrivers/display16.h"


namespace fabgl {


class Keyboard;
class Mouse;
class SoundGenerator;
class WiFiManager;
class WebServer;
class MQTTClient;
class LLMClient;
class DisplayModes;
struct BasicHardware;
struct BasicRuntimeNatives;


/**
 * @brief Runs FabBASIC programs on a display: text console, graphics, sprites, sound, keyboard, mouse, files, network
 *
 * BasicRuntime owns a fabgl::FabBasic interpreter, adds to it the commands of the library (see @ref guide_basic)
 * and implements its console: print and input use the whole screen as a text terminal, the graphics commands draw on
 * the same screen. Keyboard and mouse are read directly from the devices: when the program runs inside a uiApp,
 * disable the application input first (uiApp::enableKeyboardAndMouseEvents()).
 *
 * The program can be stopped with CTRL+C (or CTRL+PAUSE).
 *
 * Example:
 *
 *     fabgl::BasicRuntime runtime;
 *     runtime.setDisplay(&DisplayController);
 *     runtime.setPaletteDisplay(&DisplayController);
 *     runtime.setModesDisplay(&DisplayController);
 *     runtime.setKeyboard(PS2Controller.keyboard());
 *     if (runtime.compile("for i = 1 to 10\n  circle 320, 240, i * 20, i\nnext\n"))
 *       runtime.run();
 *     else
 *       printf("Error at line %d: %s\n", runtime.basic().errorLine(), runtime.basic().errorMessage());
 *
 * @ingroup scripting
 */
class BasicRuntime : public BasicHost {

  friend struct BasicRuntimeNatives;

public:

  BasicRuntime();

  ~BasicRuntime();

  /** @brief The interpreter (to add more commands, call subs and functions, read globals...) */
  FabBasic & basic()                           { return m_basic; }

  /** @brief Sets the display (required) */
  void setDisplay(BitmappedDisplayController * display);

  /** @brief The display (while the program uses another screen mode it may not be the one of setDisplay()) */
  BitmappedDisplayController * display()       { return m_display; }

  /** @brief The canvas used by the program. It is another object after a change of the screen mode: don't keep it */
  Canvas * canvas()                            { return m_canvas; }

  /**
   * @brief Sets the keyboard (input, inkey, getkey, keydown, CTRL+C)
   *
   * The keyboard must have the virtual keys queue (KbdMode::CreateVirtualKeysQueue in PS2Controller::begin()). With a
   * uiApp detach it first (uiApp::enableKeyboardAndMouseEvents(false)): begin() empties the queue.
   */
  void setKeyboard(Keyboard * keyboard)        { m_keyboard = keyboard; }

  /** @brief Sets the mouse (mouse, mousex, mousey, mouseb) */
  void setMouse(Mouse * mouse)                 { m_mouse = mouse; }

  /** @brief Sets the sound generator (sound, play, beep) */
  void setSoundGenerator(SoundGenerator * sound) { m_sound = sound; }

  /** @brief Sets the network manager (wifi, httpget, download, webstart, mqttconnect, llmask). Without it the network commands fail */
  void setWiFiManager(WiFiManager * wifi)      { m_wifi = wifi; }

  /**
   * @brief Enables the palette command on a paletted display
   *
   * @param display A display with setPaletteItem() (VGA16Controller, Display16Controller...)
   */
  template <typename DisplayController>
  void setPaletteDisplay(DisplayController * display) {
    onSetPalette = [display](int index, RGB888 const & color) { display->setPaletteItem(index, color); };
    m_paletteSize = display->colorsCount();
  }

  #if FABGL_HAS_VGA || FABGL_HAS_TFT
  /**
   * @brief Enables the screen command: the program can change the resolution and the number of colors
   *
   * end() goes back to the starting mode. The display loses its content then: draw it again. See fabgl::DisplayModes.
   *
   * @param display The display given to setDisplay()
   */
  void setModesDisplay(Display16Controller * display);

  /**
   * @brief Like setModesDisplay(), with a DisplayModes object shared with the application
   *
   * The program starts with the mode in use at begin(), whatever it is, and end() goes back to it: the monitor
   * has to synchronize again only if the program changes the mode. If the mode has been changed by the program,
   * DisplayModes::display() may be another object after end().
   *
   * @param modes The screen modes. It must live as long as this object, or until the next call
   */
  void setDisplayModes(DisplayModes * modes);
  #endif

  /** @brief Number of colors of the current screen mode (screencolors) */
  int screenColors();

  /**
   * @brief Sets the folder of the relative file paths (default "/SD")
   *
   * @param path The folder
   */
  void setBasePath(char const * path);

  /** @brief The current folder of the relative file paths (chdir changes it while the program runs) */
  char const * currentDirectory()              { return m_curDir; }

  /**
   * @brief Sets the console font (default: 9x15 on screens of at least 400 lines, 6x10 below 280 lines, else 8x13)
   *
   * @param font A fixed width font, nullptr = default
   */
  void setConsoleFont(FontInfo const * font)   { m_userConsoleFont = font; }

  /**
   * @brief Sets the character set of the text sent to onOutput when the screen is not used (default 1252)
   *
   * Used to convert the texts received from the network (llmask...) and typed with the keyboard. On the screen it is
   * the one of the console font.
   *
   * @param codepage 437 or 1252, see FontInfo::codepage of the font that shows the text
   */
  void setOutputCodePage(int codepage)         { m_outputCodePage = codepage; }

  /**
   * @brief Compiles a program
   *
   * @param source The program text
   *
   * @return True on success, otherwise see FabBasic::errorMessage(), FabBasic::errorLine(), FabBasic::errorColumn()
   */
  bool compile(char const * source)            { return m_basic.compile(source); }

  /**
   * @brief Runs the compiled program from the start until it ends, stops or fails (blocking)
   *
   * Calls begin(), runs the program and calls end().
   *
   * @return The result: on BasicResult::Error see FabBasic::errorMessage() and FabBasic::errorLine()
   */
  BasicResult run();

  /**
   * @brief Prepares the screen and the devices: clears the screen, sets the default colors and palette
   *
   * Called by run(). Call it directly to use FabBasic::run() or FabBasic::call() step by step.
   *
   * @param screen If false the screen is not touched (neither here nor by end()): for code that doesn't use the
   *   screen (see FabBasic::usedNativeFlags() and FabBasic::graphicsOff()) whose output goes to onOutput
   * @param keepFolder If true the current folder (chdir) of the previous run is kept, for example for statements run
   *   with FabBasic::execute()
   */
  void begin(bool screen = true, bool keepFolder = false);

  /**
   * @brief Releases what the program used: sprites, sounds, mouse pointer, files; restores the default palette
   *
   * Called by run().
   */
  void end();

  /**
   * @brief Writes text to the console
   *
   * @param text The text
   */
  void print(char const * text)                { write(text, (int) strlen(text)); }

  /**
   * @brief Waits for a key (blocking) and returns its virtual key
   *
   * @return The pressed key, VK_NONE if the program has been stopped
   */
  VirtualKey waitKey();

  /** @brief True when the program has been stopped with CTRL+C */
  bool breakPressed();

  /** @brief Shows the sprites moved by the program (done also by poll() and by the waiting commands) */
  void updateSprites();

  /**
   * @brief Called by palette: sets a palette entry of the display (see setPaletteDisplay())
   */
  Delegate<int, RGB888 const &> onSetPalette;

  /**
   * @brief When set, the text of the console (print, files, error messages...) goes to this function instead of
   * the screen
   *
   * Parameters: the text and its length. Used by the IDE of the FabBASIC app for its Immediate pane.
   */
  Delegate<char const *, int> onOutput;

  /**
   * @brief When set, input and line input read the line with this function instead of the console editor
   *
   * Parameters: the buffer, its size and a pointer to the result (set it to true when a line has been read, leave it
   * false to stop the program). Used with onOutput.
   */
  Delegate<char *, int, bool *> onReadLine;

  /** @brief When set, cls calls this function instead of clearing the screen (used with onOutput) */
  Delegate<> onClear;

  /**
   * @brief Called while the program runs: by poll() and inside the waits (delay, input, getkey, network...)
   *
   * Called often (up to thousands of times per second): use it to show the text of onOutput from time to time.
   */
  Delegate<> onPoll;


  // BasicHost

  /** @brief Writes text on the console */
  void write(char const * text, int length) override;

  /** @brief Reads a line with an editor on the console */
  bool readLine(char * buffer, int size) override;

  /** @brief Refreshes the sprites, yields to the other tasks and checks CTRL+C */
  bool poll() override;

  /** @brief Relative paths are relative to the current folder */
  void resolvePath(char const * path, char * buffer, int size) override;


  /** @brief Maximum number of sprites */
  static constexpr int MaxSprites = 32;

  /** @brief Maximum number of bitmaps */
  static constexpr int MaxBitmaps = 64;

private:

  void registerNatives();

  // screen
  void setupScreen();
  void removeSprites();
  void setMousePointer(bool value);
  bool changeMode(int width, int height, int colors);
  void setupConsole(FontInfo const * font);
  void drawText(int x, int y, char const * text, RGB888 const & color);
  void drawScaledGlyph(int x, int y, int width, uint8_t const * data);

  // console
  void consoleNewLine();
  void consolePutChar(char c);
  void consoleScroll();
  void consoleClear();
  void consoleCursor(bool show);

  // canvas state cache
  void setPen(RGB888 const & color);
  void setBrush(RGB888 const & color);
  void setFillBackground(bool value);
  void invalidateCanvasState();
  RGB888 color(BasicValue const & value);

  bool waitMS(int ms);
  void serviceNetwork();
  bool getKey(VirtualKeyItem * item, int timeOutMS);
  void resetDefaultPalette();

  FabBasic                     m_basic;
  BitmappedDisplayController * m_display;
  Canvas *                     m_canvas;
  Keyboard *                   m_keyboard;
  bool                         m_screenOn;      // begin(true): end() restores the screen
  Mouse *                      m_mouse;
  SoundGenerator *             m_sound;
  WiFiManager *                m_wifi;
  WebServer *                  m_web;           // created by webstart, deleted by end()
  MQTTClient *                 m_mqtt;          // created by mqttconnect, deleted by end()
  LLMClient *                  m_llm;           // created by the llm commands, deleted by end()
  DisplayModes *               m_modes;         // nullptr: the screen mode can't be changed
  bool                         m_ownModes;      // m_modes created by setModesDisplay()
  int                          m_startWidth;    // screen mode at begin()
  int                          m_startHeight;
  int                          m_startColors;
  BasicHardware *              m_hw;            // GPIO/PWM/I2C/SPI state, released by end()
  int                          m_paletteSize;
  int                          m_outputCodePage;
  int                          m_codePage;      // of the strings of the program: the one of the font that shows them

  // console
  FontInfo const *             m_userConsoleFont;
  FontInfo const *             m_consoleFont;
  int                          m_cols;
  int                          m_rows;
  int                          m_row;
  int                          m_col;
  RGB888                       m_fg;
  RGB888                       m_bg;

  // graphics
  RGB888                       m_penColor;
  RGB888                       m_brushColor;
  FontInfo const *             m_textFont;
  int                          m_textScale;     // text is drawn m_textScale times larger

  // canvas state cache
  RGB888                       m_canvasPen;
  RGB888                       m_canvasBrush;
  int8_t                       m_canvasFill;    // -1 unknown
  bool                         m_canvasPenValid;
  bool                         m_canvasBrushValid;

  // sprites
  Sprite                       m_sprites[MaxSprites];
  Bitmap *                     m_bitmaps[MaxBitmaps];
  int                          m_spritesCount;
  bool                         m_spritesDirty;
  bool                         m_mouseOn;

  int64_t                      m_lastYield;
  int64_t                      m_lastNetService;
  int                          m_httpStatus;
  char                         m_curDir[128];
  char                         m_basePath[64];
};


} // end of namespace
