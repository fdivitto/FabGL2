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


#include "freertos/FreeRTOS.h"
#include "freertos/timers.h"

#include <string.h>
#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <limits.h>

#include "fabutils.h"
#include "fabui.h"
#include "canvas.h"
#include "devdrivers/mouse.h"
#include "devdrivers/keyboard.h"
#include "images/bitmaps.h"
#if FABGL_HAS_TFT
#include "devdrivers/touchscreen.h"
#endif
#if FABGL_HAS_VGA || FABGL_HAS_TFT
#include "dispdrivers/display16.h"
#endif



#pragma GCC optimize ("O2")



#define DUMPEVENTS 0


namespace fabgl {



// debug only!
#if DUMPEVENTS
void dumpEvent(uiEvent * event)
{
  static int idx = 0;
  static const char * TOSTR[] = { "UIEVT_NULL", "UIEVT_DEBUGMSG", "UIEVT_APPINIT", "UIEVT_GENPAINTEVENTS", "UIEVT_PAINT", "UIEVT_ACTIVATE",
                                  "UIEVT_DEACTIVATE", "UIEVT_MOUSEMOVE", "UIEVT_MOUSEWHEEL", "UIEVT_MOUSEBUTTONDOWN",
                                  "UIEVT_MOUSEBUTTONUP", "UIEVT_SETPOS", "UIEVT_SETSIZE", "UIEVT_RESHAPEWINDOW",
                                  "UIEVT_MOUSEENTER", "UIEVT_MOUSELEAVE", "UIEVT_MAXIMIZE", "UIEVT_MINIMIZE", "UIEVT_RESTORE",
                                  "UIEVT_SHOW", "UIEVT_HIDE", "UIEVT_SETFOCUS", "UIEVT_KILLFOCUS", "UIEVT_KEYDOWN", "UIEVT_KEYUP", "UIEVT_KEYTYPE",
                                  "UIEVT_TIMER", "UIEVT_CLICK", "UIEVT_DBLCLICK", "UIEVT_EXITMODAL", "UIEVT_DESTROY", "UIEVT_CLOSE",
                                  "UIEVT_QUIT", "UIEVT_CREATE", "UIEVT_CHILDSETFOCUS", "UIEVT_CHILDKILLFOCUS"
                                };
  printf("#%d ", idx++);
  printf(TOSTR[event->id]);
  if (event->dest && event->dest->objectType().uiFrame && ((uiFrame*)(event->dest))->title())
    printf(" dst=\"%s\"(%p) ", ((uiFrame*)(event->dest))->title(), event->dest);
  else
    printf(" dst=%p ", event->dest);
  if (event->dest) {
    auto ot = event->dest->objectType();
    printf("[");
    if (ot.uiApp) printf("uiApp ");
    if (ot.uiEvtHandler) printf("uiEvtHandler ");
    if (ot.uiWindow) printf("uiWindow ");
    if (ot.uiFrame) printf("uiFrame ");
    if (ot.uiControl) printf("uiControl ");
    if (ot.uiScrollableControl) printf("uiScrollableControl ");
    if (ot.uiButton) printf("uiButton ");
    if (ot.uiTextEdit) printf("uiTextEdit ");
    if (ot.uiLabel) printf("uiLabel ");
    if (ot.uiStaticLabel) printf("uiStaticLabel ");
    if (ot.uiImage) printf("uiImage ");
    if (ot.uiPanel) printf("uiPanel ");
    if (ot.uiPaintBox) printf("uiPaintBox ");
    if (ot.uiCustomListBox) printf("uiCustomListBox ");
    if (ot.uiListBox) printf("uiListBox ");
    if (ot.uiFileBrowser) printf("uiFileBrowser ");
    if (ot.uiComboBox) printf("uiComboBox ");
    if (ot.uiCheckBox) printf("uiCheckBox ");
    if (ot.uiSlider) printf("uiSlider ");
    if (ot.uiColorListBox) printf("uiColorListBox ");
    if (ot.uiCustomComboBox) printf("uiCustomComboBox ");
    if (ot.uiColorBox) printf("uiColorBox ");
    if (ot.uiColorComboBox) printf("uiColorComboBox ");
    if (ot.uiProgressBar) printf("uiProgressBar ");
    if (ot.uiSplitButton) printf("uiSplitButton ");
    if (ot.uiSimpleMenu) printf("uiSimpleMenu ");
    printf("] ");
  }
  switch (event->id) {
    case UIEVT_DEBUGMSG:
      printf(event->params.debugMsg);
      break;
    case UIEVT_MOUSEMOVE:
      printf("X=%d Y=%d", event->params.mouse.status.X, event->params.mouse.status.Y);
      break;
    case UIEVT_MOUSEWHEEL:
      printf("delta=%d", event->params.mouse.status.wheelDelta);
      break;
    case UIEVT_MOUSEBUTTONDOWN:
    case UIEVT_MOUSEBUTTONUP:
    case UIEVT_DBLCLICK:
      printf("btn=%d", event->params.mouse.changedButton);
      break;
    case UIEVT_PAINT:
    case UIEVT_GENPAINTEVENTS:
    case UIEVT_RESHAPEWINDOW:
      printf("rect=%d,%d,%d,%d", event->params.rect.X1, event->params.rect.Y1, event->params.rect.X2, event->params.rect.Y2);
      break;
    case UIEVT_SETPOS:
      printf("pos=%d,%d", event->params.pos.X, event->params.pos.Y);
      break;
    case UIEVT_SETSIZE:
      printf("size=%d,%d", event->params.size.width, event->params.size.height);
      break;
    case UIEVT_KEYDOWN:
    case UIEVT_KEYUP:
    case UIEVT_KEYTYPE:
      #ifdef FABGLIB_HAS_VirtualKeyO_STRING
      printf("VK=%s ", Keyboard::virtualKeyToString(event->params.key.VK));
      if (event->params.key.LALT) printf(" +LALT");
      if (event->params.key.RALT) printf(" +RALT");
      if (event->params.key.CTRL) printf(" +CTRL");
      if (event->params.key.SHIFT) printf(" +SHIFT");
      if (event->params.key.GUI) printf(" +GUI");
      #endif
      break;
    case UIEVT_TIMER:
      printf("handle=%p", event->params.timerHandle);
      break;
    default:
      break;
  }
  printf("\n");
}
#endif



////////////////////////////////////////////////////////////////////////////////////////////////////
// uiObject


uiObject::uiObject()
{
}


uiObject::~uiObject()
{
}


// uiObject
////////////////////////////////////////////////////////////////////////////////////////////////////



////////////////////////////////////////////////////////////////////////////////////////////////////
// uiEvtHandler


uiEvtHandler::uiEvtHandler(uiApp * app)
  : m_app(app)
{
  objectType().uiEvtHandler = true;
}


uiEvtHandler::~uiEvtHandler()
{
  if (m_app)
    m_app->killEvtHandlerTimers(this);
}


void uiEvtHandler::processEvent(uiEvent * event)
{
  switch (event->id) {

    default:
      break;

  }
}


// uiEvtHandler
////////////////////////////////////////////////////////////////////////////////////////////////////



////////////////////////////////////////////////////////////////////////////////////////////////////
// uiApp


uiApp::uiApp()
  : uiEvtHandler(nullptr),
    m_rootWindow(nullptr),
    m_activeWindow(nullptr),
    m_focusedWindow(nullptr),
    m_lastFocusedWindow(nullptr),
    m_capturedMouseWindow(nullptr),
    m_freeMouseWindow(nullptr),
    m_modalWindow(nullptr),
    m_combineMouseMoveEvents(false),
    m_keyDownHandler(nullptr),
    m_caretWindow(nullptr),
    m_caretTimer(nullptr),
    m_caretInvertState(-1),
    m_caretMoveTimeMS(0),
    m_caretRestoreAfterPaint(false),
    m_lastMouseUpTimeMS(0),
    m_style(nullptr),
    m_touchScreen(nullptr),
    m_touchWindow{ nullptr, nullptr },
    m_touchDownTimeMS{ 0, 0 },
    m_mouseFinger(-1),
    m_pointerHidden(false),
    m_cursor(CursorName::CursorPointerSimpleReduced),
    m_lastTapWindow(nullptr),
    m_lastTapTimeMS(0)
{
  objectType().uiApp = true;
  setApp(this);
  m_eventsQueue  = nullptr;
  m_asyncRunWait = nullptr;
}


uiApp::~uiApp()
{
}


int uiApp::run(BitmappedDisplayController * displayController, Keyboard * keyboard, Mouse * mouse)
{
  m_displayController = displayController;
  m_displayColors     = displayController->colorsCount();

  m_canvas = new Canvas(m_displayController);

  m_keyboard = keyboard;
  m_mouse    = mouse;
  if (PS2Controller::initialized()) {
    // get default keyboard and mouse from the PS/2 controller
    if (m_keyboard == nullptr)
      m_keyboard = PS2Controller::keyboard();
    if (m_mouse == nullptr)
      m_mouse = PS2Controller::mouse();
  }

  m_eventsQueue = xQueueCreate(FABGLIB_UI_EVENTS_QUEUE_SIZE, sizeof(uiEvent));

  // touch screen: started by beginTouchScreen() (or set by setTouchScreen()). The pointer stays hidden until a mouse moves
  #if FABGL_DISPLAY16_IS_TFT
  if (m_touchScreen == nullptr)
    m_touchScreen = touchScreen();
  #endif
  m_touchWindow[0] = m_touchWindow[1] = nullptr;
  m_mouseFinger   = -1;
  m_lastTapWindow = nullptr;
  m_pointerHidden = m_touchScreen != nullptr;
  #if FABGL_HAS_TFT
  if (m_touchScreen)
    m_touchScreen->attachApp(this);
  #endif

  // setup absolute events from mouse
  if (m_mouse && m_mouse->isMouseAvailable())
    m_mouse->setupAbsolutePositioner(m_canvas->getWidth(), m_canvas->getHeight(), false, m_displayController, this);

  // setup keyboard
  if (m_keyboard)
    m_keyboard->setUIApp(this);

  // root window always stays at 0, 0 and cannot be moved
  m_rootWindow = new uiFrame(nullptr, "", Point(0, 0), Size(m_canvas->getWidth(), m_canvas->getHeight()), false);
  m_rootWindow->setApp(this);

  m_rootWindow->windowStyle().borderSize     = 0;
  m_rootWindow->frameStyle().backgroundColor = RGB888(255, 255, 255);

  m_rootWindow->frameProps().resizeable = false;
  m_rootWindow->frameProps().moveable   = false;

  // setup mouse cursor (otherwise it has to wait mouse first moving to show mouse pointer)
  if (m_mouse && m_mouse->isMouseAvailable())
    setMouseCursor(m_rootWindow->windowStyle().defaultCursor);

  // avoid slow paint on low resolutions
  m_displayController->enableBackgroundPrimitiveTimeout(false);

  m_lastUserActionTimeMS = (int) (esp_timer_get_time() / 1000);

  showWindow(m_rootWindow, true);

  m_activeWindow = m_rootWindow;

  // generate UIEVT_APPINIT event
  uiEvent evt = uiEvent(this, UIEVT_APPINIT);
  postEvent(&evt);

  int exitCode = 0;

  // dispatch events
  while (true) {
    uiEvent event;
    if (getEvent(&event, -1)) {

      preprocessEvent(&event);

      #if DUMPEVENTS
      printf("run(): ");
      dumpEvent(&event);
      #endif

      if (event.dest)
        event.dest->processEvent(&event);

      postprocessEvent(&event);

      if (event.id == UIEVT_QUIT) {
        exitCode = event.params.exitCode;
        break;
      }
    }
  }

  killEvtHandlerTimers(this);

  // stop the touch screen events before the queue is deleted
  #if FABGL_HAS_TFT
  if (m_touchScreen)
    m_touchScreen->attachApp(nullptr);
  #endif

  showCaret(nullptr);

  m_displayController->holdPrimitives(false);
  m_displayController->setMouseCursor(nullptr);

  if (m_rootWindow->frameProps().fillBackground) {
    m_canvas->setBrushColor(m_rootWindow->frameStyle().backgroundColor);
    m_canvas->clear();
  }

  delete m_rootWindow;
  m_rootWindow = nullptr;

  if (m_keyboard)
    m_keyboard->setUIApp(nullptr);

  if (m_mouse && m_mouse->isMouseAvailable())
    m_mouse->terminateAbsolutePositioner();

  vQueueDelete(m_eventsQueue);
  m_eventsQueue = nullptr;

  delete m_canvas;
  m_canvas = nullptr;

  return exitCode;
}


void uiApp::asyncRunTask(void * arg)
{
  auto app = (uiApp*)arg;
  app->run(app->m_displayController, app->m_keyboard, app->m_mouse);
  if (app->m_asyncRunWait)
    xSemaphoreGive(app->m_asyncRunWait);
  vTaskDelete(NULL);
}


uiApp & uiApp::runAsync(BitmappedDisplayController * displayController, int taskStack, Keyboard * keyboard, Mouse * mouse)
{
  m_displayController = displayController;
  m_keyboard          = keyboard;
  m_mouse             = mouse;
  // created here: if it were created by joinAsyncRun() a fast quitting app would never signal it
  if (m_asyncRunWait)
    vSemaphoreDelete(m_asyncRunWait);
  m_asyncRunWait      = xSemaphoreCreateBinary();

  if (CoreUsage::busiestCore() == -1)
    xTaskCreate(&asyncRunTask, "", taskStack, this, 5, nullptr);
  else
    xTaskCreatePinnedToCore(&asyncRunTask, "", taskStack, this, 5, nullptr, CoreUsage::quietCore());

  return *this;
}


void uiApp::joinAsyncRun()
{
  if (!m_asyncRunWait)
    return;
  xSemaphoreTake(m_asyncRunWait, portMAX_DELAY);
  vSemaphoreDelete(m_asyncRunWait);
  m_asyncRunWait = nullptr;
}


void uiApp::processEvents()
{
  uiEvent event;
  while (getEvent(&event, 0)) {

    preprocessEvent(&event);

    #if DUMPEVENTS
    printf("processEvents(): ");
    dumpEvent(&event);
    #endif

    if (event.dest)
      event.dest->processEvent(&event);

    postprocessEvent(&event);
  }
}


void uiApp::quit(int exitCode)
{
  for (auto child = m_rootWindow->lastChild(); child; child = child->prev())
    destroyWindow(child);
  uiEvent evt = uiEvent(nullptr, UIEVT_QUIT);
  evt.params.exitCode = exitCode;
  postEvent(&evt);
}


// repaints (UIEVT_GENPAINTEVENTS, that paints the windows, and UIEVT_PAINT)
static bool isPaintEvent(uiEvent const & event)
{
  return event.id == UIEVT_GENPAINTEVENTS || event.id == UIEVT_PAINT;
}


// paint events: the background drawing is held while a paint event is processed (see preprocessEvent()).
// Released after each event: between two repaints the screen shows complete windows, and a continuous sequence of
// repaints (dragging a control) doesn't stop the drawing
void uiApp::postprocessEvent(uiEvent * event)
{
  if (isPaintEvent(*event) && m_caretRestoreAfterPaint) {
    m_caretRestoreAfterPaint = false;
    if (m_caretInvertState == 0)
      blinkCaret();
  }

  if (m_appProps.holdDrawingWhilePainting && m_displayController && isPaintEvent(*event))
    m_displayController->holdPrimitives(false);

  // a finger acting as the mouse left the screen: the "pointer" is not over the window any more (no hover look)
  if (event->id == UIEVT_MOUSEBUTTONUP && event->params.mouse.fromTouch && m_freeMouseWindow && !m_capturedMouseWindow) {
    uiEvent evt = uiEvent(m_freeMouseWindow, UIEVT_MOUSELEAVE);
    postEvent(&evt);
    m_freeMouseWindow = nullptr;
  }
}


void uiApp::preprocessEvent(uiEvent * event)
{
  if (m_appProps.holdDrawingWhilePainting && m_displayController && isPaintEvent(*event))
    m_displayController->holdPrimitives(true);

  if (event->dest == nullptr) {
    // events with no destination
    switch (event->id) {
      case UIEVT_MOUSEMOVE:
      case UIEVT_MOUSEWHEEL:
      case UIEVT_MOUSEBUTTONDOWN:
      case UIEVT_MOUSEBUTTONUP:
        preprocessMouseEvent(event);
        break;
      case UIEVT_KEYDOWN:
      case UIEVT_KEYUP:
        preprocessKeyboardEvent(event);
        break;
      case UIEVT_TOUCHDOWN:
      case UIEVT_TOUCHMOVE:
      case UIEVT_TOUCHUP:
        preprocessTouchEvent(event);
        break;
      default:
        break;
    }
  } else {
    // events with destination
    switch (event->id) {
      case UIEVT_TIMER:
        if (event->params.timerHandle == m_caretTimer) {
          // a timer event queued before the last caret move must not hide the caret just shown
          if (m_caretInvertState != 1 || (int) (esp_timer_get_time() / 1000) - m_caretMoveTimeMS >= m_appProps.caretBlinkingTime / 2)
            blinkCaret();
          event->dest = nullptr;  // do not send this event to the root window
        }
        break;
      case UIEVT_PAINT:
      case UIEVT_GENPAINTEVENTS:
        // the caret is removed while the windows paint and drawn again after (postprocessEvent())
        m_caretRestoreAfterPaint = (m_caretInvertState == 1);
        blinkCaret(true);
        break;
      default:
        break;
    }
  }
  if (m_modalWindow != nullptr)
    filterModalEvent(event);
}


// decide if an event with destination to non-modal windows can pass when a modal window is active
void uiApp::filterModalEvent(uiEvent * event)
{
  if (event->dest != nullptr &&
      event->dest->objectType().uiWindow &&
      event->dest != m_modalWindow &&
      event->dest != m_activeWindow &&
      event->dest != m_focusedWindow &&
      !m_modalWindow->isChild((uiWindow*)event->dest)) {
    switch (event->id) {
      case UIEVT_MOUSEMOVE:
      case UIEVT_MOUSEWHEEL:
      case UIEVT_MOUSEBUTTONDOWN:
      case UIEVT_MOUSEBUTTONUP:
      case UIEVT_MOUSEENTER:
      case UIEVT_DBLCLICK:
        // block these events
        event->dest = nullptr;
        if (event->id == UIEVT_MOUSEENTER) {
          // a little hack to set the right mouse pointer exiting from modal window
          setMouseCursor(m_modalWindow->windowStyle().defaultCursor);
        }
        break;

      default:
        break;
    }
  }
}


// look for destination window at event X, Y coordinates, then set "dest" field and modify mouse X, Y coordinates (convert to window coordinates)
// generate UIEVT_MOUSEENTER and UIEVT_MOUSELEAVE events
void uiApp::preprocessMouseEvent(uiEvent * event)
{
  // combine a sequence of UIEVT_MOUSEMOVE events?
  if (m_combineMouseMoveEvents && event->id == UIEVT_MOUSEMOVE) {
    uiEvent nextEvent;
    while (peekEvent(&nextEvent, 0) && nextEvent.id == UIEVT_MOUSEMOVE)
      getEvent(event, -1);
  }

  m_lastUserActionTimeMS = (int) (esp_timer_get_time() / 1000);

  // a real mouse moved: show the pointer hidden by the touch screen
  if (!event->params.mouse.fromTouch && m_pointerHidden)
    showPointer(true);

  Point mousePos = Point(event->params.mouse.status.X, event->params.mouse.status.Y);

  // search for window under the mouse or mouse capturing window
  // insert UIEVT_MOUSELEAVE when mouse capture is finished over a non-capturing window
  uiWindow * oldFreeMouseWindow = m_freeMouseWindow;
  Point winMousePos = mousePos;
  if (m_capturedMouseWindow) {
    // mouse captured, just go back up to m_rootWindow
    for (uiWindow * cur = m_capturedMouseWindow; cur != m_rootWindow; cur = cur->parent())
      winMousePos = winMousePos.sub(cur->pos());
    event->dest = m_capturedMouseWindow;
    // left mouse button UP?
    if (event->id == UIEVT_MOUSEBUTTONUP && event->params.mouse.changedButton == 1) {
      // mouse up will end mouse capture, check that mouse is still inside
      if (!m_capturedMouseWindow->rect(uiOrigin::Window).contains(winMousePos)) {
        // mouse is not inside, post mouse leave and enter events
        uiEvent evt = uiEvent(m_capturedMouseWindow, UIEVT_MOUSELEAVE);
        postEvent(&evt);
        m_freeMouseWindow = oldFreeMouseWindow = nullptr;
      }
      captureMouse(nullptr);
    }
  } else {
    m_freeMouseWindow = screenToWindow(winMousePos);  // translates winMousePos
    event->dest = m_freeMouseWindow;
  }
  event->params.mouse.status.X = winMousePos.X;
  event->params.mouse.status.Y = winMousePos.Y;

  // insert UIEVT_MOUSEENTER and UIEVT_MOUSELEAVE events
  if (oldFreeMouseWindow != m_freeMouseWindow) {
    if (m_freeMouseWindow) {
      uiEvent evt = uiEvent(m_freeMouseWindow, UIEVT_MOUSEENTER);
      insertEvent(&evt);
    }
    if (oldFreeMouseWindow) {
      uiEvent evt = uiEvent(oldFreeMouseWindow, UIEVT_MOUSELEAVE);
      insertEvent(&evt);
    }
  }

  // double click?
  if (event->id == UIEVT_MOUSEBUTTONUP && event->params.mouse.changedButton == 1) {
    int curTime = (int) (esp_timer_get_time() / 1000);  // uS -> MS
    if (m_lastMouseUpPos == mousePos && curTime - m_lastMouseUpTimeMS <= m_appProps.doubleClickTime) {
      // post double click message
      uiEvent evt = *event;
      evt.id = UIEVT_DBLCLICK;
      postEvent(&evt);
    }
    m_lastMouseUpTimeMS = curTime;
    m_lastMouseUpPos    = mousePos;
  }
}


void uiApp::preprocessKeyboardEvent(uiEvent * event)
{
  m_lastUserActionTimeMS = (int) (esp_timer_get_time() / 1000);

  // keyboard events go to focused window
  if (m_focusedWindow) {
    event->dest = m_focusedWindow;
  }
  // keyboard events go also to active window (if not focused)
  if (m_focusedWindow != m_activeWindow) {
    uiEvent evt = *event;
    evt.dest = m_activeWindow;
    insertEvent(&evt);
  }
  // eventually produce UIEVT_KEYTYPE if keydown and keyup delivered to the same window
  if (event->id == UIEVT_KEYDOWN)
    m_keyDownHandler = event->dest;
  else if (event->id == UIEVT_KEYUP && m_keyDownHandler == event->dest) {
    uiEvent evt = uiEvent(event->dest, UIEVT_KEYTYPE);
    evt.params.key = event->params.key;
    postEvent(&evt);
  }
}


// Touch screen events, posted by the touch driver with screen coordinates. On UIEVT_TOUCHDOWN the finger is given to
// the touchable window under it (or one of its parents) until UIEVT_TOUCHUP. A finger that touches any other window
// becomes the mouse (left button), if no other finger is the mouse already
void uiApp::preprocessTouchEvent(uiEvent * event)
{
  int now = (int) (esp_timer_get_time() / 1000);
  m_lastUserActionTimeMS = now;

  showPointer(false);

  int   finger = event->params.touch.finger & 1;
  Point pos    = Point(event->params.touch.X, event->params.touch.Y);
  event->dest  = nullptr;

  if (event->id == UIEVT_TOUCHDOWN) {
    m_touchWindow[finger] = nullptr;
    Point winPos = pos;
    uiWindow * win = screenToWindow(winPos);
    while (win && !(win->windowProps().touchable && win->state().visible))
      win = win->parent();
    // a modal window accepts only its own controls
    if (win && m_modalWindow && win != m_modalWindow && !m_modalWindow->isChild(win))
      win = nullptr;
    if (win) {
      m_touchWindow[finger]     = win;
      m_touchDownTimeMS[finger] = now;
      int tapTime = imax(300, (int) m_appProps.doubleClickTime);
      bool doubleTap = win == m_lastTapWindow && now - m_lastTapTimeMS <= tapTime &&
                       abs(pos.X - m_lastTapPos.X) <= 24 && abs(pos.Y - m_lastTapPos.Y) <= 24;
      m_lastTapWindow = doubleTap ? nullptr : win;
      m_lastTapTimeMS = now;
      m_lastTapPos    = pos;
      event->params.touch.doubleTap = doubleTap;
    } else if (m_mouseFinger < 0) {
      // acts as the mouse: move there, then press the left button
      m_mouseFinger = finger;
      uiEvent evt = uiEvent(nullptr, UIEVT_MOUSEBUTTONDOWN);
      evt.params.mouse.status.X            = pos.X;
      evt.params.mouse.status.Y            = pos.Y;
      evt.params.mouse.status.buttons.left = 1;
      evt.params.mouse.changedButton       = 1;
      evt.params.mouse.fromTouch           = 1;
      insertEvent(&evt);
      event->id = UIEVT_MOUSEMOVE;
      event->params.mouse = uiMouseEventInfo();
      event->params.mouse.status.X  = pos.X;
      event->params.mouse.status.Y  = pos.Y;
      event->params.mouse.fromTouch = 1;
      preprocessMouseEvent(event);
      return;
    } else
      return;   // dropped: the other finger is the mouse
  }

  if (finger == m_mouseFinger && m_touchWindow[finger] == nullptr) {
    // finger acting as the mouse
    bool up = event->id == UIEVT_TOUCHUP;
    event->id = up ? UIEVT_MOUSEBUTTONUP : UIEVT_MOUSEMOVE;
    event->params.mouse = uiMouseEventInfo();
    event->params.mouse.status.X            = pos.X;
    event->params.mouse.status.Y            = pos.Y;
    event->params.mouse.status.buttons.left = !up;
    event->params.mouse.changedButton       = up ? 1 : 0;
    event->params.mouse.fromTouch           = 1;
    if (up)
      m_mouseFinger = -1;
    preprocessMouseEvent(event);
    return;
  }

  uiWindow * win = m_touchWindow[finger];
  if (win == nullptr)
    return;   // the window has been destroyed, or the finger was dropped
  Point org = win->rect(uiOrigin::Screen).pos();
  event->dest = win;
  event->params.touch.X = pos.X - org.X;
  event->params.touch.Y = pos.Y - org.Y;
  if (event->id == UIEVT_TOUCHUP) {
    event->params.touch.duration = (uint16_t) imin(now - m_touchDownTimeMS[finger], 65535);
    m_touchWindow[finger] = nullptr;
  }
}


void uiApp::showPointer(bool value)
{
  if (value == !m_pointerHidden || !m_displayController)
    return;
  m_pointerHidden = !value;
  if (value) {
    if (m_mouse && m_mouse->isMouseAvailable())
      m_displayController->setMouseCursor(m_cursor);
  } else
    m_displayController->setMouseCursor(nullptr);
}


void uiApp::setMouseCursor(CursorName cursorName)
{
  m_cursor = cursorName;
  if (!m_pointerHidden && m_displayController)
    m_displayController->setMouseCursor(cursorName);
}


void uiApp::setTouchScreen(TouchScreen * touchScreen)
{
  #if FABGL_HAS_TFT
  if (m_touchScreen && m_eventsQueue)
    m_touchScreen->attachApp(nullptr);
  m_touchScreen = touchScreen;
  if (m_touchScreen && m_eventsQueue)
    m_touchScreen->attachApp(this);
  #endif
}


// allow a window to capture mouse. window = nullptr to end mouse capture
void uiApp::captureMouse(uiWindow * window)
{
  m_capturedMouseWindow = window;
  if (m_capturedMouseWindow)
    suspendCaret(true);
  else
    suspendCaret(false);
}


// convert screen coordinates to window coordinates (the most visible window)
// return the window under specified absolute coordinates
uiWindow * uiApp::screenToWindow(Point & point)
{
  uiWindow * win = m_rootWindow;
  while (win->hasChildren()) {
    uiWindow * child = win->lastChild();
    for (; child; child = child->prev()) {
      if (child->state().visible && win->clientRect(uiOrigin::Window).contains(point) && child->rect(uiOrigin::Parent).contains(point)) {
        win   = child;
        point = point.sub(child->pos());
        break;
      }
    }
    if (child == nullptr)
      break;
  }
  return win;
}


void uiApp::init()
{
}


bool uiApp::postEvent(uiEvent const * event)
{
  return m_eventsQueue && xQueueSendToBack(m_eventsQueue, event, 0) == pdTRUE;
}


bool uiApp::insertEvent(uiEvent const * event)
{
  return xQueueSendToFront(m_eventsQueue, event, 0) == pdTRUE;
}


void uiApp::postDebugMsg(char const * msg)
{
  uiEvent evt = uiEvent(nullptr, UIEVT_DEBUGMSG);
  evt.params.debugMsg = msg;
  postEvent(&evt);
}


bool uiApp::getEvent(uiEvent * event, int timeOutMS)
{
  return xQueueReceive(m_eventsQueue, event,  msToTicks(timeOutMS)) == pdTRUE;
}


bool uiApp::peekEvent(uiEvent * event, int timeOutMS)
{
  return xQueuePeek(m_eventsQueue, event,  msToTicks(timeOutMS)) == pdTRUE;
}


void uiApp::processEvent(uiEvent * event)
{
  uiEvtHandler::processEvent(event);

  switch (event->id) {

    case UIEVT_APPINIT:
      init();
      break;

    case UIEVT_TIMER:
      onTimer(event->params.timerHandle);
      break;

    default:
      break;

  }
}


uiWindow * uiApp::setActiveWindow(uiWindow * value)
{
  // move on top of the children
  uiWindow * prev = m_activeWindow;

  if (value != m_activeWindow) {
    // is "value" window activable? If not turn "value" to the first activable parent
    while (value && !value->m_windowProps.activable) {
      value = value->m_parent;
      if (!value)
        return prev; // no parent is activable
    }
    if (value == m_activeWindow)
      return prev;  // already active, nothing to do

    // changed active window, disable focus
    setFocusedWindow(nullptr);

    // ...and caret (setFocusedWindow() may not disable caret)
    showCaret(nullptr);

    m_activeWindow = value;

    if (prev) {
      // deactivate previous window
      uiEvent evt = uiEvent(prev, UIEVT_DEACTIVATE);
      postEvent(&evt);
    }

    if (m_activeWindow) {
      // activate window
      uiEvent evt = uiEvent(m_activeWindow, UIEVT_ACTIVATE);
      postEvent(&evt);
    }
  }

  return prev;
}


// value = nullptr              -> kill focus on old focused window
// value = focusable window     -> kill focus on old focused window, set focus on new window
// value = non-focusable window -> kill focus on old focused window (same of nullptr)
uiWindow * uiApp::setFocusedWindow(uiWindow * value)
{
  uiWindow * prev = m_focusedWindow;

  if (value && !value->isFocusable())
    value = nullptr;

  if (m_focusedWindow != value) {

    if (prev) {

      // assign m_lastFocusedWindow here because it is necessary it is not null
      // that is the case when a change of active window occurs, or "value" pointed window is not focusable
      m_lastFocusedWindow = prev;

      uiEvent evt = uiEvent(prev, UIEVT_KILLFOCUS);
      evt.params.focusInfo.oldFocused = m_lastFocusedWindow;
      evt.params.focusInfo.newFocused = value;
      postEvent(&evt);
      if (prev->parent()) {
        // send UIEVT_CHILDKILLFOCUS to its parent
        evt = uiEvent(prev->parent(), UIEVT_CHILDKILLFOCUS);
        evt.params.focusInfo.oldFocused = m_lastFocusedWindow;
        evt.params.focusInfo.newFocused = value;
        postEvent(&evt);
      }
    }

    m_focusedWindow = value;

    // changed focus, disable caret
    showCaret(nullptr);

    if (m_focusedWindow) {
      uiEvent evt = uiEvent(m_focusedWindow, UIEVT_SETFOCUS);
      evt.params.focusInfo.oldFocused = m_lastFocusedWindow;
      evt.params.focusInfo.newFocused = m_focusedWindow;
      postEvent(&evt);
      if (m_focusedWindow->parent()) {
        // send UIEVT_CHILDSETFOCUS to its parent
        evt = uiEvent(m_focusedWindow->parent(), UIEVT_CHILDSETFOCUS);
        evt.params.focusInfo.oldFocused = m_lastFocusedWindow;
        evt.params.focusInfo.newFocused = m_focusedWindow;
        postEvent(&evt);
      }
    }

  }

  return prev;
}


// delta = 1, go next focused index
// delta = -1, go previous focused index
uiWindow * uiApp::moveFocus(int delta)
{
  if (delta) {
    uiWindow * parent = m_focusedWindow ? m_focusedWindow->parentFrame() : m_activeWindow;
    int startingIndex = m_focusedWindow ? m_focusedWindow->focusIndex() + delta : 0;
    delta /= abs(delta); // from here delta must be in -1...+1 range
    int newIndex = startingIndex;
    do {
      int maxIndex = -1;
      uiWindow * newFocusedCtrl = parent->findChildWithFocusIndex(newIndex, &maxIndex);
      if (maxIndex == -1) {
        return m_focusedWindow; // no change
      }
      if (newFocusedCtrl) {
        setFocusedWindow(newFocusedCtrl);
        return newFocusedCtrl;
      }
      if (delta > 0)
        newIndex = (newIndex >= maxIndex ? 0 : newIndex + delta);
      else
        newIndex = (newIndex <= 0 ? maxIndex : newIndex + delta);
    } while (newIndex != startingIndex);
  }
  return m_focusedWindow; // no change
}


void uiApp::repaintWindow(uiWindow * window)
{
  repaintRect(window->rect(uiOrigin::Screen));
}


void uiApp::repaintRect(Rect const & rect)
{
  uiEvent evt = uiEvent(m_rootWindow, UIEVT_GENPAINTEVENTS);
  evt.params.rect = rect;
  postEvent(&evt);
}


// move to position (x, y) relative to the parent window
void uiApp::moveWindow(uiWindow * window, int x, int y)
{
  reshapeWindow(window, Rect(x, y, x + window->size().width - 1, y + window->size().height - 1));
}


void uiApp::resizeWindow(uiWindow * window, int width, int height)
{
  reshapeWindow(window, window->rect(uiOrigin::Parent).resize(width, height));
}


void uiApp::resizeWindow(uiWindow * window, Size size)
{
  reshapeWindow(window, window->rect(uiOrigin::Parent).resize(size));
}


// coordinates relative to the parent window
void uiApp::reshapeWindow(uiWindow * window, Rect const & rect)
{
  uiEvent evt = uiEvent(window, UIEVT_RESHAPEWINDOW);
  evt.params.rect = rect;
  postEvent(&evt);
}


void uiApp::showWindow(uiWindow * window, bool value)
{
  window->m_state.visible = value;  // set now so setFocusedWindow can focus a just made visible window
  uiEvent evt = uiEvent(window, value ? UIEVT_SHOW : UIEVT_HIDE);
  postEvent(&evt);
}


ModalWindowState * uiApp::initModalWindow(uiWindow * window)
{
  showWindow(window, true);

  auto state = new ModalWindowState;
  state->window            = window;
  state->modalResult       = -1;
  state->prevFocusedWindow = setFocusedWindow(nullptr);
  state->prevActiveWindow  = setActiveWindow(window);
  state->prevModal         = m_modalWindow;

  return state;
}


// ret:
//   false = EXIT or CLOSE received, modal window should close (call endModalWindow)
//   true  = other processModalWindowEvents required, continue outer loop
bool uiApp::processModalWindowEvents(ModalWindowState * state, int timeout)
{
  // a new inner event loop...
  uiEvent event;
  while (getEvent(&event, timeout)) {

    if (m_modalWindow != state->window && event.dest == state->window) {
      // becomes modal when first message arrives
      m_modalWindow = state->window;
    }

    preprocessEvent(&event);

    #if DUMPEVENTS
    printf("processModalWindowEvents(): ");
    dumpEvent(&event);
    #endif

    if (event.id == UIEVT_EXITMODAL && event.dest == state->window) {
      // clean exit using exitModal() method
      state->modalResult = event.params.modalResult;
      return false;
    } else if (event.id == UIEVT_CLOSE) {
      // exit using Close button (default return value remains -1)
      return false;
    }

    if (event.dest)
      event.dest->processEvent(&event);

    postprocessEvent(&event);

  }
  return true;
}


// ret: modal result
int uiApp::endModalWindow(ModalWindowState * state)
{
  m_modalWindow = state->prevModal;
  setActiveWindow(state->prevActiveWindow);
  showWindow(state->window, false);
  setFocusedWindow(state->prevFocusedWindow);
  int result = state->modalResult;
  free(state);
  return result;
}


int uiApp::showModalWindow(uiWindow * window)
{
  auto state = initModalWindow(window);
  while (processModalWindowEvents(state, -1))
    ;
  return endModalWindow(state);
}


void uiApp::maximizeFrame(uiFrame * frame, bool value)
{
  uiEvent evt = uiEvent(frame, value ? UIEVT_MAXIMIZE : UIEVT_RESTORE);
  postEvent(&evt);
}


void uiApp::minimizeFrame(uiFrame * frame, bool value)
{
  uiEvent evt = uiEvent(frame, value ? UIEVT_MINIMIZE : UIEVT_RESTORE);
  postEvent(&evt);
}


void uiApp::timerFunc(TimerHandle_t xTimer)
{
  uiEvtHandler * dest = (uiEvtHandler*) pvTimerGetTimerID(xTimer);
  uiEvent evt = uiEvent(dest, UIEVT_TIMER);
  evt.params.timerHandle = xTimer;
  dest->app()->postEvent(&evt);
}


// return handler to pass to deleteTimer()
uiTimerHandle uiApp::setTimer(uiEvtHandler * dest, int periodMS)
{
  TimerHandle_t h = xTimerCreate("", pdMS_TO_TICKS(periodMS), pdTRUE, dest, &uiApp::timerFunc);
  m_timers.push_back(uiTimerAssoc(dest, h));
  xTimerStart(h, 0);
  return h;
}


void uiApp::killTimer(uiTimerHandle handle)
{
  auto dest = (uiEvtHandler *) pvTimerGetTimerID(handle);
  m_timers.remove(uiTimerAssoc(dest, handle));
  xTimerStop(handle, portMAX_DELAY);
  xTimerDelete(handle, portMAX_DELAY);
}


void uiApp::killEvtHandlerTimers(uiEvtHandler * dest)
{
  for (auto t : m_timers)
    if (t.first == dest) {
      xTimerStop(t.second, portMAX_DELAY);
      xTimerDelete(t.second, portMAX_DELAY);
    }
  m_timers.remove_if([&](uiTimerAssoc const & p) { return p.first == dest; });
}


// window = nullptr -> disable caret
// "window" must be focused window (and top-level window, otherwise caret is painted wrongly)
void uiApp::showCaret(uiWindow * window)
{
  if (m_caretWindow != window) {
    if (window && window == m_focusedWindow) {
      // enable caret
      m_caretWindow = window;
      m_caretTimer  = setTimer(m_rootWindow, m_appProps.caretBlinkingTime);
      m_caretInvertState = 0;
      blinkCaret();
    } else if (m_caretTimer) {
      // disable caret
      suspendCaret(true);
      killTimer(m_caretTimer);
      m_caretTimer  = nullptr;
      m_caretWindow = NULL;
    }
  }
}


void uiApp::suspendCaret(bool value)
{
  if (m_caretTimer) {
    if (value) {
      if (m_caretInvertState != -1) {
        xTimerStop(m_caretTimer, 0);
        blinkCaret(true); // force off
        m_caretInvertState = -1;
      }
    } else {
      if (m_caretInvertState == -1) {
        xTimerStart(m_caretTimer, 0);
        m_caretInvertState = 0;
        blinkCaret();
      }
    }
  }
}


// just to force blinking
void uiApp::setCaret(bool value)
{
  blinkCaret(!value);
}


void uiApp::setCaret(Point const & pos)
{
  setCaret(m_caretRect.move(pos));
}


void uiApp::setCaret(Rect const & rect)
{
  blinkCaret(true);
  m_caretRect = rect;
  blinkCaret();
  // the caret has just been shown at the new position: it stays visible while it moves (for example holding an
  // arrow key) and blinks again one period after the last move
  if (m_caretTimer && m_caretInvertState != -1) {
    m_caretMoveTimeMS = (int) (esp_timer_get_time() / 1000);
    xTimerReset(m_caretTimer, 0);
  }
}


void uiApp::blinkCaret(bool forceOFF)
{
  if (m_caretWindow && m_caretInvertState != -1 && (forceOFF == false || m_caretInvertState == 1)) {
    m_canvas->resetPaintOptions();
    m_canvas->setOrigin(m_rootWindow->pos());
    m_canvas->setClippingRect(m_caretWindow->clientRect(uiOrigin::Screen));
    Rect aRect = m_caretWindow->transformRect(m_caretRect, m_rootWindow);
    m_canvas->invertRectangle(aRect);
    m_caretInvertState = m_caretInvertState ? 0 : 1;
  }
}


// this is the unique way to manually destroy a window
void uiApp::destroyWindow(uiWindow * window)
{
  if (window) {
    // first destroy children
    for (auto child = window->lastChild(); child; child = child->prev())
      destroyWindow(child);
    // is this window used for something?
    if (m_caretWindow == window)
      showCaret(nullptr);
    if (m_focusedWindow == window)
      setFocusedWindow(nullptr);
    if (m_activeWindow == window)
      setActiveWindow(nullptr);
    // to send Hide event and repaint area
    showWindow(window, false);
    // to actually detach from parent and destroy the object
    uiEvent evt = uiEvent(window, UIEVT_DESTROY);
    postEvent(&evt);
  }
}


void uiApp::cleanWindowReferences(uiWindow * window)
{
  if (m_capturedMouseWindow == window)
    m_capturedMouseWindow = nullptr;
  if (m_freeMouseWindow == window)
    m_freeMouseWindow = nullptr;
  if (m_activeWindow == window)
    m_activeWindow = nullptr;
  if (m_focusedWindow == window)
    m_focusedWindow = nullptr;
  if (m_modalWindow == window)
    m_modalWindow = nullptr;
  if (m_caretWindow == window)
    m_caretWindow = nullptr;
  if (m_lastFocusedWindow == window)
    m_lastFocusedWindow = nullptr;
  if (m_keyDownHandler == window)
    m_keyDownHandler = nullptr;
  for (int f = 0; f < 2; ++f)
    if (m_touchWindow[f] == window)
      m_touchWindow[f] = nullptr;
  if (m_lastTapWindow == window)
    m_lastTapWindow = nullptr;
  purgeEvents(window);
}


// removes queued events directed to "dest" (about to be deleted): dispatching them would use freed memory
void uiApp::purgeEvents(uiEvtHandler * dest)
{
  if (!m_eventsQueue)
    return;
  uiEvent evt;
  for (int count = uxQueueMessagesWaiting(m_eventsQueue); count > 0; --count) {
    if (xQueueReceive(m_eventsQueue, &evt, 0) != pdTRUE)
      break;
    if (evt.dest != dest)
      xQueueSendToBack(m_eventsQueue, &evt, 0);
  }
}


uiMessageBoxResult uiApp::messageBox(char const * title, char const * text, char const * button1Text, char const * button2Text, char const * button3Text, uiMessageBoxIcon icon)
{
  auto font = &FONT_std_14;
  const int titleHeight = title && strlen(title) ? font->height : 0;
  const int textExtent = m_canvas->textExtent(font, text);
  const int button1Extent = button1Text ? m_canvas->textExtent(font, button1Text) + 10 : 0;
  const int button2Extent = button2Text ? m_canvas->textExtent(font, button2Text) + 10 : 0;
  const int button3Extent = button3Text ? m_canvas->textExtent(font, button3Text) + 10 : 0;
  const int buttonsWidth  = imax(imax(imax(button1Extent, button2Extent), button3Extent), 40);
  int totButtons = 0;
  if (button1Extent)
    ++totButtons;
  if (button2Extent)
    ++totButtons;
  if (button3Extent)
    ++totButtons;
  const int buttonsHeight = font->height + 6;
  auto bitmap = (icon == uiMessageBoxIcon::Question ? &questionBitmap :
                (icon == uiMessageBoxIcon::Info ?     &infoBitmap :
                (icon == uiMessageBoxIcon::Warning ?  &warnBitmap :
                (icon == uiMessageBoxIcon::Error ?    &errorBitmap : nullptr))));
  const int bitmapWidth  = bitmap ? bitmap->width : 0;
  const int bitmapHeight = bitmap ? bitmap->height : 0;
  constexpr int buttonsSpace = 10;
  const int bitmapSpace = bitmap ? 8 : 0;
  const int textHeight = imax(font->height, bitmapHeight);
  const int requiredWidth  = imin(imax(bitmapWidth + bitmapSpace + textExtent + 10, buttonsWidth * totButtons + (2 + buttonsSpace) * totButtons), m_canvas->getWidth());
  const int requiredHeight = textHeight + buttonsHeight + titleHeight + font->height * 3;
  const int frameX = (m_canvas->getWidth() - requiredWidth) / 2;
  const int frameY = (m_canvas->getHeight() - requiredHeight) / 2;

  auto const & styles = m_appProps.dialogStyleClasses;

  auto mainFrame = new uiFrame(m_rootWindow, title, Point(frameX, frameY), Size(requiredWidth, requiredHeight), false, styles.frame);
  mainFrame->frameProps().resizeable        = false;
  mainFrame->frameProps().hasMaximizeButton = false;
  mainFrame->frameProps().hasMinimizeButton = false;

  int x = (requiredWidth - bitmapWidth - bitmapSpace - textExtent) / 2;
  if (bitmap) {
    int y = font->height + titleHeight + (textHeight - bitmapHeight) / 2;
    new uiImage(mainFrame, bitmap, Point(x, y));
    x += bitmapWidth + bitmapSpace;
  }

  int y = font->height + titleHeight + (textHeight - font->height) / 2;
  new uiStaticLabel(mainFrame, text, Point(x, y), true, styles.label);

  // setup panel (where buttons are positioned)

  y += textHeight + titleHeight;
  auto panel = new uiPanel(mainFrame, Point(0, y), Size(mainFrame->size().width, mainFrame->size().height - y), true, styles.panel);
  if (!styles.panel) {
    panel->windowStyle().borderColor = RGB888(128, 128, 128);
    panel->panelStyle().backgroundColor = mainFrame->frameStyle().backgroundColor;
  }

  // setup buttons

  y = (panel->size().height - buttonsHeight) / 2;
  x = mainFrame->windowStyle().borderSize + requiredWidth - buttonsWidth * totButtons - buttonsSpace * totButtons;  // right aligned

  auto button1 = button1Text ? new uiButton(panel, button1Text, Point(x, y), Size(buttonsWidth, buttonsHeight), uiButtonKind::Button, true, styles.button) : nullptr;
  if (button1) {
    button1->onClick = [&]() { mainFrame->exitModal(1); };
    x += buttonsWidth + buttonsSpace;
  }

  auto button2 = button2Text ? new uiButton(panel, button2Text, Point(x, y), Size(buttonsWidth, buttonsHeight), uiButtonKind::Button, true, styles.button) : nullptr;
  if (button2) {
    button2->onClick = [&]() { mainFrame->exitModal(2); };
    x += buttonsWidth + buttonsSpace;
  }

  auto button3 = button3Text ? new uiButton(panel, button3Text, Point(x, y), Size(buttonsWidth, buttonsHeight), uiButtonKind::Button, true, styles.button) : nullptr;
  if (button3) {
    button3->onClick = [&]() { mainFrame->exitModal(3); };
    x += buttonsWidth + buttonsSpace;
  }

  // focus on fist button
  mainFrame->onShow = [&]() {
    setFocusedWindow(button1);
  };

  // run

  int modalResult = showModalWindow(mainFrame);
  destroyWindow(mainFrame);

  switch (modalResult) {
    case 1:
      return uiMessageBoxResult::Button1;
    case 2:
      return uiMessageBoxResult::Button2;
    case 3:
      return uiMessageBoxResult::Button3;
    default:
      return uiMessageBoxResult::Cancel;
  }
}


uiMessageBoxResult uiApp::inputBox(char const * title, char const * text, char * inOutString, int maxLength, char const * button1Text, char const * button2Text)
{
  auto font = &FONT_std_14;
  const int titleHeight   = title && strlen(title) ? font->height : 0;
  const int textExtent    = m_canvas->textExtent(font, text);
  const int editExtent    = imin(maxLength * m_canvas->textExtent(font, "M"), m_rootWindow->clientSize().width / 2 - textExtent);
  const int button1Extent = button1Text ? m_canvas->textExtent(font, button1Text) + 10 : 0;
  const int button2Extent = button2Text ? m_canvas->textExtent(font, button2Text) + 10 : 0;
  const int buttonsWidth  = imax(imax(button1Extent, button2Extent), 40);
  int totButtons = 0;
  if (button1Extent)
    ++totButtons;
  if (button2Extent)
    ++totButtons;
  const int buttonsHeight    = font->height + 6;
  const int textHeight       = font->height;
  constexpr int buttonsSpace = 10;
  const int requiredWidth    = imin(imax(editExtent + textExtent + 10, buttonsWidth * totButtons + (2 + buttonsSpace) * totButtons), m_canvas->getWidth());
  const int requiredHeight   = textHeight + buttonsHeight + titleHeight + font->height * 3;
  const int frameX           = (m_canvas->getWidth() - requiredWidth) / 2;
  const int frameY           = (m_canvas->getHeight() - requiredHeight) / 2;

  auto const & styles = m_appProps.dialogStyleClasses;

  auto mainFrame = new uiFrame(m_rootWindow, title, Point(frameX, frameY), Size(requiredWidth, requiredHeight), false, styles.frame);
  mainFrame->frameProps().resizeable        = false;
  mainFrame->frameProps().hasMaximizeButton = false;
  mainFrame->frameProps().hasMinimizeButton = false;
  mainFrame->onKeyUp = [&](uiKeyEventInfo const & key) {
    if (key.VK == VK_RETURN || key.VK == VK_KP_ENTER)
      mainFrame->exitModal(1);
    else if (key.VK == VK_ESCAPE)
      mainFrame->exitModal(0);
  };

  int x = 10;
  int y = font->height + titleHeight + (textHeight - font->height) / 2;
  new uiStaticLabel(mainFrame, text, Point(x, y), true, styles.label);

  auto edit = new uiTextEdit(mainFrame, inOutString, Point(x + textExtent + 5, y - 4), Size(editExtent - 15, textHeight + 6), true, styles.textEdit);

  // setup panel (where buttons are positioned)

  y += textHeight + titleHeight;
  auto panel = new uiPanel(mainFrame, Point(0, y), Size(mainFrame->size().width, mainFrame->size().height - y), true, styles.panel);
  if (!styles.panel) {
    panel->windowStyle().borderColor = RGB888(128, 128, 128);
    panel->panelStyle().backgroundColor = mainFrame->frameStyle().backgroundColor;
  }

  // setup buttons

  y = (panel->size().height - buttonsHeight) / 2;
  x = mainFrame->windowStyle().borderSize + requiredWidth - buttonsWidth * totButtons - buttonsSpace * totButtons;  // right aligned

  auto button1 = button1Text ? new uiButton(panel, button1Text, Point(x, y), Size(buttonsWidth, buttonsHeight), uiButtonKind::Button, true, styles.button) : nullptr;
  if (button1) {
    button1->onClick = [&]() { mainFrame->exitModal(1); };
    x += buttonsWidth + buttonsSpace;
  }

  auto button2 = button2Text ? new uiButton(panel, button2Text, Point(x, y), Size(buttonsWidth, buttonsHeight), uiButtonKind::Button, true, styles.button) : nullptr;
  if (button2) {
    button2->onClick = [&]() { mainFrame->exitModal(2); };
    x += buttonsWidth + buttonsSpace;
  }

  // focus on edit
  mainFrame->onShow = [&]() {
    setFocusedWindow(edit);
  };

  // run

  int modalResult = showModalWindow(mainFrame);
  destroyWindow(mainFrame);

  switch (modalResult) {
    case 1:
    {
      auto len = imin(maxLength, (int) strlen(edit->text()));
      memcpy(inOutString, edit->text(), len);
      inOutString[len] = 0;
      return uiMessageBoxResult::Button1;
    }
    case 2:
      return uiMessageBoxResult::Button2;
    default:
      return uiMessageBoxResult::Cancel;
  }
}


uiMessageBoxResult uiApp::fileDialog(char const * title, char * inOutDirectory, int maxDirNameSize, char * inOutFilename, int maxFileNameSize, char const * buttonOKText, char const * buttonCancelText, int frameWidth, int frameHeight, char const * fileFilter)
{
  auto mainFrame = new uiFrame(m_rootWindow, title, UIWINDOW_PARENTCENTER, Size(frameWidth, frameHeight), false);
  mainFrame->frameProps().resizeable        = false;
  mainFrame->frameProps().hasMaximizeButton = false;
  mainFrame->frameProps().hasMinimizeButton = false;
  mainFrame->onKeyUp = [&](uiKeyEventInfo const & key) {
    if (key.VK == VK_RETURN || key.VK == VK_KP_ENTER)
      mainFrame->exitModal(1);
    else if (key.VK == VK_ESCAPE)
      mainFrame->exitModal(0);
  };

  int y = 25;
  constexpr int x = 8;
  constexpr int hh = 20;
  constexpr int dy = hh + 8;
  constexpr int lbloy = 3;

  constexpr int fnBorder = 20;
  new uiStaticLabel(mainFrame, "Filename", Point(x + fnBorder, y + lbloy));
  auto filenameEdit = new uiTextEdit(mainFrame, inOutFilename, Point(x + 50 + fnBorder, y), Size(frameWidth - x - 58 - fnBorder * 2, hh));

  y += dy;

  auto browser = new uiFileBrowser(mainFrame, Point(x, y), Size(frameWidth - x * 2, frameHeight - y - 35));
  browser->content().setFileFilter(fileFilter);
  browser->setDirectory(inOutDirectory);
  browser->onChange = [&]() {
    if (!browser->isDirectory()) {
      filenameEdit->setText(browser->filename());
      filenameEdit->repaint();
    }
  };
  browser->onDblClick = [&]() {
    if (!browser->isDirectory())
      mainFrame->exitModal(1);
  };

  y += browser->clientSize().height + (dy - hh);

  auto buttonCancelLen = m_canvas->textExtent(uiButtonStyle().textFont, buttonCancelText) + 10;
  auto buttonOKLen     = m_canvas->textExtent(uiButtonStyle().textFont, buttonOKText) + 10;

  auto buttonCancel = new uiButton(mainFrame, buttonCancelText, Point(frameWidth - buttonCancelLen - buttonOKLen - 20, y), Size(buttonCancelLen, hh));
  auto buttonOK     = new uiButton(mainFrame, buttonOKText, Point(frameWidth - buttonOKLen - 8, y), Size(buttonOKLen, hh));

  buttonCancel->onClick = [&]() { mainFrame->exitModal(0); };
  buttonOK->onClick     = [&]() { mainFrame->exitModal(1); };

  // focus on edit
  mainFrame->onShow = [&]() {
    setFocusedWindow(filenameEdit);
  };

  int modalResult = showModalWindow(mainFrame);
  destroyWindow(mainFrame);

  switch (modalResult) {
    case 1:
    {
      auto len = imin(maxDirNameSize, (int) strlen(browser->directory()));
      memcpy(inOutDirectory, browser->directory(), len);
      inOutDirectory[len] = 0;

      len = imin(maxFileNameSize, (int) strlen(filenameEdit->text()));
      memcpy(inOutFilename, filenameEdit->text(), len);
      inOutFilename[len] = 0;

      return uiMessageBoxResult::ButtonOK;
    }
    default:
      return uiMessageBoxResult::Cancel;
  }
}


void uiApp::setDisplayController(BitmappedDisplayController * displayController)
{
  delete m_canvas;
  m_displayController = displayController;
  m_displayColors     = displayController->colorsCount();
  m_canvas            = new Canvas(m_displayController);
  m_displayController->enableBackgroundPrimitiveTimeout(false);
}


void uiApp::enableKeyboardAndMouseEvents(bool value)
{
  if (value) {
    if (m_keyboard)
      m_keyboard->setUIApp(this);
    if (m_mouse && m_mouse->isMouseAvailable()) {
      m_mouse->setupAbsolutePositioner(m_canvas->getWidth(), m_canvas->getHeight(), false, m_displayController, this);
      setMouseCursor(m_rootWindow->windowStyle().defaultCursor);
    }
  } else {
    if (m_keyboard)
      m_keyboard->setUIApp(nullptr);
    if (m_mouse && m_mouse->isMouseAvailable()) {
      m_mouse->terminateAbsolutePositioner();
      m_displayController->setMouseCursor(nullptr);
    }
  }
}


// uiApp
////////////////////////////////////////////////////////////////////////////////////////////////////



////////////////////////////////////////////////////////////////////////////////////////////////////
// uiWindow


uiWindow::uiWindow(uiWindow * parent, const Point & pos, const Size & size, bool visible, uint32_t styleClassID)
  : uiEvtHandler(parent ? parent->app() : nullptr),
    m_parent(parent),
    m_pos(pos),
    m_size(size),
    m_next(nullptr),
    m_prev(nullptr),
    m_firstChild(nullptr),
    m_lastChild(nullptr),
    m_styleClassID(styleClassID),
    m_isMouseOver(false),
    m_parentProcessKbdEvents(false)
{
  objectType().uiWindow = true;

  m_state.visible   = false;
  m_state.active    = false;

  if (app()) {
    m_windowStyle.adaptToDisplayColors(app()->displayColors());
    if (app()->style() && (styleClassID || app()->style()->applyToUnstyled))
      app()->style()->setStyle(this, styleClassID);
  }

  if (m_pos == UIWINDOW_PARENTCENTER) {
    if (parent) {
      m_pos = Point((parent->size().width - size.width) / 2, (parent->size().height - size.height) / 2);
    } else {
      m_pos = Point(0, 0);
    }
  }

  if (parent)
    parent->addChild(this);

  if (visible && app())
    app()->showWindow(this, true);

  auto pframe = parentFrame();
  m_focusIndex = pframe ? ((uiFrame*)pframe)->getNextFreeFocusIndex() : 0;

  if (app()) {
    uiEvent evt = uiEvent(this, UIEVT_CREATE);
    app()->postEvent(&evt);
  }
}


uiWindow::~uiWindow()
{
  freeChildren();
  // children are deleted by freeChildren() too: every window clears its own references and queued events
  if (app())
    app()->cleanWindowReferences(this);
}


void uiWindow::freeChildren()
{
  for (uiWindow * next, * cur = m_firstChild; cur; cur = next) {
    next = cur->m_next;
    delete cur;
  }
  m_firstChild = m_lastChild = nullptr;
}


void uiWindow::addChild(uiWindow * child)
{
  if (m_firstChild) {
    // append after last child
    m_lastChild->m_next = child;
    child->m_prev = m_lastChild;
    m_lastChild = child;
  } else {
    // there are no children
    m_firstChild = m_lastChild = child;
  }
}


// insert child over (one position after) underlyingChild
// underlyingChild = nullptr, first position
void uiWindow::insertAfter(uiWindow * child, uiWindow * underlyingChild)
{
  if (!hasChildren()) {
    // this is the first child, just add
    addChild(child);
    return;
  }
  child->m_prev = underlyingChild;
  if (underlyingChild) {
    // insert before underlyingChild
    child->m_next = underlyingChild->m_next;
    if (child->m_next)
      child->m_next->m_prev = child;
    underlyingChild->m_next = child;
    if (m_lastChild == underlyingChild)
      m_lastChild = child;
  } else {
    // insert at first position (before m_firstChild)
    m_firstChild->m_prev = child;
    child->m_next = m_firstChild;
    m_firstChild = child;
  }
}


void uiWindow::removeChild(uiWindow * child, bool freeChild)
{
  if (child) {
    if (child == m_firstChild)
      m_firstChild = child->m_next;
    else
      child->m_prev->m_next = child->m_next;

    if (child == m_lastChild)
      m_lastChild = child->m_prev;
    else
      child->m_next->m_prev = child->m_prev;

    if (freeChild) {
      delete child;   // the destructor calls cleanWindowReferences()
    } else
      child->m_prev = child->m_next = nullptr;

  }
}


// move to the last position (top window)
void uiWindow::moveChildOnTop(uiWindow * child)
{
  removeChild(child, false);
  addChild(child);
}


// move child over (one position after) underlyingChild
// underlyingChild = nullptr, first position
void uiWindow::moveAfter(uiWindow * child, uiWindow * underlyingChild)
{
  removeChild(child, false);
  insertAfter(child, underlyingChild);
}


void uiWindow::bringOnTop()
{
  parent()->moveChildOnTop(this);
}


void uiWindow::bringAfter(uiWindow * insertionPoint)
{
  parent()->moveAfter(this, insertionPoint);
}


// return true if "window" is a child (or descendant) of this window
bool uiWindow::isChild(uiWindow * window)
{
  for (auto child = firstChild(); child; child = child->next())
    if (child == window || (child->hasChildren() && child->isChild(window)))
      return true;
  return false;
}


// transform a rect relative to this window to a rect relative to the specified base window
Rect uiWindow::transformRect(Rect const & rect, uiWindow * baseWindow)
{
  Rect r = rect;
  for (uiWindow * win = this; win != baseWindow; win = win->m_parent)
    r = r.translate(win->m_pos);
  return r;
}


// rect is based on window coordinates
void uiWindow::repaint(Rect const & rect)
{
  app()->repaintRect(transformRect(rect, app()->rootWindow()));
}


void uiWindow::repaint()
{
  app()->repaintRect(rect(uiOrigin::Screen));
}


Rect uiWindow::rect(uiOrigin origin)
{
  switch (origin) {
    case uiOrigin::Screen:
      return transformRect(Rect(0, 0, m_size.width - 1, m_size.height - 1), app()->rootWindow());

    case uiOrigin::Parent:
      return Rect(m_pos.X, m_pos.Y, m_pos.X + m_size.width - 1, m_pos.Y + m_size.height - 1);

    case uiOrigin::Window:
      return Rect(0, 0, m_size.width - 1, m_size.height - 1);
  }
  return Rect();
}


Rect uiWindow::clientRect(uiOrigin origin)
{
  int bSize = hasFocus() ? m_windowStyle.focusedBorderSize : m_windowStyle.borderSize;
  return rect(origin).shrink(bSize);
}


Size uiWindow::clientSize()
{
  return clientRect(uiOrigin::Window).size();
}


Point uiWindow::clientPos()
{
  return clientRect(uiOrigin::Window).pos();
}


void uiWindow::beginPaint(uiEvent * paintEvent, Rect const & clippingRect)
{
  Rect srect = rect(uiOrigin::Screen);
  canvas()->setOrigin(srect.X1, srect.Y1);
  canvas()->setClippingRect( clippingRect.intersection(paintEvent->params.rect) );
  canvas()->resetGlyphOptions();
  canvas()->resetPaintOptions();
}


void uiWindow::processEvent(uiEvent * event)
{
  uiEvtHandler::processEvent(event);

  switch (event->id) {

    case UIEVT_DESTROY:
      m_parent->removeChild(this);
      break;

    case UIEVT_CLOSE:
      // for default a Close request just hides the window
      app()->showWindow(this, false);
      break;

    case UIEVT_ACTIVATE:
      {
        m_state.active = true;
        uiWindow * winToRepaint = this;
        // move this window and parent windows on top (last position), and select the window to actually repaint
        for (uiWindow * child = this; child->parent() != nullptr; child = child->parent()) {
          if (child != child->parent()->lastChild()) {
            child->parent()->moveChildOnTop(child);
            winToRepaint = child;
          }
        }
        winToRepaint->repaint();
        break;
      }

    case UIEVT_DEACTIVATE:
      m_state.active = false;
      repaint();
      break;

    case UIEVT_MOUSEBUTTONDOWN:
      if (event->params.mouse.changedButton == 1) {
        // activate window? setActiveWindow() will activate the right window (maybe a parent)
        if (!m_state.active)
          app()->setActiveWindow(this);
        // focus window?
        app()->setFocusedWindow(this);
        // capture mouse
        app()->captureMouse(this);
      }
      break;

    case UIEVT_MOUSEBUTTONUP:
      // end capture mouse if left button is up
      if (event->params.mouse.changedButton == 1) {
        // generate UIEVT_CLICK. The check is required to avoid onclick event when mouse is captured and moved out of button area
        if (rect(uiOrigin::Window).contains(event->params.mouse.status.X, event->params.mouse.status.Y)) {
          uiEvent evt = *event;
          evt.id = UIEVT_CLICK;
          app()->postEvent(&evt);
        }
      }
      break;

    case UIEVT_SHOW:
      repaint();
      break;

    case UIEVT_HIDE:
      repaint();
      break;

    case UIEVT_RESHAPEWINDOW:
      reshape(event->params.rect);
      break;

    case UIEVT_GENPAINTEVENTS:
      generatePaintEvents(event->params.rect);
      break;

    case UIEVT_MOUSEENTER:
      m_isMouseOver = true;
      app()->setMouseCursor(m_windowStyle.defaultCursor);
      break;

    case UIEVT_MOUSELEAVE:
      m_isMouseOver = false;
      break;

    case UIEVT_KEYDOWN:
      if (m_parentProcessKbdEvents)
        m_parent->processEvent(event);
      break;

    case UIEVT_KEYUP:
      if (m_parentProcessKbdEvents)
        m_parent->processEvent(event);
      break;

    case UIEVT_PAINT:
      beginPaint(event, rect(uiOrigin::Window));
      paintWindow();
      break;

    case UIEVT_SETFOCUS:
    case UIEVT_KILLFOCUS:
      repaint();  // to update border
      break;

    default:
      break;
  }
}


RGB888 uiWindow::currentBorderColor()
{
  return hasFocus() ? m_windowStyle.focusedBorderColor : (state().active || windowProps().activeLook ? m_windowStyle.activeBorderColor : m_windowStyle.borderColor);
}


void uiWindow::paintWindow()
{
  // border
  int bSize = hasFocus() ? m_windowStyle.focusedBorderSize : m_windowStyle.borderSize;
  if (bSize > 0) {
    canvas()->setPenColor(currentBorderColor());
    for (int i = 0; i < bSize; ++i)
      canvas()->drawRectangle(i, i, m_size.width - 1 - i, m_size.height - 1 - i);
  }
}


RGB888 uiWindow::parentBackgroundColor()
{
  for (uiWindow * win = m_parent; win; win = win->m_parent) {
    if (win->objectType().uiFrame)
      return ((uiFrame *) win)->frameStyle().backgroundColor;
    if (win->objectType().uiPanel)
      return ((uiPanel *) win)->panelStyle().backgroundColor;
  }
  return RGB888(0, 0, 0);
}


// paints the rounded corners (uiWindowStyle.cornerRadius) over the content painted by the window:
// pixels outside the curve take the parent background, pixels on the curve the border color
void uiWindow::paintCorners(Rect const & paintRect)
{
  constexpr int MAXRADIUS = 32;
  int w = m_size.width;
  int h = m_size.height;
  int r = imin(imin(m_windowStyle.cornerRadius, MAXRADIUS), imin(w, h) / 2);
  if (r < 2)
    return;

  // the corners are inside the paint rect?
  Rect wrect = rect(uiOrigin::Window);
  if (!paintRect.intersects(Rect(0, 0, r - 1, r - 1)) && !paintRect.intersects(Rect(w - r, 0, w - 1, r - 1)) &&
      !paintRect.intersects(Rect(0, h - r, r - 1, h - 1)) && !paintRect.intersects(Rect(w - r, h - r, w - 1, h - 1)))
    return;

  Rect srect = rect(uiOrigin::Screen);
  canvas()->setOrigin(srect.X1, srect.Y1);
  canvas()->setClippingRect(wrect.intersection(paintRect));
  canvas()->resetPaintOptions();

  // inset[y] = number of pixels outside the curve on row y (from the top of the corner)
  uint8_t inset[MAXRADIUS];
  for (int y = 0; y < r; ++y) {
    int dy = 2 * r - 2 * y - 1;
    int x  = 0;
    while (x < r && (2 * r - 2 * x - 1) * (2 * r - 2 * x - 1) + dy * dy > 4 * r * r)
      ++x;
    inset[y] = x;
  }

  // outside the curve
  canvas()->setBrushColor(parentBackgroundColor());
  for (int y = 0; y < r; ++y) {
    int x = inset[y];
    if (x > 0) {
      canvas()->fillRectangle(0, y, x - 1, y);
      canvas()->fillRectangle(w - x, y, w - 1, y);
      canvas()->fillRectangle(0, h - 1 - y, x - 1, h - 1 - y);
      canvas()->fillRectangle(w - x, h - 1 - y, w - 1, h - 1 - y);
    }
  }

  // border on the curve (row 0 is the straight border line)
  int bSize = hasFocus() ? m_windowStyle.focusedBorderSize : m_windowStyle.borderSize;
  if (bSize > 0) {
    canvas()->setPenColor(currentBorderColor());
    for (int y = 1; y < r; ++y) {
      int x1 = inset[y];
      int x2 = imax(x1, inset[y - 1] - 1);
      canvas()->drawLine(x1, y, x2, y);
      canvas()->drawLine(w - 1 - x2, y, w - 1 - x1, y);
      canvas()->drawLine(x1, h - 1 - y, x2, h - 1 - y);
      canvas()->drawLine(w - 1 - x2, h - 1 - y, w - 1 - x1, h - 1 - y);
    }
  }
}


// given a relative paint rect generate a set of UIEVT_PAINT events
void uiWindow::generatePaintEvents(Rect const & paintRect)
{
  app()->setCaret(false);
  Stack<Rect> rects;
  rects.push(paintRect);
  while (!rects.isEmpty()) {
    Rect thisRect = rects.pop();
    bool noIntesections = true;
    for (uiWindow * win = lastChild(); win; win = win->prev()) {
      Rect winRect = clientRect(uiOrigin::Window).intersection(win->rect(uiOrigin::Parent));
      if (win->state().visible && thisRect.intersects(winRect)) {
        noIntesections = false;
        removeRectangle(rects, thisRect, winRect);
        Rect newRect = thisRect.intersection(winRect).translate(-win->pos().X, -win->pos().Y);
        win->generatePaintEvents(newRect);
        break;
      }
    }
    if (noIntesections) {
      uiEvent evt = uiEvent(nullptr, UIEVT_PAINT);
      evt.dest = this;
      evt.params.rect = thisRect;
      // process event now. insertEvent() may dry events queue. On the other side, this may use too much stack!
      processEvent(&evt);
      if (m_windowStyle.cornerRadius > 1)
        paintCorners(thisRect);
    }
  }
}


// insert/post UIEVT_PAINT, UIEVT_SETPOS and UIEVT_SETSIZE events in order to modify window bounding rect
// rect: new window rectangle based on parent coordinates
// handle anchors of its children
void uiWindow::reshape(Rect const & r)
{
  // new rect based on root window coordinates
  Rect newRect = parent()->transformRect(r, app()->rootWindow());

  // old rect based on root window coordinates
  Rect oldRect = rect(uiOrigin::Screen);

  if (oldRect == newRect)
    return;

  // set here because generatePaintEvents() requires updated window pos() and size()
  m_pos  = Point(r.X1, r.Y1);
  m_size = r.size();

  if (!oldRect.intersects(newRect)) {
    // old position and new position do not intersect, just repaint old rect
    app()->rootWindow()->generatePaintEvents(oldRect);
  } else {
    Stack<Rect> rects;
    removeRectangle(rects, oldRect, newRect); // remove newRect from oldRect
    while (!rects.isEmpty())
      app()->rootWindow()->generatePaintEvents(rects.pop());
  }

  // generate set position event
  uiEvent evt = uiEvent(this, UIEVT_SETPOS);
  evt.params.pos = pos();
  app()->postEvent(&evt);

  // generate set size event
  evt = uiEvent(this, UIEVT_SETSIZE);
  evt.params.size = size();
  app()->postEvent(&evt);

  // handle children's anchors
  int dx = newRect.width() - oldRect.width();
  int dy = newRect.height() - oldRect.height();
  if (dx != 0 || dy != 0) {
    for (auto child = firstChild(); child; child = child->next()) {
      Rect childRect = child->rect(uiOrigin::Parent);
      Rect newChildRect = childRect;
      if (dx) {
        if (!child->m_anchors.left && !child->m_anchors.right) {
          // TODO: due the integer division the window may not stay at center when resizing by odd values. "ofs" is just a bad workaround
          int ofs = dx > 0 ? imax(1, dx / 2) : imin(-1, dx / 2);
          newChildRect.X1 += ofs;
          newChildRect.X2 += ofs;
        } else if (!child->m_anchors.left)
          newChildRect.X1 += dx;
        if (child->m_anchors.right)
          newChildRect.X2 += dx;
      }
      if (dy) {
        if (!child->m_anchors.top && !child->m_anchors.bottom) {
          // TODO: due the integer division the window may not stay at center when resizing by odd values. "ofs" is just a bad workaround
          int ofs = dy > 0 ? imax(1, dy / 2) : imin(-1, dy / 2);
          newChildRect.Y1 += ofs;
          newChildRect.Y2 += ofs;
        } else if (!child->m_anchors.top)
          newChildRect.Y1 += dy;
        if (child->m_anchors.bottom)
          newChildRect.Y2 += dy;
      }
      if (newChildRect != childRect) {
        uiEvent evt = uiEvent(child, UIEVT_RESHAPEWINDOW);
        evt.params.rect = newChildRect;
        app()->postEvent(&evt);
      }
    }
  }

  app()->rootWindow()->generatePaintEvents(newRect);
}


Canvas * uiWindow::canvas()
{
  return app()->canvas();
}


void uiWindow::exitModal(int modalResult)
{
  uiEvent evt = uiEvent(this, UIEVT_EXITMODAL);
  evt.params.modalResult = modalResult;
  app()->postEvent(&evt);
}


bool uiWindow::isActiveWindow()
{
  return app()->activeWindow() == this;
}


bool uiWindow::hasFocus()
{
  return app()->focusedWindow() == this;
}


bool uiWindow::isFocusable()
{
  return windowProps().focusable && state().visible;
}


// set maxIndex = -1 at first call
uiWindow * uiWindow::findChildWithFocusIndex(int focusIndex, int * maxIndex)
{
  for (auto child = m_firstChild; child; child = child->m_next) {
    if (child->isFocusable()) {
      *maxIndex = imax(*maxIndex, child->m_focusIndex);
      if (child->m_focusIndex == focusIndex) {
        return child;
      }
    }
    if (child->hasChildren()) {
      auto r = child->findChildWithFocusIndex(focusIndex, maxIndex);
      if (r) {
        return r;
      }
    }
  }
  return nullptr;
}


uiWindow * uiWindow::parentFrame()
{
  uiWindow * ret = m_parent;
  while (ret && ret->objectType().uiFrame == 0)
    ret = ret->parent();
  return ret;
}


// uiWindow
////////////////////////////////////////////////////////////////////////////////////////////////////



////////////////////////////////////////////////////////////////////////////////////////////////////
// uiFrame


uiFrame::uiFrame(uiWindow * parent, char const * title, const Point & pos, const Size & size, bool visible, uint32_t styleClassID)
  : uiWindow(parent, pos, size, visible, 0),
    m_title(nullptr),
    m_titleLength(0),
    m_mouseDownFrameItem(uiFrameItem::None),
    m_mouseMoveFrameItem(uiFrameItem::None),
    m_lastReshapingBox(Rect(0, 0, 0, 0)),
    m_nextFreeFocusIndex(0),
    m_mouseDownPos(Point(-1, -1))
{
  objectType().uiFrame = true;

  m_frameState.maximized = false;
  m_frameState.minimized = false;

  setTitle(title);   // before setStyle(): the style can check title()

  if (app()) {
    m_frameStyle.adaptToDisplayColors(app()->displayColors());
    if (app()->style() && (styleClassID || app()->style()->applyToUnstyled))
      app()->style()->setStyle(this, styleClassID);
  }
}


uiFrame::~uiFrame()
{
  free(m_title);
}


void uiFrame::setTitle(char const * value)
{
  if (value) {
    m_titleLength = (int) strlen(value);
    m_title = (char*) realloc(m_title, m_titleLength + 1);
    strcpy(m_title, value);
  } else {
    free(m_title);
    m_title = nullptr;
    m_titleLength = 0;
  }
}


void uiFrame::setTitleFmt(const char *format, ...)
{
  va_list ap;
  va_start(ap, format);
  int size = vsnprintf(nullptr, 0, format, ap) + 1;
  if (size > 0) {
    va_end(ap);
    va_start(ap, format);
    char buf[size + 1];
    vsnprintf(buf, size, format, ap);
    setTitle(buf);
  }
  va_end(ap);
}


int uiFrame::titleBarHeight()
{
  return m_frameStyle.titleFont->height + 3 + m_frameStyle.titleSeparatorSize;
}


Rect uiFrame::titleBarRect()
{
  Rect r = uiWindow::clientRect(uiOrigin::Window);
  r.Y2 = r.Y1 + titleBarHeight() - 1;
  return r;
}


Rect uiFrame::clientRect(uiOrigin origin)
{
  Rect r = uiWindow::clientRect(origin);

  // title bar
  if (m_titleLength > 0)
    r.Y1 += titleBarHeight();

  return r;
}


Size uiFrame::minWindowSize()
{
  Size r = Size(0, 0);
  if (m_frameProps.resizeable && !m_frameState.minimized && m_titleLength == 0) {
    r.width  += CORNERSENSE * 2;
    r.height += CORNERSENSE * 2;
  }
  r.width  += windowStyle().borderSize * 2;
  r.height += windowStyle().borderSize * 2;
  if (m_titleLength > 0) {
    int barHeight = titleBarHeight();  // titleBarHeight is also the button width
    r.height += barHeight;
    if (m_frameProps.hasCloseButton || m_frameProps.hasMaximizeButton || m_frameProps.hasMinimizeButton)
      r.width += barHeight * 3;
    r.width += barHeight * 4;  // additional space to let some characters visible
  }
  return r;
}


// buttonIndex:
//   0 = close button
//   1 = maximize button
//   2 = minimize button
Rect uiFrame::getBtnRect(int buttonIndex)
{
  int btnSize = titleBarHeight();  // horiz and vert size of each button
  Rect barRect = titleBarRect();
  Rect btnRect = Rect(barRect.X2 - btnSize - CORNERSENSE / 2, barRect.Y1,
                      barRect.X2 - CORNERSENSE / 2, barRect.Y2);
  while (buttonIndex--)
    btnRect = btnRect.translate(-btnSize, 0);
  return btnRect;
}


void uiFrame::paintFrame()
{
  Rect bkgRect = uiWindow::clientRect(uiOrigin::Window);
  // title bar
  if (m_titleLength > 0) {
    int barHeight = titleBarHeight();
    // title bar background
    RGB888 titleBarBrushColor = state().active || windowProps().activeLook ? m_frameStyle.activeTitleBackgroundColor : m_frameStyle.titleBackgroundColor;
    canvas()->setBrushColor(titleBarBrushColor);
    canvas()->fillRectangle(titleBarRect());
    // close, maximize and minimize buttons
    int btnX = paintButtons(bkgRect);
    // title
    canvas()->setPenColor(state().active || windowProps().activeLook ? m_frameStyle.activeTitleColor : m_frameStyle.titleColor);
    canvas()->setGlyphOptions(GlyphOptions().FillBackground(false).DoubleWidth(0).Bold(false).Italic(false).Underline(false).Invert(0));
    canvas()->drawTextWithEllipsis(m_frameStyle.titleFont, 1 + bkgRect.X1, 1 + bkgRect.Y1, m_title, btnX);
    // line below the title
    if (m_frameStyle.titleSeparatorSize > 0) {
      Rect barRect = titleBarRect();
      canvas()->setBrushColor(state().active || windowProps().activeLook ? m_frameStyle.activeTitleSeparatorColor : m_frameStyle.titleSeparatorColor);
      canvas()->fillRectangle(barRect.X1, barRect.Y2 - m_frameStyle.titleSeparatorSize + 1, barRect.X2, barRect.Y2);
    }
    // adjust background rect
    bkgRect.Y1 += barHeight;
  }
  // background
  if (m_frameProps.fillBackground && !m_frameState.minimized && bkgRect.width() > 0 && bkgRect.height() > 0) {
    canvas()->setBrushColor(m_frameStyle.backgroundColor);
    canvas()->fillRectangle(bkgRect);
  }
  // size grip: three diagonal lines in the bottom-right corner
  if (m_frameProps.hasSizeGrip && m_frameProps.resizeable && !m_frameState.maximized && !m_frameState.minimized &&
      bkgRect.width() > 12 && bkgRect.height() > 12) {
    canvas()->setPenColor(m_frameStyle.sizeGripColor);
    for (int i = 0; i < 3; ++i) {
      int d = 3 + i * 3;
      canvas()->drawLine(bkgRect.X2 - d, bkgRect.Y2 - 1, bkgRect.X2 - 1, bkgRect.Y2 - d);
    }
  }
}


// return the X coordinate where button start
int uiFrame::paintButtons(Rect const & bkgRect)
{
  int buttonsX = bkgRect.X2;
  if (m_frameProps.hasCloseButton) {
    // close button
    Rect r = getBtnRect(0);
    buttonsX = r.X1;
    if (m_mouseMoveFrameItem == uiFrameItem::CloseButton) {
      canvas()->setBrushColor(m_frameStyle.mouseOverBackgroundButtonColor);
      canvas()->fillRectangle(r);
      canvas()->setPenColor(m_frameStyle.mouseOverButtonColor);
    } else
      canvas()->setPenColor(state().active || windowProps().activeLook ? m_frameStyle.activeButtonColor : m_frameStyle.buttonColor);
    r = r.shrink(4);
    canvas()->drawLine(r.X1, r.Y1, r.X2, r.Y2);
    canvas()->drawLine(r.X2, r.Y1, r.X1, r.Y2);
  }
  if (m_frameProps.hasMaximizeButton) {
    // maximize/restore button
    Rect r = getBtnRect(1);
    buttonsX = r.X1;
    if (m_mouseMoveFrameItem == uiFrameItem::MaximizeButton) {
      canvas()->setBrushColor(m_frameStyle.mouseOverBackgroundButtonColor);
      canvas()->fillRectangle(r);
      canvas()->setPenColor(m_frameStyle.mouseOverButtonColor);
    } else
      canvas()->setPenColor(state().active || windowProps().activeLook ? m_frameStyle.activeButtonColor : m_frameStyle.buttonColor);
    r = r.shrink(4);
    if (m_frameState.maximized || m_frameState.minimized) {
      // draw restore (from maximize or minimize) button
      r = r.shrink(1).translate(-1, +1);
      canvas()->drawRectangle(r);
      r = r.translate(+2, -2);
      canvas()->moveTo(r.X1, r.Y1 + 2);
      canvas()->lineTo(r.X1, r.Y1);
      canvas()->lineTo(r.X2, r.Y1);
      canvas()->lineTo(r.X2, r.Y2);
      canvas()->lineTo(r.X2 - 2, r.Y2);
    } else
      canvas()->drawRectangle(r);
  }
  if (m_frameProps.hasMinimizeButton && !m_frameState.minimized) {
    // minimize button
    Rect r = getBtnRect(2);
    buttonsX = r.X1;
    if (m_mouseMoveFrameItem == uiFrameItem::MinimizeButton) {
      canvas()->setBrushColor(m_frameStyle.mouseOverBackgroundButtonColor);
      canvas()->fillRectangle(r);
      canvas()->setPenColor(m_frameStyle.mouseOverButtonColor);
    } else
      canvas()->setPenColor(state().active || windowProps().activeLook  ? m_frameStyle.activeButtonColor : m_frameStyle.buttonColor);
    r = r.shrink(4);
    int h = (r.Y2 - r.Y1 + 1) / 2;
    canvas()->drawLine(r.X1, r.Y1 + h, r.X2, r.Y1 + h);
  }
  return buttonsX;
}


void uiFrame::processEvent(uiEvent * event)
{
  uiWindow::processEvent(event);

  switch (event->id) {

    case UIEVT_PAINT:
      beginPaint(event, uiWindow::clientRect(uiOrigin::Window));
      paintFrame();
      onPaint();
      break;

    case UIEVT_MOUSEBUTTONDOWN:
      if (event->params.mouse.changedButton == 1) {
        m_mouseDownPos       = Point(event->params.mouse.status.X, event->params.mouse.status.Y);
        m_mouseDownFrameItem = getFrameItemAt(event->params.mouse.status.X, event->params.mouse.status.Y);
        m_sizeAtMouseDown    = size();
        app()->combineMouseMoveEvents(true);
      }
      break;

    case UIEVT_MOUSEBUTTONUP:
      if (event->params.mouse.changedButton == 1) {
        int mouseX = event->params.mouse.status.X;
        int mouseY = event->params.mouse.status.Y;

        // this actually moves or resizes the window in case of non-realtime mode
        movingCapturedMouse(mouseX, mouseY, false);

        // this sets the right mouse cursor in case of end of capturing
        movingFreeMouse(mouseX, mouseY);

        // handle buttons clicks
        handleButtonsClick(mouseX, mouseY, false);

        app()->combineMouseMoveEvents(false);
      }
      break;

    case UIEVT_MOUSEMOVE:
      if (app()->capturedMouseWindow() == this)
        movingCapturedMouse(event->params.mouse.status.X, event->params.mouse.status.Y, true);
      else
        movingFreeMouse(event->params.mouse.status.X, event->params.mouse.status.Y);
      break;

    case UIEVT_MOUSELEAVE:
      if (m_mouseMoveFrameItem == uiFrameItem::CloseButton)
        repaint(getBtnRect(0));
      if (m_mouseMoveFrameItem == uiFrameItem::MaximizeButton)
        repaint(getBtnRect(1));
      if (m_mouseMoveFrameItem == uiFrameItem::MinimizeButton)
        repaint(getBtnRect(2));
      m_mouseMoveFrameItem = uiFrameItem::None;
      break;

    case UIEVT_DBLCLICK:
      handleButtonsClick(event->params.mouse.status.X, event->params.mouse.status.Y, true);
      break;

    case UIEVT_SHOW:
      onShow();
      break;

    case UIEVT_HIDE:
      onHide();
      break;

    case UIEVT_MAXIMIZE:
      if (!m_frameState.minimized)
        m_savedScreenRect = rect(uiOrigin::Parent);
      m_frameState.maximized = true;
      m_frameState.minimized = false;
      app()->reshapeWindow(this, parent()->clientRect(uiOrigin::Window));
      break;

    case UIEVT_MINIMIZE:
      if (!m_frameState.maximized)
        m_savedScreenRect = rect(uiOrigin::Parent);
      m_frameState.maximized = false;
      m_frameState.minimized = true;
      app()->resizeWindow(this, minWindowSize());
      break;

    case UIEVT_RESTORE:
      m_frameState.maximized = false;
      m_frameState.minimized = false;
      app()->reshapeWindow(this, m_savedScreenRect);
      break;

    case UIEVT_SETSIZE:
      onResize();
      break;

    case UIEVT_TIMER:
      onTimer(event->params.timerHandle);
      break;

    case UIEVT_KEYDOWN:
      // move focused child (unless the focused control uses TAB itself)
      if (event->params.key.VK == VK_TAB && !(app()->focusedWindow() && app()->focusedWindow()->wantsTabKey())) {
        if (event->params.key.SHIFT)
          app()->moveFocus(-1);
        else
          app()->moveFocus(1);
      }
      onKeyDown(event->params.key);
      break;

    case UIEVT_KEYUP:
      onKeyUp(event->params.key);
      break;

    default:
      break;
  }
}


uiFrameItem uiFrame::getFrameItemAt(int x, int y)
{
  Point p = Point(x, y);

  if (m_titleLength > 0) {
    if (m_frameProps.hasCloseButton && getBtnRect(0).contains(p))
      return uiFrameItem::CloseButton;    // on Close Button area

    if (m_frameProps.hasMaximizeButton && getBtnRect(1).contains(p))
      return uiFrameItem::MaximizeButton; // on maximize button area

    if (m_frameProps.hasMinimizeButton && !m_frameState.minimized && getBtnRect(2).contains(p))
      return uiFrameItem::MinimizeButton; // on minimize button area
  }

  if (m_frameProps.resizeable && !m_frameState.maximized && !m_frameState.minimized) {

    int w = size().width;
    int h = size().height;

    // on top center, resize
    if (Rect(CORNERSENSE, 0, w - CORNERSENSE, windowStyle().borderSize).contains(p))
      return uiFrameItem::TopCenterResize;

    // on left center side, resize
    if (Rect(0, CORNERSENSE, windowStyle().borderSize, h - CORNERSENSE).contains(p))
      return uiFrameItem::CenterLeftResize;

    // on right center side, resize
    if (Rect(w - windowStyle().borderSize, CORNERSENSE, w - 1, h - CORNERSENSE).contains(p))
      return uiFrameItem::CenterRightResize;

    // on bottom center, resize
    if (Rect(CORNERSENSE, h - windowStyle().borderSize, w - CORNERSENSE, h - 1).contains(p))
      return uiFrameItem::BottomCenterResize;

    // on top left side, resize
    if (Rect(0, 0, CORNERSENSE, CORNERSENSE).contains(p))
      return uiFrameItem::TopLeftResize;

    // on top right side, resize
    if (Rect(w - CORNERSENSE, 0, w - 1, CORNERSENSE).contains(p))
      return uiFrameItem::TopRightResize;

    // on bottom left side, resize
    if (Rect(0, h - CORNERSENSE, CORNERSENSE, h - 1).contains(p))
      return uiFrameItem::BottomLeftResize;

    // on bottom right side, resize
    if (Rect(w - CORNERSENSE, h - CORNERSENSE, w - 1, h - 1).contains(p))
      return uiFrameItem::BottomRightResize;

  }

  // on title bar, moving area
  if (m_titleLength > 0 && m_frameProps.moveable && !m_frameState.maximized && titleBarRect().contains(p))
    return uiFrameItem::MoveArea;

  return uiFrameItem::None;
}


void uiFrame::movingCapturedMouse(int mouseX, int mouseY, bool mouseIsDown)
{
  int dx = mouseX - m_mouseDownPos.X;
  int dy = mouseY - m_mouseDownPos.Y;

  Size minSize = minWindowSize();

  Rect newRect = rect(uiOrigin::Parent);

  switch (m_mouseDownFrameItem) {

    case uiFrameItem::MoveArea:
      newRect = newRect.move(pos().X + dx, pos().Y + dy);
      break;

    case uiFrameItem::CenterRightResize:
      newRect = newRect.resize(imax(m_sizeAtMouseDown.width + dx, minSize.width), newRect.height());
      break;

    case uiFrameItem::CenterLeftResize:
      {
        Rect r = newRect;
        r.X1 = pos().X + dx;
        newRect.X1 = r.X1 - imax(0, minSize.width - r.size().width);
        break;
      }

    case uiFrameItem::TopLeftResize:
      {
        Rect r = newRect;
        r.X1 = pos().X + dx;
        newRect.X1 = r.X1 - imax(0, minSize.width - r.size().width);
        r.Y1 = pos().Y + dy;
        newRect.Y1 = r.Y1 - imax(0, minSize.height - r.size().height);
        break;
      }

    case uiFrameItem::TopCenterResize:
      {
        Rect r = newRect;
        r.Y1 = pos().Y + dy;
        newRect.Y1 = r.Y1 - imax(0, minSize.height - r.size().height);
        break;
      }

    case uiFrameItem::TopRightResize:
      {
        Rect r = newRect;
        r.X2 = pos().X + m_sizeAtMouseDown.width + dx;
        newRect.X2 = r.X2 + imax(0, minSize.width - r.size().width);
        r.Y1 = pos().Y + dy;
        newRect.Y1 = r.Y1 - imax(0, minSize.height - r.size().height);
        break;
      }

    case uiFrameItem::BottomLeftResize:
      {
        Rect r = newRect;
        r.X1 = pos().X + dx;
        newRect.X1 = r.X1 - imax(0, minSize.width - r.size().width);
        r.Y2 = pos().Y + m_sizeAtMouseDown.height + dy;
        newRect.Y2 = r.Y2 + imax(0, minSize.height - r.size().height);
        break;
      }

    case uiFrameItem::BottomCenterResize:
      newRect = newRect.resize(newRect.width(), imax(m_sizeAtMouseDown.height + dy, minSize.height));
      break;

    case uiFrameItem::BottomRightResize:
      newRect = newRect.resize(imax(m_sizeAtMouseDown.width + dx, minSize.width), imax(m_sizeAtMouseDown.height + dy, minSize.height));
      break;

    default:
      return; // no action
  }

  // reshape to newRect or draw the reshaping box)
  if (mouseIsDown == false || (app()->appProps().realtimeReshaping && m_mouseDownFrameItem != uiFrameItem::MoveArea) || (app()->appProps().realtimeMoving && m_mouseDownFrameItem == uiFrameItem::MoveArea)) {
    m_lastReshapingBox = Rect();
    app()->reshapeWindow(this, newRect);
  } else
    drawReshapingBox(newRect);
}


void uiFrame::drawReshapingBox(Rect boxRect)
{
  int clientOffsetY = clientRect(uiOrigin::Window).Y1;
  canvas()->setOrigin(parent()->rect(uiOrigin::Screen).pos());
  canvas()->setClippingRect(parent()->clientRect(uiOrigin::Window));
  PaintOptions popt;
  popt.NOT = true;
  canvas()->setPaintOptions(popt);
  if (m_lastReshapingBox != Rect()) {
    canvas()->drawRectangle(m_lastReshapingBox);
    if (m_titleLength > 0)
      canvas()->drawLine(m_lastReshapingBox.X1, m_lastReshapingBox.Y1 + clientOffsetY, m_lastReshapingBox.X2, m_lastReshapingBox.Y1 + clientOffsetY);
  }
  if (boxRect != Rect()) {
    canvas()->drawRectangle(boxRect);
    if (m_titleLength > 0)
      canvas()->drawLine(boxRect.X1, boxRect.Y1 + clientOffsetY, boxRect.X2, boxRect.Y1 + clientOffsetY);
  }
  canvas()->setPaintOptions(PaintOptions());
  m_lastReshapingBox = boxRect;
}


void uiFrame::movingFreeMouse(int mouseX, int mouseY)
{
  uiFrameItem prevSensPos = m_mouseMoveFrameItem;

  m_mouseMoveFrameItem = getFrameItemAt(mouseX, mouseY);

  if ((m_mouseMoveFrameItem == uiFrameItem::CloseButton || prevSensPos == uiFrameItem::CloseButton) && m_mouseMoveFrameItem != prevSensPos)
    repaint(getBtnRect(0));

  if ((m_mouseMoveFrameItem == uiFrameItem::MaximizeButton || prevSensPos == uiFrameItem::MaximizeButton) && m_mouseMoveFrameItem != prevSensPos)
    repaint(getBtnRect(1));

  if ((m_mouseMoveFrameItem == uiFrameItem::MinimizeButton || prevSensPos == uiFrameItem::MinimizeButton) && m_mouseMoveFrameItem != prevSensPos)
    repaint(getBtnRect(2));

  CursorName cur = windowStyle().defaultCursor;

  switch (m_mouseMoveFrameItem) {

    case uiFrameItem::TopLeftResize:
      cur = CursorName::CursorResize2;
      break;

    case uiFrameItem::TopCenterResize:
      cur = CursorName::CursorResize3;
      break;

    case uiFrameItem::TopRightResize:
      cur = CursorName::CursorResize1;
      break;

    case uiFrameItem::CenterLeftResize:
      cur = CursorName::CursorResize4;
      break;

    case uiFrameItem::CenterRightResize:
      cur = CursorName::CursorResize4;
      break;

    case uiFrameItem::BottomLeftResize:
      cur = CursorName::CursorResize1;
      break;

    case uiFrameItem::BottomCenterResize:
      cur = CursorName::CursorResize3;
      break;

    case uiFrameItem::BottomRightResize:
      cur = CursorName::CursorResize2;
      break;

    default:
      break;
  }

  app()->setMouseCursor(cur);
}


void uiFrame::handleButtonsClick(int x, int y, bool doubleClick)
{
  if (m_titleLength > 0) {
    if (m_frameProps.hasCloseButton && getBtnRect(0).contains(x, y) && getBtnRect(0).contains(m_mouseDownPos)) {
      // generate UIEVT_CLOSE event
      uiEvent evt = uiEvent(this, UIEVT_CLOSE);
      app()->postEvent(&evt);
    } else if (m_frameProps.hasMaximizeButton && ((getBtnRect(1).contains(x, y) && getBtnRect(1).contains(m_mouseDownPos)) ||
                                                  (doubleClick && titleBarRect().contains(x, y)))) {
      // maximize or restore on:
      //   - click on maximize/restore button
      //   - double click on the title bar
      app()->maximizeFrame(this, !m_frameState.maximized && !m_frameState.minimized);  // used also for "restore" from minimized
    } else if (m_frameProps.hasMinimizeButton && !m_frameState.minimized && getBtnRect(2).contains(x, y) && getBtnRect(2).contains(m_mouseDownPos)) {
      app()->minimizeFrame(this, !m_frameState.minimized);
    } else
      return;
    // this avoids the button remains selected (background colored) when window change size
    m_mouseMoveFrameItem = uiFrameItem::None;
  }
}


// uiFrame
////////////////////////////////////////////////////////////////////////////////////////////////////



////////////////////////////////////////////////////////////////////////////////////////////////////
// uiControl


uiControl::uiControl(uiWindow * parent, const Point & pos, const Size & size, bool visible, uint32_t styleClassID)
  : uiWindow(parent, pos, size, visible, 0)
{
  objectType().uiControl = true;
  windowProps().activable = false;

  if (app()->style() && (styleClassID || app()->style()->applyToUnstyled))
    app()->style()->setStyle(this, styleClassID);
}


uiControl::~uiControl()
{
}


void uiControl::processEvent(uiEvent * event)
{
  uiWindow::processEvent(event);
}



// uiControl
////////////////////////////////////////////////////////////////////////////////////////////////////



////////////////////////////////////////////////////////////////////////////////////////////////////
// uiButton


uiButton::uiButton(uiWindow * parent, char const * text, const Point & pos, const Size & size, uiButtonKind kind, bool visible, uint32_t styleClassID)
  : uiControl(parent, pos, size, visible, 0),
    m_text(nullptr),
    m_textExtent(0),
    m_down(false),
    m_kind(kind)
{
  objectType().uiButton = true;

  windowProps().focusable = true;

  windowStyle().borderSize         = 1;
  windowStyle().focusedBorderSize  = 2;
  windowStyle().borderColor        = RGB888(64, 64, 64);

  if (app()) {
    m_buttonStyle.adaptToDisplayColors(app()->displayColors());
    if (app()->style() && (styleClassID || app()->style()->applyToUnstyled))
      app()->style()->setStyle(this, styleClassID);
  }

  setText(text);
}


uiButton::~uiButton()
{
  free(m_text);
}


void uiButton::setText(char const * value)
{
  auto len = strlen(value);
  m_text = (char*) realloc(m_text, len + 1);
  strcpy(m_text, value);

  m_textExtent = canvas()->textExtent(m_buttonStyle.textFont, value);
}


void uiButton::paintButton()
{
  Rect bkgRect = uiControl::clientRect(uiOrigin::Window);
  // background
  RGB888 bkColor = m_down ? m_buttonStyle.downBackgroundColor : m_buttonStyle.backgroundColor;
  if (app()->capturedMouseWindow() == this)
    bkColor = m_buttonStyle.mouseDownBackgroundColor;
  else if (isMouseOver())
    bkColor = m_buttonStyle.mouseOverBackgroundColor;
  canvas()->setBrushColor(bkColor);
  canvas()->fillRectangle(bkgRect);
  // content (text and bitmap)
  paintContent(bkgRect);
}


void uiButton::paintContent(Rect const & rect)
{
  Bitmap const * bitmap = m_down ? m_buttonStyle.downBitmap : m_buttonStyle.bitmap;
  int textHeight        = m_buttonStyle.textFont->height;
  int bitmapWidth       = bitmap ? bitmap->width : 0;
  int bitmapHeight      = bitmap ? bitmap->height : 0;
  int bitmapTextSpace   = bitmap ? m_buttonStyle.bitmapTextSpace : 0;

  int x = rect.X1 + (rect.size().width - m_textExtent - bitmapTextSpace - bitmapWidth) / 2;
  int y = rect.Y1 + (rect.size().height - imax(textHeight, bitmapHeight)) / 2;

  if (bitmap) {
    canvas()->drawBitmap(x, y, bitmap);
    x += bitmapWidth + bitmapTextSpace;
    y += (imax(textHeight, bitmapHeight) - textHeight) / 2;
  }
  canvas()->setGlyphOptions(GlyphOptions().FillBackground(false).DoubleWidth(0).Bold(false).Italic(false).Underline(false).Invert(0));
  if (isMouseOver())
    canvas()->setPenColor(m_buttonStyle.mouseOverTextColor);
  else if (m_down)
    canvas()->setPenColor(m_buttonStyle.downTextColor);
  else
    canvas()->setPenColor(m_buttonStyle.textColor);
  canvas()->drawText(m_buttonStyle.textFont, x, y, m_text);
}


void uiButton::processEvent(uiEvent * event)
{
  uiControl::processEvent(event);

  switch (event->id) {

    case UIEVT_PAINT:
      beginPaint(event, uiControl::clientRect(uiOrigin::Window));
      paintButton();
      break;

    case UIEVT_CLICK:
      trigger();
      onClick();
      break;

    case UIEVT_MOUSEENTER:
      repaint();  // to update background color
      break;

    case UIEVT_MOUSEBUTTONDOWN:
      if (event->params.mouse.changedButton == 1)
        repaint();
      onMouseDown(event->params.mouse);
      break;

    case UIEVT_MOUSEBUTTONUP:
      onMouseUp(event->params.mouse);
      break;

    case UIEVT_MOUSELEAVE:
      repaint();  // to update background
      break;

    case UIEVT_KEYUP:
      if (event->params.key.VK == VK_RETURN || event->params.key.VK == VK_KP_ENTER || event->params.key.VK == VK_SPACE) {
        trigger();
        onClick();
      }
      break;

    default:
      break;
  }
}


// action to perform on mouse up or keyboard space/enter
void uiButton::trigger()
{
  if (m_kind == uiButtonKind::Switch) {
    m_down = !m_down;
    onChange();
  }
  repaint();
}


void uiButton::setDown(bool value)
{
  if (value != m_down) {
    m_down = value;
    repaint();
  }
}



// uiButton
////////////////////////////////////////////////////////////////////////////////////////////////////




////////////////////////////////////////////////////////////////////////////////////////////////////
// uiTextEdit


uiTextEdit::uiTextEdit(uiWindow * parent, char const * text, const Point & pos, const Size & size, bool visible, uint32_t styleClassID)
  : uiControl(parent, pos, size, visible, 0),
    m_text(nullptr),
    m_textLength(0),
    m_textSpace(0),
    m_viewX(0),
    m_cursorCol(0),
    m_selCursorCol(0),
    m_codepage(nullptr)
{
  objectType().uiTextEdit = true;

  windowProps().focusable = true;

  windowStyle().defaultCursor = CursorName::CursorTextInput;
  windowStyle().borderColor   = RGB888(64, 64, 64);
  windowStyle().borderSize    = 1;

  if (app()) {
    m_textEditStyle.adaptToDisplayColors(app()->displayColors());
    if (app()->style() && (styleClassID || app()->style()->applyToUnstyled))
      app()->style()->setStyle(this, styleClassID);
  }

  setText(text);
}


uiTextEdit::~uiTextEdit()
{
  free(m_text);
}


void uiTextEdit::setText(char const * value)
{
  if (value) {
    m_textLength = (int) strlen(value);
    checkAllocatedSpace(m_textLength);
    strcpy(m_text, value);
  } else {
    checkAllocatedSpace(0);
    m_text[0] = 0;
    m_textLength = 0;
  }
  textReplaced();
}


// the cursor (and the selection) must stay inside the new text: puts it at the end
void uiTextEdit::textReplaced()
{
  m_viewX        = 0;
  m_cursorCol    = 0;
  m_selCursorCol = 0;
  if (m_contentRect.X2 > m_contentRect.X1) {   // painted at least once: scrolls to show the cursor
    moveCursor(m_textLength, m_textLength);
    updateCaret();   // moveCursor() does nothing when the cursor doesn't move (e.g. empty text)
  } else
    m_cursorCol = m_selCursorCol = m_textLength;
}


void uiTextEdit::setTextFmt(const char *format, ...)
{
  va_list ap;
  va_start(ap, format);
  int size = vsnprintf(nullptr, 0, format, ap) + 1;
  if (size > 0) {
    va_end(ap);
    va_start(ap, format);
    checkAllocatedSpace(size + 1);
    vsnprintf(m_text, size, format, ap);
    m_textLength = (int) strlen(m_text);
    textReplaced();
  }
  va_end(ap);
}


void uiTextEdit::processEvent(uiEvent * event)
{
  uiControl::processEvent(event);

  switch (event->id) {

    case UIEVT_PAINT:
      beginPaint(event, uiControl::clientRect(uiOrigin::Window));
      paintTextEdit();
      if (m_textEditProps.hasCaret)
        app()->setCaret(true); // force blinking (previous painting may cover caret)
      break;

    case UIEVT_MOUSEBUTTONDOWN:
      if (event->params.mouse.changedButton == 1) {
        int col = getColFromMouseX(event->params.mouse.status.X);
        moveCursor(col, col);
        repaint();
      }
      break;

    case UIEVT_MOUSEBUTTONUP:
      break;

    case UIEVT_MOUSEENTER:
      repaint();  // to update background color
      break;

    case UIEVT_MOUSELEAVE:
      repaint();  // to update background and border
      break;

    case UIEVT_MOUSEMOVE:
      // dragging mouse? select
      if (app()->capturedMouseWindow() == this)
        moveCursor(getColFromMouseX(event->params.mouse.status.X), m_selCursorCol);
      break;

    case UIEVT_SETFOCUS:
      if (m_textEditProps.hasCaret) {
        updateCaret();
        app()->showCaret(this);
      }
      repaint();
      break;

    case UIEVT_KILLFOCUS:
      if (m_textEditProps.hasCaret)
        app()->showCaret(NULL);
      moveCursor(0, 0);
      repaint();
      break;

    case UIEVT_KEYDOWN:
      handleKeyDown(event->params.key);
      break;

    case UIEVT_KEYTYPE:
      onKeyType(event->params.key);
      break;

    case UIEVT_DBLCLICK:
      selectWordAt(event->params.mouse.status.X);
      break;

    default:
      break;
  }
}


int uiTextEdit::keyToASCII(uiKeyEventInfo const & key)
{
  // check codepage consistency
  if (m_codepage == nullptr || m_codepage->codepage != m_textEditStyle.textFont->codepage)
    m_codepage = CodePages::get(m_textEditStyle.textFont->codepage);

  VirtualKeyItem item = { };
  item.vk    = key.VK;
  item.CTRL  = key.CTRL;
  item.SHIFT = key.SHIFT;
  return virtualKeyToASCII(item, m_codepage);
}


void uiTextEdit::handleKeyDown(uiKeyEventInfo const & key)
{
  if (m_textEditProps.allowEdit) {
    switch (key.VK) {

      case VK_BACKSPACE:
        if (m_cursorCol != m_selCursorCol)
          removeSel();  // there is a selection, same behavior of VK_DELETE
        else if (m_cursorCol > 0) {
          // remove character at left
          moveCursor(m_cursorCol - 1, m_cursorCol - 1);
          removeSel();
        }
        break;

      case VK_DELETE:
      case VK_KP_DELETE:
        removeSel();
        break;

      default:
      {
        // normal keys

        // we don't use key.ASCII because it uses codepage stored in Keyboard object but
        // each textedit may have a different font and codepage
        auto ASCII = keyToASCII(key);

        // ALT shortcuts are not characters (e.g. they open the menus of a uiMenuBar): left ALT + key, AltGr + a
        // letter or digit. AltGr + a symbol of the layout ("@", "[", "#"...) is a character
        if ((key.LALT || key.RALT) && uiIsAltShortcut(key, ASCII))
          ASCII = 0;

        if (ASCII >= 0x20 && ASCII != 0x7F) {
          if (m_cursorCol != m_selCursorCol)
            removeSel();  // there is a selection, same behavior of VK_DELETE
          insert(ASCII);
        }
        break;
      }
    }
  }

  switch (key.VK) {

    case VK_LEFT:
    case VK_KP_LEFT:
    {
      // LEFT                : cancel selection and move cursor by one character
      // SHIFT + LEFT        : move cursor and select
      // CTRL + LEFT         : cancel selection and move cursor by one word
      // SHIFT + CTRL + LEFT : move cursor by one word and select
      int newCurCol = key.CTRL ? getWordPosAtLeft() : m_cursorCol - 1;
      moveCursor(newCurCol, (key.SHIFT ? m_selCursorCol : newCurCol));
      break;
    }

    case VK_RIGHT:
    case VK_KP_RIGHT:
    {
      // RIGHT                : cancel selection and move cursor by one character
      // SHIFT + RIGHT        : move cursor and select
      // CTRL + RIGHT         : cancel selection and move cursor by one word
      // SHIFT + CTRL + RIGHT : move cursor by one word and select
      int newCurCol = key.CTRL ? getWordPosAtRight() : m_cursorCol + 1;
      moveCursor(newCurCol, (key.SHIFT ? m_selCursorCol : newCurCol));
      break;
    }

    case VK_HOME:
    case VK_KP_HOME:
      // SHIFT + HOME, select up to Home
      // HOME, move cursor to home
      moveCursor(0, (key.SHIFT ? m_selCursorCol : 0));
      break;

    case VK_END:
    case VK_KP_END:
      // SHIFT + END, select up to End
      // END, move cursor to End
      moveCursor(m_textLength, (key.SHIFT ? m_selCursorCol : m_textLength));
      break;

    default:
    {
      if (key.CTRL) {
        // keys with CTRL
        switch (key.VK) {
          case VK_a:
            // CTRL+A, select all
            moveCursor(m_textLength, 0);
            break;
          default:
            break;
        }
      }
      break;
    }
  }
}


Rect uiTextEdit::getEditRect()
{
  return uiControl::clientRect(uiOrigin::Window);
}


void uiTextEdit::paintTextEdit()
{
  m_contentRect = getEditRect();
  // background
  RGB888 bkColor = hasFocus() ? m_textEditStyle.focusedBackgroundColor : (isMouseOver() ? m_textEditStyle.mouseOverBackgroundColor : m_textEditStyle.backgroundColor);
  canvas()->setBrushColor(bkColor);
  canvas()->fillRectangle(m_contentRect);
  // content
  paintContent();
}


// get width of specified character
// return glyph data of the specified character
uint8_t const * uiTextEdit::getCharInfo(char ch, int * width)
{
  if (m_textEditProps.passwordMode)
    ch = '*';
  uint8_t const * chptr;
  if (m_textEditStyle.textFont->chptr) {
    // variable width
    chptr = m_textEditStyle.textFont->data + m_textEditStyle.textFont->chptr[(uint8_t)ch];
    *width = *chptr++;
  } else {
    // fixed width: each glyph is height rows of (width + 7) / 8 bytes
    auto font = m_textEditStyle.textFont;
    chptr = font->data + (uint8_t)ch * font->height * ((font->width + 7) / 8);
    *width = font->width;
  }
  return chptr;
}


void uiTextEdit::paintContent()
{
  m_contentRect = m_contentRect.shrink(2);
  canvas()->setClippingRect(canvas()->getClippingRect().intersection(m_contentRect));
  canvas()->setPenColor(m_textEditStyle.textColor);

  GlyphOptions glyphOpt = GlyphOptions().FillBackground(false).DoubleWidth(0).Bold(false).Italic(false).Underline(false).Invert(0);
  if (m_selCursorCol != m_cursorCol)
    glyphOpt.FillBackground(true);
  canvas()->setGlyphOptions(glyphOpt);

  for (int x = m_contentRect.X1 + m_viewX, y = m_contentRect.Y1, col = 0, fontWidth; m_text[col]; ++col, x += fontWidth) {
    uint8_t const * chptr = getCharInfo(m_text[col], &fontWidth);
    if (m_selCursorCol != m_cursorCol && (col == m_selCursorCol || col == m_cursorCol)) {
      glyphOpt.invert = !glyphOpt.invert;
      canvas()->setGlyphOptions(glyphOpt);
    }
    if (x >= m_contentRect.X1 && x <= m_contentRect.X2)
      canvas()->drawGlyph(x, y, fontWidth, m_textEditStyle.textFont->height, chptr, 0);
  }
}


// returns the X coordinate where is character "col"
// return value is < m_contentRect.X1 if "col" is at left of visible area
// return value is > m_contentRect.X2 if "col" is at the right of visible area
int uiTextEdit::charColumnToWindowX(int col)
{
  int x = m_contentRect.X1 + m_viewX;
  for (int curcol = 0, fontWidth; m_text[curcol]; ++curcol, x += fontWidth) {
    getCharInfo(m_text[curcol], &fontWidth);
    if (curcol == col)
      break;
  }
  return x;
}


// update caret coordinates from current pos (m_cursorCol)
void uiTextEdit::updateCaret()
{
  if (m_textEditProps.hasCaret) {
    int x = charColumnToWindowX(m_cursorCol);
    int h = m_textEditStyle.textFont->height;
    int cw = 0;
    if (m_textEditProps.caretShape != uiCaretShape::VerticalBar)
      getCharInfo(m_cursorCol < m_textLength && m_text[m_cursorCol] != ' ' ? m_text[m_cursorCol] : 'n', &cw);   // proportional space is narrow
    switch (m_textEditProps.caretShape) {
      case uiCaretShape::Underscore:
        app()->setCaret(Rect(x, m_contentRect.Y1 + h - 1, x + cw - 1, m_contentRect.Y1 + h));
        break;
      case uiCaretShape::Block:
        app()->setCaret(Rect(x, m_contentRect.Y1, x + cw - 1, m_contentRect.Y1 + h - 1));
        break;
      default:
        app()->setCaret(Rect(x, m_contentRect.Y1, x, m_contentRect.Y1 + h));
        break;
    }
  }
}


// col (cursor position):
//     0 up to m_textLength. For example having a m_text="1234", min col is 0, max col is 4 (passing last char).
// selCol (selection position):
//     0 up to m_textLength
void uiTextEdit::moveCursor(int col, int selCol)
{
  col    = iclamp(col, 0, m_textLength);
  selCol = iclamp(selCol, 0, m_textLength);

  if (col == m_cursorCol && selCol == m_selCursorCol)
    return; // nothing to do

  bool doRepaint = false;

  // there was a selection, now there is no selection
  if (m_cursorCol != m_selCursorCol && col == selCol)
    doRepaint = true;

  m_cursorCol    = col;
  m_selCursorCol = selCol;

  if (m_cursorCol != m_selCursorCol)
    doRepaint = true;

  // need to scroll?
  int x = charColumnToWindowX(m_cursorCol);

  int prevCharWidth = 0;
  if (col > 0)
    getCharInfo(m_text[col - 1], &prevCharWidth);

  int charWidth;
  getCharInfo(m_text[col < m_textLength ? col : col - 1], &charWidth);

  if (x - prevCharWidth < m_contentRect.X1) {
    // scroll right
    m_viewX += m_contentRect.X1 - (x - prevCharWidth);
    doRepaint = true;
  } else if (x + charWidth > m_contentRect.X2) {
    // scroll left
    m_viewX -= (x + charWidth - m_contentRect.X2);
    doRepaint = true;
  }

  updateCaret();

  if (doRepaint)
    repaint();
}


// return column (that is character index in m_text[]) from specified mouseX
int uiTextEdit::getColFromMouseX(int mouseX)
{
  int col = 0;
  for (int x = m_contentRect.X1 + m_viewX, fontWidth; m_text[col]; ++col, x += fontWidth) {
    getCharInfo(m_text[col], &fontWidth);
    if (mouseX < x || (mouseX >= x && mouseX < x + fontWidth))
      break;
  }
  return col;
}


// requiredLength does NOT include ending zero
void uiTextEdit::checkAllocatedSpace(int requiredLength)
{
  ++requiredLength; // add ending zero
  if (m_textSpace < requiredLength) {
    if (m_textSpace == 0) {
      // first time allocates exact space
      m_textSpace = requiredLength;
    } else {
      // next times allocate double
      while (m_textSpace < requiredLength)
        m_textSpace *= 2;
    }
    m_text = (char*) realloc(m_text, m_textSpace);
  }
}


// insert specified char at m_cursorCol
void uiTextEdit::insert(char c)
{
  ++m_textLength;
  checkAllocatedSpace(m_textLength);
  memmove(m_text + m_cursorCol + 1, m_text + m_cursorCol, m_textLength - m_cursorCol);
  m_text[m_cursorCol] = c;
  moveCursor(m_cursorCol + 1, m_cursorCol + 1);
  onChange();
  repaint();
}


// remove from m_cursorCol to m_selCursorCol
void uiTextEdit::removeSel()
{
  if (m_textLength > 0) {
    if (m_cursorCol > m_selCursorCol)
      iswap(m_cursorCol, m_selCursorCol);
    int count = imax(1, m_selCursorCol - m_cursorCol);
    if (m_cursorCol < m_textLength) {
      memmove(m_text + m_cursorCol, m_text + m_cursorCol + count, m_textLength - m_cursorCol - count + 1);
      m_textLength -= count;
      moveCursor(m_cursorCol, m_cursorCol);
      onChange();
      repaint();
    }
  }
}


// return starting position of next word at left of m_cursorCol
int uiTextEdit::getWordPosAtLeft()
{
  int col = m_cursorCol - 1;
  while (col > 0 && (!isspace(m_text[col - 1]) || isspace(m_text[col])))
    --col;
  return imax(0, col);
}


// return starting position of next word at right of m_cursorCol
int uiTextEdit::getWordPosAtRight()
{
  int col = m_cursorCol + 1;
  while (col < m_textLength && (!isspace(m_text[col - 1]) || isspace(m_text[col])))
    ++col;
  return imin(m_textLength, col);
}


// if mouseX is at space, select all space at left and right
// if mouseX is at character, select all characters at left and right
void uiTextEdit::selectWordAt(int mouseX)
{
  int col = getColFromMouseX(mouseX), left = col, right = col;
  bool lspc = isspace(m_text[col]);  // look for spaces?
  while (left > 0 && (bool)isspace(m_text[left - 1]) == lspc)
    --left;
  while (right < m_textLength && (bool)isspace(m_text[right]) == lspc)
    ++right;
  moveCursor(left, right);
}



// uiTextEdit
////////////////////////////////////////////////////////////////////////////////////////////////////




////////////////////////////////////////////////////////////////////////////////////////////////////
// uiLabel


uiLabel::uiLabel(uiWindow * parent, char const * text, const Point & pos, const Size & size, bool visible, uint32_t styleClassID)
  : uiControl(parent, pos, size, visible, 0),
    m_text(nullptr)
{
  objectType().uiLabel = true;

  windowProps().focusable = false;
  windowStyle().borderSize = 0;

  if (app()) {
    m_labelStyle.adaptToDisplayColors(app()->displayColors());
    if (app()->style() && (styleClassID || app()->style()->applyToUnstyled))
      app()->style()->setStyle(this, styleClassID);
  }

  m_autoSize = (size.width == 0 && size.height == 0);

  setText(text);
}


uiLabel::~uiLabel()
{
  free(m_text);
}


void uiLabel::setText(char const * value)
{
  auto len = strlen(value);
  m_text = (char*) realloc(m_text, len + 1);
  strcpy(m_text, value);
  update();
}


void uiLabel::setTextFmt(const char *format, ...)
{
  va_list ap;
  va_start(ap, format);
  int size = vsnprintf(nullptr, 0, format, ap) + 1;
  if (size > 0) {
    va_end(ap);
    va_start(ap, format);
    m_text = (char*) realloc(m_text, size + 1);
    vsnprintf(m_text, size, format, ap);
    update();
  }
  va_end(ap);
}


void uiLabel::update()
{
  if (m_autoSize)
    app()->resizeWindow(this, canvas()->textExtent(m_labelStyle.textFont, m_text), m_labelStyle.textFont->height);
  repaint();
}


void uiLabel::paintLabel()
{
  Rect r = uiControl::clientRect(uiOrigin::Window);
  canvas()->setBrushColor(m_labelStyle.backgroundColor);
  canvas()->fillRectangle(r);
  canvas()->setGlyphOptions(GlyphOptions().FillBackground(false).DoubleWidth(0).Bold(false).Italic(false).Underline(false).Invert(0));
  canvas()->setPenColor(m_labelStyle.textColor);

  int x = r.X1; // default left align

  switch (m_labelStyle.textAlign) {
    case uiHAlign::Right:
      x = r.X2 - canvas()->textExtent(m_labelStyle.textFont, m_text);
      break;
    case uiHAlign::Center:
      x = r.X1 + (r.width() - canvas()->textExtent(m_labelStyle.textFont, m_text)) / 2;
      break;
    default:
      break;
  }

  int y = r.Y1 + (r.height() - m_labelStyle.textFont->height) / 2;
  canvas()->drawText(m_labelStyle.textFont, x, y, m_text);
}


void uiLabel::processEvent(uiEvent * event)
{
  uiControl::processEvent(event);

  switch (event->id) {

    case UIEVT_PAINT:
      beginPaint(event, uiControl::clientRect(uiOrigin::Window));
      paintLabel();
      break;

    case UIEVT_CLICK:
      onClick();
      break;

    default:
      break;
  }
}


// uiLabel
////////////////////////////////////////////////////////////////////////////////////////////////////



////////////////////////////////////////////////////////////////////////////////////////////////////
// uiStaticLabel


uiStaticLabel::uiStaticLabel(uiWindow * parent, char const * text, const Point & pos, bool visible, uint32_t styleClassID)
  : uiControl(parent, pos, Size(0, 0), visible, 0),
    m_text(nullptr)
{
  objectType().uiStaticLabel = true;

  windowProps().focusable = false;
  windowStyle().borderSize = 0;

  if (app()) {
    m_staticLabelStyle.adaptToDisplayColors(app()->displayColors());
    if (app()->style() && (styleClassID || app()->style()->applyToUnstyled))
      app()->style()->setStyle(this, styleClassID);
  }

  setText(text);
}


void uiStaticLabel::setText(char const * value)
{
  m_text = value;
  update();
}


void uiStaticLabel::update()
{
  app()->resizeWindow(this, canvas()->textExtent(m_staticLabelStyle.textFont, m_text), m_staticLabelStyle.textFont->height);
  repaint();
}


void uiStaticLabel::paintLabel()
{
  Rect r = uiControl::clientRect(uiOrigin::Window);
  canvas()->setBrushColor(m_staticLabelStyle.backgroundColor);
  canvas()->fillRectangle(r);
  canvas()->setGlyphOptions(GlyphOptions().FillBackground(false).DoubleWidth(0).Bold(false).Italic(false).Underline(false).Invert(0));
  canvas()->setPenColor(m_staticLabelStyle.textColor);

  int x = r.X1; // default left align
  int y = r.Y1 + (r.height() - m_staticLabelStyle.textFont->height) / 2;
  canvas()->drawText(m_staticLabelStyle.textFont, x, y, m_text);
}


void uiStaticLabel::processEvent(uiEvent * event)
{
  uiControl::processEvent(event);

  switch (event->id) {

    case UIEVT_PAINT:
      beginPaint(event, uiControl::clientRect(uiOrigin::Window));
      paintLabel();
      break;

    default:
      break;
  }
}


// uiStaticLabel
////////////////////////////////////////////////////////////////////////////////////////////////////




////////////////////////////////////////////////////////////////////////////////////////////////////
// uiImage
// TODO? bitmap is not copied, but just referenced


uiImage::uiImage(uiWindow * parent, Bitmap const * bitmap, const Point & pos, const Size & size, bool visible, uint32_t styleClassID)
  : uiControl(parent, pos, size, visible, 0),
    m_bitmap(nullptr)
{
  objectType().uiImage = true;

  windowProps().focusable = false;
  windowStyle().borderSize = 0;

  if (app()) {
    m_imageStyle.adaptToDisplayColors(app()->displayColors());
    if (app()->style() && (styleClassID || app()->style()->applyToUnstyled))
      app()->style()->setStyle(this, styleClassID);
  }

  m_autoSize = (size.width == 0 && size.height == 0);

  setBitmap(bitmap);
}


uiImage::~uiImage()
{
}


void uiImage::setBitmap(Bitmap const * bitmap)
{
  m_bitmap = bitmap;

  if (m_autoSize && bitmap)
    app()->resizeWindow(this, bitmap->width, bitmap->height);
}


void uiImage::paintImage()
{
  Rect r = uiControl::clientRect(uiOrigin::Window);
  canvas()->setBrushColor(m_imageStyle.backgroundColor);
  canvas()->fillRectangle(r);
  if (m_bitmap) {
    int x = r.X1 + (r.X2 + 1 - m_bitmap->width) / 2;
    int y = r.Y1 + (r.Y2 + 1 - m_bitmap->height) / 2;
    canvas()->drawBitmap(x, y, m_bitmap);
  }
}


void uiImage::processEvent(uiEvent * event)
{
  uiControl::processEvent(event);

  switch (event->id) {

    case UIEVT_PAINT:
      beginPaint(event, uiControl::clientRect(uiOrigin::Window));
      paintImage();
      break;

    default:
      break;
  }
}


// uiImage
////////////////////////////////////////////////////////////////////////////////////////////////////



////////////////////////////////////////////////////////////////////////////////////////////////////
// uiPanel


uiPanel::uiPanel(uiWindow * parent, const Point & pos, const Size & size, bool visible, uint32_t styleClassID)
  : uiControl(parent, pos, size, visible, 0)
{
  objectType().uiPanel = true;

  windowProps().focusable = false;
  windowStyle().borderSize = 1;
  windowStyle().borderColor = RGB888(64, 64, 64);

  if (app()) {
    m_panelStyle.adaptToDisplayColors(app()->displayColors());
    if (app()->style() && (styleClassID || app()->style()->applyToUnstyled))
      app()->style()->setStyle(this, styleClassID);
  }
}


uiPanel::~uiPanel()
{
}


void uiPanel::paintPanel()
{
  Rect bkgRect = uiControl::clientRect(uiOrigin::Window);
  // background
  canvas()->setBrushColor(m_panelStyle.backgroundColor);
  canvas()->fillRectangle(bkgRect);
}


void uiPanel::processEvent(uiEvent * event)
{
  uiControl::processEvent(event);

  switch (event->id) {

    case UIEVT_PAINT:
      beginPaint(event, uiControl::clientRect(uiOrigin::Window));
      paintPanel();
      break;

    default:
      break;
  }
}


// uiPanel
////////////////////////////////////////////////////////////////////////////////////////////////////



////////////////////////////////////////////////////////////////////////////////////////////////////
// uiPaintBox


uiPaintBox::uiPaintBox(uiWindow * parent, const Point & pos, const Size & size, bool visible, uint32_t styleClassID)
  : uiScrollableControl(parent, pos, size, visible, 0)
{
  objectType().uiPaintBox = true;

  windowProps().focusable = false;
  windowStyle().borderSize  = 1;
  windowStyle().borderColor = RGB888(64, 64, 64);

  if (app()) {
    m_paintBoxStyle.adaptToDisplayColors(app()->displayColors());
    if (app()->style() && (styleClassID || app()->style()->applyToUnstyled))
      app()->style()->setStyle(this, styleClassID);
  }
}


uiPaintBox::~uiPaintBox()
{
}


void uiPaintBox::paintPaintBox()
{
  Rect bkgRect = uiScrollableControl::clientRect(uiOrigin::Window);

  // background
  canvas()->setBrushColor(m_paintBoxStyle.backgroundColor);
  canvas()->fillRectangle(bkgRect);

  onPaint(bkgRect);
}


void uiPaintBox::processEvent(uiEvent * event)
{
  uiScrollableControl::processEvent(event);

  switch (event->id) {

    case UIEVT_PAINT:
      beginPaint(event, uiScrollableControl::clientRect(uiOrigin::Window));
      paintPaintBox();
      break;

    default:
      break;
  }
}


// uiPaintBox
////////////////////////////////////////////////////////////////////////////////////////////////////



////////////////////////////////////////////////////////////////////////////////////////////////////
// uiColorBox


uiColorBox::uiColorBox(uiWindow * parent, const Point & pos, const Size & size, Color color, bool visible, uint32_t styleClassID)
  : uiControl(parent, pos, size, visible, 0),
    m_color(color)
{
  objectType().uiColorBox = true;

  windowProps().focusable = true;
  windowStyle().borderSize = 1;
  windowStyle().borderColor = RGB888(64, 64, 64);

  if (app()->style() && (styleClassID || app()->style()->applyToUnstyled))
    app()->style()->setStyle(this, styleClassID);
}


uiColorBox::~uiColorBox()
{
}


void uiColorBox::setColor(Color value)
{
  m_color = value;
  repaint();
}


void uiColorBox::paintColorBox()
{
  Rect bkgRect = uiControl::clientRect(uiOrigin::Window);
  // main color
  canvas()->setBrushColor(m_color);
  canvas()->fillRectangle(bkgRect);
}


void uiColorBox::processEvent(uiEvent * event)
{
  uiControl::processEvent(event);

  switch (event->id) {

    case UIEVT_PAINT:
      beginPaint(event, uiControl::clientRect(uiOrigin::Window));
      paintColorBox();
      break;

    default:
      break;
  }
}


// uiPanel
////////////////////////////////////////////////////////////////////////////////////////////////////



////////////////////////////////////////////////////////////////////////////////////////////////////
// uiScrollableControl


uiScrollableControl::uiScrollableControl(uiWindow * parent, const Point & pos, const Size & size, bool visible, uint32_t styleClassID)
  : uiControl(parent, pos, size, visible, 0),
    m_HScrollBarPosition(0),
    m_HScrollBarVisible(0),
    m_HScrollBarRange(0),
    m_VScrollBarPosition(0),
    m_VScrollBarVisible(0),
    m_VScrollBarRange(0),
    m_mouseOverItem(uiScrollBarItem::None),
    m_scrollTimer(nullptr),
    m_mouseDownPos(Point(-1, -1))
{
  objectType().uiScrollableControl = true;

  if (app()) {
    m_scrollableControlStyle.adaptToDisplayColors(app()->displayColors());
    if (app()->style() && (styleClassID || app()->style()->applyToUnstyled))
      app()->style()->setStyle(this, styleClassID);
  }
}


uiScrollableControl::~uiScrollableControl()
{
  if (m_scrollTimer)
    app()->killTimer(m_scrollTimer);
}


// position: The position of the scrollbar in scroll units.
// visible: The size of the visible portion of the scrollbar, in scroll units.
// range: The maximum position of the scrollbar
void uiScrollableControl::setScrollBar(uiOrientation orientation, int position, int visible, int range, bool repaintScrollbar)
{
  position = iclamp(position, 0, range - visible);
  switch (orientation) {
    case uiOrientation::Vertical:
    {
      bool changedPos = (m_VScrollBarPosition != position);
      if (m_VScrollBarVisible != visible || m_VScrollBarRange != range || changedPos) {
        m_VScrollBarVisible  = visible;
        m_VScrollBarRange    = range;
        m_VScrollBarPosition = position;
        if (repaintScrollbar)
          repaintScrollBar(orientation);
        if (changedPos)
          onChangeVScrollBar();
      }
      break;
    }
    case uiOrientation::Horizontal:
    {
      bool changedPos = (m_HScrollBarPosition != position);
      if (m_HScrollBarVisible != visible || m_HScrollBarRange != range || changedPos) {
        m_HScrollBarVisible  = visible;
        m_HScrollBarRange    = range;
        m_HScrollBarPosition = position;
        if (repaintScrollbar)
          repaintScrollBar(orientation);
        if (changedPos)
          onChangeHScrollBar();
      }
      break;
    }
  };
}


void uiScrollableControl::repaintScrollBar(uiOrientation orientation)
{
  repaint( orientation == uiOrientation::Vertical ? getVScrollBarRects() : getHScrollBarRects() );
}


void uiScrollableControl::processEvent(uiEvent * event)
{
  uiControl::processEvent(event);

  switch (event->id) {

    case UIEVT_PAINT:
      beginPaint(event, uiControl::clientRect(uiOrigin::Window));
      paintScrollableControl();
      break;

    case UIEVT_MOUSEBUTTONDOWN:
      if (event->params.mouse.changedButton == 1) {
        m_mouseDownPos                = Point(event->params.mouse.status.X, event->params.mouse.status.Y);
        m_mouseDownHScrollBarPosition = m_HScrollBarPosition;
        m_mouseDownVScrollBarPosition = m_VScrollBarPosition;
        if (m_mouseOverItem == uiScrollBarItem::LeftButton || m_mouseOverItem == uiScrollBarItem::RightButton ||
            m_mouseOverItem == uiScrollBarItem::TopButton || m_mouseOverItem == uiScrollBarItem::BottomButton) {
          // start the timer to repeat buttons
          m_scrollTimer = app()->setTimer(this, 250);
          handleButtonsScroll();
        } else {
          handlePageScroll();
        }
        app()->combineMouseMoveEvents(true);
      }
      break;

    case UIEVT_MOUSEBUTTONUP:
      if (event->params.mouse.changedButton == 1) {
        app()->combineMouseMoveEvents(false);
        if (m_scrollTimer) {
          app()->killTimer(m_scrollTimer);
          m_scrollTimer = nullptr;
        }
      }
      break;

    case UIEVT_MOUSEMOVE:
      if (app()->capturedMouseWindow() == this)
        handleCapturedMouseMove(event->params.mouse.status.X, event->params.mouse.status.Y);
      else
        handleFreeMouseMove(event->params.mouse.status.X, event->params.mouse.status.Y);
      break;

    case UIEVT_MOUSEWHEEL:
      if (m_VScrollBarRange)
        setScrollBar(uiOrientation::Vertical, m_VScrollBarPosition + event->params.mouse.status.wheelDelta, m_VScrollBarVisible, m_VScrollBarRange);
      break;

    case UIEVT_TIMER:
      if (event->params.timerHandle == m_scrollTimer)
        handleButtonsScroll();
      break;

    default:
      break;
  }
}


void uiScrollableControl::handleButtonsScroll()
{
  switch (m_mouseOverItem) {
    case uiScrollBarItem::LeftButton:
      setScrollBar(uiOrientation::Horizontal, m_HScrollBarPosition - 1, m_HScrollBarVisible, m_HScrollBarRange);
      break;
    case uiScrollBarItem::RightButton:
      setScrollBar(uiOrientation::Horizontal, m_HScrollBarPosition + 1, m_HScrollBarVisible, m_HScrollBarRange);
      break;
    case uiScrollBarItem::TopButton:
      setScrollBar(uiOrientation::Vertical, m_VScrollBarPosition - 1, m_VScrollBarVisible, m_VScrollBarRange);
      break;
    case uiScrollBarItem::BottomButton:
      setScrollBar(uiOrientation::Vertical, m_VScrollBarPosition + 1, m_VScrollBarVisible, m_VScrollBarRange);
      break;
    default:
      break;
  }
}


void uiScrollableControl::handlePageScroll()
{
  switch (m_mouseOverItem) {
    case uiScrollBarItem::PageLeft:
      setScrollBar(uiOrientation::Horizontal, m_HScrollBarPosition - m_HScrollBarVisible, m_HScrollBarVisible, m_HScrollBarRange);
      break;
    case uiScrollBarItem::PageRight:
      setScrollBar(uiOrientation::Horizontal, m_HScrollBarPosition + m_HScrollBarVisible, m_HScrollBarVisible, m_HScrollBarRange);
      break;
    case uiScrollBarItem::PageUp:
      setScrollBar(uiOrientation::Vertical, m_VScrollBarPosition - m_VScrollBarVisible, m_VScrollBarVisible, m_VScrollBarRange);
      break;
    case uiScrollBarItem::PageDown:
      setScrollBar(uiOrientation::Vertical, m_VScrollBarPosition + m_VScrollBarVisible, m_VScrollBarVisible, m_VScrollBarRange);
      break;
    default:
      break;
  }
}


void uiScrollableControl::handleFreeMouseMove(int mouseX, int mouseY)
{
  auto prev = m_mouseOverItem;
  m_mouseOverItem = getItemAt(mouseX, mouseY);
  if (m_mouseOverItem != prev) {
    if (m_VScrollBarRange)
      repaintScrollBar(uiOrientation::Vertical);
    if (m_HScrollBarRange)
      repaintScrollBar(uiOrientation::Horizontal);
  }
}


void uiScrollableControl::handleCapturedMouseMove(int mouseX, int mouseY)
{
  if (m_mouseOverItem == uiScrollBarItem::HBar) {
    // dragging horizontal bar
    int offset = mouseX - m_mouseDownPos.X;
    int newPos = m_mouseDownHScrollBarPosition + offset * m_HScrollBarRange / m_HBarArea;
    setScrollBar(uiOrientation::Horizontal, newPos, m_HScrollBarVisible, m_HScrollBarRange);
  } else if (m_mouseOverItem == uiScrollBarItem::VBar) {
    // dragging vertical bar
    int offset = mouseY - m_mouseDownPos.Y;
    int newPos = m_mouseDownVScrollBarPosition + offset * m_VScrollBarRange / m_VBarArea;
    setScrollBar(uiOrientation::Vertical, newPos, m_VScrollBarVisible, m_VScrollBarRange);
  }
}


uiScrollBarItem uiScrollableControl::getItemAt(int x, int y)
{
  if (m_HScrollBarRange) {
    Rect lbtn, rbtn, bar;
    Rect box = getHScrollBarRects(&lbtn, &rbtn, &bar);
    if (lbtn.contains(x, y))
      return uiScrollBarItem::LeftButton;
    if (rbtn.contains(x, y))
      return uiScrollBarItem::RightButton;
    if (bar.contains(x, y))
      return uiScrollBarItem::HBar;
    if (box.contains(x, y))
      return x < bar.X1 ? uiScrollBarItem::PageLeft : uiScrollBarItem::PageRight;
  }
  if (m_VScrollBarRange) {
    Rect tbtn, bbtn, bar;
    Rect box = getVScrollBarRects(&tbtn, &bbtn, &bar);
    if (tbtn.contains(x, y))
      return uiScrollBarItem::TopButton;
    if (bbtn.contains(x, y))
      return uiScrollBarItem::BottomButton;
    if (bar.contains(x, y))
      return uiScrollBarItem::VBar;
    if (box.contains(x, y))
      return y < bar.Y1 ? uiScrollBarItem::PageUp: uiScrollBarItem::PageDown;
  }
  return uiScrollBarItem::None;
}


Rect uiScrollableControl::getVScrollBarRects(Rect * topButton, Rect * bottomButton, Rect * bar)
{
  Rect cArea = uiControl::clientRect(uiOrigin::Window);
  const int sbSize = m_scrollableControlStyle.scrollBarSize;
  Rect box = Rect(cArea.X2 + 1 - sbSize, cArea.Y1, cArea.X2, cArea.Y2 - (m_HScrollBarRange ? sbSize : 0));
  if (topButton && bottomButton && bar) {
    // buttons
    *topButton    = Rect(box.X1 + 2, box.Y1 + 2, box.X2 - 2, box.Y1 + sbSize - 2);
    *bottomButton = Rect(box.X1 + 2, box.Y2 - sbSize + 2, box.X2 - 2, box.Y2 - 2);
    // the bar
    int barAreaY1 = topButton->Y2 + 2;
    int barAreaY2 = bottomButton->Y1 - 2;
    m_VBarArea = barAreaY2 - barAreaY1 + 1;
    int barOffsetY = m_VScrollBarPosition * m_VBarArea / m_VScrollBarRange;
    int barHeight  = m_VScrollBarVisible * m_VBarArea / m_VScrollBarRange;
    *bar = Rect(box.X1 + 1, barAreaY1 + barOffsetY, box.X2 - 1, barAreaY1 + barOffsetY + barHeight);
  }
  return box;
}


Rect uiScrollableControl::getHScrollBarRects(Rect * leftButton, Rect * rightButton, Rect * bar)
{
  Rect cArea = uiControl::clientRect(uiOrigin::Window);
  const int sbSize = m_scrollableControlStyle.scrollBarSize;
  Rect box = Rect(cArea.X1, cArea.Y2 + 1 - sbSize, cArea.X2 - (m_VScrollBarRange ? sbSize : 0), cArea.Y2);
  if (leftButton && rightButton && bar) {
    // buttons
    *leftButton  = Rect(box.X1 + 2, box.Y1 + 2, box.X1 + sbSize - 2, box.Y2 - 2);
    *rightButton = Rect(box.X2 - sbSize + 2, box.Y1 + 2, box.X2 - 2, box.Y2 - 2);
    // the bar
    int barAreaX1 = leftButton->X2 + 2;
    int barAreaX2 = rightButton->X1 - 2;
    m_HBarArea = barAreaX2 - barAreaX1 + 1;
    int barOffsetX = m_HScrollBarPosition * m_HBarArea / m_HScrollBarRange;
    int barWidth   = m_HScrollBarVisible * m_HBarArea / m_HScrollBarRange;
    *bar = Rect(barAreaX1 + barOffsetX, box.Y1 + 1, barAreaX1 + barOffsetX + barWidth, box.Y2 - 1);
  }
  return box;
}


void uiScrollableControl::paintScrollableControl()
{
  RGB888 FColor          = m_scrollableControlStyle.scrollBarForegroundColor;
  RGB888 mouseOverFColor = m_scrollableControlStyle.mouseOverScrollBarForegroundColor;
  if (m_HScrollBarRange) {
    //// paint horizontal scroll bar (at bottom side of the window)
    Rect lbtn, rbtn, bar;
    Rect box = getHScrollBarRects(&lbtn, &rbtn, &bar);
    // background
    canvas()->setBrushColor(m_scrollableControlStyle.scrollBarBackgroundColor);
    canvas()->setPenColor(m_scrollableControlStyle.scrollBarBackgroundColor);
    canvas()->fillRectangle(Rect(box.X1, box.Y1, bar.X1 - 1, box.Y2)); // left part
    canvas()->fillRectangle(Rect(bar.X2 + 1, box.Y1, box.X2, box.Y2)); // right part
    canvas()->drawLine(bar.X1, box.Y1, bar.X2, box.Y1);  // fill line above the bar
    canvas()->drawLine(bar.X1, box.Y2, bar.X2, box.Y2);  // fill line below the bar
    // buttons (arrows)
    canvas()->setPenColor(m_mouseOverItem == uiScrollBarItem::LeftButton ? mouseOverFColor : FColor);
    canvas()->drawLine(lbtn.X2, lbtn.Y1, lbtn.X1, lbtn.Y1 + lbtn.height() / 2);
    canvas()->drawLine(lbtn.X1, lbtn.Y1 + lbtn.height() / 2, lbtn.X2, lbtn.Y2);
    canvas()->setPenColor(m_mouseOverItem == uiScrollBarItem::RightButton ? mouseOverFColor : FColor);
    canvas()->drawLine(rbtn.X1, rbtn.Y1, rbtn.X2, rbtn.Y1 + lbtn.height() / 2);
    canvas()->drawLine(rbtn.X2, rbtn.Y1 + lbtn.height() / 2, rbtn.X1, rbtn.Y2);
    // the bar
    canvas()->setBrushColor(m_mouseOverItem == uiScrollBarItem::HBar ? mouseOverFColor : FColor);
    canvas()->fillRectangle(bar);
  }
  if (m_VScrollBarRange) {
    // paint vertical scroll bar (at right side of the window)
    Rect ubtn, bbtn, bar;
    Rect box = getVScrollBarRects(&ubtn, &bbtn, &bar);
    // background
    canvas()->setBrushColor(m_scrollableControlStyle.scrollBarBackgroundColor);
    canvas()->setPenColor(m_scrollableControlStyle.scrollBarBackgroundColor);
    canvas()->fillRectangle(Rect(box.X1, box.Y1, box.X2, bar.Y1 - 1)); // upper part
    canvas()->fillRectangle(Rect(box.X1, bar.Y2 + 1, box.X2, box.Y2)); // bottom part
    canvas()->drawLine(box.X1, bar.Y1, box.X1, bar.Y2);  // fill line at left of the bar
    canvas()->drawLine(box.X2, bar.Y1, box.X2, bar.Y2);  // fill line at right of the bar
    // fill box between scrollbars
    if (m_HScrollBarRange)
      canvas()->fillRectangle(Rect(box.X1, box.Y2 + 1, box.X2, box.Y2 + m_scrollableControlStyle.scrollBarSize));
    // buttons (arrows)
    canvas()->setPenColor(m_mouseOverItem == uiScrollBarItem::TopButton ? mouseOverFColor : FColor);
    canvas()->drawLine(ubtn.X1, ubtn.Y2, ubtn.X1 + ubtn.width() / 2, ubtn.Y1);
    canvas()->drawLine(ubtn.X1 + ubtn.width() / 2, ubtn.Y1, ubtn.X2, ubtn.Y2);
    canvas()->setPenColor(m_mouseOverItem == uiScrollBarItem::BottomButton ? mouseOverFColor : FColor);
    canvas()->drawLine(bbtn.X1, bbtn.Y1, bbtn.X1 + bbtn.width() / 2, bbtn.Y2);
    canvas()->drawLine(bbtn.X1 + bbtn.width() / 2, bbtn.Y2, bbtn.X2, bbtn.Y1);
    // the bar
    canvas()->setBrushColor(m_mouseOverItem == uiScrollBarItem::VBar ? mouseOverFColor : FColor);
    canvas()->fillRectangle(bar);
  }
}


Rect uiScrollableControl::clientRect(uiOrigin origin)
{
  Rect r = uiControl::clientRect(origin);
  r.X2 -= (m_VScrollBarRange ? m_scrollableControlStyle.scrollBarSize : 0);
  r.Y2 -= (m_HScrollBarRange ? m_scrollableControlStyle.scrollBarSize : 0);
  return r;
}


// uiScrollableControl
////////////////////////////////////////////////////////////////////////////////////////////////////




////////////////////////////////////////////////////////////////////////////////////////////////////
// uiCustomListBox


uiCustomListBox::uiCustomListBox(uiWindow * parent, const Point & pos, const Size & size, bool visible, uint32_t styleClassID)
  : uiScrollableControl(parent, pos, size, visible, 0),
    m_firstVisibleItem(0),
    m_mouseDownOnItem(false)
{
  objectType().uiCustomListBox = true;

  windowProps().focusable = true;

  windowStyle().borderSize  = 1;
  windowStyle().borderColor = RGB888(64, 64, 64);

  if (app()) {
    m_listBoxStyle.adaptToDisplayColors(app()->displayColors());
    if (app()->style() && (styleClassID || app()->style()->applyToUnstyled))
      app()->style()->setStyle(this, styleClassID);
  }
}


uiCustomListBox::~uiCustomListBox()
{
}


void uiCustomListBox::processEvent(uiEvent * event)
{
  uiScrollableControl::processEvent(event);

  switch (event->id) {

    case UIEVT_PAINT:
      beginPaint(event, uiScrollableControl::clientRect(uiOrigin::Window));
      paintListBox();
      break;

    case UIEVT_MOUSEBUTTONDOWN:
      if (event->params.mouse.changedButton == 1)
        mouseDownSelect(event->params.mouse.status.X, event->params.mouse.status.Y);
      break;

    case UIEVT_MOUSEMOVE:
      if (m_listBoxProps.selectOnMouseOver)
        mouseMoveSelect(event->params.mouse.status.X, event->params.mouse.status.Y);
      break;

    case UIEVT_KEYDOWN:
      handleKeyDown(event->params.key);
      break;

    case UIEVT_KEYUP:
      onKeyUp(event->params.key);
      break;

    case UIEVT_KEYTYPE:
      onKeyType(event->params.key);
      break;

    case UIEVT_KILLFOCUS:
      onKillFocus();
      break;

    case UIEVT_SHOW:
      makeItemVisible(firstSelectedItem());
      break;

    case UIEVT_CLICK:
      onClick();
      if (m_mouseDownOnItem) {
        int idx = getItemAtMousePos(event->params.mouse.status.X, event->params.mouse.status.Y);
        if (idx >= 0)
          onItemClick(idx);
      }
      break;

    case UIEVT_DBLCLICK:
      // only on an item: two quick clicks on the scroll bars are not a double click on the list
      if (getItemAtMousePos(event->params.mouse.status.X, event->params.mouse.status.Y) >= 0)
        onDblClick();
      break;

    default:
      break;
  }
}


void uiCustomListBox::handleKeyDown(uiKeyEventInfo key)
{
  bool shift = key.SHIFT;
  switch (key.VK) {
    case VK_UP:
    case VK_KP_UP:
      selectItem(firstSelectedItem() - 1, shift, false);
      break;

    case VK_DOWN:
    case VK_KP_DOWN:
      selectItem(lastSelectedItem() + 1, shift, false);
      break;

    case VK_PAGEUP:
    case VK_KP_PAGEUP:
      selectItem(firstSelectedItem() - VScrollBarVisible(), shift, false);
      break;

    case VK_PAGEDOWN:
    case VK_KP_PAGEDOWN:
      selectItem(lastSelectedItem() + VScrollBarVisible(), shift, false);
      break;

    case VK_HOME:
    case VK_KP_HOME:
      selectItem(0, shift, shift);
      break;

    case VK_END:
    case VK_KP_END:
      selectItem(items_getCount() - 1, shift, shift);
      break;

    default:
      break;
  }
}


void uiCustomListBox::selectItem(int index, bool add, bool range)
{
  if (items_getCount() > 0) {
    index = iclamp(index, 0, items_getCount() - 1);
    int first = firstSelectedItem();
    if (!add || !m_listBoxProps.allowMultiSelect)
      items_deselectAll();
    if (m_listBoxProps.allowMultiSelect && range) {
      if (index <= first) {
        for (int i = index; i <= first; ++i)
          items_select(i, true);
      } else {
        for (int i = index; i >= first; --i)
          items_select(i, true);
      }
    } else {
      items_select(index, true);
    }

    // make sure the selected item is visible
    makeItemVisible(index);

    onChange();

    repaint();
  }
}


void uiCustomListBox::makeItemVisible(int index)
{
  if (VScrollBarVisible()) {
    if (index < m_firstVisibleItem)
      m_firstVisibleItem = index;
    else if (index >= m_firstVisibleItem + VScrollBarVisible())
      m_firstVisibleItem = index - VScrollBarVisible() + 1;
  }
}


void uiCustomListBox::deselectAll()
{
  items_deselectAll();
  onChange();
  repaint();
}


void uiCustomListBox::paintListBox()
{
  Rect cliRect = uiScrollableControl::clientRect(uiOrigin::Window);
  Rect itmRect = Rect(cliRect.X1, cliRect.Y1, cliRect.X2, cliRect.Y1 + m_listBoxStyle.itemHeight - 1);

  // do we need a vert scrollbar?
  if (itmRect.height() * items_getCount() > cliRect.height()) {
    // at least one item, even when partially visible: with 0 the scrollbar is considered hidden, and it would repaint forever
    int visible = imax(1, cliRect.height() / itmRect.height());
    int range = items_getCount();
    if (!VScrollBarVisible() || visible != VScrollBarVisible() || range != VScrollBarRange() || m_firstVisibleItem != VScrollBarPos()) {
      // show vertical scrollbar
      setScrollBar(uiOrientation::Vertical, m_firstVisibleItem, visible, range, false);
      repaint();
      return;
    }
  } else if (VScrollBarVisible()) {
    // hide vertical scrollbar
    m_firstVisibleItem = 0;
    setScrollBar(uiOrientation::Vertical, 0, 0, 0, false);
    repaint();
    return;
  }

  int index = m_firstVisibleItem;
  while (true) {
    if (!itmRect.intersects(cliRect))
      break;

    // background
    RGB888 bkColor = hasFocus() ? m_listBoxStyle.focusedBackgroundColor : m_listBoxStyle.backgroundColor;
    if (index < items_getCount() && items_selected(index))
      bkColor = (hasFocus() ? m_listBoxStyle.focusedSelectedBackgroundColor : m_listBoxStyle.selectedBackgroundColor);
    canvas()->setBrushColor(bkColor);
    canvas()->fillRectangle(itmRect);

    if (index < items_getCount()) {
      // text
      bool selected = items_selected(index);
      canvas()->setPenColor(selected ? m_listBoxStyle.selectedTextColor : m_listBoxStyle.textColor);
      if (onPaintItem)
        onPaintItem(index, itmRect, selected);
      else
        items_draw(index, itmRect);
    }

    // move to next item
    itmRect = itmRect.translate(0, m_listBoxStyle.itemHeight);
    ++index;
  }

}


// get first selected item (-1 = no selected item)
int uiCustomListBox::firstSelectedItem()
{
  for (int i = 0; i < items_getCount(); ++i)
    if (items_selected(i))
      return i;
  return -1;
}


// get last selected item (-1 = no selected item)
int uiCustomListBox::lastSelectedItem()
{
  for (int i = items_getCount() - 1; i >= 0; --i)
    if (items_selected(i))
      return i;
  return -1;
}


void uiCustomListBox::setScrollBar(uiOrientation orientation, int position, int visible, int range, bool repaintScrollbar)
{
  uiScrollableControl::setScrollBar(orientation, position, visible, range, false);
  if (VScrollBarVisible() && m_firstVisibleItem != VScrollBarPos()) {
    m_firstVisibleItem = VScrollBarPos();
    repaint();
  }
}


// >= 0 : mouse point an item
// -1   : mouse inside items area, but doesn't point an item (e.g. just below last item)
// -2   : mouse outside items area (e.g. over vertical or horizontal scrollbar)
int uiCustomListBox::getItemAtMousePos(int mouseX, int mouseY)
{
  Rect cliRect = uiScrollableControl::clientRect(uiOrigin::Window);
  if (cliRect.contains(mouseX, mouseY)) {
    int idx = m_firstVisibleItem + (mouseY - cliRect.Y1) / m_listBoxStyle.itemHeight;
    return idx < items_getCount() ? idx : -1;
  }
  return -2;
}


void uiCustomListBox::mouseDownSelect(int mouseX, int mouseY)
{
  int idx = getItemAtMousePos(mouseX, mouseY);
  m_mouseDownOnItem = idx >= 0;
  if (idx >= 0) {
    if (app()->keyboard()->isVKDown(VK_LCTRL) || app()->keyboard()->isVKDown(VK_RCTRL)) {
      // CTRL is down
      bool wasSelected = items_selected(idx);
      if (m_listBoxProps.allowMultiSelect) {
        items_select(idx, !wasSelected);
      } else {
        items_deselectAll();
        if (!wasSelected)
          items_select(idx, true);
      }
    } else {
      // CTRL is up
      items_deselectAll();
      items_select(idx, true);
    }
  } else if (idx == -1)
    items_deselectAll();
  else
    return;
  onChange();
  repaint();
}


void uiCustomListBox::mouseMoveSelect(int mouseX, int mouseY)
{
  int idx = getItemAtMousePos(mouseX, mouseY);
  if (idx >= 0 && !items_selected(idx)) {
    items_deselectAll();
    items_select(idx, true);
    onChange();
    repaint();
  }
}


// uiCustomListBox
////////////////////////////////////////////////////////////////////////////////////////////////////



////////////////////////////////////////////////////////////////////////////////////////////////////
// uiListBox


uiListBox::uiListBox(uiWindow * parent, const Point & pos, const Size & size, bool visible, uint32_t styleClassID)
  : uiCustomListBox(parent, pos, size, visible, 0)
{
  objectType().uiListBox = true;

  if (app()->style() && (styleClassID || app()->style()->applyToUnstyled))
    app()->style()->setStyle(this, styleClassID);
}


void uiListBox::items_draw(int index, const Rect & itemRect)
{
  int x = itemRect.X1 + 1;
  int y = itemRect.Y1 + (itemRect.height() - listBoxStyle().textFont->height) / 2;
  canvas()->drawText(listBoxStyle().textFont, x, y, m_items.get(index));
}


// uiListBox
////////////////////////////////////////////////////////////////////////////////////////////////////



////////////////////////////////////////////////////////////////////////////////////////////////////
// uiColorListBox


uiColorListBox::uiColorListBox(uiWindow * parent, const Point & pos, const Size & size, bool visible, uint32_t styleClassID)
  : uiCustomListBox(parent, pos, size, visible, 0),
    m_selectedColor((Color)0)
{
  objectType().uiColorListBox = true;

  listBoxStyle().itemHeight = 10;

  if (app()->style() && (styleClassID || app()->style()->applyToUnstyled))
    app()->style()->setStyle(this, styleClassID);
}


void uiColorListBox::items_draw(int index, const Rect & itemRect)
{
  constexpr int BORDER = 1;
  canvas()->setBrushColor((Color)index);
  canvas()->fillRectangle(itemRect.X1 + BORDER, itemRect.Y1 + BORDER, itemRect.X2 - BORDER, itemRect.Y2 - BORDER);
}


// uiColorListBox
////////////////////////////////////////////////////////////////////////////////////////////////////



////////////////////////////////////////////////////////////////////////////////////////////////////
// uiFileBrowser


uiFileBrowser::uiFileBrowser(uiWindow * parent, const Point & pos, const Size & size, bool visible, uint32_t styleClassID)
  : uiCustomListBox(parent, pos, size, visible, 0),
    m_selected(-1)
{
  objectType().uiFileBrowser = true;

  if (app()->style() && (styleClassID || app()->style()->applyToUnstyled))
    app()->style()->setStyle(this, styleClassID);
}


void uiFileBrowser::items_draw(int index, const Rect & itemRect)
{
  int x = itemRect.X1 + 1;
  int y = itemRect.Y1 + (itemRect.height() - listBoxStyle().textFont->height) / 2;
  canvas()->drawText(listBoxStyle().textFont, x, y, m_dir.get(index)->name);
  if (m_dir.get(index)->isDir) {
    static const char * DIRTXT = "[dir]";
    int x = itemRect.X2 - canvas()->textExtent(listBoxStyle().textFont, DIRTXT);
    canvas()->drawText(listBoxStyle().textFont, x, y, DIRTXT);
  }
}


void uiFileBrowser::items_select(int index, bool select)
{
  if (select)
    m_selected = index;
  else if (index == m_selected || index == -1)
    m_selected = -1;
}


void uiFileBrowser::setDirectory(char const * path)
{
  m_dir.setDirectory(path);
  m_selected = m_dir.count() > 0 ? 0 : -1;
  repaint();
}


void uiFileBrowser::changeDirectory(char const * path)
{
  m_dir.changeDirectory(path);
  m_selected = m_dir.count() > 0 ? 0 : -1;
  repaint();
}


char const * uiFileBrowser::filename()
{
  return m_selected >= 0 ? m_dir.get(m_selected)->name : nullptr;
}


bool uiFileBrowser::isDirectory()
{
  return m_selected >= 0 ? m_dir.get(m_selected)->isDir : false;
}


void uiFileBrowser::enterSubDir()
{
  if (m_selected >= 0) {
    auto selItem = m_dir.get(m_selected);
    if (selItem->isDir) {
      m_dir.changeDirectory(selItem->name);
      m_selected = 0;
      onChange();
      repaint();
    }
  }
}


void uiFileBrowser::update()
{
  m_dir.reload();
  m_selected = imin(m_dir.count() - 1, m_selected);
  onChange();
  repaint();
}


void uiFileBrowser::processEvent(uiEvent * event)
{
  uiCustomListBox::processEvent(event);

  switch (event->id) {

    case UIEVT_KEYDOWN:
      if (event->params.key.VK == VK_RETURN)
        enterSubDir();
      else if (event->params.key.VK == VK_BACKSPACE) {
        // backspace moves to parent dir
        m_selected = 0; // select ".."
        enterSubDir();
      }
      break;

    case UIEVT_KEYUP:
      break;

    case UIEVT_DBLCLICK:
      // only on an item: two quick clicks on the scroll bar must not enter the selected directory ("..")
      if (getItemAtMousePos(event->params.mouse.status.X, event->params.mouse.status.Y) >= 0)
        enterSubDir();
      break;

    default:
      break;
  }
}


// uiFileBrowser
////////////////////////////////////////////////////////////////////////////////////////////////////



////////////////////////////////////////////////////////////////////////////////////////////////////
// uiCustomComboBox


uiCustomComboBox::uiCustomComboBox(uiWindow * parent, const Point & pos, const Size & size, int listHeight, bool visible, uint32_t styleClassID)
  : uiControl(parent, pos, size, visible, 0),
    m_listHeight(listHeight),
    m_loseFocusBy(0),
    m_listBoxParent(nullptr)
{
  objectType().uiCustomComboBox = true;

  windowProps().focusable = true;

  windowStyle().borderSize = 0;

  if (app()) {
    m_comboBoxStyle.adaptToDisplayColors(app()->displayColors());
    if (app()->style() && (styleClassID || app()->style()->applyToUnstyled))
      app()->style()->setStyle(this, styleClassID);

    m_listBoxParent = new uiWindow(app()->rootWindow(), Point(0, 0), Size(0, 0), false, 0);
    m_listBoxParent->windowStyle().borderSize        = 0;
    m_listBoxParent->windowStyle().focusedBorderSize = 0;
  }

}


uiCustomComboBox::~uiCustomComboBox()
{
}


// index = -1 -> deselect all
void uiCustomComboBox::selectItem(int index)
{
  if (index < 0)
    listbox()->deselectAll();
  else
    listbox()->selectItem(index);
  updateEditControl();
}


void uiCustomComboBox::processEvent(uiEvent * event)
{
  uiControl::processEvent(event);

  switch (event->id) {

    case UIEVT_CREATE:
      listbox()->onKillFocus = [&]() {
        closeListBox();
      };
      listbox()->onChange = [&]() {
        updateEditControl();
        onChange();
      };
      listbox()->onItemClick = [&](int index) {
        // item chosen with the mouse (uiSplitButton has already closed the list)
        if (isListBoxOpen())
          closeListBox();
      };
      listbox()->onKeyType = [&](uiKeyEventInfo const & key) {
        if (key.VK == VK_TAB || key.VK == VK_RETURN) {
          closeListBox();
          if (key.VK == VK_TAB)
            m_loseFocusBy = key.SHIFT ? -1 : 2;
        } else {
          uiEvent evt = uiEvent(parentFrame(), UIEVT_KEYDOWN);
          evt.params.key = key;
          app()->postEvent(&evt);
          evt.id = UIEVT_KEYUP;
          app()->postEvent(&evt);
        }
      };
      editcontrol()->setParentProcessKbdEvents(true); // we want keyboard events also here
      break;

    case UIEVT_PAINT:
      beginPaint(event, uiControl::clientRect(uiOrigin::Window));
      paintButton();
      break;

    case UIEVT_MOUSEBUTTONDOWN:
      if (event->params.mouse.changedButton == 1 && getButtonRect().contains(event->params.mouse.status.X, event->params.mouse.status.Y))
        switchListBox();
      break;

    case UIEVT_CHILDSETFOCUS:
      if (m_comboBoxProps.openOnFocus && event->params.focusInfo.newFocused == editcontrol()
                                      && event->params.focusInfo.oldFocused != listbox()
                                      && event->params.focusInfo.oldFocused != this) {
        openListBox();
      }
      break;

    case UIEVT_SETFOCUS:
      if (m_loseFocusBy) {
        app()->moveFocus(m_loseFocusBy);
        m_loseFocusBy = 0;
      } else {
        if (event->params.focusInfo.oldFocused != listbox() && event->params.focusInfo.oldFocused != editcontrol()) {
          if (m_comboBoxProps.openOnFocus) {
            openListBox();
          } else if (!isListBoxOpen()) {
            app()->setFocusedWindow(editcontrol());
          }
        } else if (event->params.focusInfo.oldFocused == listbox()) {
          app()->setFocusedWindow(editcontrol());
        }
      }
      break;

    case UIEVT_KEYDOWN:
      listbox()->processEvent(event);
      break;

    case UIEVT_KEYUP:
      // ALT-DOWN or ALT-UP or ENTER opens listbox
      if (((event->params.key.RALT || event->params.key.LALT) && (event->params.key.VK == VK_DOWN || event->params.key.VK == VK_UP)) || (event->params.key.VK == VK_RETURN))
        switchListBox();
      break;

    case UIEVT_DESTROY:
      app()->destroyWindow(m_listBoxParent);
      break;

    default:
      break;
  }
}


void uiCustomComboBox::openListBox()
{
  Rect r = rect(uiOrigin::Screen);
  if (r.Y2 + m_listHeight + 1 >= app()->rootWindow()->size().height) {
    // open upwards
    r.Y2 = r.Y1 - 1;
    r.Y1 = r.Y2 - m_listHeight;
  } else {
    // open downwards
    r.Y1 = r.Y2 + 1;
    r.Y2 = r.Y1 + m_listHeight;
  }
  app()->reshapeWindow(m_listBoxParent, r);

  m_listBoxParent->bringOnTop();
  app()->showWindow(m_listBoxParent, true);
  app()->setActiveWindow(m_listBoxParent);
  app()->reshapeWindow(listbox(), r.translate(-r.X1, -r.Y1));
  app()->setFocusedWindow(listbox());
  parentFrame()->windowProps().activeLook = true;
}


void uiCustomComboBox::closeListBox()
{
  app()->showWindow(m_listBoxParent, false);
  if (app()->focusedWindow() == nullptr || app()->focusedWindow() == listbox()) {
    app()->setActiveWindow(parent());
    app()->setFocusedWindow(this);
  }
  parentFrame()->windowProps().activeLook = false;
}


void uiCustomComboBox::switchListBox()
{
  if (isListBoxOpen()) {
    closeListBox();
    app()->setFocusedWindow(editcontrol());
  } else {
    openListBox();
  }
}


Size uiCustomComboBox::getEditControlSize()
{
  Rect clientArea = uiControl::clientRect(uiOrigin::Window);
  return Size(clientArea.width() - buttonWidth(), clientArea.height());
}


int uiCustomComboBox::buttonWidth()
{
  Rect clientArea = uiControl::clientRect(uiOrigin::Window);
  return clientArea.height() / 2;
}


Rect uiCustomComboBox::getButtonRect()
{
  Rect btnRect = uiControl::clientRect(uiOrigin::Window);
  btnRect.X1 = btnRect.X2 - buttonWidth() + 1;
  return btnRect;
}


void uiCustomComboBox::paintButton()
{
  Rect btnRect = getButtonRect();

  // button background
  canvas()->setBrushColor(m_comboBoxStyle.buttonBackgroundColor);
  canvas()->fillRectangle(btnRect);

  // button glyph
  canvas()->setPenColor(m_comboBoxStyle.buttonColor);
  Rect arrowRect = btnRect.hShrink(1).vShrink(2);
  int hHeight = arrowRect.height() / 2;
  int hWidth  = arrowRect.width() / 2;
  constexpr int vDist = 2;
  canvas()->drawLine(arrowRect.X1, arrowRect.Y1 + hHeight - vDist, arrowRect.X1 + hWidth, arrowRect.Y1);
  canvas()->drawLine(arrowRect.X1 + hWidth, arrowRect.Y1, arrowRect.X2, arrowRect.Y1 + hHeight - vDist);
  canvas()->drawLine(arrowRect.X1, arrowRect.Y1 + hHeight + vDist, arrowRect.X1 + hWidth, arrowRect.Y2);
  canvas()->drawLine(arrowRect.X1 + hWidth, arrowRect.Y2, arrowRect.X2, arrowRect.Y1 + hHeight + vDist);
}


// uiCustomComboBox
////////////////////////////////////////////////////////////////////////////////////////////////////



////////////////////////////////////////////////////////////////////////////////////////////////////
// uiComboBox


uiComboBox::uiComboBox(uiWindow * parent, const Point & pos, const Size & size, int listHeight, bool visible, uint32_t styleClassID)
  : uiCustomComboBox(parent, pos, size, listHeight, visible, 0),
    m_textEdit(nullptr),
    m_listBox(nullptr)
{
  objectType().uiComboBox = true;

  m_textEdit = new uiTextEdit(this, "", Point(windowStyle().borderSize, windowStyle().borderSize), getEditControlSize(), true, 0);
  m_textEdit->textEditProps().hasCaret  = false;
  m_textEdit->textEditProps().allowEdit = false;

  m_listBox = new uiListBox(getListBoxParent(), Point(0, 0), Size(0, 0), true, 0);

  if (app()->style() && (styleClassID || app()->style()->applyToUnstyled))
    app()->style()->setStyle(this, styleClassID);
}


uiComboBox::~uiComboBox()
{
}


// refresh text edit with the selected listbox item
void uiComboBox::updateEditControl()
{
  int idx = selectedItem();
  m_textEdit->setText(idx > -1 ? items().get(idx) : "");
  m_textEdit->repaint();
}


// uiComboBox
////////////////////////////////////////////////////////////////////////////////////////////////////



////////////////////////////////////////////////////////////////////////////////////////////////////
// uiColorComboBox


uiColorComboBox::uiColorComboBox(uiWindow * parent, const Point & pos, const Size & size, int listHeight, bool visible, uint32_t styleClassID)
  : uiCustomComboBox(parent, pos, size, listHeight, visible, 0),
    m_colorBox(nullptr),
    m_colorListBox(nullptr)
{
  objectType().uiColorComboBox = true;

  m_colorBox     = new uiColorBox(this, Point(windowStyle().borderSize, windowStyle().borderSize), getEditControlSize(), Color::BrightWhite, true, 0);
  m_colorListBox = new uiColorListBox(getListBoxParent(), Point(0, 0), Size(0, 0), true, 0);

  if (app()->style() && (styleClassID || app()->style()->applyToUnstyled))
    app()->style()->setStyle(this, styleClassID);
}


uiColorComboBox::~uiColorComboBox()
{
}


// refresh text edit with the selected listbox item
void uiColorComboBox::updateEditControl()
{
  m_colorBox->setColor( (Color) selectedItem() );
}


// uiColorComboBox
////////////////////////////////////////////////////////////////////////////////////////////////////



////////////////////////////////////////////////////////////////////////////////////////////////////
// uiCheckBox


uiCheckBox::uiCheckBox(uiWindow * parent, const Point & pos, const Size & size, uiCheckBoxKind kind, bool visible, uint32_t styleClassID)
  : uiControl(parent, pos, size, visible, 0),
    m_checked(false),
    m_kind(kind),
    m_groupIndex(-1)
{
  objectType().uiCheckBox = true;

  windowProps().focusable = true;

  windowStyle().borderSize         = 1;
  windowStyle().focusedBorderSize  = 2;
  windowStyle().borderColor        = RGB888(64, 64, 64);

  if (app()) {
    m_checkBoxStyle.adaptToDisplayColors(app()->displayColors());
    if (app()->style() && (styleClassID || app()->style()->applyToUnstyled))
      app()->style()->setStyle(this, styleClassID);
  }
}


uiCheckBox::~uiCheckBox()
{
}


RGB888 uiCheckBox::currentBorderColor()
{
  if (m_checkBoxStyle.filledWhenChecked && m_checked && !hasFocus())
    return isMouseOver() ? m_checkBoxStyle.mouseOverCheckedBackgroundColor : m_checkBoxStyle.checkedBackgroundColor;
  return uiControl::currentBorderColor();
}


void uiCheckBox::paintCheckBox()
{
  Rect bkgRect = uiControl::clientRect(uiOrigin::Window);
  bool filled  = m_checkBoxStyle.filledWhenChecked && m_checked;
  // background
  RGB888 bkColor = m_checked ? m_checkBoxStyle.checkedBackgroundColor : m_checkBoxStyle.backgroundColor;
  if (isMouseOver())
    bkColor = filled ? m_checkBoxStyle.mouseOverCheckedBackgroundColor : m_checkBoxStyle.mouseOverBackgroundColor;
  canvas()->setBrushColor(bkColor);
  canvas()->fillRectangle(bkgRect);
  // content
  if (m_checked) {
    bool bold = m_checkBoxStyle.boldMark;
    Rect r = rect(uiOrigin::Window).shrink(bold ? 4 : 5);
    switch (m_kind) {
      case uiCheckBoxKind::CheckBox:
        canvas()->setPenColor(isMouseOver() ? m_checkBoxStyle.mouseOverForegroundColor : m_checkBoxStyle.foregroundColor);
        canvas()->drawLine(r.X1, r.Y2 - r.height() / 3, r.X1 + r.width() / 3, r.Y2);
        canvas()->drawLine(r.X1 + r.width() / 3, r.Y2, r.X2, r.Y1);
        if (bold) {
          // thicker mark
          canvas()->drawLine(r.X1, r.Y2 - r.height() / 3 - 1, r.X1 + r.width() / 3, r.Y2 - 1);
          canvas()->drawLine(r.X1 + r.width() / 3, r.Y2 - 1, r.X2, r.Y1 - 1);
        }
        break;
      case uiCheckBoxKind::RadioButton:
        canvas()->setBrushColor(isMouseOver() ? m_checkBoxStyle.mouseOverForegroundColor : m_checkBoxStyle.foregroundColor);
        canvas()->fillEllipse(r.X1 + r.width() / 2 - 1, r.Y1 + r.height() / 2 - 1, r.width(), r.height());
        break;
    }
  }
}


void uiCheckBox::processEvent(uiEvent * event)
{
  uiControl::processEvent(event);

  switch (event->id) {

    case UIEVT_PAINT:
      beginPaint(event, uiControl::clientRect(uiOrigin::Window));
      paintCheckBox();
      break;

    case UIEVT_CLICK:
      trigger();
      onClick();
      break;

    case UIEVT_MOUSEENTER:
      repaint();  // to update background color
      break;

    case UIEVT_MOUSEBUTTONDOWN:
      if (event->params.mouse.changedButton == 1)
        repaint();
      break;

    case UIEVT_MOUSELEAVE:
      repaint();  // to update background
      break;

    case UIEVT_KEYUP:
      if (event->params.key.VK == VK_RETURN || event->params.key.VK == VK_KP_ENTER || event->params.key.VK == VK_SPACE) {
        trigger();
        onClick();
      }
      break;

    default:
      break;
  }
}


// action to perform on mouse up or keyboard space/enter
void uiCheckBox::trigger()
{
  switch (m_kind) {
    case uiCheckBoxKind::CheckBox:
      m_checked = !m_checked;
      break;
    case uiCheckBoxKind::RadioButton:
      m_checked = true;
      unCheckGroup();
      break;
  }
  onChange();
  repaint();
}


void uiCheckBox::setChecked(bool value)
{
  if (value != m_checked) {
    m_checked = value;
    if (m_kind == uiCheckBoxKind::RadioButton && value == true)
      unCheckGroup();
    repaint();
  }
}


// unchecks all other items of the same group
void uiCheckBox::unCheckGroup()
{
  if (m_groupIndex == -1)
    return;
  for (auto sibling = parent()->firstChild(); sibling; sibling = sibling->next()) {
    if (sibling != this && objectType().uiCheckBox) {
      uiCheckBox * chk = (uiCheckBox*) sibling;
      if (chk->m_groupIndex == m_groupIndex)
        chk->setChecked(false);
    }
  }
}



// uiCheckBox
////////////////////////////////////////////////////////////////////////////////////////////////////



////////////////////////////////////////////////////////////////////////////////////////////////////
// uiSlider


uiSlider::uiSlider(uiWindow * parent, const Point & pos, const Size & size, uiOrientation orientation, bool visible, uint32_t styleClassID)
  : uiControl(parent, pos, size, visible, 0),
    m_orientation(orientation),
    m_position(0),
    m_min(0),
    m_max(99),
    m_ticksFrequency(25)
{
  objectType().uiSlider = true;

  windowStyle().borderSize         = 1;
  windowStyle().borderColor        = RGB888(255, 255, 255);

  windowProps().focusable = true;

  if (app()) {
    m_sliderStyle.adaptToDisplayColors(app()->displayColors());
    if (app()->style() && (styleClassID || app()->style()->applyToUnstyled))
      app()->style()->setStyle(this, styleClassID);
  }
}


uiSlider::~uiSlider()
{
}


void uiSlider::setPosition(int value)
{
  if (value != m_position) {
    m_position = iclamp(value, m_min, m_max);
    repaint();
    onChange();
  }
}


void uiSlider::setup(int min, int max, int ticksFrequency)
{
  m_min = min;
  m_max = max;
  m_ticksFrequency = ticksFrequency;
  m_position = iclamp(m_position, m_min, m_max);
}


void uiSlider::paintSlider()
{
  Rect cRect     = uiControl::clientRect(uiOrigin::Window);
  Rect slideRect = cRect.shrink(4);
  Rect gripRect  = getGripRect();
  // background
  canvas()->setBrushColor(m_sliderStyle.backgroundColor);
  canvas()->fillRectangle(cRect);
  // slide
  canvas()->setBrushColor(m_sliderStyle.slideColor);
  switch (m_orientation) {
    case uiOrientation::Horizontal:
      canvas()->fillRectangle(gripRect.X2, slideRect.Y1, slideRect.X2, slideRect.Y2);  // right slide
      canvas()->setBrushColor(m_sliderStyle.rangeColor);
      canvas()->fillRectangle(slideRect.X1, slideRect.Y1, gripRect.X1, slideRect.Y2);  // left slide
      break;
    case uiOrientation::Vertical:
      canvas()->fillRectangle(slideRect.X1, slideRect.Y1, slideRect.X2, gripRect.Y1);  // upper slide
      canvas()->setBrushColor(m_sliderStyle.rangeColor);
      canvas()->fillRectangle(slideRect.X1, gripRect.Y2, slideRect.X2, slideRect.Y2);  // bottom slide
      break;
  }
  // ticks
  if (m_ticksFrequency > 0) {
    canvas()->setPenColor(m_sliderStyle.ticksColor);
    int range = m_max - m_min + 0;
    for (int p = m_min; p <= m_max; p += m_ticksFrequency) {
      switch (m_orientation) {
        case uiOrientation::Horizontal:
        {
          int x = slideRect.X1 + slideRect.width() * (p - m_min) / range;
          canvas()->drawLine(x, slideRect.Y1, x, slideRect.Y2);
          break;
        }
        case uiOrientation::Vertical:
        {
          int y = slideRect.Y2 - slideRect.height() * (p - m_min) / range;
          canvas()->drawLine(slideRect.X1, y, slideRect.X2, y);
          break;
        }
      }
    }
  }
  // grip
  canvas()->setBrushColor(isMouseOver() ? m_sliderStyle.mouseOverGripColor : m_sliderStyle.gripColor);
  canvas()->fillRectangle(gripRect);
  canvas()->setPenColor(m_sliderStyle.gripColor);
  canvas()->drawRectangle(gripRect);
}


Rect uiSlider::getGripRect()
{
  Rect cRect = uiControl::clientRect(uiOrigin::Window);
  Rect slideRect = cRect.shrink(4);
  int range = m_max - m_min + 0;
  switch (m_orientation) {
    case uiOrientation::Horizontal:
    {
      int x = slideRect.X1 + slideRect.width() * (m_position - m_min) / range;
      return Rect(x - 4, cRect.Y1, x + 4, cRect.Y2);
    }
    case uiOrientation::Vertical:
    {
      int y = slideRect.Y2 - slideRect.height() * (m_position - m_min) / range;
      return Rect(cRect.X1, y - 4, cRect.X2, y + 4);
    }
    default:
      return Rect();
  }
}


void uiSlider::moveGripTo(int x, int y)
{
  Rect cRect = uiControl::clientRect(uiOrigin::Window);
  Rect slideRect = cRect.shrink(4);
  int range = m_max - m_min + 1;
  switch (m_orientation) {
    case uiOrientation::Horizontal:
      setPosition(m_min + (x - slideRect.X1) * range / slideRect.width());
      break;
    case uiOrientation::Vertical:
      setPosition(m_min + (slideRect.Y2 - y) * range / slideRect.height());
      break;
  }
}


void uiSlider::processEvent(uiEvent * event)
{
  uiControl::processEvent(event);

  switch (event->id) {

    case UIEVT_PAINT:
      beginPaint(event, uiControl::clientRect(uiOrigin::Window));
      paintSlider();
      break;

    case UIEVT_MOUSEBUTTONDOWN:
      moveGripTo(event->params.mouse.status.X, event->params.mouse.status.Y);
      break;

    case UIEVT_MOUSEMOVE:
      if (app()->capturedMouseWindow() == this)
        moveGripTo(event->params.mouse.status.X, event->params.mouse.status.Y);
      break;

    case UIEVT_KEYDOWN:
      handleKeyDown(event->params.key);
      break;

    case UIEVT_MOUSEENTER:
      repaint();  // to update background color
      break;

    case UIEVT_MOUSELEAVE:
      repaint();  // to update background
      break;

    default:
      break;
  }
}


void uiSlider::handleKeyDown(uiKeyEventInfo key)
{
  switch (key.VK) {
    case VK_UP:
    case VK_KP_UP:
    case VK_LEFT:
    case VK_KP_LEFT:
      setPosition(m_position - 1);
      break;

    case VK_DOWN:
    case VK_KP_DOWN:
    case VK_RIGHT:
    case VK_KP_RIGHT:
      setPosition(m_position + 1);
      break;

    case VK_PAGEUP:
    case VK_KP_PAGEUP:
      setPosition(m_position + m_ticksFrequency);
      break;

    case VK_PAGEDOWN:
    case VK_KP_PAGEDOWN:
      setPosition(m_position - m_ticksFrequency);
      break;

    case VK_HOME:
    case VK_KP_HOME:
      setPosition(m_min);
      break;

    case VK_END:
    case VK_KP_END:
      setPosition(m_max);
      break;

    default:
      break;
  }
}



////////////////////////////////////////////////////////////////////////////////////////////////////
// uiSplitter


uiSplitter::uiSplitter(uiWindow * parent, uiOrientation orientation, const Point & pos, const Size & size, bool visible, uint32_t styleClassID)
  : uiControl(parent, pos, size, visible, 0),
    m_orientation(orientation),
    m_dragging(false),
    m_realTime(false),
    m_guideShown(false),
    m_dragStart(0),
    m_lastDelta(0),
    m_guideDelta(0),
    m_minDelta(INT_MIN),
    m_maxDelta(INT_MAX)
{
  objectType().uiSplitter = true;

  if (app())
    m_realTime = app()->appProps().realtimeReshaping;

  windowStyle().borderSize    = 0;
  windowStyle().defaultCursor = orientation == uiOrientation::Horizontal ? CursorName::CursorResize3 : CursorName::CursorResize4;

  windowProps().focusable = false;

  if (app() && app()->style() && (styleClassID || app()->style()->applyToUnstyled))
    app()->style()->setStyle(this, styleClassID);
}


uiSplitter::~uiSplitter()
{
  if (m_dragging && app())
    app()->combineMouseMoveEvents(false);
}


// mouse position along the moving axis, in screen coordinates (the splitter may be moved while dragging)
int uiSplitter::screenPos(uiEvent * event)
{
  Rect r = rect(uiOrigin::Screen);
  return m_orientation == uiOrientation::Horizontal ? r.Y1 + event->params.mouse.status.Y : r.X1 + event->params.mouse.status.X;
}


// draws (or removes, drawing it again) the inverted guide band at "delta" from the splitter position
void uiSplitter::drawGuide(int delta)
{
  Rect r = rect(uiOrigin::Parent);
  r = m_orientation == uiOrientation::Horizontal ? r.translate(0, delta) : r.translate(delta, 0);
  canvas()->setOrigin(parent()->rect(uiOrigin::Screen).pos());
  canvas()->setClippingRect(parent()->clientRect(uiOrigin::Window));
  PaintOptions popt;
  popt.NOT = true;
  canvas()->setPaintOptions(popt);
  // NOT works with lines (fillRectangle ignores it)
  if (m_orientation == uiOrientation::Horizontal) {
    for (int y = r.Y1; y <= r.Y2; ++y)
      canvas()->drawLine(r.X1, y, r.X2, y);
  } else {
    for (int x = r.X1; x <= r.X2; ++x)
      canvas()->drawLine(x, r.Y1, x, r.Y2);
  }
  canvas()->setPaintOptions(PaintOptions());
}


void uiSplitter::paintSplitter()
{
  Rect r = uiControl::clientRect(uiOrigin::Window);
  bool active = m_dragging || isMouseOver();
  canvas()->setBrushColor(active ? m_splitterStyle.activeColor : m_splitterStyle.backgroundColor);
  canvas()->fillRectangle(r);
  // grip: short double line at the center
  canvas()->setPenColor(m_splitterStyle.gripColor);
  if (m_orientation == uiOrientation::Horizontal) {
    int cx = (r.X1 + r.X2) / 2, cy = (r.Y1 + r.Y2) / 2;
    canvas()->drawLine(cx - 12, cy - 1, cx + 12, cy - 1);
    canvas()->drawLine(cx - 12, cy + 1, cx + 12, cy + 1);
  } else {
    int cx = (r.X1 + r.X2) / 2, cy = (r.Y1 + r.Y2) / 2;
    canvas()->drawLine(cx - 1, cy - 12, cx - 1, cy + 12);
    canvas()->drawLine(cx + 1, cy - 12, cx + 1, cy + 12);
  }
}


void uiSplitter::processEvent(uiEvent * event)
{
  uiControl::processEvent(event);

  switch (event->id) {

    case UIEVT_PAINT:
      beginPaint(event, uiControl::clientRect(uiOrigin::Window));
      paintSplitter();
      break;

    case UIEVT_MOUSEBUTTONDOWN:
      if (event->params.mouse.changedButton == 1) {
        m_dragging  = true;
        m_dragStart = screenPos(event);
        m_lastDelta = 0;
        m_minDelta  = INT_MIN;
        m_maxDelta  = INT_MAX;
        // while dragging only the last of the queued mouse movements is used: the application usually reshapes and
        // repaints big windows at every onMove, slower than the mouse on the ESP32 (the bar would lag behind)
        app()->combineMouseMoveEvents(true);
        onMoveBegin();
        repaint();
      }
      break;

    case UIEVT_MOUSEMOVE:
      if (m_dragging && app()->capturedMouseWindow() == this) {
        int delta = iclamp(screenPos(event) - m_dragStart, m_minDelta, m_maxDelta);
        if (delta != m_lastDelta) {
          m_lastDelta = delta;
          if (m_realTime)
            onMove(delta);
          else {
            // move the guide band: remove the previous one, draw the new one
            if (m_guideShown)
              drawGuide(m_guideDelta);
            drawGuide(delta);
            m_guideDelta = delta;
            m_guideShown = true;
          }
        }
      }
      break;

    case UIEVT_MOUSEBUTTONUP:
      if (m_dragging && event->params.mouse.changedButton == 1) {
        m_dragging = false;
        app()->combineMouseMoveEvents(false);
        if (!m_realTime) {
          if (m_guideShown)
            drawGuide(m_guideDelta);
          m_guideShown = false;
          if (m_lastDelta != 0)
            onMove(m_lastDelta);
        }
        onMoveEnd();
        repaint();
      }
      break;

    case UIEVT_MOUSEENTER:
    case UIEVT_MOUSELEAVE:
      repaint();  // active color
      break;

    default:
      break;
  }
}




// uiSlider
////////////////////////////////////////////////////////////////////////////////////////////////////



////////////////////////////////////////////////////////////////////////////////////////////////////
// uiProgressBar


uiProgressBar::uiProgressBar(uiWindow * parent, const Point & pos, const Size & size, bool visible, uint32_t styleClassID)
  : uiControl(parent, pos, size, visible, 0)
{
  objectType().uiProgressBar = true;

  windowProps().focusable = false;
  windowStyle().borderSize = 1;
  windowStyle().borderColor = RGB888(64, 64, 64);

  if (app()) {
    m_progressBarStyle.adaptToDisplayColors(app()->displayColors());
    if (app()->style() && (styleClassID || app()->style()->applyToUnstyled))
      app()->style()->setStyle(this, styleClassID);
  }

  m_percentage = 0;
}


uiProgressBar::~uiProgressBar()
{
}


void uiProgressBar::paintProgressBar()
{
  Rect cRect = uiControl::clientRect(uiOrigin::Window);

  int splitPos = cRect.width() * m_percentage / 100;
  Rect fRect = Rect(cRect.X1, cRect.Y1, cRect.X1 + splitPos, cRect.Y2);
  Rect bRect = Rect(cRect.X1 + splitPos + 1, cRect.Y1, cRect.X2, cRect.Y2);

  // the bar
  canvas()->setBrushColor(m_progressBarStyle.foregroundColor);
  canvas()->fillRectangle(fRect);
  canvas()->setBrushColor(m_progressBarStyle.backgroundColor);
  canvas()->fillRectangle(bRect);

  if (m_progressBarProps.showPercentage) {
    char txt[5];
    sprintf(txt, "%d%%", m_percentage);
    canvas()->setGlyphOptions(GlyphOptions().FillBackground(false).DoubleWidth(0).Bold(false).Italic(false).Underline(false).Invert(0));
    canvas()->setPenColor(m_progressBarStyle.textColor);
    int x = fRect.X2 - canvas()->textExtent(m_progressBarStyle.textFont, txt);
    int y = cRect.Y1 + (cRect.height() - m_progressBarStyle.textFont->height) / 2;
    canvas()->drawText(m_progressBarStyle.textFont, x, y, txt);
  }
}


void uiProgressBar::processEvent(uiEvent * event)
{
  uiControl::processEvent(event);

  switch (event->id) {

    case UIEVT_PAINT:
      beginPaint(event, uiControl::clientRect(uiOrigin::Window));
      paintProgressBar();
      break;

    default:
      break;
  }
}


void uiProgressBar::setPercentage(int value)
{
  value = imin(imax(0, value), 100);
  if (value != m_percentage) {
    m_percentage = value;
    repaint();
  }
}


// uiProgressBar
////////////////////////////////////////////////////////////////////////////////////////////////////



////////////////////////////////////////////////////////////////////////////////////////////////////
// uiSimpleMenu


uiSimpleMenu::uiSimpleMenu(uiWindow * parent, const Point & pos, const Size & size, bool visible, uint32_t styleClassID)
  : uiCustomListBox(parent, pos, size, visible, 0)
{
  objectType().uiSimpleMenu = true;

  listBoxProps().allowMultiSelect  = false;
  listBoxProps().selectOnMouseOver = true;

  if (app()->style() && (styleClassID || app()->style()->applyToUnstyled))
    app()->style()->setStyle(this, styleClassID);
}


void uiSimpleMenu::processEvent(uiEvent * event)
{
  uiCustomListBox::processEvent(event);

  switch (event->id) {

    case UIEVT_MOUSEBUTTONUP:
      if (event->params.mouse.changedButton == 1) {
        int idx = getItemAtMousePos(event->params.mouse.status.X, event->params.mouse.status.Y);
        if (idx >= 0)
          onSelect(idx);
      }
      break;

    case UIEVT_KEYUP:
      if (event->params.key.VK == VK_RETURN || event->params.key.VK == VK_KP_ENTER || event->params.key.VK == VK_SPACE) {
        int idx = firstSelectedItem();
        if (idx >= 0)
          onSelect(idx);
      } else if (event->params.key.VK == VK_ESCAPE) {
        onSelect(-1);
      }
      break;

    default:
      break;

  }
}


void uiSimpleMenu::items_draw(int index, const Rect & itemRect)
{
  int x = itemRect.X1 + 1;
  int y = itemRect.Y1 + (itemRect.height() - listBoxStyle().textFont->height) / 2;
  canvas()->drawText(listBoxStyle().textFont, x, y, m_items.get(index));
}


// uiSimpleMenu
////////////////////////////////////////////////////////////////////////////////////////////////////



////////////////////////////////////////////////////////////////////////////////////////////////////
// uiSplitButton


uiSplitButton::uiSplitButton(uiWindow * parent, char const * text, const Point & pos, const Size & size, int listHeight, char const * itemsText, char separator, bool visible, uint32_t styleClassID)
  : uiCustomComboBox(parent, pos, size, listHeight, visible, 0),
    m_button(nullptr),
    m_menu(nullptr),
    m_selectedItem(-1)
{
  objectType().uiSplitButton = true;

  comboBoxProps().openOnFocus = false;

  m_button  = new uiButton(this, text, Point(windowStyle().borderSize, windowStyle().borderSize), getEditControlSize(), uiButtonKind::Button, true, 0);
  m_button->onMouseDown = [&](uiMouseEventInfo const & ev) {
    if (!isListBoxOpen())
      openListBox();
  };

  m_menu = new uiSimpleMenu(getListBoxParent(), Point(0, 0), Size(0, 0), true, 0);
  m_menu->items().appendSepList(itemsText, separator);
  m_menu->onSelect = [&](int idx) {
    closeListBox();
    app()->setFocusedWindow(this);
    m_selectedItem = idx;
  };

  if (app()->style() && (styleClassID || app()->style()->applyToUnstyled))
    app()->style()->setStyle(this, styleClassID);
}


uiSplitButton::~uiSplitButton()
{
}


void uiSplitButton::processEvent(uiEvent * event)
{
  uiCustomComboBox::processEvent(event);

  switch (event->id) {

    case UIEVT_SETFOCUS:
      if (m_selectedItem > -1) {
        onSelect(m_selectedItem);
        m_selectedItem = -1;
      }
      break;

    default:
      break;
  };
}


void uiSplitButton::openListBox()
{
  m_menu->deselectAll();
  uiCustomComboBox::openListBox();
}


void uiSplitButton::updateEditControl()
{
}


void uiSplitButton::paintButton()
{
  Rect btnRect = getButtonRect();

  // button background
  canvas()->setBrushColor(comboBoxStyle().buttonBackgroundColor);
  canvas()->fillRectangle(btnRect);

  // button glyph
  Rect arrowRect = btnRect.hShrink(btnRect.width() / 4).vShrink(btnRect.height() / 4);
  if ((arrowRect.X1 + arrowRect.X2) & 1)
    --arrowRect.X1;
  bool up = isListBoxOpen();
  Point points[3] = { { arrowRect.X1, up ? arrowRect.Y2 : arrowRect.Y1 },
                      { arrowRect.X2, up ? arrowRect.Y2 : arrowRect.Y1 },
                      { (arrowRect.X1 + arrowRect.X2) / 2, up ? arrowRect.Y1 : arrowRect.Y2 } };
  canvas()->setBrushColor(comboBoxStyle().buttonColor);
  canvas()->setPenColor(comboBoxStyle().buttonColor);
  canvas()->fillPath(points, 3);
  canvas()->drawPath(points, 3);
}


// uiSplitButton
////////////////////////////////////////////////////////////////////////////////////////////////////



////////////////////////////////////////////////////////////////////////////////////////////////////
// helpers for the controls below


static void resetGlyphOptions(Canvas * canvas, bool bold = false)
{
  canvas->setGlyphOptions(GlyphOptions().FillBackground(false).DoubleWidth(0).Bold(bold).Italic(false).Underline(false).Invert(0));
}


// draws a text horizontally centered on "centerX"
static void drawCenteredText(Canvas * canvas, FontInfo const * font, RGB888 const & color, int centerX, int y, char const * text, bool bold = false)
{
  resetGlyphOptions(canvas, bold);
  canvas->setPenColor(color);
  canvas->drawText(font, centerX - (canvas->textExtent(font, text) + (bold ? (int) strlen(text) : 0)) / 2, y, text);
}


// draws a text that ends at "rightX"
static void drawRightAlignedText(Canvas * canvas, FontInfo const * font, RGB888 const & color, int rightX, int y, char const * text, bool bold = false)
{
  resetGlyphOptions(canvas, bold);
  canvas->setPenColor(color);
  canvas->drawText(font, rightX - canvas->textExtent(font, text) - (bold ? (int) strlen(text) : 0), y, text);
}


// sets "dest" to a copy of "value" (nullptr allowed)
static void replaceString(char * & dest, char const * value)
{
  free(dest);
  dest = value ? strdup(value) : nullptr;
}



////////////////////////////////////////////////////////////////////////////////////////////////////
// uiKnob


uiKnob::uiKnob(uiWindow * parent, char const * label, const Point & pos, const Size & size, bool visible, uint32_t styleClassID)
  : uiControl(parent, pos, size, visible, 0),
    m_label(nullptr),
    m_position(0),
    m_min(0),
    m_max(99),
    m_default(0),
    m_dragX(0),
    m_dragY(0),
    m_dragPosition(0),
    m_touchFinger(-1),
    m_changing(false)
{
  objectType().uiKnob = true;
  windowProps().touchable = true;

  windowStyle().borderSize = 0;
  windowProps().focusable  = true;

  replaceString(m_label, label);
  snprintf(m_valueText, sizeof(m_valueText), "%d", m_position);

  if (app()) {
    m_knobStyle.adaptToDisplayColors(app()->displayColors());
    if (app()->style() && (styleClassID || app()->style()->applyToUnstyled))
      app()->style()->setStyle(this, styleClassID);
  }
}


uiKnob::~uiKnob()
{
  free(m_label);
}


void uiKnob::setup(int min, int max, int defaultPosition)
{
  m_min      = min;
  m_max      = imax(max, min + 1);
  m_default  = iclamp(defaultPosition, m_min, m_max);
  m_position = m_default;
  snprintf(m_valueText, sizeof(m_valueText), "%d", m_position);
  m_changing = true;
  onChange();
  m_changing = false;
  repaint();
}


void uiKnob::setPosition(int value)
{
  value = iclamp(value, m_min, m_max);
  if (value != m_position) {
    m_position = value;
    snprintf(m_valueText, sizeof(m_valueText), "%d", m_position);
    // onChange() usually sets the value text: one repaint for both
    m_changing = true;
    onChange();
    m_changing = false;
    repaint();
  }
}


void uiKnob::setLabel(char const * value)
{
  replaceString(m_label, value);
  repaint();
}


void uiKnob::setValueText(char const * value)
{
  strlcpy(m_valueText, value ? value : "", sizeof(m_valueText));
  if (!m_changing)
    repaint();
}


void uiKnob::setValueTextFmt(const char * format, ...)
{
  va_list ap;
  va_start(ap, format);
  vsnprintf(m_valueText, sizeof(m_valueText), format, ap);
  va_end(ap);
  if (!m_changing)
    repaint();
}


bool uiKnob::isDragging()
{
  return app()->capturedMouseWindow() == this || m_touchFinger >= 0;
}


void uiKnob::paintKnob()
{
  Rect cRect = uiControl::clientRect(uiOrigin::Window);
  auto cv    = canvas();

  cv->setBrushColor(m_knobStyle.backgroundColor);
  cv->fillRectangle(cRect);

  int labelH = m_label ? m_knobStyle.labelFont->height + 2 : 0;
  int valueH = m_knobStyle.valueFont->height + 2;
  int availH = cRect.height() - labelH - valueH;
  int ring   = imax(imin(cRect.width(), availH) / 2 - 2, 6);   // radius of the dots ring
  int cx     = (cRect.X1 + cRect.X2) / 2;
  int cy     = cRect.Y1 + labelH + availH / 2;

  if (m_label)
    drawCenteredText(cv, m_knobStyle.labelFont, m_knobStyle.labelColor, cx, cRect.Y1, m_label);

  float pos = (float) (m_position - m_min) / (m_max - m_min);

  // ring of dots: 270 degrees, from bottom-left (225) to bottom-right (-45), clockwise
  int dots = imax(7, ring * 471 / 500 + 1);   // a dot every ~5 pixels
  for (int i = 0; i < dots; ++i) {
    float a = (225.0f - 270.0f * i / (dots - 1)) * (float) M_PI / 180.0f;
    int x = cx + (int) lroundf(ring * cosf(a));
    int y = cy - (int) lroundf(ring * sinf(a));
    bool lit = (float) i / (dots - 1) <= pos + 0.001f;
    cv->setBrushColor(lit ? m_knobStyle.ringColor : m_knobStyle.ringBackgroundColor);
    cv->fillRectangle(x - 1, y - 1, x, y);
  }

  // body, cap and pointer
  int bodyD = imax(2 * ring - 11, 6);
  int capD  = imax(bodyD - 6, 4);
  cv->setBrushColor(m_knobStyle.bodyColor);
  cv->fillEllipse(cx, cy, bodyD, bodyD);
  cv->setBrushColor(m_knobStyle.capColor);
  cv->fillEllipse(cx, cy, capD, capD);
  float a = (225.0f - 270.0f * pos) * (float) M_PI / 180.0f;
  int r1 = 3, r2 = capD / 2 + 1;
  cv->setPenColor(m_knobStyle.pointerColor);
  cv->setPenWidth(2);
  cv->drawLine(cx + (int) lroundf(r1 * cosf(a)), cy - (int) lroundf(r1 * sinf(a)),
               cx + (int) lroundf(r2 * cosf(a)), cy - (int) lroundf(r2 * sinf(a)));
  cv->setPenWidth(1);

  // value
  bool active = isDragging() || hasFocus();
  drawCenteredText(cv, m_knobStyle.valueFont, active ? m_knobStyle.activeValueColor : m_knobStyle.valueColor, cx, cy + ring + 4, m_valueText);
}


void uiKnob::handleKeyDown(uiKeyEventInfo const & key)
{
  int page = imax(1, (m_max - m_min) / 10);
  switch (key.VK) {
    case VK_UP:
    case VK_KP_UP:
    case VK_RIGHT:
    case VK_KP_RIGHT:
      setPosition(m_position + 1);
      break;
    case VK_DOWN:
    case VK_KP_DOWN:
    case VK_LEFT:
    case VK_KP_LEFT:
      setPosition(m_position - 1);
      break;
    case VK_PAGEUP:
    case VK_KP_PAGEUP:
      setPosition(m_position + page);
      break;
    case VK_PAGEDOWN:
    case VK_KP_PAGEDOWN:
      setPosition(m_position - page);
      break;
    case VK_HOME:
    case VK_KP_HOME:
      setPosition(m_min);
      break;
    case VK_END:
    case VK_KP_END:
      setPosition(m_max);
      break;
    default:
      break;
  }
}


void uiKnob::processEvent(uiEvent * event)
{
  uiControl::processEvent(event);

  switch (event->id) {

    case UIEVT_PAINT:
      beginPaint(event, uiControl::clientRect(uiOrigin::Window));
      paintKnob();
      break;

    case UIEVT_MOUSEBUTTONDOWN:
      if (event->params.mouse.changedButton == 1) {
        m_dragY        = event->params.mouse.status.Y;
        m_dragPosition = m_position;
        repaint();
      }
      break;

    case UIEVT_MOUSEMOVE:
      if (isDragging())
        setPosition(m_dragPosition + (m_dragY - event->params.mouse.status.Y) * (m_max - m_min) / imax(1, (int) m_knobProps.dragPixels));
      break;

    case UIEVT_MOUSEBUTTONUP:
      repaint();
      break;

    case UIEVT_MOUSEWHEEL:
      setPosition(m_position - event->params.mouse.status.wheelDelta * imax(1, (m_max - m_min) / 50));
      break;

    case UIEVT_DBLCLICK:
      setPosition(m_default);
      break;

    case UIEVT_TOUCHDOWN:
      if (m_touchFinger < 0) {
        m_touchFinger = event->params.touch.finger;
        m_dragX       = event->params.touch.X;
        m_dragY       = event->params.touch.Y;
        if (event->params.touch.doubleTap)
          setPosition(m_default);
        m_dragPosition = m_position;
        repaint();
      }
      break;

    case UIEVT_TOUCHMOVE:
      if (event->params.touch.finger == m_touchFinger) {
        // up or right increases: the axis moved the most counts
        int dx = event->params.touch.X - m_dragX;
        int dy = m_dragY - event->params.touch.Y;
        int d  = abs(dy) >= abs(dx) ? dy : dx;
        setPosition(m_dragPosition + d * (m_max - m_min) / imax(1, (int) m_knobProps.dragPixels));
      }
      break;

    case UIEVT_TOUCHUP:
      if (event->params.touch.finger == m_touchFinger) {
        m_touchFinger = -1;
        repaint();
      }
      break;

    case UIEVT_KEYDOWN:
      handleKeyDown(event->params.key);
      break;

    case UIEVT_SETFOCUS:
    case UIEVT_KILLFOCUS:
      repaint();
      break;

    default:
      break;
  }
}


// uiKnob
////////////////////////////////////////////////////////////////////////////////////////////////////



////////////////////////////////////////////////////////////////////////////////////////////////////
// uiToggleSwitch


uiToggleSwitch::uiToggleSwitch(uiWindow * parent, const Point & pos, const Size & size, bool checked, bool visible, uint32_t styleClassID)
  : uiControl(parent, pos, size, visible, 0),
    m_checked(checked)
{
  objectType().uiToggleSwitch = true;

  windowStyle().borderSize = 0;
  windowProps().focusable  = true;

  if (app()) {
    m_toggleSwitchStyle.adaptToDisplayColors(app()->displayColors());
    if (app()->style() && (styleClassID || app()->style()->applyToUnstyled))
      app()->style()->setStyle(this, styleClassID);
  }
}


uiToggleSwitch::~uiToggleSwitch()
{
}


void uiToggleSwitch::setChecked(bool value)
{
  if (value != m_checked) {
    m_checked = value;
    repaint();
  }
}


void uiToggleSwitch::toggle()
{
  setChecked(!m_checked);
  onChange();
}


void uiToggleSwitch::paintToggleSwitch()
{
  Rect cRect = uiControl::clientRect(uiOrigin::Window);
  auto cv    = canvas();

  cv->setBrushColor(m_toggleSwitchStyle.backgroundColor);
  cv->fillRectangle(cRect);

  int h      = cRect.height();
  int r      = h / 2;
  int trackW = h * 7 / 4;
  int x1     = cRect.X2 - trackW + 1;
  int x2     = cRect.X2;
  int cy     = cRect.Y1 + r;

  // text
  char const * text = m_checked ? m_toggleSwitchStyle.onText : m_toggleSwitchStyle.offText;
  if (text) {
    auto font = m_toggleSwitchStyle.textFont;
    drawRightAlignedText(cv, font, m_checked ? m_toggleSwitchStyle.onTextColor : m_toggleSwitchStyle.offTextColor,
                         x1 - 6, cRect.Y1 + (h - font->height) / 2, text, true);
  }

  // track
  cv->setBrushColor(m_checked ? m_toggleSwitchStyle.onColor : m_toggleSwitchStyle.offColor);
  cv->fillRectangle(x1 + r, cRect.Y1, x2 - r, cRect.Y1 + 2 * r - 1);
  cv->fillEllipse(x1 + r, cy, 2 * r, 2 * r);
  cv->fillEllipse(x2 - r, cy, 2 * r, 2 * r);

  // thumb
  cv->setBrushColor(m_toggleSwitchStyle.thumbColor);
  cv->fillEllipse(m_checked ? x2 - r : x1 + r, cy, 2 * r - 4, 2 * r - 4);
}


void uiToggleSwitch::processEvent(uiEvent * event)
{
  uiControl::processEvent(event);

  switch (event->id) {

    case UIEVT_PAINT:
      beginPaint(event, uiControl::clientRect(uiOrigin::Window));
      paintToggleSwitch();
      break;

    case UIEVT_CLICK:
      toggle();
      break;

    case UIEVT_KEYUP:
      if (event->params.key.VK == VK_RETURN || event->params.key.VK == VK_KP_ENTER || event->params.key.VK == VK_SPACE)
        toggle();
      break;

    default:
      break;
  }
}


// uiToggleSwitch
////////////////////////////////////////////////////////////////////////////////////////////////////



////////////////////////////////////////////////////////////////////////////////////////////////////
// uiLevelBar


uiLevelBar::uiLevelBar(uiWindow * parent, const Point & pos, const Size & size, bool visible, uint32_t styleClassID)
  : uiControl(parent, pos, size, visible, 0),
    m_position(0),
    m_min(0),
    m_max(100)
{
  objectType().uiLevelBar = true;

  windowStyle().borderSize = 0;
  windowProps().focusable  = true;

  if (app()) {
    m_levelBarStyle.adaptToDisplayColors(app()->displayColors());
    if (app()->style() && (styleClassID || app()->style()->applyToUnstyled))
      app()->style()->setStyle(this, styleClassID);
  }
}


uiLevelBar::~uiLevelBar()
{
}


void uiLevelBar::setRange(int min, int max)
{
  m_min      = min;
  m_max      = imax(max, min + 1);
  m_position = iclamp(m_position, m_min, m_max);
  repaint();
}


void uiLevelBar::setPosition(int value)
{
  value = iclamp(value, m_min, m_max);
  if (value != m_position) {
    m_position = value;
    repaint();
    onChange();
  }
}


int uiLevelBar::barWidth()
{
  int width = uiControl::clientRect(uiOrigin::Window).width();
  if (m_levelBarProps.showPercentage)
    width -= canvas()->textExtent(m_levelBarStyle.textFont, "100%") + 8;
  return imax(width, 1);
}


void uiLevelBar::setPositionFromX(int x)
{
  int bw = barWidth();
  setPosition(m_min + (x - uiControl::clientRect(uiOrigin::Window).X1) * (m_max - m_min) / imax(bw - 1, 1));
}


void uiLevelBar::paintLevelBar()
{
  Rect cRect = uiControl::clientRect(uiOrigin::Window);
  auto cv    = canvas();

  cv->setBrushColor(m_levelBarStyle.backgroundColor);
  cv->fillRectangle(cRect);

  int segments = imax(1, m_levelBarProps.segments);
  int segW     = barWidth() / segments;
  int range    = m_max - m_min;
  int lit      = ((m_position - m_min) * segments + range / 2) / range;
  int firstHot = segments - m_levelBarProps.highSegments;
  for (int i = 0; i < segments; ++i) {
    bool hot = i >= firstHot;
    if (i < lit)
      cv->setBrushColor(hot ? m_levelBarStyle.highColor : m_levelBarStyle.lowColor);
    else
      cv->setBrushColor(hot ? m_levelBarStyle.highOffColor : m_levelBarStyle.lowOffColor);
    int x = cRect.X1 + i * segW;
    cv->fillRectangle(x, cRect.Y1, x + imax(segW - 1 - m_levelBarProps.segmentGap, 0), cRect.Y2);
  }

  if (m_levelBarProps.showPercentage) {
    char txt[8];
    snprintf(txt, sizeof(txt), "%d%%", (m_position - m_min) * 100 / range);
    auto font = m_levelBarStyle.textFont;
    drawRightAlignedText(cv, font, m_levelBarStyle.textColor, cRect.X2, cRect.Y1 + (cRect.height() - font->height) / 2, txt, true);
  }
}


void uiLevelBar::processEvent(uiEvent * event)
{
  uiControl::processEvent(event);

  switch (event->id) {

    case UIEVT_PAINT:
      beginPaint(event, uiControl::clientRect(uiOrigin::Window));
      paintLevelBar();
      break;

    case UIEVT_MOUSEBUTTONDOWN:
      if (m_levelBarProps.allowEdit && event->params.mouse.changedButton == 1)
        setPositionFromX(event->params.mouse.status.X);
      break;

    case UIEVT_MOUSEMOVE:
      if (m_levelBarProps.allowEdit && app()->capturedMouseWindow() == this)
        setPositionFromX(event->params.mouse.status.X);
      break;

    case UIEVT_MOUSEWHEEL:
      if (m_levelBarProps.allowEdit)
        setPosition(m_position - event->params.mouse.status.wheelDelta * imax(1, (m_max - m_min) / imax(1, (int) m_levelBarProps.segments)));
      break;

    case UIEVT_KEYDOWN:
      if (m_levelBarProps.allowEdit) {
        int step = imax(1, (m_max - m_min) / imax(1, (int) m_levelBarProps.segments));
        switch (event->params.key.VK) {
          case VK_RIGHT: case VK_KP_RIGHT: case VK_UP: case VK_KP_UP:
            setPosition(m_position + step);
            break;
          case VK_LEFT: case VK_KP_LEFT: case VK_DOWN: case VK_KP_DOWN:
            setPosition(m_position - step);
            break;
          default:
            break;
        }
      }
      break;

    default:
      break;
  }
}


// uiLevelBar
////////////////////////////////////////////////////////////////////////////////////////////////////



////////////////////////////////////////////////////////////////////////////////////////////////////
// uiLedBar


uiLedBar::uiLedBar(uiWindow * parent, const Point & pos, const Size & size, int count, bool visible, uint32_t styleClassID)
  : uiControl(parent, pos, size, visible, 0),
    m_count(count)
{
  objectType().uiLedBar = true;

  windowStyle().borderSize = 0;
  windowProps().focusable  = false;

  m_states = (uint8_t *) calloc(imax(count, 1), 1);

  if (app()) {
    m_ledBarStyle.adaptToDisplayColors(app()->displayColors());
    if (app()->style() && (styleClassID || app()->style()->applyToUnstyled))
      app()->style()->setStyle(this, styleClassID);
  }
}


uiLedBar::~uiLedBar()
{
  free(m_states);
}


void uiLedBar::setLed(int index, int state)
{
  if (index >= 0 && index < m_count) {
    state = iclamp(state, 0, 3);
    if (state != m_states[index]) {
      m_states[index] = state;
      repaint();
    }
  }
}


void uiLedBar::paintLedBar()
{
  Rect cRect = uiControl::clientRect(uiOrigin::Window);
  auto cv    = canvas();

  cv->setBrushColor(m_ledBarStyle.backgroundColor);
  cv->fillRectangle(cRect);

  int gap  = m_ledBarProps.ledGap;
  int ledW = (cRect.width() - gap * (m_count - 1)) / imax(m_count, 1);
  for (int i = 0; i < m_count; ++i) {
    int x = cRect.X1 + i * (ledW + gap);
    cv->setBrushColor(m_ledBarStyle.ledColors[m_states[i]]);
    cv->fillRectangle(x, cRect.Y1, x + ledW - 1, cRect.Y2);
  }
}


void uiLedBar::processEvent(uiEvent * event)
{
  uiControl::processEvent(event);

  if (event->id == UIEVT_PAINT) {
    beginPaint(event, uiControl::clientRect(uiOrigin::Window));
    paintLedBar();
  }
}


// uiLedBar
////////////////////////////////////////////////////////////////////////////////////////////////////



////////////////////////////////////////////////////////////////////////////////////////////////////
// uiStepper


uiStepper::uiStepper(uiWindow * parent, const Point & pos, const Size & size, bool visible, uint32_t styleClassID)
  : uiControl(parent, pos, size, visible, 0),
    m_text(nullptr),
    m_pressed(-1)
{
  objectType().uiStepper = true;

  windowStyle().borderSize = 0;
  windowProps().focusable  = true;

  if (app()) {
    m_stepperStyle.adaptToDisplayColors(app()->displayColors());
    if (app()->style() && (styleClassID || app()->style()->applyToUnstyled))
      app()->style()->setStyle(this, styleClassID);
  }
}


uiStepper::~uiStepper()
{
  free(m_text);
}


void uiStepper::setText(char const * value)
{
  replaceString(m_text, value);
  repaint();
}


Rect uiStepper::buttonRect(int index)
{
  Rect cRect = uiControl::clientRect(uiOrigin::Window);
  int s = cRect.height();
  return index == 0 ? Rect(cRect.X1, cRect.Y1, cRect.X1 + s - 1, cRect.Y2) : Rect(cRect.X2 - s + 1, cRect.Y1, cRect.X2, cRect.Y2);
}


void uiStepper::paintStepper()
{
  Rect cRect = uiControl::clientRect(uiOrigin::Window);
  auto cv    = canvas();

  cv->setBrushColor(m_stepperStyle.backgroundColor);
  cv->fillRectangle(cRect);

  for (int i = 0; i < 2; ++i) {
    Rect r = buttonRect(i);
    bool pressed = (m_pressed == i);
    cv->setBrushColor(pressed ? m_stepperStyle.mouseDownButtonBackgroundColor : m_stepperStyle.buttonBackgroundColor);
    cv->fillRectangle(r);
    cv->setPenColor(m_stepperStyle.buttonBorderColor);
    cv->drawRectangle(r);
    // arrow
    int cx = (r.X1 + r.X2) / 2, cy = (r.Y1 + r.Y2) / 2, s = imax(r.height() / 6, 2);
    Point arrow[3] = { Point(cx + (i ? -s / 2 : s / 2), cy - s),
                       Point(cx + (i ? -s / 2 : s / 2), cy + s),
                       Point(cx + (i ? s : -s), cy) };
    cv->setBrushColor(pressed ? m_stepperStyle.mouseDownArrowColor : m_stepperStyle.arrowColor);
    cv->fillPath(arrow, 3);
  }

  if (m_text) {
    auto font = m_stepperStyle.textFont;
    drawCenteredText(cv, font, m_stepperStyle.textColor, (cRect.X1 + cRect.X2) / 2, cRect.Y1 + (cRect.height() - font->height) / 2, m_text, true);
  }
}


void uiStepper::processEvent(uiEvent * event)
{
  uiControl::processEvent(event);

  switch (event->id) {

    case UIEVT_PAINT:
      beginPaint(event, uiControl::clientRect(uiOrigin::Window));
      paintStepper();
      break;

    case UIEVT_MOUSEBUTTONDOWN:
      if (event->params.mouse.changedButton == 1) {
        for (int i = 0; i < 2; ++i)
          if (buttonRect(i).contains(event->params.mouse.status.X, event->params.mouse.status.Y)) {
            m_pressed = i;
            repaint();
            onStep(i == 0 ? -1 : +1);
          }
      }
      break;

    case UIEVT_MOUSEBUTTONUP:
      if (m_pressed >= 0) {
        m_pressed = -1;
        repaint();
      }
      break;

    case UIEVT_KEYDOWN:
      switch (event->params.key.VK) {
        case VK_LEFT: case VK_KP_LEFT: case VK_DOWN: case VK_KP_DOWN:
          onStep(-1);
          break;
        case VK_RIGHT: case VK_KP_RIGHT: case VK_UP: case VK_KP_UP:
          onStep(+1);
          break;
        default:
          break;
      }
      break;

    default:
      break;
  }
}


// uiStepper
////////////////////////////////////////////////////////////////////////////////////////////////////



////////////////////////////////////////////////////////////////////////////////////////////////////
// uiTileSelector


uiTileSelector::uiTileSelector(uiWindow * parent, const Point & pos, const Size & size, bool visible, uint32_t styleClassID)
  : uiControl(parent, pos, size, visible, 0),
    m_selected(-1)
{
  objectType().uiTileSelector = true;

  windowStyle().borderSize = 0;
  windowProps().focusable  = true;

  if (app()) {
    m_tileSelectorStyle.adaptToDisplayColors(app()->displayColors());
    if (app()->style() && (styleClassID || app()->style()->applyToUnstyled))
      app()->style()->setStyle(this, styleClassID);
  }
}


uiTileSelector::~uiTileSelector()
{
}


void uiTileSelector::selectItem(int index)
{
  index = iclamp(index, -1, m_items.count() - 1);
  if (index != m_selected) {
    m_selected = index;
    repaint();
  }
}


int uiTileSelector::captionHeight()
{
  for (int i = 0; i < m_items.count(); ++i)
    if (m_items.get(i) && m_items.get(i)[0])
      return m_tileSelectorStyle.textFont->height + 3;
  return 0;
}


Rect uiTileSelector::tileRect(int index)
{
  Rect cRect = uiControl::clientRect(uiOrigin::Window);
  int count  = imax(m_items.count(), 1);
  int gap    = m_tileSelectorProps.tileGap;
  int avail  = cRect.width() - gap * (count - 1);   // the remainder is spread over the tiles: they fill the width
  int x1     = cRect.X1 + index * gap + avail * index / count;
  int x2     = cRect.X1 + index * gap + avail * (index + 1) / count - 1;
  return Rect(x1, cRect.Y1, x2, cRect.Y2 - captionHeight());
}


void uiTileSelector::paintTileSelector()
{
  Rect cRect = uiControl::clientRect(uiOrigin::Window);
  auto cv    = canvas();

  cv->setBrushColor(m_tileSelectorStyle.backgroundColor);
  cv->fillRectangle(cRect);

  for (int i = 0; i < m_items.count(); ++i) {
    Rect r   = tileRect(i);
    bool sel = (i == m_selected);
    cv->setBrushColor(m_tileSelectorStyle.tileBackgroundColor);
    cv->fillRectangle(r);
    cv->setPenColor(sel ? m_tileSelectorStyle.selectedTileBorderColor : m_tileSelectorStyle.tileBorderColor);
    cv->drawRectangle(r);
    onPaintTile(i, r, sel);
    char const * caption = m_items.get(i);
    if (caption && caption[0])
      drawCenteredText(cv, m_tileSelectorStyle.textFont, sel ? m_tileSelectorStyle.selectedTextColor : m_tileSelectorStyle.textColor,
                       (r.X1 + r.X2) / 2, r.Y2 + 2, caption);
  }
}


void uiTileSelector::processEvent(uiEvent * event)
{
  uiControl::processEvent(event);

  switch (event->id) {

    case UIEVT_PAINT:
      beginPaint(event, uiControl::clientRect(uiOrigin::Window));
      paintTileSelector();
      break;

    case UIEVT_MOUSEBUTTONDOWN:
      if (event->params.mouse.changedButton == 1) {
        for (int i = 0; i < m_items.count(); ++i)
          if (tileRect(i).contains(event->params.mouse.status.X, event->params.mouse.status.Y)) {
            if (i != m_selected) {
              selectItem(i);
              onChange();
            }
            break;
          }
      }
      break;

    case UIEVT_KEYDOWN:
    {
      int index = m_selected;
      if (event->params.key.VK == VK_LEFT || event->params.key.VK == VK_KP_LEFT)
        index = imax(index - 1, 0);
      else if (event->params.key.VK == VK_RIGHT || event->params.key.VK == VK_KP_RIGHT)
        index = imin(index + 1, m_items.count() - 1);
      if (index != m_selected) {
        selectItem(index);
        onChange();
      }
      break;
    }

    default:
      break;
  }
}


// uiTileSelector
////////////////////////////////////////////////////////////////////////////////////////////////////



////////////////////////////////////////////////////////////////////////////////////////////////////
// uiGraph


uiGraph::uiGraph(uiWindow * parent, const Point & pos, const Size & size, bool visible, uint32_t styleClassID)
  : uiControl(parent, pos, size, visible, 0),
    m_values(nullptr),
    m_count(0),
    m_min(-100),
    m_max(100)
{
  objectType().uiGraph = true;

  windowStyle().borderSize  = 1;
  windowStyle().borderColor = RGB888(128, 128, 128);
  windowProps().focusable   = false;

  if (app()) {
    m_graphStyle.adaptToDisplayColors(app()->displayColors());
    if (app()->style() && (styleClassID || app()->style()->applyToUnstyled))
      app()->style()->setStyle(this, styleClassID);
  }
}


uiGraph::~uiGraph()
{
  free(m_values);
}


void uiGraph::setRange(int min, int max)
{
  m_min = min;
  m_max = max != min ? max : min + 1;
  repaint();
}


void uiGraph::setValues(int16_t const * values, int count)
{
  if (count != m_count) {
    free(m_values);
    m_values = count > 0 ? (int16_t *) malloc(count * sizeof(int16_t)) : nullptr;
    m_count  = m_values ? count : 0;
  }
  if (m_count)
    memcpy(m_values, values, m_count * sizeof(int16_t));
  repaint();
}


Rect uiGraph::plotRect()
{
  return uiControl::clientRect(uiOrigin::Window).shrink(m_graphProps.margin);
}


int uiGraph::valueToY(int value)
{
  Rect r = plotRect();
  int y = r.Y2 - (value - m_min) * (r.height() - 1) / (m_max - m_min);
  return iclamp(y, r.Y1, r.Y2);
}


int uiGraph::indexToX(int index)
{
  Rect r = plotRect();
  return m_count > 1 ? r.X1 + index * (r.width() - 1) / (m_count - 1) : r.X1;
}


void uiGraph::paintGraph()
{
  Rect cRect = uiControl::clientRect(uiOrigin::Window);
  Rect plot  = plotRect();
  auto cv    = canvas();

  cv->setBrushColor(m_graphStyle.backgroundColor);
  cv->fillRectangle(cRect);

  // grid
  cv->setPenColor(m_graphStyle.gridColor);
  for (int i = 1; i <= m_graphProps.hGridLines; ++i) {
    int y = plot.Y1 + plot.height() * i / (m_graphProps.hGridLines + 1);
    cv->drawLine(plot.X1, y, plot.X2, y);
  }
  for (int i = 1; i <= m_graphProps.vGridLines; ++i) {
    int x = plot.X1 + plot.width() * i / (m_graphProps.vGridLines + 1);
    cv->drawLine(x, plot.Y1, x, plot.Y2);
  }

  onPaintBackground(plot);

  // Few primitives (the drawing queue holds them until the drawing task executes them): adjacent columns of the
  // filled area with the same top are one rectangle, the curve is a polyline (one primitive per vertex) and
  // horizontal runs are a single segment
  if (m_count > 1) {
    // area below the curve
    if (m_graphProps.fillArea) {
      cv->setBrushColor(m_graphStyle.fillColor);
      int runX = -1, runY = 0;
      for (int i = 1; i < m_count; ++i) {
        int x1 = indexToX(i - 1), y1 = valueToY(m_values[i - 1]);
        int x2 = indexToX(i),     y2 = valueToY(m_values[i]);
        for (int x = (i == 1 ? x1 : x1 + 1); x <= x2; ++x) {
          int y = x2 > x1 ? y1 + (y2 - y1) * (x - x1) / (x2 - x1) : y2;
          if (runX >= 0 && y != runY) {
            if (runY < plot.Y2)
              cv->fillRectangle(runX, runY + 1, x - 1, plot.Y2);
            runX = -1;
          }
          if (runX < 0) {
            runX = x;
            runY = y;
          }
        }
      }
      if (runX >= 0 && runY < plot.Y2)
        cv->fillRectangle(runX, runY + 1, indexToX(m_count - 1), plot.Y2);
    }
    // curve
    cv->setPenColor(m_graphStyle.lineColor);
    int py = valueToY(m_values[0]);
    cv->moveTo(indexToX(0), py);
    for (int i = 1; i < m_count; ++i) {
      int y = valueToY(m_values[i]);
      // skip the inner vertices of a horizontal run
      if (i < m_count - 1 && y == py && valueToY(m_values[i + 1]) == y)
        continue;
      cv->lineTo(indexToX(i), y);
      py = y;
    }
  }

  onPaint(plot);
}


void uiGraph::processEvent(uiEvent * event)
{
  uiControl::processEvent(event);

  if (event->id == UIEVT_PAINT) {
    beginPaint(event, uiControl::clientRect(uiOrigin::Window));
    paintGraph();
  }
}


// uiGraph
////////////////////////////////////////////////////////////////////////////////////////////////////



////////////////////////////////////////////////////////////////////////////////////////////////////
// uiPianoKeyboard


uiPianoKeyboard::uiPianoKeyboard(uiWindow * parent, const Point & pos, const Size & size, int keysCount, bool visible, uint32_t styleClassID)
  : uiControl(parent, pos, size, visible, 0),
    m_keysCount(imax(keysCount, 1)),
    m_baseNote(60),
    m_whiteKeys(1),
    m_mouseKey(-1),
    m_touchKey{ -1, -1 },
    m_keyLabels(nullptr)
{
  objectType().uiPianoKeyboard = true;
  windowProps().touchable = true;

  windowStyle().borderSize = 0;
  windowProps().focusable  = false;

  m_pressed      = (uint8_t *) calloc(m_keysCount, 1);
  m_whitesBefore = (uint8_t *) calloc(m_keysCount, 1);
  updateLayout();

  if (app()) {
    m_pianoKeyboardStyle.adaptToDisplayColors(app()->displayColors());
    if (app()->style() && (styleClassID || app()->style()->applyToUnstyled))
      app()->style()->setStyle(this, styleClassID);
  }
}


uiPianoKeyboard::~uiPianoKeyboard()
{
  free(m_pressed);
  free(m_whitesBefore);
}


bool uiPianoKeyboard::isBlack(int index)
{
  static const bool black[12] = { false, true, false, true, false, false, true, false, true, false, true, false };
  return black[(m_baseNote + index) % 12];
}


void uiPianoKeyboard::updateLayout()
{
  int whites = 0;
  for (int i = 0; i < m_keysCount; ++i) {
    m_whitesBefore[i] = whites;
    if (!isBlack(i))
      ++whites;
  }
  m_whiteKeys = imax(whites, 1);
}


void uiPianoKeyboard::setBaseNote(int value)
{
  releaseAll();
  m_baseNote = value;
  updateLayout();
  repaint();
}


void uiPianoKeyboard::press(int index, uint8_t source)
{
  if (index < 0 || index >= m_keysCount || (m_pressed[index] & source))
    return;   // ignore typematic repeats
  bool wasPressed = m_pressed[index];
  m_pressed[index] |= source;
  if (!wasPressed) {
    repaint(keyRect(index));
    onNoteOn(m_baseNote + index);
  }
}


void uiPianoKeyboard::release(int index, uint8_t source)
{
  if (index < 0 || index >= m_keysCount || !(m_pressed[index] & source))
    return;
  m_pressed[index] &= ~source;
  if (!m_pressed[index]) {
    repaint(keyRect(index));
    onNoteOff(m_baseNote + index);
  }
}


void uiPianoKeyboard::releaseAll()
{
  for (int i = 0; i < m_keysCount; ++i)
    if (m_pressed[i]) {
      m_pressed[i] = 0;
      onNoteOff(m_baseNote + i);
    }
  m_mouseKey    = -1;
  m_touchKey[0] = m_touchKey[1] = -1;
  repaint();
}


void uiPianoKeyboard::touchPress(int finger, int x, int y)
{
  if (finger < 0 || finger > 1)
    return;
  Point origin = rect(uiOrigin::Screen).pos();
  touchKey(finger, keyAt(x - origin.X, y - origin.Y));
}


// the finger moved to "key" (-1 = outside the keys): releases the previous key, presses the new one
void uiPianoKeyboard::touchKey(int finger, int key)
{
  if (key != m_touchKey[finger]) {
    release(m_touchKey[finger], TouchSource << finger);
    m_touchKey[finger] = key;
    press(key, TouchSource << finger);
  }
}


void uiPianoKeyboard::touchRelease(int finger)
{
  if (finger < 0 || finger > 1)
    return;
  release(m_touchKey[finger], TouchSource << finger);
  m_touchKey[finger] = -1;
}


// forHitTest = true: white keys include the 1 pixel gap on their right
Rect uiPianoKeyboard::keyRect(int index, bool forHitTest)
{
  Rect cRect = uiControl::clientRect(uiOrigin::Window);
  int top    = m_pianoKeyboardProps.topLineSize ? m_pianoKeyboardProps.topLineSize + 1 : 0;
  int ww     = cRect.width() / m_whiteKeys;
  int x      = cRect.X1 + m_whitesBefore[index] * ww;
  if (isBlack(index)) {
    int bw = ww * 2 / 3;
    int bh = (cRect.height() - top) * 6 / 10;
    x -= bw / 2;
    return Rect(x, cRect.Y1 + top, x + bw - 1, cRect.Y1 + top + bh - 1);
  } else {
    return Rect(x, cRect.Y1 + top, x + ww - (forHitTest ? 1 : 2), cRect.Y2);
  }
}


int uiPianoKeyboard::keyAt(int x, int y)
{
  // black keys are over white keys: check them first
  for (int i = 0; i < m_keysCount; ++i)
    if (isBlack(i) && keyRect(i, true).contains(x, y))
      return i;
  for (int i = 0; i < m_keysCount; ++i)
    if (!isBlack(i) && keyRect(i, true).contains(x, y))
      return i;
  return -1;
}


void uiPianoKeyboard::paintKey(int index)
{
  auto & style  = m_pianoKeyboardStyle;
  auto   cv     = canvas();
  Rect   r      = keyRect(index);
  bool   black  = isBlack(index);
  bool   pressed = m_pressed[index] != 0;
  int    front  = m_pianoKeyboardProps.frontSize;
  int    fh     = style.textFont->height;
  int    cx     = (r.X1 + r.X2) / 2;

  if (black) {
    // bevelled key: lighter sides and front
    cv->setBrushColor(pressed ? style.pressedKeyFrontColor : style.blackKeyBevelColor);
    cv->fillRectangle(r);
    cv->setBrushColor(pressed ? style.pressedKeyColor : style.blackKeyColor);
    cv->fillRectangle(r.X1 + 2, r.Y1, r.X2 - 2, r.Y2 - front);
  } else {
    cv->setBrushColor(pressed ? style.pressedKeyColor : style.whiteKeyColor);
    cv->fillRectangle(r.X1, r.Y1, r.X2, r.Y2 - front);
    cv->setBrushColor(pressed ? style.pressedKeyFrontColor : style.whiteKeyFrontColor);
    cv->fillRectangle(r.X1, r.Y2 - front + 1, r.X2, r.Y2);
  }

  // key label
  if (m_keyLabels && m_keyLabels[index]) {
    RGB888 color = pressed ? style.pressedTextColor : (black ? style.blackLabelColor : style.labelColor);
    int y = black || !m_pianoKeyboardProps.showNoteNames ? r.Y2 - front - fh - 3 : r.Y2 - front - 2 * fh - 8;
    drawCenteredText(cv, style.textFont, color, cx, y, m_keyLabels[index], true);
  }

  // note name on white keys, highlighted on C
  if (!black && m_pianoKeyboardProps.showNoteNames) {
    char name[8];
    midiNoteName(m_baseNote + index, name, sizeof(name));
    bool isC = (m_baseNote + index) % 12 == 0;
    RGB888 color = pressed ? style.pressedTextColor : (isC ? style.cNoteNameColor : style.noteNameColor);
    drawCenteredText(cv, style.textFont, color, cx, r.Y2 - front - fh - 3, name, isC);
  }
}


void uiPianoKeyboard::paintPianoKeyboard()
{
  Rect cRect = uiControl::clientRect(uiOrigin::Window);
  auto cv    = canvas();

  cv->setBrushColor(m_pianoKeyboardStyle.backgroundColor);
  cv->fillRectangle(cRect);
  if (m_pianoKeyboardProps.topLineSize) {
    cv->setBrushColor(m_pianoKeyboardStyle.topLineColor);
    cv->fillRectangle(cRect.X1, cRect.Y1, cRect.X2, cRect.Y1 + m_pianoKeyboardProps.topLineSize - 1);
  }
  // white keys first, then black keys on top
  for (int i = 0; i < m_keysCount; ++i)
    if (!isBlack(i))
      paintKey(i);
  for (int i = 0; i < m_keysCount; ++i)
    if (isBlack(i))
      paintKey(i);
}


void uiPianoKeyboard::processEvent(uiEvent * event)
{
  uiControl::processEvent(event);

  switch (event->id) {

    case UIEVT_PAINT:
      beginPaint(event, uiControl::clientRect(uiOrigin::Window));
      paintPianoKeyboard();
      break;

    case UIEVT_MOUSEBUTTONDOWN:
      if (event->params.mouse.changedButton == 1) {
        m_mouseKey = keyAt(event->params.mouse.status.X, event->params.mouse.status.Y);
        press(m_mouseKey, MouseSource);
      }
      break;

    case UIEVT_MOUSEMOVE:
      // glissando: dragging the mouse with the button pressed changes note
      if (m_mouseKey >= 0 && app()->capturedMouseWindow() == this) {
        int key = keyAt(event->params.mouse.status.X, event->params.mouse.status.Y);
        if (key != m_mouseKey) {
          release(m_mouseKey, MouseSource);
          m_mouseKey = key;
          press(m_mouseKey, MouseSource);
        }
      }
      break;

    case UIEVT_MOUSEBUTTONUP:
      if (event->params.mouse.changedButton == 1) {
        release(m_mouseKey, MouseSource);
        m_mouseKey = -1;
      }
      break;

    // every finger plays its own key (glissando when it slides)
    case UIEVT_TOUCHDOWN:
    case UIEVT_TOUCHMOVE:
      touchKey(event->params.touch.finger & 1, keyAt(event->params.touch.X, event->params.touch.Y));
      break;

    case UIEVT_TOUCHUP:
      touchRelease(event->params.touch.finger & 1);
      break;

    default:
      break;
  }
}


// uiPianoKeyboard
////////////////////////////////////////////////////////////////////////////////////////////////////



////////////////////////////////////////////////////////////////////////////////////////////////////
// uiFader


uiFader::uiFader(uiWindow * parent, const Point & pos, const Size & size, bool visible, uint32_t styleClassID)
  : uiControl(parent, pos, size, visible, 0),
    m_position(0),
    m_min(0),
    m_max(100),
    m_default(0),
    m_dragDelta(0),
    m_touchFinger(-1),
    m_touchStart(0),
    m_touchOffset(0)
{
  objectType().uiFader = true;
  windowProps().touchable = true;

  windowStyle().borderSize = 0;
  windowProps().focusable  = true;

  if (app()) {
    m_faderStyle.adaptToDisplayColors(app()->displayColors());
    if (app()->style() && (styleClassID || app()->style()->applyToUnstyled))
      app()->style()->setStyle(this, styleClassID);
  }
}


uiFader::~uiFader()
{
}


void uiFader::setup(int min, int max, int defaultPosition)
{
  m_min      = min;
  m_max      = imax(min + 1, max);
  m_default  = iclamp(defaultPosition, m_min, m_max);
  m_position = m_default;
  onChange();
  repaint();
}


void uiFader::setPosition(int value)
{
  value = iclamp(value, m_min, m_max);
  if (value != m_position) {
    m_position = value;
    onChange();
    repaint();
  }
}


// travel of the cap start, in pixels
int uiFader::travel()
{
  Rect r = uiControl::clientRect(uiOrigin::Window);
  int len = m_faderProps.orientation == uiOrientation::Vertical ? r.height() : r.width();
  return imax(1, len - m_faderProps.capLength);
}


// distance of the cap from the minimum end, in pixels
int uiFader::capOffset()
{
  return (m_position - m_min) * travel() / (m_max - m_min);
}


int uiFader::positionAt(int offset)
{
  int t = travel();
  offset = iclamp(offset, 0, t);
  return m_min + (offset * (m_max - m_min) + t / 2) / t;
}


// offset of the cap start when the mouse is at x, y (window coordinates) while dragging
int uiFader::mouseOffset(int x, int y)
{
  Rect r = uiControl::clientRect(uiOrigin::Window);
  if (m_faderProps.orientation == uiOrientation::Vertical)
    return r.Y1 + travel() - (y - m_dragDelta);
  else
    return x - m_dragDelta - r.X1;
}


Rect uiFader::capRect()
{
  Rect r   = uiControl::clientRect(uiOrigin::Window);
  int  len = m_faderProps.capLength;
  if (m_faderProps.orientation == uiOrientation::Vertical) {
    int w  = m_faderProps.capWidth ? imin((int) m_faderProps.capWidth, r.width()) : r.width();
    int x1 = r.X1 + (r.width() - w) / 2;
    int y1 = r.Y1 + travel() - capOffset();
    return Rect(x1, y1, x1 + w - 1, y1 + len - 1);
  } else {
    int h  = m_faderProps.capWidth ? imin((int) m_faderProps.capWidth, r.height()) : r.height();
    int y1 = r.Y1 + (r.height() - h) / 2;
    int x1 = r.X1 + capOffset();
    return Rect(x1, y1, x1 + len - 1, y1 + h - 1);
  }
}


void uiFader::paintFader()
{
  Rect r   = uiControl::clientRect(uiOrigin::Window);
  auto cv  = canvas();
  auto & s = m_faderStyle;
  auto & p = m_faderProps;
  bool vertical = p.orientation == uiOrientation::Vertical;
  int  half = p.capLength / 2;
  int  sw   = p.slotWidth;
  Rect cap  = capRect();

  cv->setBrushColor(s.backgroundColor);
  cv->fillRectangle(r);

  // scale ticks, at both sides of the slot (the first, the middle and the last are longer)
  if (p.ticks > 1) {
    cv->setPenColor(s.tickColor);
    int t = travel();
    for (int i = 0; i < p.ticks; ++i) {
      bool major = i == 0 || i == p.ticks - 1 || i * 2 == p.ticks - 1;
      if (vertical) {
        int y     = r.Y1 + half + i * t / (p.ticks - 1);
        int cx    = (r.X1 + r.X2) / 2;
        int inner = sw / 2 + 2;
        int len   = imax(2, (r.width() / 2 - inner - 1) * (major ? 1 : 2) / (major ? 1 : 3));
        cv->drawLine(cx - inner - len, y, cx - inner, y);
        cv->drawLine(cx + inner, y, cx + inner + len, y);
      } else {
        int x     = r.X1 + half + i * t / (p.ticks - 1);
        int cy    = (r.Y1 + r.Y2) / 2;
        int inner = sw / 2 + 2;
        int len   = imax(2, (r.height() / 2 - inner - 1) * (major ? 1 : 2) / (major ? 1 : 3));
        cv->drawLine(x, cy - inner - len, x, cy - inner);
        cv->drawLine(x, cy + inner, x, cy + inner + len);
      }
    }
  }

  // slot and level
  if (vertical) {
    int  x1   = (r.X1 + r.X2) / 2 - sw / 2;
    Rect slot = Rect(x1, r.Y1 + half, x1 + sw - 1, r.Y2 - half);
    cv->setBrushColor(s.slotColor);
    cv->fillRectangle(slot);
    if (p.showLevel) {
      cv->setBrushColor(s.levelColor);
      cv->fillRectangle(slot.X1, (cap.Y1 + cap.Y2) / 2, slot.X2, slot.Y2);
    }
  } else {
    int  y1   = (r.Y1 + r.Y2) / 2 - sw / 2;
    Rect slot = Rect(r.X1 + half, y1, r.X2 - half, y1 + sw - 1);
    cv->setBrushColor(s.slotColor);
    cv->fillRectangle(slot);
    if (p.showLevel) {
      cv->setBrushColor(s.levelColor);
      cv->fillRectangle(slot.X1, slot.Y1, (cap.X1 + cap.X2) / 2, slot.Y2);
    }
  }

  // cap: bevel at the top and left side, a line across the middle
  cv->setBrushColor(s.capColor);
  cv->fillRectangle(cap);
  cv->setPenColor(s.capEdgeColor);
  cv->drawLine(cap.X1, cap.Y1, cap.X2, cap.Y1);
  cv->drawLine(cap.X1, cap.Y1, cap.X1, cap.Y2);
  bool active = app()->capturedMouseWindow() == this || m_touchFinger >= 0 || hasFocus();
  cv->setBrushColor(active ? s.activeCapLineColor : s.capLineColor);
  if (vertical) {
    int cy = (cap.Y1 + cap.Y2) / 2;
    cv->fillRectangle(cap.X1 + 2, cy - (p.capLength >= 10 ? 1 : 0), cap.X2 - 2, cy);
  } else {
    int cx = (cap.X1 + cap.X2) / 2;
    cv->fillRectangle(cx - (p.capLength >= 10 ? 1 : 0), cap.Y1 + 2, cx, cap.Y2 - 2);
  }
}


void uiFader::handleKeyDown(uiKeyEventInfo const & key)
{
  int page = imax(1, (m_max - m_min) / 10);
  switch (key.VK) {
    case VK_UP:
    case VK_KP_UP:
    case VK_RIGHT:
    case VK_KP_RIGHT:
      setPosition(m_position + 1);
      break;
    case VK_DOWN:
    case VK_KP_DOWN:
    case VK_LEFT:
    case VK_KP_LEFT:
      setPosition(m_position - 1);
      break;
    case VK_PAGEUP:
    case VK_KP_PAGEUP:
      setPosition(m_position + page);
      break;
    case VK_PAGEDOWN:
    case VK_KP_PAGEDOWN:
      setPosition(m_position - page);
      break;
    case VK_HOME:
    case VK_KP_HOME:
      setPosition(m_max);
      break;
    case VK_END:
    case VK_KP_END:
      setPosition(m_min);
      break;
    default:
      break;
  }
}


void uiFader::processEvent(uiEvent * event)
{
  uiControl::processEvent(event);

  switch (event->id) {

    case UIEVT_PAINT:
      beginPaint(event, uiControl::clientRect(uiOrigin::Window));
      paintFader();
      break;

    case UIEVT_MOUSEBUTTONDOWN:
      if (event->params.mouse.changedButton == 1) {
        int  x   = event->params.mouse.status.X;
        int  y   = event->params.mouse.status.Y;
        Rect cap = capRect();
        bool vertical = m_faderProps.orientation == uiOrientation::Vertical;
        if (cap.contains(x, y))
          m_dragDelta = vertical ? y - cap.Y1 : x - cap.X1;   // grab the cap where it has been clicked
        else {
          m_dragDelta = m_faderProps.capLength / 2;           // the cap jumps to the mouse
          setPosition(positionAt(mouseOffset(x, y)));
        }
        repaint();
      }
      break;

    case UIEVT_MOUSEMOVE:
      if (app()->capturedMouseWindow() == this)
        setPosition(positionAt(mouseOffset(event->params.mouse.status.X, event->params.mouse.status.Y)));
      break;

    // the cap moves by the distance the finger slides (never jumps under the finger)
    case UIEVT_TOUCHDOWN:
      if (m_touchFinger < 0) {
        m_touchFinger = event->params.touch.finger;
        if (event->params.touch.doubleTap)
          setPosition(m_default);
        bool vertical = m_faderProps.orientation == uiOrientation::Vertical;
        m_touchStart  = vertical ? -event->params.touch.Y : event->params.touch.X;
        m_touchOffset = capOffset();
        repaint();
      }
      break;

    case UIEVT_TOUCHMOVE:
      if (event->params.touch.finger == m_touchFinger) {
        bool vertical = m_faderProps.orientation == uiOrientation::Vertical;
        int  pos      = vertical ? -event->params.touch.Y : event->params.touch.X;
        setPosition(positionAt(m_touchOffset + pos - m_touchStart));
      }
      break;

    case UIEVT_TOUCHUP:
      if (event->params.touch.finger == m_touchFinger) {
        m_touchFinger = -1;
        repaint();
      }
      break;

    case UIEVT_MOUSEBUTTONUP:
      repaint();
      break;

    case UIEVT_MOUSEWHEEL:
      setPosition(m_position - event->params.mouse.status.wheelDelta * imax(1, (m_max - m_min) / 50));
      break;

    case UIEVT_DBLCLICK:
      setPosition(m_default);
      break;

    case UIEVT_KEYDOWN:
      handleKeyDown(event->params.key);
      break;

    case UIEVT_SETFOCUS:
    case UIEVT_KILLFOCUS:
      repaint();
      break;

    default:
      break;
  }
}


// uiFader
////////////////////////////////////////////////////////////////////////////////////////////////////



////////////////////////////////////////////////////////////////////////////////////////////////////
// uiPad


uiPad::uiPad(uiWindow * parent, char const * text, const Point & pos, const Size & size, bool visible, uint32_t styleClassID)
  : uiControl(parent, pos, size, visible, 0),
    m_text(nullptr),
    m_keyLabel(nullptr),
    m_led(false),
    m_lit(false),
    m_pressed(false),
    m_touchFingers(0)
{
  objectType().uiPad = true;
  windowProps().touchable = true;

  windowStyle().borderSize = 0;
  windowProps().focusable  = true;

  replaceString(m_text, text);

  if (app()) {
    m_padStyle.adaptToDisplayColors(app()->displayColors());
    if (app()->style() && (styleClassID || app()->style()->applyToUnstyled))
      app()->style()->setStyle(this, styleClassID);
  }
}


uiPad::~uiPad()
{
  free(m_text);
  free(m_keyLabel);
}


void uiPad::setText(char const * value)
{
  replaceString(m_text, value);
  repaint();
}


void uiPad::setKeyLabel(char const * value)
{
  if (value && value[0])
    replaceString(m_keyLabel, value);
  else {
    free(m_keyLabel);
    m_keyLabel = nullptr;
  }
  repaint();
}


void uiPad::setLed(bool value)
{
  if (value != m_led) {
    m_led = value;
    repaint();
  }
}


void uiPad::setLit(bool value)
{
  if (value != m_lit) {
    m_lit = value;
    repaint();
  }
}


void uiPad::press(bool value)
{
  if (value != m_pressed) {
    m_pressed = value;
    repaint();
    if (value)
      onPress();
    else
      onRelease();
  }
}


void uiPad::paintPad()
{
  Rect r   = uiControl::clientRect(uiOrigin::Window);
  auto cv  = canvas();
  auto & s = m_padStyle;
  auto & p = m_padProps;

  cv->setBrushColor(s.backgroundColor);
  cv->fillRectangle(r);

  // pad with a bevel (inverted when pressed)
  Rect pad = r;
  bool down = m_pressed || m_lit;
  cv->setBrushColor(m_pressed ? s.pressedPadColor : (m_lit ? s.litPadColor : (isMouseOver() ? s.mouseOverPadColor : s.padColor)));
  cv->fillRectangle(pad);
  cv->setPenColor(m_pressed ? s.padShadowColor : s.padBevelColor);
  cv->drawLine(pad.X1, pad.Y1, pad.X2, pad.Y1);
  cv->drawLine(pad.X1, pad.Y1, pad.X1, pad.Y2);
  cv->setPenColor(m_pressed ? s.padBevelColor : s.padShadowColor);
  cv->drawLine(pad.X1, pad.Y2, pad.X2, pad.Y2);
  cv->drawLine(pad.X2, pad.Y1, pad.X2, pad.Y2);
  if (hasFocus()) {
    cv->setPenColor(s.pressedPadColor);
    cv->drawRectangle(pad.X1 + 1, pad.Y1 + 1, pad.X2 - 1, pad.Y2 - 1);
  }

  // led
  Rect textArea = Rect(pad.X1 + 2, pad.Y1 + 2, pad.X2 - 2, pad.Y2 - 2);
  if (p.led == uiPadLed::Top) {
    int w  = imin(pad.width() / 2, 16);
    int x1 = (pad.X1 + pad.X2 + 1 - w) / 2;
    cv->setBrushColor(m_led ? s.ledOnColor : s.ledOffColor);
    cv->fillRectangle(x1, pad.Y1 + 4, x1 + w - 1, pad.Y1 + 4 + p.ledSize - 1);
    textArea.Y1 = pad.Y1 + 4 + p.ledSize + 1;
  } else if (p.led == uiPadLed::Left) {
    int y1 = (pad.Y1 + pad.Y2 + 1 - p.ledSize) / 2;
    cv->setBrushColor(m_led ? s.ledOnColor : s.ledOffColor);
    cv->fillRectangle(pad.X1 + 5, y1, pad.X1 + 5 + p.ledSize - 1, y1 + p.ledSize - 1);
    textArea.X1 = pad.X1 + 5 + p.ledSize + 2;
  }

  // key label
  if (m_keyLabel) {
    auto font = s.keyLabelFont;
    int  w    = cv->textExtent(font, m_keyLabel);
    int  x, y;
    switch (p.keyLabelPos) {
      case uiPadKeyLabel::TopLeft:
      case uiPadKeyLabel::BottomLeft:
        x = textArea.X1;
        break;
      default:
        x = textArea.X2 - w;
        break;
    }
    switch (p.keyLabelPos) {
      case uiPadKeyLabel::TopLeft:
      case uiPadKeyLabel::TopRight:
        y = textArea.Y1;
        textArea.Y1 += font->height;
        break;
      case uiPadKeyLabel::BottomLeft:
      case uiPadKeyLabel::BottomRight:
        y = textArea.Y2 + 1 - font->height;
        textArea.Y2 -= font->height;
        break;
      default:  // Right
        y = (textArea.Y1 + textArea.Y2 + 1 - font->height) / 2;
        textArea.X2 = x - 2;
        break;
    }
    resetGlyphOptions(cv, false);
    cv->setPenColor(s.keyLabelColor);
    cv->drawText(font, x, y, m_keyLabel);
  }

  // text lines, centered
  if (m_text && m_text[0]) {
    auto font  = s.textFont;
    int  lines = 1;
    for (auto c = m_text; *c; ++c)
      if (*c == '\n')
        ++lines;
    int  y  = (textArea.Y1 + textArea.Y2 + 1 - lines * font->height) / 2;
    int  cx = (textArea.X1 + textArea.X2 + 1) / 2;
    char line[32];
    for (auto c = m_text; *c; ) {
      int len = 0;
      while (*c && *c != '\n') {
        if (len < (int) sizeof(line) - 1)
          line[len++] = *c;
        ++c;
      }
      line[len] = 0;
      if (*c == '\n')
        ++c;
      drawCenteredText(cv, font, down ? s.pressedTextColor : s.textColor, cx, y, line);
      y += font->height;
    }
  }
}


void uiPad::processEvent(uiEvent * event)
{
  uiControl::processEvent(event);

  switch (event->id) {

    case UIEVT_PAINT:
      beginPaint(event, uiControl::clientRect(uiOrigin::Window));
      paintPad();
      break;

    case UIEVT_MOUSEBUTTONDOWN:
      if (event->params.mouse.changedButton == 1)
        press(true);
      break;

    case UIEVT_MOUSEBUTTONUP:
      if (event->params.mouse.changedButton == 1)
        press(false);
      break;

    // pressed while at least one finger holds it
    case UIEVT_TOUCHDOWN:
      m_touchFingers |= 1 << (event->params.touch.finger & 1);
      press(true);
      break;

    case UIEVT_TOUCHUP:
      m_touchFingers &= ~(1 << (event->params.touch.finger & 1));
      if (!m_touchFingers)
        press(false);
      break;

    case UIEVT_MOUSEENTER:
    case UIEVT_MOUSELEAVE:
    case UIEVT_SETFOCUS:
      repaint();
      break;

    case UIEVT_KILLFOCUS:
      press(false);
      repaint();
      break;

    case UIEVT_KEYDOWN:
      if (event->params.key.VK == VK_SPACE || event->params.key.VK == VK_RETURN || event->params.key.VK == VK_KP_ENTER)
        press(true);
      break;

    case UIEVT_KEYUP:
      if (event->params.key.VK == VK_SPACE || event->params.key.VK == VK_RETURN || event->params.key.VK == VK_KP_ENTER)
        press(false);
      break;

    default:
      break;
  }
}


// uiPad
////////////////////////////////////////////////////////////////////////////////////////////////////



////////////////////////////////////////////////////////////////////////////////////////////////////
// uiSegmentDisplay


static constexpr uint8_t SEG_A = 0x01, SEG_B = 0x02, SEG_C = 0x04, SEG_D = 0x08, SEG_E = 0x10, SEG_F = 0x20, SEG_G = 0x40, SEG_DP = 0x80;


uiSegmentDisplay::uiSegmentDisplay(uiWindow * parent, const Point & pos, const Size & size, int digits, bool visible, uint32_t styleClassID)
  : uiControl(parent, pos, size, visible, 0),
    m_digits(imax(1, digits))
{
  objectType().uiSegmentDisplay = true;

  windowStyle().borderSize = 0;
  windowProps().focusable  = false;

  m_segments = (uint8_t *) calloc(m_digits, 1);

  if (app()) {
    m_segmentDisplayStyle.adaptToDisplayColors(app()->displayColors());
    if (app()->style() && (styleClassID || app()->style()->applyToUnstyled))
      app()->style()->setStyle(this, styleClassID);
  }
}


uiSegmentDisplay::~uiSegmentDisplay()
{
  free(m_segments);
}


uint8_t uiSegmentDisplay::charSegments(char c)
{
  static const uint8_t DIGITS[10] = {
    SEG_A | SEG_B | SEG_C | SEG_D | SEG_E | SEG_F,           // 0
    SEG_B | SEG_C,                                           // 1
    SEG_A | SEG_B | SEG_D | SEG_E | SEG_G,                   // 2
    SEG_A | SEG_B | SEG_C | SEG_D | SEG_G,                   // 3
    SEG_B | SEG_C | SEG_F | SEG_G,                           // 4
    SEG_A | SEG_C | SEG_D | SEG_F | SEG_G,                   // 5
    SEG_A | SEG_C | SEG_D | SEG_E | SEG_F | SEG_G,           // 6
    SEG_A | SEG_B | SEG_C,                                   // 7
    SEG_A | SEG_B | SEG_C | SEG_D | SEG_E | SEG_F | SEG_G,   // 8
    SEG_A | SEG_B | SEG_C | SEG_D | SEG_F | SEG_G,           // 9
  };
  if (c >= '0' && c <= '9')
    return DIGITS[c - '0'];
  switch (c) {
    case 'A': case 'a': return SEG_A | SEG_B | SEG_C | SEG_E | SEG_F | SEG_G;
    case 'B': case 'b': return SEG_C | SEG_D | SEG_E | SEG_F | SEG_G;
    case 'C':           return SEG_A | SEG_D | SEG_E | SEG_F;
    case 'c':           return SEG_D | SEG_E | SEG_G;
    case 'D': case 'd': return SEG_B | SEG_C | SEG_D | SEG_E | SEG_G;
    case 'E': case 'e': return SEG_A | SEG_D | SEG_E | SEG_F | SEG_G;
    case 'F': case 'f': return SEG_A | SEG_E | SEG_F | SEG_G;
    case 'G': case 'g': return SEG_A | SEG_C | SEG_D | SEG_E | SEG_F;
    case 'H':           return SEG_B | SEG_C | SEG_E | SEG_F | SEG_G;
    case 'h':           return SEG_C | SEG_E | SEG_F | SEG_G;
    case 'I': case 'i': return SEG_E | SEG_F;
    case 'J': case 'j': return SEG_B | SEG_C | SEG_D | SEG_E;
    case 'L': case 'l': return SEG_D | SEG_E | SEG_F;
    case 'N': case 'n': return SEG_C | SEG_E | SEG_G;
    case 'O':           return DIGITS[0];
    case 'o':           return SEG_C | SEG_D | SEG_E | SEG_G;
    case 'P': case 'p': return SEG_A | SEG_B | SEG_E | SEG_F | SEG_G;
    case 'R': case 'r': return SEG_E | SEG_G;
    case 'S': case 's': return DIGITS[5];
    case 'T': case 't': return SEG_D | SEG_E | SEG_F | SEG_G;
    case 'U':           return SEG_B | SEG_C | SEG_D | SEG_E | SEG_F;
    case 'u':           return SEG_C | SEG_D | SEG_E;
    case 'Y': case 'y': return SEG_B | SEG_C | SEG_D | SEG_F | SEG_G;
    case '-':           return SEG_G;
    case '_':           return SEG_D;
    case '=':           return SEG_D | SEG_G;
    default:            return 0;
  }
}


void uiSegmentDisplay::setText(char const * value)
{
  // characters to cells (a '.' goes to the previous cell), right aligned
  uint8_t cells[32];
  int     count = 0;
  for (auto c = value ? value : ""; *c && count < (int) sizeof(cells); ++c) {
    if (*c == '.' && count > 0 && !(cells[count - 1] & SEG_DP))
      cells[count - 1] |= SEG_DP;
    else
      cells[count++] = *c == '.' ? SEG_DP : charSegments(*c);
  }
  bool changed = false;
  for (int i = 0; i < m_digits; ++i) {
    int     src = count - m_digits + i;
    uint8_t seg = src >= 0 ? cells[src] : 0;
    if (seg != m_segments[i]) {
      m_segments[i] = seg;
      changed = true;
    }
  }
  if (changed)
    repaint();
}


void uiSegmentDisplay::setTextFmt(const char * format, ...)
{
  char text[32];
  va_list ap;
  va_start(ap, format);
  vsnprintf(text, sizeof(text), format, ap);
  va_end(ap);
  setText(text);
}


void uiSegmentDisplay::setNumber(int value, bool leadingZeros)
{
  char text[16];
  if (leadingZeros)
    snprintf(text, sizeof(text), "%0*d", m_digits, value);
  else
    snprintf(text, sizeof(text), "%d", value);
  setText(text);
}


void uiSegmentDisplay::paintDigit(int x, int y, int width, int height, uint8_t segments)
{
  auto cv  = canvas();
  auto & s = m_segmentDisplayStyle;
  auto & p = m_segmentDisplayProps;
  bool showOff = p.showOffSegments;

  int t  = p.thickness ? p.thickness : imax(2, height / 9);
  int ht = imax(1, t / 2);
  int g  = 1;   // gap between segments
  int xL = x + ht, xR = x + width - 1 - ht;
  int yT = y + ht, yB = y + height - 1 - ht, yM = (yT + yB) / 2;

  // slant: points higher in the digit are shifted to the right
  auto sx = [&](int px, int py) { return p.slant ? px + p.slant * (y + height - 1 - py) / imax(1, height - 1) : px; };

  auto horizontal = [&](int py, bool on) {
    if (!on && !showOff)
      return;
    Point pts[6] = { Point(sx(xL + g, py), py),           Point(sx(xL + g + ht, py - ht), py - ht), Point(sx(xR - g - ht, py - ht), py - ht),
                     Point(sx(xR - g, py), py),           Point(sx(xR - g - ht, py + ht), py + ht), Point(sx(xL + g + ht, py + ht), py + ht) };
    cv->setBrushColor(on ? s.segmentColor : s.offSegmentColor);
    cv->setPenColor(on ? s.segmentColor : s.offSegmentColor);
    cv->fillPath(pts, 6);
    cv->drawPath(pts, 6);
  };

  auto vertical = [&](int px, int y1, int y2, bool on) {
    if (!on && !showOff)
      return;
    Point pts[6] = { Point(sx(px, y1 + g), y1 + g),           Point(sx(px + ht, y1 + g + ht), y1 + g + ht), Point(sx(px + ht, y2 - g - ht), y2 - g - ht),
                     Point(sx(px, y2 - g), y2 - g),           Point(sx(px - ht, y2 - g - ht), y2 - g - ht), Point(sx(px - ht, y1 + g + ht), y1 + g + ht) };
    cv->setBrushColor(on ? s.segmentColor : s.offSegmentColor);
    cv->setPenColor(on ? s.segmentColor : s.offSegmentColor);
    cv->fillPath(pts, 6);
    cv->drawPath(pts, 6);
  };

  horizontal(yT, segments & SEG_A);
  vertical(xR, yT, yM, segments & SEG_B);
  vertical(xR, yM, yB, segments & SEG_C);
  horizontal(yB, segments & SEG_D);
  vertical(xL, yM, yB, segments & SEG_E);
  vertical(xL, yT, yM, segments & SEG_F);
  horizontal(yM, segments & SEG_G);

  // decimal point, at the right of the digit
  bool dp = segments & SEG_DP;
  if (dp || showOff) {
    cv->setBrushColor(dp ? s.segmentColor : s.offSegmentColor);
    int px = x + width + 1;
    cv->fillRectangle(px, yB - ht, px + t - 1, yB - ht + t - 1);
  }
}


void uiSegmentDisplay::paintSegmentDisplay()
{
  Rect r  = uiControl::clientRect(uiOrigin::Window);
  auto cv = canvas();

  cv->setBrushColor(m_segmentDisplayStyle.backgroundColor);
  cv->fillRectangle(r);

  // every digit has a cell: the digit and, at its right, the decimal point
  int margin = imax(2, r.height() / 8);
  int height = r.height() - margin * 2;
  int t      = m_segmentDisplayProps.thickness ? m_segmentDisplayProps.thickness : imax(2, height / 9);
  int cellW  = (r.width() - margin * 2) / m_digits;
  int width  = imin(cellW - t - 3, height * 11 / 20);
  int x      = r.X2 - margin - m_digits * cellW + 1 + (cellW - width - t - 2) / 2;
  for (int i = 0; i < m_digits; ++i, x += cellW)
    paintDigit(x, r.Y1 + margin, width, height, m_segments[i]);
}


void uiSegmentDisplay::processEvent(uiEvent * event)
{
  uiControl::processEvent(event);

  if (event->id == UIEVT_PAINT) {
    beginPaint(event, uiControl::clientRect(uiOrigin::Window));
    paintSegmentDisplay();
  }
}


// uiSegmentDisplay
////////////////////////////////////////////////////////////////////////////////////////////////////



////////////////////////////////////////////////////////////////////////////////////////////////////
// uiStepGrid


uiStepGrid::uiStepGrid(uiWindow * parent, const Point & pos, const Size & size, int rows, int columns, bool visible, uint32_t styleClassID)
  : uiControl(parent, pos, size, visible, 0),
    m_rows(imax(1, rows)),
    m_columns(imax(1, columns)),
    m_selectedRow(-1),
    m_playhead(-1),
    m_activeColumns(imax(1, columns)),
    m_dragValue(-1),
    m_cursorRow(0),
    m_cursorColumn(0),
    m_touchFinger(-1),
    m_touchRow(-1),
    m_touchColumn(-1)
{
  objectType().uiStepGrid = true;
  windowProps().touchable = true;

  windowStyle().borderSize = 0;
  windowProps().focusable  = true;

  m_cells    = (uint8_t *) calloc(m_rows * m_columns, 1);
  m_rowFlags = (uint8_t *) calloc(m_rows, 1);
  m_labels   = (char * *) calloc(m_rows, sizeof(char *));

  if (app()) {
    m_stepGridStyle.adaptToDisplayColors(app()->displayColors());
    if (app()->style() && (styleClassID || app()->style()->applyToUnstyled))
      app()->style()->setStyle(this, styleClassID);
  }
}


uiStepGrid::~uiStepGrid()
{
  for (int i = 0; i < m_rows; ++i)
    free(m_labels[i]);
  free(m_labels);
  free(m_rowFlags);
  free(m_cells);
}


int uiStepGrid::columnWidth()
{
  Rect r      = uiControl::clientRect(uiOrigin::Window);
  auto & p    = m_stepGridProps;
  int  gs     = imax(1, (int) p.groupSize);
  int  groups = (m_columns + gs - 1) / gs;
  int  width  = r.width() - (p.labelWidth ? p.labelWidth + p.cellGap * 2 : 0);
  return imax(1, (width - (m_columns - 1) * p.cellGap - (groups - 1) * p.groupGap) / m_columns);
}


int uiStepGrid::columnX(int column)
{
  Rect r   = uiControl::clientRect(uiOrigin::Window);
  auto & p = m_stepGridProps;
  int  x0  = r.X1 + (p.labelWidth ? p.labelWidth + p.cellGap * 2 : 0);
  return x0 + column * (columnWidth() + p.cellGap) + column / imax(1, (int) p.groupSize) * p.groupGap;
}


int uiStepGrid::rowHeight()
{
  Rect r   = uiControl::clientRect(uiOrigin::Window);
  auto & p = m_stepGridProps;
  int  height = r.height() - (p.headerHeight ? p.headerHeight + p.cellGap : 0);
  return imax(1, (height - (m_rows - 1) * p.cellGap) / m_rows);
}


int uiStepGrid::rowY(int row)
{
  Rect r   = uiControl::clientRect(uiOrigin::Window);
  auto & p = m_stepGridProps;
  return r.Y1 + (p.headerHeight ? p.headerHeight + p.cellGap : 0) + row * (rowHeight() + p.cellGap);
}


Rect uiStepGrid::cellRect(int row, int column)
{
  int x = columnX(column), y = rowY(row);
  return Rect(x, y, x + columnWidth() - 1, y + rowHeight() - 1);
}


// row = -1 and column >= 0: header; column = -1 and row >= 0: label
bool uiStepGrid::cellAt(int x, int y, int * row, int * column)
{
  auto & p = m_stepGridProps;
  int  rh  = rowHeight(), cw = columnWidth();
  *row = *column = -1;
  for (int i = 0; i < m_rows; ++i) {
    int ry = rowY(i);
    if (y >= ry && y < ry + rh) {
      *row = i;
      break;
    }
  }
  if (p.labelWidth && x < columnX(0) - p.cellGap)
    return *row >= 0;
  for (int i = 0; i < m_columns; ++i) {
    int cx = columnX(i);
    if (x >= cx && x < cx + cw) {
      *column = i;
      break;
    }
  }
  return *row >= 0 || *column >= 0;
}


void uiStepGrid::setCell(int row, int column, int value, bool repaint)
{
  if (row < 0 || row >= m_rows || column < 0 || column >= m_columns)
    return;
  value = iclamp(value, 0, imax(1, m_stepGridProps.levels - 1));
  auto & c = m_cells[row * m_columns + column];
  if (c != value) {
    c = value;
    if (repaint)
      uiWindow::repaint(cellRect(row, column));
  }
}


static Rect labelRect(Rect const & r, int y, int height, int width)
{
  return Rect(r.X1, y, r.X1 + width - 1, y + height - 1);
}


void uiStepGrid::setRowLabel(int row, char const * text)
{
  if (row >= 0 && row < m_rows) {
    replaceString(m_labels[row], text);
    if (m_stepGridProps.labelWidth)
      uiWindow::repaint(labelRect(uiControl::clientRect(uiOrigin::Window), rowY(row), rowHeight(), m_stepGridProps.labelWidth));
  }
}


void uiStepGrid::setRowMuted(int row, bool value)
{
  if (row >= 0 && row < m_rows && rowMuted(row) != value) {
    m_rowFlags[row] ^= FLAG_MUTED;
    if (m_stepGridProps.labelWidth)
      uiWindow::repaint(labelRect(uiControl::clientRect(uiOrigin::Window), rowY(row), rowHeight(), m_stepGridProps.labelWidth));
  }
}


void uiStepGrid::setRowActive(int row, bool value)
{
  if (row >= 0 && row < m_rows && ((m_rowFlags[row] & FLAG_ACTIVE) != 0) != value) {
    m_rowFlags[row] ^= FLAG_ACTIVE;
    if (m_stepGridProps.labelWidth)
      uiWindow::repaint(labelRect(uiControl::clientRect(uiOrigin::Window), rowY(row), rowHeight(), m_stepGridProps.labelWidth));
  }
}


void uiStepGrid::selectRow(int row)
{
  if (row != m_selectedRow) {
    int old = m_selectedRow;
    m_selectedRow = row;
    Rect r = uiControl::clientRect(uiOrigin::Window);
    for (int i : { old, row })
      if (i >= 0 && i < m_rows && m_stepGridProps.labelWidth)
        uiWindow::repaint(labelRect(r, rowY(i), rowHeight(), m_stepGridProps.labelWidth));
  }
}


void uiStepGrid::repaintColumn(int column)
{
  if (column >= 0 && column < m_columns) {
    Rect r = uiControl::clientRect(uiOrigin::Window);
    int  x = columnX(column);
    uiWindow::repaint(Rect(x, r.Y1, x + columnWidth() - 1, r.Y2));
  }
}


void uiStepGrid::setPlayhead(int column)
{
  if (column != m_playhead) {
    int old = m_playhead;
    m_playhead = column;
    repaintColumn(old);
    repaintColumn(column);
  }
}


void uiStepGrid::setActiveColumns(int value)
{
  value = iclamp(value, 0, m_columns);
  if (value != m_activeColumns) {
    m_activeColumns = value;
    repaint();
  }
}


void uiStepGrid::paintHeader(int column)
{
  auto & p = m_stepGridProps;
  auto & s = m_stepGridStyle;
  auto cv  = canvas();
  Rect r   = uiControl::clientRect(uiOrigin::Window);
  int  x   = columnX(column), cw = columnWidth();
  int  gs  = imax(1, (int) p.groupSize);
  char num[8];
  snprintf(num, sizeof(num), "%d", column + p.firstNumber);
  RGB888 color = column == m_playhead ? s.playheadColor : (column % gs == 0 ? s.beatHeaderColor : s.headerColor);
  if (column >= m_activeColumns)
    color = s.headerColor;
  drawCenteredText(cv, s.labelFont, color, x + cw / 2, r.Y1 + (p.headerHeight - s.labelFont->height) / 2, num);
}


void uiStepGrid::paintLabel(int row)
{
  auto & p = m_stepGridProps;
  auto & s = m_stepGridStyle;
  auto cv  = canvas();
  Rect lr  = labelRect(uiControl::clientRect(uiOrigin::Window), rowY(row), rowHeight(), p.labelWidth);
  bool selected = row == m_selectedRow;
  bool muted    = rowMuted(row);
  cv->setBrushColor(selected ? s.selectedLabelBackgroundColor : s.labelBackgroundColor);
  cv->fillRectangle(lr);
  // activity / mute mark at the right side
  int mark = imax(3, imin(lr.height() - 4, 6));
  if (m_rowFlags[row] & (FLAG_ACTIVE | FLAG_MUTED)) {
    cv->setBrushColor((m_rowFlags[row] & FLAG_ACTIVE) ? s.activeLabelColor : s.mutedMarkColor);
    int my = (lr.Y1 + lr.Y2 + 1 - mark) / 2;
    cv->fillRectangle(lr.X2 - 2 - mark + 1, my, lr.X2 - 2, my + mark - 1);
  }
  if (m_labels[row]) {
    resetGlyphOptions(cv);
    cv->setPenColor(muted ? s.mutedLabelColor : (selected ? s.selectedLabelColor : s.labelColor));
    cv->drawText(s.labelFont, lr.X1 + 4, lr.Y1 + (lr.height() - s.labelFont->height) / 2, m_labels[row]);
  }
}


void uiStepGrid::paintCell(int row, int column)
{
  auto & p = m_stepGridProps;
  auto & s = m_stepGridStyle;
  auto cv  = canvas();
  Rect cr  = cellRect(row, column);
  int  v   = cell(row, column);
  bool active = column < m_activeColumns;
  RGB888 color;
  if (!active)
    color = s.disabledCellColor;
  else if (v)
    color = s.cellColors[v & 3];
  else if (column == m_playhead)
    color = s.playheadCellColor;
  else
    color = (column / imax(1, (int) p.groupSize)) & 1 ? s.groupCellColor : s.cellColors[0];
  cv->setBrushColor(color);
  cv->fillRectangle(cr);
  if (active && column == m_playhead) {
    cv->setPenColor(s.playheadColor);
    cv->drawRectangle(cr);
  }
  if (hasFocus() && row == m_cursorRow && column == m_cursorColumn) {
    cv->setPenColor(s.cursorColor);
    cv->drawRectangle(cr.X1 + 1, cr.Y1 + 1, cr.X2 - 1, cr.Y2 - 1);
  }
}


// paints only the parts that intersect updateRect
void uiStepGrid::paintStepGrid(Rect const & updateRect)
{
  auto & p = m_stepGridProps;
  auto cv  = canvas();
  Rect r   = uiControl::clientRect(uiOrigin::Window);

  cv->setBrushColor(m_stepGridStyle.backgroundColor);
  cv->fillRectangle(r.intersection(updateRect));

  int cw = columnWidth(), rh = rowHeight();

  if (p.headerHeight)
    for (int c = 0; c < m_columns; ++c) {
      int x = columnX(c);
      if (Rect(x, r.Y1, x + cw - 1, r.Y1 + p.headerHeight - 1).intersects(updateRect))
        paintHeader(c);
    }

  for (int row = 0; row < m_rows; ++row) {
    int y = rowY(row);
    if (y > updateRect.Y2 || y + rh - 1 < updateRect.Y1)
      continue;
    if (p.labelWidth && labelRect(r, y, rh, p.labelWidth).intersects(updateRect))
      paintLabel(row);
    for (int c = 0; c < m_columns; ++c) {
      int x = columnX(c);
      if (x <= updateRect.X2 && x + cw - 1 >= updateRect.X1)
        paintCell(row, c);
    }
  }
}


// a change made by the user
void uiStepGrid::changeCell(int row, int column, int value)
{
  if (row < 0 || column < 0 || column >= m_activeColumns || cell(row, column) == value)
    return;
  setCell(row, column, value);
  onCellChange(row, column);
}


void uiStepGrid::handleKeyDown(uiKeyEventInfo const & key)
{
  int  row = m_cursorRow, column = m_cursorColumn;
  int  maxValue = imax(1, m_stepGridProps.levels - 1);
  int  v   = cell(row, column);
  switch (key.VK) {
    case VK_UP:    case VK_KP_UP:    row    = imax(0, row - 1); break;
    case VK_DOWN:  case VK_KP_DOWN:  row    = imin(m_rows - 1, row + 1); break;
    case VK_LEFT:  case VK_KP_LEFT:  column = imax(0, column - 1); break;
    case VK_RIGHT: case VK_KP_RIGHT: column = imin(m_columns - 1, column + 1); break;
    case VK_SPACE:
      changeCell(row, column, v ? 0 : iclamp(m_stepGridProps.clickValue, 1, maxValue));
      break;
    case VK_PLUS:  case VK_KP_PLUS:
      changeCell(row, column, imin(maxValue, v + 1));
      break;
    case VK_MINUS: case VK_KP_MINUS:
      changeCell(row, column, imax(0, v - 1));
      break;
    default:
      break;
  }
  if (row != m_cursorRow || column != m_cursorColumn) {
    int oldRow = m_cursorRow, oldColumn = m_cursorColumn;
    m_cursorRow    = row;
    m_cursorColumn = column;
    uiWindow::repaint(cellRect(oldRow, oldColumn));
    uiWindow::repaint(cellRect(row, column));
  }
}


void uiStepGrid::setCursor(int row, int column)
{
  if (row != m_cursorRow || column != m_cursorColumn) {
    int oldRow = m_cursorRow, oldColumn = m_cursorColumn;
    m_cursorRow    = row;
    m_cursorColumn = column;
    uiWindow::repaint(cellRect(oldRow, oldColumn));
  }
}


void uiStepGrid::processEvent(uiEvent * event)
{
  uiControl::processEvent(event);

  switch (event->id) {

    case UIEVT_PAINT:
      beginPaint(event, uiControl::clientRect(uiOrigin::Window));
      paintStepGrid(event->params.rect);
      break;

    case UIEVT_MOUSEBUTTONDOWN:
    {
      int row, column;
      int button = event->params.mouse.changedButton;
      if (!cellAt(event->params.mouse.status.X, event->params.mouse.status.Y, &row, &column) || row < 0)
        break;
      if (column < 0) {
        onLabelClick(row, button);
        break;
      }
      int maxValue = imax(1, m_stepGridProps.levels - 1);
      int v = cell(row, column);
      if (button == 1) {
        m_dragValue = v ? 0 : iclamp(m_stepGridProps.clickValue, 1, maxValue);
        changeCell(row, column, m_dragValue);
      } else if (button == 3 && v)
        changeCell(row, column, v % maxValue + 1);   // cycles 1..maxValue
      setCursor(row, column);
      break;
    }

    // An empty cell is filled at once and the finger slides filling. A full cell waits: sliding empties the cells, a
    // short tap empties it, a long press changes its value (like the right button). Labels: tap = left click, long
    // press = right click
    case UIEVT_TOUCHDOWN:
    {
      int row, column;
      if (m_touchFinger >= 0 || !cellAt(event->params.touch.X, event->params.touch.Y, &row, &column) || row < 0)
        break;
      m_touchFinger = event->params.touch.finger;
      m_touchRow    = row;
      m_touchColumn = column;
      if (column >= 0) {
        setCursor(row, column);
        if (cell(row, column) == 0) {
          m_dragValue = iclamp(m_stepGridProps.clickValue, 1, imax(1, m_stepGridProps.levels - 1));
          changeCell(row, column, m_dragValue);
          m_touchRow = -1;
        }
      }
      break;
    }

    case UIEVT_TOUCHMOVE:
    {
      int row, column;
      if (event->params.touch.finger != m_touchFinger || !cellAt(event->params.touch.X, event->params.touch.Y, &row, &column) || row < 0 || column < 0)
        break;
      if (m_touchRow >= 0 && m_touchColumn >= 0 && (row != m_touchRow || column != m_touchColumn)) {
        // slid away from a full cell: empty the cells
        m_dragValue = 0;
        changeCell(m_touchRow, m_touchColumn, 0);
        m_touchRow = -1;
      }
      if (m_dragValue >= 0)
        changeCell(row, column, m_dragValue);
      break;
    }

    case UIEVT_TOUCHUP:
      if (event->params.touch.finger == m_touchFinger) {
        bool longPress = event->params.touch.duration >= 500;
        if (m_touchRow >= 0 && m_touchColumn < 0)
          onLabelClick(m_touchRow, longPress ? 3 : 1);
        else if (m_touchRow >= 0) {
          int maxValue = imax(1, m_stepGridProps.levels - 1);
          int v = cell(m_touchRow, m_touchColumn);
          changeCell(m_touchRow, m_touchColumn, longPress ? v % maxValue + 1 : 0);
        }
        m_touchFinger = -1;
        m_touchRow    = -1;
        m_dragValue   = -1;
      }
      break;

    case UIEVT_MOUSEMOVE:
      if (m_dragValue >= 0 && app()->capturedMouseWindow() == this) {
        int row, column;
        if (cellAt(event->params.mouse.status.X, event->params.mouse.status.Y, &row, &column) && row >= 0 && column >= 0)
          changeCell(row, column, m_dragValue);
      }
      break;

    case UIEVT_MOUSEBUTTONUP:
      m_dragValue = -1;
      break;

    case UIEVT_MOUSEWHEEL:
    {
      int row, column;
      if (cellAt(event->params.mouse.status.X, event->params.mouse.status.Y, &row, &column) && row >= 0 && column >= 0) {
        int v = cell(row, column);
        if (v)
          changeCell(row, column, iclamp(v - event->params.mouse.status.wheelDelta, 1, imax(1, m_stepGridProps.levels - 1)));
      }
      break;
    }

    case UIEVT_KEYDOWN:
      handleKeyDown(event->params.key);
      break;

    case UIEVT_SETFOCUS:
    case UIEVT_KILLFOCUS:
      uiWindow::repaint(cellRect(m_cursorRow, m_cursorColumn));
      break;

    default:
      break;
  }
}


// uiStepGrid
////////////////////////////////////////////////////////////////////////////////////////////////////



////////////////////////////////////////////////////////////////////////////////////////////////////
// uiPageSet


uiPageSet::uiPageSet(uiWindow * parent)
  : m_parent(parent),
    m_selector(nullptr),
    m_pageStart(nullptr),
    m_windows(nullptr),
    m_windowsCount(0),
    m_windowsCapacity(0),
    m_pagesCount(0),
    m_current(-1)
{
}


uiPageSet::~uiPageSet()
{
  free(m_windows);
}


void uiPageSet::beginPage()
{
  m_pageStart = m_parent->lastChild();
}


int uiPageSet::endPage()
{
  int page = m_pagesCount++;
  for (auto w = m_pageStart ? m_pageStart->next() : m_parent->firstChild(); w; w = w->next())
    addWindow(page, w);
  m_pageStart = nullptr;
  return page;
}


void uiPageSet::addWindow(int page, uiWindow * window)
{
  if (m_windowsCount == m_windowsCapacity) {
    int capacity = m_windowsCapacity ? m_windowsCapacity * 2 : 32;
    auto windows = (PageWindow *) realloc(m_windows, capacity * sizeof(PageWindow));
    if (!windows)
      return;
    m_windows         = windows;
    m_windowsCapacity = capacity;
  }
  m_windows[m_windowsCount++] = { page, window };
  if (page >= m_pagesCount)
    m_pagesCount = page + 1;
}


void uiPageSet::showPage(int page)
{
  m_current = page;
  if (m_selector)
    m_selector->selectItem(page);
  auto app = m_parent->app();
  for (int i = 0; i < m_windowsCount; ++i)
    if (m_windows[i].page != page)
      app->showWindow(m_windows[i].window, false);
  for (int i = 0; i < m_windowsCount; ++i)
    if (m_windows[i].page == page)
      app->showWindow(m_windows[i].window, true);
  onPageChange(page);
  m_parent->repaint();
}


void uiPageSet::setSelector(uiTileSelector * selector)
{
  m_selector = selector;
  if (selector) {
    selector->onChange = [this]() { showPage(m_selector->selectedItem()); };
    if (m_current >= 0)
      selector->selectItem(m_current);
  }
}


// uiPageSet
////////////////////////////////////////////////////////////////////////////////////////////////////



} // end of namespace

