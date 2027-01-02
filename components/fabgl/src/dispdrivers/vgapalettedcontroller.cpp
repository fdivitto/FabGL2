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



#include "fabglconf.h"
#if FABGL_HAS_VGA   // classic ESP32 only: I2S LCD mode, APLL, DAC (see fabglconf.h)

#include <alloca.h>
#include <stdarg.h>
#include <math.h>
#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "soc/soc.h"
#include "soc/i2s_struct.h"
#include "soc/i2s_reg.h"
#include "esp_private/periph_ctrl.h"
#include "soc/rtc.h"
#include "esp_private/cache_utils.h"
#include "esp_heap_caps.h"
#include "esp_memory_utils.h"

#include "fabutils.h"
#include "vgapalettedcontroller.h"
#include "devdrivers/swgenerator.h"



#pragma GCC optimize ("O2")



namespace fabgl {





/*************************************************************************************/
/* VGAPalettedController definitions */


volatile uint8_t * * VGAPalettedController::s_viewPort;
volatile uint8_t * * VGAPalettedController::s_viewPortVisible;
volatile uint8_t * * volatile VGAPalettedController::s_viewPortNext;
lldesc_t volatile *  VGAPalettedController::s_frameResetDesc;
volatile int         VGAPalettedController::s_eofStride;
volatile int         VGAPalettedController::s_scanLine;




VGAPalettedController::VGAPalettedController(int linesCount, int columnsQuantum, NativePixelFormat nativePixelFormat, int viewPortRatioDiv, int viewPortRatioMul, intr_handler_t isrHandler)
  : m_linesCount(linesCount),
    m_defaultLinesCount(linesCount),
    m_columnsQuantum(columnsQuantum),
    m_nativePixelFormat(nativePixelFormat),
    m_viewPortRatioDiv(viewPortRatioDiv),
    m_viewPortRatioMul(viewPortRatioMul),
    m_isrHandler(isrHandler),
    m_frameBufferCaps(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL)
{
  m_frameBufferExternal = false;
  m_lines   = (volatile uint8_t**) heap_caps_calloc(tmax(linesCount, PSRAMLinesCount), sizeof(uint8_t*), MALLOC_CAP_32BIT | MALLOC_CAP_INTERNAL);
  m_palette = (RGB222*) heap_caps_malloc(sizeof(RGB222) * getPaletteSize(), MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL);
}


VGAPalettedController::~VGAPalettedController()
{
  heap_caps_free(m_palette);
  heap_caps_free(m_lines);
}


void VGAPalettedController::init()
{
  VGABaseController::init();

  m_doubleBufferOverDMA      = false;
  m_taskProcessingPrimitives = false;
  m_processPrimitivesOnBlank = false;
  m_primitiveExecTask        = nullptr;
}


void VGAPalettedController::end()
{
  if (m_primitiveExecTask) {
    vTaskDelete(m_primitiveExecTask);
    m_primitiveExecTask = nullptr;
    m_taskProcessingPrimitives = false;
  }
  VGABaseController::end();
}


void VGAPalettedController::suspendBackgroundPrimitiveExecution()
{
  VGABaseController::suspendBackgroundPrimitiveExecution();
  while (m_taskProcessingPrimitives)
    ;
}

// make sure view port height is divisible by m_linesCount, view port width is divisible by m_columnsQuantum
void VGAPalettedController::checkViewPortSize()
{
  m_viewPortHeight &= ~(m_linesCount - 1);
  m_viewPortWidth  &= ~(m_columnsQuantum - 1);
}


// ESP32 dual core, PSRAM larger than 2 MB: the cache works in low/high mode and the half of the PSRAM cached together
// with the video core is read much faster by the video interrupt. Measured on an ESP32-SBC-FabGL (640x480x16, WiFi
// connected): frame buffer in the low half max 200K cycles per interrupt call (late lines, flickering), in the high
// half 87K. Returns a block that fills the free space of the other half below the right one (to be freed after the
// frame buffer allocation), or nullptr.
static void * reservePSRAMBelowVideoHalf(size_t frameBufferSize, uint32_t caps)
{
  #if CONFIG_IDF_TARGET_ESP32 && !CONFIG_FREERTOS_UNICORE
  constexpr uintptr_t HALF = 2 * 1024 * 1024;
  uintptr_t const mid = SOC_EXTRAM_DATA_LOW + HALF;
  if (FABGLIB_VIDEO_CPUINTENSIVE_TASKS_CORE != 1 || heap_caps_get_total_size(MALLOC_CAP_SPIRAM) <= HALF)
    return nullptr;
  // where would the frame buffer go?
  auto probe = (uintptr_t) heap_caps_malloc(frameBufferSize, caps);
  if (probe == 0)
    return nullptr;
  heap_caps_free((void*) probe);
  if (probe >= mid)
    return nullptr;   // already in the high half
  // fill the low half from there: the next allocation goes above
  return heap_caps_malloc(mid - probe, caps);
  #else
  return nullptr;
  #endif
}


void VGAPalettedController::allocateViewPort()
{
  int const rowlen    = m_viewPortWidth / m_viewPortRatioDiv * m_viewPortRatioMul;
  int const requested = m_viewPortHeight;
  void * reserved = nullptr;
  if (m_frameBufferCaps & MALLOC_CAP_SPIRAM)
    reserved = reservePSRAMBelowVideoHalf(rowlen * requested * (isDoubleBuffered() ? 2 : 1), m_frameBufferCaps);
  VGABaseController::allocateViewPort(m_frameBufferCaps, rowlen);
  heap_caps_free(reserved);
  if (m_viewPortHeight == 0 && (m_frameBufferCaps & MALLOC_CAP_SPIRAM)) {
    // no PSRAM: internal RAM
    VGABaseController::freeViewPort();
    m_viewPortHeight = requested;
    VGABaseController::allocateViewPort(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL, rowlen);
  }
  m_frameBufferExternal = m_viewPortHeight > 0 && esp_ptr_external_ram((void*) m_viewPort[0]);

  for (int i = 0; i < m_linesCount; ++i)
    m_lines[i] = (uint8_t*) heap_caps_malloc(m_viewPortWidth, MALLOC_CAP_DMA);
}


void VGAPalettedController::freeViewPort()
{
  m_frameBufferExternal = false;
  VGABaseController::freeViewPort();

  for (int i = 0; i < tmax(m_defaultLinesCount, PSRAMLinesCount); ++i) {
    heap_caps_free((void*)m_lines[i]);
    m_lines[i] = nullptr;
  }
}


void VGAPalettedController::setResolution(VGATimings const& timings, int viewPortWidth, int viewPortHeight, bool doubleBuffered)
{
  // stops the video and its interrupt (they use m_linesCount and m_lines) before changing the line buffers count
  end();
  m_linesCount = (m_frameBufferCaps & MALLOC_CAP_SPIRAM) ? PSRAMLinesCount : m_defaultLinesCount;

  VGABaseController::setResolution(timings, viewPortWidth, viewPortHeight, doubleBuffered);

  s_viewPort        = m_viewPort;
  s_viewPortVisible = m_viewPortVisible;
  s_viewPortNext    = nullptr;

  // fill view port
  for (int i = 0; i < m_viewPortHeight; ++i) {
    memset((void*)(m_viewPort[i]), 0, m_viewPortWidth / m_viewPortRatioDiv * m_viewPortRatioMul);
    if (m_viewPortVisible != m_viewPort)
      memset((void*)(m_viewPortVisible[i]), 0, m_viewPortWidth / m_viewPortRatioDiv * m_viewPortRatioMul);
  }

  setupDefaultPalette();
  updateRGB2PaletteLUT();

  calculateAvailableCyclesForDrawings();

  // must be started before interrupt alloc
  startGPIOStream();

  // ESP_INTR_FLAG_LEVEL1: should be less than PS2Controller interrupt level, necessary when running on the same core
  // ESP_INTR_FLAG_IRAM: the video keeps running while the flash cache is disabled (flash writes). Not with the frame
  // buffer in PSRAM: an IRAM interrupt may be reading the PSRAM just when the other core disables the cache (crash
  // "Cache disabled but cached memory region accessed"); a normal interrupt is held off by IDF before the cache is
  // disabled. Meanwhile the DMA shows the last prepared lines again.
  if (m_isr_handle == nullptr) {
    CoreUsage::setBusiestCore(FABGLIB_VIDEO_CPUINTENSIVE_TASKS_CORE);
    int const flags = ESP_INTR_FLAG_LEVEL1 | (m_frameBufferExternal ? 0 : ESP_INTR_FLAG_IRAM);
    esp_intr_alloc_pinnedToCore(ETS_I2S1_INTR_SOURCE, flags, m_isrHandler, this, &m_isr_handle, FABGLIB_VIDEO_CPUINTENSIVE_TASKS_CORE);
    I2S1.int_clr.val     = 0xFFFFFFFF;
    I2S1.int_ena.out_eof = 1;
  }

  // primitives are drawn on the quiet core. With the frame buffer in PSRAM they are drawn on the video core instead:
  // writes into the PSRAM from the other core slowed down the reads of the video interrupt (late lines, flickering
  // while the UI was repainted); on the same core the interrupt simply preempts the drawing
  int const primitiveCore = m_frameBufferExternal ? FABGLIB_VIDEO_CPUINTENSIVE_TASKS_CORE : CoreUsage::quietCore();
  if (m_primitiveExecTask && xTaskGetCoreID(m_primitiveExecTask) != primitiveCore) {
    // frame buffer moved (setFrameBufferCaps() between two setResolution()): the drawing is suspended by end()
    vTaskDelete(m_primitiveExecTask);
    m_primitiveExecTask = nullptr;
  }
  if (m_primitiveExecTask == nullptr) {
    xTaskCreatePinnedToCore(primitiveExecTask, "" , FABGLIB_VGAPALETTEDCONTROLLER_PRIMTASK_STACK_SIZE, this, FABGLIB_VGAPALETTEDCONTROLLER_PRIMTASK_PRIORITY, &m_primitiveExecTask, primitiveCore);
  }

  resumeBackgroundPrimitiveExecution();
}


void VGAPalettedController::onSetupDMABuffer(lldesc_t volatile * buffer, bool isStartOfVertFrontPorch, int scan, bool isVisible, int visibleRow)
{
  if (isVisible) {
    buffer->buf = (uint8_t *) m_lines[visibleRow % m_linesCount];

    // generate interrupt every half m_linesCount
    if ((scan == 0 && (visibleRow % (m_linesCount / 2)) == 0)) {
      if (visibleRow == 0) {
        s_frameResetDesc = buffer;
        s_eofStride      = 0;
      } else if (visibleRow == m_linesCount / 2 && s_frameResetDesc)
        s_eofStride = buffer - s_frameResetDesc;
      buffer->eof = 1;
    }
  }
}


int VGAPalettedController::getPaletteSize()
{
  switch (nativePixelFormat()) {
    case NativePixelFormat::PALETTE2:
      return 2;
    case NativePixelFormat::PALETTE4:
      return 4;
    case NativePixelFormat::PALETTE8:
      return 8;
    case NativePixelFormat::PALETTE16:
      return 16;
    default:
      return 0;
  }
}


// rebuild m_packedRGB222_to_PaletteIndex
void VGAPalettedController::updateRGB2PaletteLUT()
{
  auto paletteSize = getPaletteSize();
  for (int r = 0; r < 4; ++r)
    for (int g = 0; g < 4; ++g)
      for (int b = 0; b < 4; ++b) {
        double H1, S1, V1;
        rgb222_to_hsv(r, g, b, &H1, &S1, &V1);
        int bestIdx = 0;
        int bestDst = 1000000000;
        for (int i = 0; i < paletteSize; ++i) {
          double H2, S2, V2;
          rgb222_to_hsv(m_palette[i].R, m_palette[i].G, m_palette[i].B, &H2, &S2, &V2);
          double AH = H1 - H2;
          double AS = S1 - S2;
          double AV = V1 - V2;
          int dst = AH * AH + AS * AS + AV * AV;
          if (dst <= bestDst) {  // "<=" to prioritize higher indexes
            bestIdx = i;
            bestDst = dst;
            if (bestDst == 0)
              break;
          }
        }
        m_packedRGB222_to_PaletteIndex[r | (g << 2) | (b << 4)] = bestIdx;
      }
}


// calculates number of CPU cycles usable to draw primitives
void VGAPalettedController::calculateAvailableCyclesForDrawings()
{
  int availtime_us;

  if (m_processPrimitivesOnBlank) {
    // allowed time to process primitives is limited to the vertical blank. Slow, but avoid flickering
    availtime_us = ceil(1000000.0 / m_timings.frequency * m_timings.scanCount * m_HLineSize * (m_linesCount / 2 + m_timings.VFrontPorch + m_timings.VSyncPulse + m_timings.VBackPorch + m_viewPortRow));
  } else {
    // allowed time is the half of an entire frame. Fast, but may flick
    availtime_us = ceil(1000000.0 / m_timings.frequency * m_timings.scanCount * m_HLineSize * (m_timings.VVisibleArea + m_timings.VFrontPorch + m_timings.VSyncPulse + m_timings.VBackPorch));
    availtime_us /= 2;
  }

  m_primitiveExecTimeoutCycles = getCPUFrequencyMHz() * availtime_us;  // at 240Mhz, there are 240 cycles every microsecond
}


// Drawing hides the sprites (the mouse pointer too) until the end of the batch: if the beam scans the pointer
// meanwhile, the pointer blinks. When the beam is about to reach the pointer, the pointer is shown again and the
// drawing waits until the beam has passed it (at most the pointer height plus POINTER_GUARD_LINES lines, and not
// beyond the drawing time).
static constexpr int POINTER_GUARD_LINES = 32;   // a primitive may take some lines to draw

void VGAPalettedController::guardMousePointer(Rect & updateRect, uint32_t startCycle)
{
  auto pointer = mouseCursor();
  if (!pointer->visible || !pointer->getFrame())
    return;
  int top    = pointer->y;
  int bottom = top + pointer->getFrame()->height;
  int line   = s_scanLine;
  if (line >= m_viewPortHeight || line + POINTER_GUARD_LINES < top || line > bottom)
    return;
  showSprites(updateRect);
  while (s_scanLine < m_viewPortHeight && s_scanLine <= bottom)
    if (backgroundPrimitiveTimeoutEnabled() && getCycleCount() - startCycle >= m_primitiveExecTimeoutCycles)
      break;
}


// we can use getCycleCount here because primitiveExecTask is pinned to a specific core (so cycle counter is the same)
// getCycleCount() requires 0.07us, while esp_timer_get_time() requires 0.78us
void VGAPalettedController::primitiveExecTask(void * arg)
{
  auto ctrl = (VGAPalettedController *) arg;

  while (true) {
    if (!ctrl->m_primitiveProcessingSuspended) {
      auto startCycle = ctrl->backgroundPrimitiveTimeoutEnabled() ? getCycleCount() : 0;
      Rect updateRect = Rect(SHRT_MAX, SHRT_MAX, SHRT_MIN, SHRT_MIN);
      ctrl->m_taskProcessingPrimitives = true;
      do {
        Primitive prim;
        if (ctrl->getPrimitive(&prim, 0) == false)
          break;
        ctrl->guardMousePointer(updateRect, startCycle);
        ctrl->execPrimitive(prim, updateRect, false);
        if (ctrl->m_primitiveProcessingSuspended)
          break;
      } while (!ctrl->backgroundPrimitiveTimeoutEnabled() || (getCycleCount() - startCycle < ctrl->m_primitiveExecTimeoutCycles));  // difference: safe on counter wrap
      ctrl->showSprites(updateRect);
      ctrl->m_taskProcessingPrimitives = false;
    }

    // wait for vertical sync
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
  }

}


void VGAPalettedController::swapBuffers()
{
  VGABaseController::swapBuffers();
  s_viewPort        = m_viewPort;
  s_viewPortVisible = m_viewPortVisible;
}


void VGAPalettedController::showFrame()
{
  if (!isDoubleBuffered())
    return;
  tswap(m_viewPort, m_viewPortVisible);
  s_viewPort     = m_viewPort;
  s_viewPortNext = m_viewPortVisible;     // the interrupt does the rest
}


bool VGAPalettedController::suspendDoubleBuffering(bool value)
{
  auto prevValue = VGABaseController::suspendDoubleBuffering(value);
  if (prevValue != value && isDoubleBuffered()) {
    s_viewPort        = m_viewPort;
    s_viewPortVisible = m_viewPortVisible;
  }
  return prevValue;
}



void VGAPalettedController::rotateRows(int y, int height, int dy)
{
  y = imax(y, 0);
  height = imin(height, m_viewPortHeight - y);
  if (height < 2 || dy % height == 0)
    return;
  int k = ((-dy % height) + height) % height;
  // three reversals. Not std::rotate(): the pointers may be in memory that accepts only 32 bit accesses
  auto reverse = [&] (int a, int b) {
    for (--b; a < b; ++a, --b)
      tswap(m_viewPort[y + a], m_viewPort[y + b]);
  };
  reverse(0, k);
  reverse(k, height);
  reverse(0, height);
}


} // end of namespace


#endif  // FABGL_HAS_VGA
