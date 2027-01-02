/*
  Created by Fabrizio Di Vittorio (fdivitto2013@gmail.com) - <http://www.fabgl.com>
  Copyright (c) 2019-2027 Fabrizio Di Vittorio.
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
 * @brief FabTouch: application, themes and display outputs
 */


#include <stdint.h>
#include <functional>
#include <vector>

#include "ftrender.h"
#include "ftwidget.h"
#include "ftvalue.h"
#include "ftcontrols.h"
#include "ftscreen.h"


namespace fabgl {
namespace touch {


/** @addtogroup touch
 *  @{ */


class Layer;
class KeyboardLayer;
struct KeyboardLayout;


/** @brief Colors of a theme (0xRRGGBB), in the order of Role */
struct Palette {
  uint32_t colors[(int) Role::Count];
};


/** @brief A theme: colors for the TFT displays and for the VGA (only 00, 55, AA, FF for each channel), shapes */
struct Theme {
  char const * name;
  Palette      tft;
  Palette      vga;
  uint8_t      radius;      // units
  float        border;      // width in units, 0 = none
  float        borderVGA;

  // around the cards, only on the TFT displays
  struct {
    uint8_t  blur;          // units
    uint8_t  offset;        // moved down, in units
    uint8_t  strength;      // 0..32, 0 = none
    bool     glow;          // light of the accent color instead of a shadow
    uint32_t color;
  } shadow;
};


/** @brief Included themes */
struct Themes {
  static Theme const Midnight;     /**< Dark and soft */
  static Theme const Porcelain;    /**< Light, with shadows */
  static Theme const Studio;       /**< Audio device: warm gray and amber */
  static Theme const Neon;         /**< Black, with luminous borders */
  static Theme const Paper;        /**< Warm paper */
  static Theme const Contrast;     /**< Maximum readability */

  static constexpr int Count = 6;

  /** @brief Theme by number, 0..Count-1 */
  static Theme const & get(int index);
};


/** @brief Course of an animation (see App::animate()) */
enum class Ease : uint8_t { Linear, In, Out, InOut };


/**
 * @brief A display: receives the picture in finished strips, never half drawn controls
 */
class Output {

public:

  virtual ~Output() { }

  virtual int width() = 0;
  virtual int height() = 0;

  /** @brief Pixels for each unit: 1 on a 480x320 display */
  virtual float scale() = 0;

  /** @brief True when the display has the colors of the VGA */
  virtual bool isVGA()                        { return false; }

  /** @brief Areas to draw start at multiples of this size, and their size is a multiple too */
  virtual Size grid()                         { return Size { 2, 1 }; }

  /** @brief True when the display can move the rows of an area by itself (see beginFrame()) */
  virtual bool canScroll(Area const & area)   { (void) area; return false; }

  /** @brief Waits until a new frame can be drawn. The input received meanwhile is still used for that frame */
  virtual void wait()                         { }

  /**
   * @brief Called before the strips of a frame
   *
   * @param areas What is going to be sent
   * @param count Number of areas
   * @param motion What the display has to move before. motion.dy = 0: nothing
   */
  virtual void beginFrame(Area const * areas, int count, Motion const & motion)  { (void) areas; (void) count; (void) motion; }

  /** @brief Returns a free buffer for a strip and its size in pixels */
  virtual RGB565 * buffer(int * pixels) = 0;

  /** @brief Shows the strip drawn in the last buffer */
  virtual void push(Area const & area, RGB565 * pixels) = 0;

  virtual void endFrame()                     { }

  /** @brief Called when the theme changes. colors = the 16 colors to use on a VGA, packed as 0bBBGGRR */
  virtual void setPalette(uint8_t const * colors, int count)  { (void) colors; (void) count; }

  /** @brief Identifies the running task */
  virtual void * currentTask()                { return nullptr; }

  /** @brief Time in microseconds */
  virtual int64_t micros() = 0;
};


/** @brief Kind of a touch */
enum class TouchAction : uint8_t { Down, Move, Up };


/** @brief Performance counters (see App::stats()) */
struct Stats {
  uint32_t frames;       /**< Frames with something to draw */
  uint32_t pixels;       /**< Pixels sent */
  uint32_t strips;
  uint32_t drawUS;       /**< Time spent drawing the strips */
  uint32_t sendUS;       /**< Time spent waiting for the buffers and sending */
  uint32_t maxFrameUS;
  uint32_t inputs;       /**< Frames drawn after an input event */
  uint32_t latencyUS;    /**< Sum of the times from the input event to the end of the frame */
  uint32_t maxLatencyUS;
};


/**
 * @brief A FabTouch application
 *
 * Example:
 *
 *     using namespace fabgl::touch;
 *
 *     static App app;
 *     app.begin();
 *     auto & page = app.page();
 *     page.add<Label>("Volume", TextStyle::Title);
 *     page.add<Slider>(0, 100, 60).onChange([] (int value) { printf("%d\n", value); });
 *     app.run();
 */
class App {

public:

  App();
  ~App();

  /** @brief The running application */
  static App * instance()                     { return s_instance; }

  /** @brief Detects the board, starts the display and the input devices. False if there isn't enough memory */
  bool begin();

  /**
   * @brief Shows the page and processes the input. Never returns
   *
   * It works in a task of its own, on the best core for the display: the callbacks of the controls are called there.
   */
  void run();

  /** @brief Calls a function in the task of run(). It can be used by every task. False if the queue is full */
  bool post(std::function<void()> function);

  /** @brief Uses a display made by the application, instead of begin() */
  void setOutput(Output * output);

  Output * output()                           { return m_output; }

  /** @brief The page on the screen */
  Page & page();

  int width() const                           { return m_width; }
  int height() const                          { return m_height; }

  /** @brief True on the larger displays (640 pixels or more): there is room for one more column */
  bool wide() const                           { return m_width >= 600; }

  /** @brief Converts units to pixels */
  int dp(float units) const                   { return (int) (units * m_scale + .5f); }

  /** @brief True when the display has the colors of the VGA */
  bool isVGA() const                          { return m_output && m_output->isVGA(); }

  /**
   * @brief Changes the theme, also while the application is running. On the TFT displays the colors change gradually
   *
   * @param theme One of Themes, or a theme of the application
   * @param accent Accent color (0xRRGGBB) instead of the one of the theme
   */
  void setTheme(Theme const & theme, uint32_t accent = ThemeAccent);

  static constexpr uint32_t ThemeAccent = 0xffffffff;

  Theme const & theme() const                 { return *m_theme; }
  RGB565 color(Role role) const               { return m_colors[(int) role]; }
  Font const & font(TextStyle style) const    { return *m_fonts[(int) style]; }

  RGB565 shadowColor() const;

  /** @brief Black or white: the one that can be read over a color */
  static RGB565 textOn(RGB565 color);

  /**
   * @brief Opens something over the page: Dialog, Menu, BottomSheet, Drawer
   *
   * It is deleted after it is closed.
   *
   * Example:
   *
   *     auto & d = app.show<Dialog>("Delete the file?", "It can't be undone.");
   *     d.addButton("Cancel");
   *     d.addButton("Delete", [] { ... });
   */
  template <typename T, typename... Args>
  T & show(Args &&... args)
  {
    auto layer = new T(std::forward<Args>(args)...);
    addLayer(layer);
    return *layer;
  }

  /**
   * @brief Shows a message at the bottom for some time. A new message replaces the previous one
   *
   * @param text Message
   * @param ms Duration
   * @param action Text of a button, nullptr = no button
   * @param onAction Called when the button is pressed
   */
  void toast(char const * text, int ms = 3000, char const * action = nullptr, std::function<void()> onAction = nullptr);

  /** @brief True while something is open over the page and takes all the input */
  bool isModal() const                        { return topModal() != nullptr; }

  /** @brief Used by the controls that show many colors: on a VGA a part of the palette is given to red, green, blue... */
  void useManyColors(bool value);

  /**
   * @brief Colors (0xRRGGBB) drawn by the controls of the application, besides the ones of the theme
   *
   * On a VGA they get a place in the palette, else they would be drawn by mixing other colors. There is room for about 6: the ones already in
   * the theme don't count. Only 00, 55, AA and FF are exact. On the other displays it does nothing.
   */
  void setExtraColors(std::vector<uint32_t> colors);

  /** @brief Time of the last frame, in milliseconds */
  uint32_t time() const                       { return m_time; }

  /** @brief Pixels that may be drawn around a widget: shadows, line of the focus */
  int spread() const                          { return m_spread; }

  /**
   * @brief Calls a function every "ms" milliseconds, in the task of run()
   *
   * every(), after(), animate() and stop() must be called from the task of run(), or before it.
   *
   * @return Number for stop()
   */
  int every(int ms, std::function<void()> function);

  /** @brief Calls a function once, after "ms" milliseconds */
  int after(int ms, std::function<void()> function);

  /**
   * @brief Calls a function at every frame, with a number that goes from 0 to 1 in "ms" milliseconds
   *
   * @param ms Duration. It follows the time: on a slow display there are less frames
   * @param step Called at least once, the last time with 1
   * @param ease Course
   * @param end Called at the end, not after a stop()
   */
  int animate(int ms, std::function<void(float)> step, Ease ease = Ease::InOut, std::function<void()> end = nullptr);

  /** @brief Stops what every(), after() and animate() started */
  void stop(int id);

  /** @brief Control with the line of the focus, nullptr when the keyboard is not being used */
  Widget * focus() const                      { return m_focusVisible ? m_focus : nullptr; }

  /** @brief Gives the focus to a control, as the keyboard does */
  void setFocus(Widget & widget)              { changeFocus(&widget, true); }

  /**
   * @brief Starts to edit a field, or ends it (nullptr). Touching a field does the same
   *
   * @param field The field that receives the characters
   * @param keyboard Shows also the keyboard on the screen, when there isn't a real one (see setPhysicalKeyboard())
   */
  void edit(TextField * field, bool keyboard = true);

  /** @brief The field being edited, or nullptr */
  TextField * editor() const                  { return m_editor; }

  /** @brief True while the keyboard is on the screen */
  bool keyboardShown() const                  { return m_keyboard; }

  /** @brief Hides the keyboard of the screen. The field is still edited with a real keyboard */
  void hideKeyboard();

  /** @brief True: a real keyboard is always there, the one on the screen is never shown. On a VGA it is set by begin() */
  void setPhysicalKeyboard(bool value)        { m_physicalKeyboard = value; }

  /**
   * @brief Keyboards for the fields, instead of KeyboardLayouts::English. They must not be deleted
   *
   * The first one is used, until the user goes to the next one with a long press on the space bar.
   */
  void setKeyboards(std::vector<KeyboardLayout const *> layouts);

  /** @brief Text of the last Copy or Cut in a field */
  std::string const & clipboard() const       { return m_clipboard; }
  void setClipboard(std::string text)         { m_clipboard = std::move(text); }

  /** @brief Called when ESC is pressed and no control has the focus */
  void onBack(std::function<void()> callback) { m_onBack = std::move(callback); }

  /**
   * @brief Shortcuts of the application: the function receives every key pressed, before the controls
   *
   * It returns true when it has used the key, which then does nothing else. It isn't called while a Dialog, a Menu... is open, nor for the
   * keys that a field being edited may need: then only for F1...F12.
   *
   * Example:
   *
   *     app.onKey([] (KeyPress const & k) {
   *       if (k.key == Key::Space && !k.repeated)
   *         play();
   *       else if (k.key == Key::F1)
   *         showHelp();
   *       else
   *         return false;
   *       return true;
   *     });
   */
  void onKey(std::function<bool(KeyPress const &)> callback)  { m_onKey = std::move(callback); }

  /** @brief Called for every key released, also while a Dialog is open: for the keys that do something as long as they are held */
  void onKeyUp(std::function<void(KeyPress const &)> callback)  { m_onKeyUp = std::move(callback); }

  /** @brief The finger (0 or 1) that is calling pressed(), moved() or released() of a control. The mouse is 0 */
  int finger() const                          { return m_finger; }

  /** @brief Position on the screen of the touch, long press, right click or mouse wheel that is calling a function */
  int eventX() const                          { return m_eventX; }
  int eventY() const                          { return m_eventY; }

  /** @brief True when the calling task may use the widgets */
  bool inTask() const                         { return !m_output || !m_task || m_output->currentTask() == m_task; }

  Stats stats() const                         { return m_stats; }
  void resetStats()                           { m_stats = Stats(); }

  // --- used by run() and by the tests

  /** @brief Processes a touch. finger = 0 or 1 */
  void touch(int finger, TouchAction action, int x, int y, uint32_t timeMS);

  /** @brief Shows and moves the mouse pointer */
  void movePointer(int x, int y);

  /** @brief Hides the mouse pointer until it moves again */
  void hidePointer();

  /** @brief Right button of the mouse: the same as a long press */
  void contextClick(int x, int y);

  /** @brief Processes a key. shift = the arrows select the text */
  void key(Key key, bool down, bool shift = false);

  /** @brief Gives a key to the function of onKey(). True when it has been used: key() and type() must not be called */
  bool shortcut(KeyPress const & press);

  /** @brief Gives a key that has been released to the function of onKeyUp() */
  void keyUp(KeyPress const & press);

  /** @brief Processes the characters (UTF-8) typed with a real keyboard */
  void type(char const * text);

  /** @brief Processes the mouse wheel */
  void wheel(int x, int y, int delta);

  /** @brief Runs the animations and draws what changed. Returns true while something is moving */
  bool frame(uint32_t timeMS);

  /** @brief Milliseconds from the last frame() to the next timer, -1 = no timer */
  int nextTimer() const;


private:

  friend class Widget;
  friend class Scroll;
  friend class ValueBase;
  friend class Layer;
  friend class Pager;
  friend class TextField;
  friend class Keyboard;
  friend class ListView;

  struct Open {
    Layer *  layer;
    Widget * focus;              // control that had the focus before
  };

  struct Finger {
    bool     active    = false;
    bool     scrolling = false;
    Widget * target    = nullptr;
    Scroll * scroller  = nullptr;
    int      startX = 0, startY = 0;
    int      x = 0, y = 0;
    float    speed = 0;          // pixels per second, vertical
    uint32_t time  = 0;
    uint32_t start = 0;          // time of the touch
    Widget * tapped = nullptr;   // widget with onTap() or onDoubleTap()
    Widget * longer = nullptr;   // widget with onLongPress()
    Widget * swiper = nullptr;   // widget with onSwipe()
    bool     swiping = false;
    Pager *  pager   = nullptr;  // container of pages moved sideways
    bool     paging  = false;
    float    speedX  = 0;
    TextField * ends = nullptr;  // field whose editing ends with a tap here
  };

  struct Timer {
    int      id;
    uint32_t period;
    uint32_t next;
    bool     started;            // "next" is valid
    bool     once;
    std::function<void()> function;
  };

  struct Tween {
    int   id;
    Ease  ease;
    float duration;              // seconds
    float time;
    std::function<void(float)> step;
    std::function<void()>      end;
  };

  void requestLayout()                        { m_layout = true; }
  void invalidate(Widget * root, Area const & area);
  void addAnimation(Widget * w)               { m_animations.push_back(w); }
  void forget(Widget * w);
  void detach(Widget * w);
  bool deliverValues();
  void wake()                                 { if (m_wake) m_wake(this); }
  void mixColors(int k);
  void runTimers();
  bool runTweens(float seconds);
  bool checkLongPress();
  void longPressed(Finger & f);
  void setHover(Widget * w);
  void changeFocus(Widget * w, bool visible);
  void collectFocusable(Widget * w, std::vector<Widget *> & list);
  Widget * nextFocus(Key key);
  bool editNext();
  void placeEditor();
  static Widget * withGesture(Widget * w, int kind);
  void addDirty(Area area);
  void addLayer(Layer * layer);
  void layerClosing(Layer * layer);
  void removeLayer(Layer * layer);
  Layer * topModal() const;
  Widget * inputRoot() const;
  Widget * hitTest(int x, int y, int reach);
  void cancelFingers();
  void showTip(Widget * w);
  void hideTip();
  bool rowsFree(Scroll * s, Area const & region);
  Scroll * keyScroller();
  void updatePalette();
  void scrolled(Scroll * s, int dy);
  Motion takeMotion();
  void render();
  Widget * findWidget(Widget * w, int x, int y, int reach, int * best);
  Area pointerArea() const;

  // device side (ftdevice.cpp)
  static void mainTask(void * arg);
  void loop();
  void pollMouse();
  void pollKeyboard();

  static App * s_instance;

  static constexpr int MaxDirty = MaxAreas;
  static constexpr int Fingers  = 2;

  Output *       m_output = nullptr;
  Page *         m_page   = nullptr;
  Theme const *  m_theme;
  RGB565         m_colors[(int) Role::Count];
  RGB565         m_oldColors[(int) Role::Count];
  RGB565         m_newColors[(int) Role::Count];
  float          m_themeTime = 1;            // 0..1, change of the colors
  bool           m_drawn  = false;
  int            m_spread = 0;
  Font const *   m_fonts[5];
  float          m_scale  = 1;
  int            m_width  = 0;
  int            m_height = 0;
  bool           m_layout = true;
  Area           m_dirty[MaxDirty];
  int            m_dirtyCount = 0;
  Scroll *       m_scroller      = nullptr;  // container whose rows are moved by the display in this frame
  int            m_scrollDY      = 0;
  bool           m_scrollRedraw  = false;    // this frame can't use the movement of the rows
  Area           m_drawnPointer;
  std::vector<Widget *> m_animations;
  Finger         m_fingers[Fingers];
  bool           m_pointerVisible = false;
  int            m_pointerX = 0;
  int            m_pointerY = 0;
  uint32_t       m_time    = 0;
  bool           m_running = false;    // the time of the last frame is valid
  Stats          m_stats   = Stats();
  void *         m_queue   = nullptr;  // QueueHandle_t
  bool           m_mouseDown  = false;
  bool           m_mouseRight = false;
  void *         m_task    = nullptr;  // task that may use the widgets
  void           (* m_wake)(App *) = nullptr;
  std::vector<Widget *> m_trash;       // removed widgets, deleted before the next frame
  std::vector<Timer>    m_timers;
  std::vector<Tween>    m_tweens;
  int            m_nextId  = 1;
  Widget *       m_hover   = nullptr;
  Widget *       m_focus   = nullptr;
  bool           m_focusVisible = false;
  bool           m_enterDown    = false;
  Widget *       m_lastTapped   = nullptr;   // for the double tap
  uint32_t       m_lastTapTime  = 0;
  std::function<void()> m_onBack;
  std::function<bool(KeyPress const &)> m_onKey;
  std::function<void(KeyPress const &)> m_onKeyUp;
  int            m_finger = 0;
  int            m_eventX = 0, m_eventY = 0;
  int            m_lastKey = -1;       // real keyboard: the last key pressed, to know when it is held
  std::vector<Open> m_layers;          // open over the page, the last one is on top
  Layer *        m_focusLayer = nullptr;     // the keyboard is in use: the focus goes to its first control
  Layer *        m_toast   = nullptr;
  Layer *        m_tip     = nullptr;
  int            m_tipTimer   = 0;
  int            m_manyColors = 0;
  std::vector<uint32_t> m_extraColors;
  TextField *    m_editor     = nullptr;
  KeyboardLayer * m_keyboard  = nullptr;
  Scroll *       m_insetScroll = nullptr;    // container with a part under the keyboard
  Layer *        m_insetLayer  = nullptr;
  bool           m_placeEditor = false;
  bool           m_keepEditing = false;      // something is being opened for the field
  bool           m_physicalKeyboard = false;
  int            m_caretTimer  = 0;
  std::string    m_clipboard;
  std::vector<KeyboardLayout const *> m_keyboards;
  KeyboardLayout const * m_language = nullptr;      // chosen by the user among them
};


/** @} */


} } // end of namespaces
