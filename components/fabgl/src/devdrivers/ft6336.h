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
 * @brief This file contains the fabgl::FT6336 touch screen driver
 */


#include <stdint.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"

#include "fabglconf.h"
#include "fabutils.h"
#include "comdrivers/tsi2c.h"
#include "devdrivers/mouse.h"


namespace fabgl {


class uiApp;


/**
 * @brief Pins and I2C address of a FT6336 touch controller
 *
 * @ingroup input
 */
struct FT6336Config {
  int  SDA       = -1;      /**< I2C data GPIO */
  int  SCL       = -1;      /**< I2C clock GPIO */
  int  I2CBus    = 0;       /**< I2C bus number (shared with the other devices, see I2C::shared()) */
  int  RST       = -1;      /**< Reset GPIO (-1 = not connected) */
  int  INT       = -1;      /**< Interrupt GPIO, low while touched (-1 = not connected: always polled) */
  int  address   = 0x38;    /**< I2C address */
  int  rawWidth  = 320;     /**< Horizontal range of the raw coordinates (panel native width) */
  int  rawHeight = 480;     /**< Vertical range of the raw coordinates (panel native height) */

  /** @brief Freenove ESP32-S3 Display (FNK0104): FT6336U on SDA 16, SCL 15 (bus shared with the ES8311), RST 18, INT 17 */
  static FT6336Config FreenoveFNK0104() {
    FT6336Config c;
    c.SDA = 16; c.SCL = 15; c.RST = 18; c.INT = 17;
    return c;
  }
};


/**
 * @brief A touch point in display coordinates
 *
 * @ingroup input
 */
struct TouchPoint {
  int16_t X;
  int16_t Y;
  uint8_t id;
};


/**
 * @brief Kind of a touch event (see FT6336::onTouch)
 *
 * @ingroup input
 */
enum class TouchEventType : uint8_t {
  Down,   /**< A finger touched the screen */
  Move,   /**< A finger moved */
  Up,     /**< A finger left the screen (X and Y = last position) */
};


/**
 * @brief A touch event: one finger touched, moved or left the screen (see FT6336::onTouch)
 *
 * @ingroup input
 */
struct TouchEvent {
  TouchEventType type;    /**< Down, Move or Up */
  uint8_t        finger;  /**< Finger slot, 0 or 1: stays the same from Down to Up */
  int16_t        X;       /**< Horizontal position in display coordinates */
  int16_t        Y;       /**< Vertical position in display coordinates */
  bool           claim;   /**< Down only: set to true by the handler to keep this finger away from the mouse */
};


/**
 * @brief FocalTech FT6336 (FT6336U, FT6236...) capacitive touch controller, up to two touch points
 *
 * A task polls the controller (about 60 times per second while touched) and converts the raw coordinates into display
 * coordinates (setTransform()). A finger can drive a Mouse (attachMouse()): touching moves the pointer there and presses
 * the left button, lifting the finger releases it. This makes every Mouse user work with the touch screen.
 *
 * A running uiApp takes the fingers itself (attachApp(), called by uiApp::run() for the touch screen started by
 * beginTouchScreen()): the touchable controls get their own fingers, the mouse is not driven (pointer-less input).
 *
 * Multitouch: onTouch receives a TouchEvent for every finger (Down, Move, Up). The handler can claim a finger on Down
 * (TouchEvent::claim): a claimed finger never drives the mouse, so the application handles it while the other finger
 * still works the GUI (for example: one finger holds a note on a piano keyboard, the other turns a knob). The mouse
 * follows the first unclaimed finger until it leaves the screen.
 *
 * Example:
 *
 *     fabgl::FT6336 touch;
 *     touch.begin(fabgl::FT6336Config::FreenoveFNK0104());
 *     touch.setTransform(&DisplayController);        // TFT display: size and orientation
 *     touch.attachMouse(PS2Controller::mouse());
 *
 * @ingroup input
 */
class FT6336 {

public:

  FT6336();
  ~FT6336();

  /**
   * @brief Initializes the controller and starts the polling task
   *
   * @param config Pins and address
   *
   * @return True when the controller answers
   */
  bool begin(FT6336Config const & config = FT6336Config::FreenoveFNK0104());

  /** @brief Stops the polling task */
  void end();

  /**
   * @brief Sets how raw coordinates become display coordinates
   *
   * The raw point is first swapped (swapXY), then mirrored, then scaled to the display size.
   *
   * @param width Display width
   * @param height Display height
   * @param swapXY Exchange raw X and Y
   * @param mirrorX Mirror the horizontal axis (after swapping)
   * @param mirrorY Mirror the vertical axis (after swapping)
   */
  void setTransform(int width, int height, bool swapXY, bool mirrorX, bool mirrorY);

#if FABGL_HAS_TFT
  /**
   * @brief Sets the transform for a TFT display, from its size and orientation (setResolution() and orientation
   * must already be set)
   *
   * Calibrated on the Freenove ESP32-S3 Display (FNK0104, ST7796 + FT6336U).
   *
   * @param display The TFT display controller
   */
  void setTransform(class TFTBaseController * display);
#endif

  /**
   * @brief Gets the current touch points
   *
   * @param points Array of at least 2 elements
   *
   * @return Number of touch points (0 = not touched)
   */
  int touches(TouchPoint * points);

  /**
   * @brief Gets the first touch point
   *
   * @param x Horizontal position (unchanged when not touched)
   * @param y Vertical position (unchanged when not touched)
   *
   * @return True when touched
   */
  bool touched(int * x = nullptr, int * y = nullptr);

  /**
   * @brief Drives a Mouse with the first touch point (see Mouse::setAbsoluteStatus())
   *
   * @param mouse The mouse (nullptr detaches it)
   */
  void attachMouse(Mouse * mouse) { m_mouse = mouse; }

  /**
   * @brief Sends the fingers to a uiApp as touch events (UIEVT_TOUCHDOWN, UIEVT_TOUCHMOVE, UIEVT_TOUCHUP) instead of
   * driving the mouse
   *
   * Called by uiApp::run() (see uiApp::setTouchScreen()). Fingers claimed by onTouch are not sent.
   *
   * @param app The application (nullptr detaches it: the mouse is driven again)
   */
  void attachApp(uiApp * app);

  /**
   * @brief Touch event delegate: called for every finger that touches, moves or leaves the screen
   *
   * Runs in the touch task (not in the uiApp task): post an event to the application (uiApp::postEvent()) to change
   * the GUI. Set TouchEvent::claim on Down to keep the finger away from the mouse.
   *
   * Example (fingers starting inside a rectangle are handled by the application):
   *
   *     touch.onTouch = [&](fabgl::TouchEvent & e) {
   *       if (e.type == fabgl::TouchEventType::Down)
   *         e.claim = area.contains(e.X, e.Y);
   *       ...
   *     };
   */
  Delegate<TouchEvent &> onTouch;

  /** @brief Reads the raw registers of the first point (for calibration). Returns false when not touched */
  bool readRaw(int * rawX, int * rawY);

  /** @brief Chip ID (0x64 = FT6336U), -1 if not read */
  int chipID() { return m_chipID; }

private:

  static void pollTask(void * arg);
  bool readPoints();
  void transform(int rx, int ry, int16_t * x, int16_t * y);
  int readReg(int reg);

  FT6336Config    m_config;
  I2C *           m_i2c;
  TaskHandle_t    m_task;
  Mouse *         m_mouse;
  uiApp *         m_app;
  SemaphoreHandle_t m_appMutex;   // held while posting to m_app (attachApp(nullptr) waits for it)
  int             m_chipID;

  // transform
  int             m_width;
  int             m_height;
  bool            m_swapXY;
  bool            m_mirrorX;
  bool            m_mirrorY;

  portMUX_TYPE    m_lock;
  TouchPoint      m_points[2];
  int             m_count;
  bool            m_mouseDown;

  // fingers (indexed by finger slot): controller ID, last position, claimed by onTouch
  struct Finger {
    bool    active;
    bool    claimed;
    bool    toApp;      // events go to m_app
    uint8_t id;
    int16_t X;
    int16_t Y;
  };
  Finger          m_fingers[2];
  int             m_mouseFinger;   // finger slot that drives the mouse, -1 = none

  void updateFingers();
  void postToApp(TouchEventType type, int finger, int x, int y);
};


} // namespace fabgl
