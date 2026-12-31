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


#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/stat.h>
#include <math.h>
#include <time.h>

#include "ff.h"
#include "diskio.h"
extern "C" {
  #include <dirent.h>
}
#include "esp_vfs_fat.h"
#include "esp_task_wdt.h"
#include "driver/sdspi_host.h"
#include "fabglconf.h"
#include "boards.h"
#if FABGL_HAS_SDMMC
  #include "driver/sdmmc_host.h"
#endif
#include "sdmmc_cmd.h"
#include "esp_spiffs.h"
#include "esp_ipc.h"
#include "esp_rom_gpio.h"
#include "esp_private/esp_clk.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_efuse.h"
#include "esp_private/periph_ctrl.h"
#include "soc/rtc.h"
#include "driver/rtc_io.h"

#include "fabutils.h"
#include "fabglconf.h"

#if FABGL_HAS_VGA
  #include "soc/dport_reg.h"
  #include "soc/dport_access.h"
  #include "hal/dac_ll.h"
#endif



#pragma GCC optimize ("O2")



namespace fabgl {



////////////////////////////////////////////////////////////////////////////////////////////
// Stream


size_t Stream::readBytes(uint8_t * buffer, size_t length)
{
  size_t count = 0;
  TimeOut timeout;
  while (count < length) {
    int c = read();
    if (c >= 0) {
      buffer[count++] = c;
      timeout = TimeOut();
    } else if (timeout.expired(m_timeOutMS))
      break;
    else
      vTaskDelay(1);
  }
  return count;
}



////////////////////////////////////////////////////////////////////////////////////////////
// TimeOut


TimeOut::TimeOut()
  : m_start(esp_timer_get_time())
{
}


bool TimeOut::expired(int valueMS)
{
  return valueMS > -1 && ((esp_timer_get_time() - m_start) / 1000) > valueMS;
}



////////////////////////////////////////////////////////////////////////////////////////////
// isqrt

// Integer square root by Halleck's method, with Legalize's speedup
int isqrt (int x)
{
  if (x < 1)
    return 0;
  int squaredbit = 0x40000000;
  int remainder = x;
  int root = 0;
  while (squaredbit > 0) {
    if (remainder >= (squaredbit | root)) {
      remainder -= (squaredbit | root);
      root >>= 1;
      root |= squaredbit;
    } else
      root >>= 1;
    squaredbit >>= 2;
  }
  return root;
}



////////////////////////////////////////////////////////////////////////////////////////////
// calcParity

bool calcParity(uint8_t v)
{
  v ^= v >> 4;
  v &= 0xf;
  return (0x6996 >> v) & 1;
}


////////////////////////////////////////////////////////////////////////////////////////////
// realloc32
// free32

// size must be a multiple of uint32_t (32 bit)
void * realloc32(void * ptr, size_t size)
{
  uint32_t * newBuffer = (uint32_t*) heap_caps_malloc(size, MALLOC_CAP_32BIT);
  if (ptr) {
    moveItems(newBuffer, (uint32_t*)ptr, size / sizeof(uint32_t));
    heap_caps_free(ptr);
  }
  return newBuffer;
}


void * realloc32(void * ptr, size_t oldSize, size_t size)
{
  uint32_t * newBuffer = (uint32_t*) heap_caps_malloc(size, MALLOC_CAP_32BIT);
  if (newBuffer == nullptr)
    return nullptr;   // the old buffer is still valid
  if (ptr) {
    moveItems(newBuffer, (uint32_t*)ptr, tmin(oldSize, size) / sizeof(uint32_t));
    heap_caps_free(ptr);
  }
  return newBuffer;
}


void free32(void * ptr)
{
  heap_caps_free(ptr);
}



////////////////////////////////////////////////////////////////////////////////////////////
// msToTicks

uint32_t msToTicks(int ms)
{
  return ms < 0 ? portMAX_DELAY : pdMS_TO_TICKS(ms);
}


////////////////////////////////////////////////////////////////////////////////////////////
// getChipPackage


ChipPackage getChipPackage()
{
#if !CONFIG_IDF_TARGET_ESP32
  return ChipPackage::Unknown;   // ESP32 packages only
#else
  switch (esp_efuse_get_pkg_ver()) {
    case 0:
      return ChipPackage::ESP32D0WDQ6;  // WROOOM-32
    case 1:
      return ChipPackage::ESP32D0WDQ5;  // WROVER-B
    case 2:
      return ChipPackage::ESP32D2WDQ5;
    case 5:
      return ChipPackage::ESP32PICOD4;  // TTGO-VGA32
    default:
      return ChipPackage::Unknown;
  }
#endif
}



////////////////////////////////////////////////////////////////////////////////////////////
// ADC1 helpers (oneshot driver)

static adc_oneshot_unit_handle_t s_ADC1Handle = nullptr;
static adc_bitwidth_t             s_ADC1BitWidth = ADC_BITWIDTH_DEFAULT;


bool ADC1_configure(gpio_num_t gpio, int bitWidth, int attenuation)
{
  adc_unit_t unit;
  adc_channel_t channel;
  if (adc_oneshot_io_to_channel(gpio, &unit, &channel) != ESP_OK || unit != ADC_UNIT_1)
    return false;
  if (s_ADC1Handle == nullptr) {
    adc_oneshot_unit_init_cfg_t unitCfg = { };
    unitCfg.unit_id = ADC_UNIT_1;
    if (adc_oneshot_new_unit(&unitCfg, &s_ADC1Handle) != ESP_OK)
      return false;
  }
  s_ADC1BitWidth = (adc_bitwidth_t) tclamp(bitWidth, 9, 12);
  adc_oneshot_chan_cfg_t chanCfg = { };
  chanCfg.atten    = (adc_atten_t) tclamp(attenuation, 0, 3);
  chanCfg.bitwidth = s_ADC1BitWidth;
  return adc_oneshot_config_channel(s_ADC1Handle, channel, &chanCfg) == ESP_OK;
}


int ADC1_read(gpio_num_t gpio)
{
  adc_unit_t unit;
  adc_channel_t channel;
  if (s_ADC1Handle == nullptr || adc_oneshot_io_to_channel(gpio, &unit, &channel) != ESP_OK || unit != ADC_UNIT_1)
    return -1;
  int value = 0;
  if (adc_oneshot_read(s_ADC1Handle, channel, &value) != ESP_OK)
    return -1;
  return value;
}


////////////////////////////////////////////////////////////////////////////////////////////
// configureGPIO
void configureGPIO(gpio_num_t gpio, gpio_mode_t mode)
{
  esp_rom_gpio_pad_select_gpio(gpio);
  gpio_set_direction(gpio, mode);
}


////////////////////////////////////////////////////////////////////////////////////////////
// getApbFrequency
uint32_t getApbFrequency()
{
  return esp_clk_apb_freq();
}


////////////////////////////////////////////////////////////////////////////////////////////
// getCPUFrequencyMHz
uint32_t getCPUFrequencyMHz()
{
  return esp_clk_cpu_freq() / 1000000;
}


////////////////////////////////////////////////////////////////////////////////////////////
// esp_intr_alloc_pinnedToCore


struct esp_intr_alloc_args {
  int             source;
  int             flags;
  intr_handler_t  handler;
  void *          arg;
  intr_handle_t * ret_handle;
  TaskHandle_t    waitingTask;
};


void esp_intr_alloc_pinnedToCore_call(void * arg)
{
  auto args = (esp_intr_alloc_args*) arg;
  esp_intr_alloc(args->source, args->flags, args->handler, args->arg, args->ret_handle);
}


void esp_intr_alloc_pinnedToCore(int source, int flags, intr_handler_t handler, void * arg, intr_handle_t * ret_handle, int core)
{
  esp_intr_alloc_args args = { source, flags, handler, arg, ret_handle, xTaskGetCurrentTaskHandle() };
  esp_ipc_call_blocking(core, esp_intr_alloc_pinnedToCore_call, &args);
}




////////////////////////////////////////////////////////////////////////////////////////////
// I2S peripheral clock/reset and APLL helpers

#if FABGL_HAS_VGA


void I2S_moduleEnable(int i2sNum)
{
  uint32_t clkEn = i2sNum == 0 ? DPORT_I2S0_CLK_EN : DPORT_I2S1_CLK_EN;
  uint32_t rst   = i2sNum == 0 ? DPORT_I2S0_RST    : DPORT_I2S1_RST;
  PERIPH_RCC_ATOMIC() {
    DPORT_SET_PERI_REG_MASK(DPORT_PERIP_CLK_EN_REG, clkEn);
    DPORT_SET_PERI_REG_MASK(DPORT_PERIP_RST_EN_REG, rst);
    DPORT_CLEAR_PERI_REG_MASK(DPORT_PERIP_RST_EN_REG, rst);
  }
}


void I2S_moduleDisable(int i2sNum)
{
  uint32_t clkEn = i2sNum == 0 ? DPORT_I2S0_CLK_EN : DPORT_I2S1_CLK_EN;
  uint32_t rst   = i2sNum == 0 ? DPORT_I2S0_RST    : DPORT_I2S1_RST;
  PERIPH_RCC_ATOMIC() {
    DPORT_CLEAR_PERI_REG_MASK(DPORT_PERIP_CLK_EN_REG, clkEn);
    DPORT_SET_PERI_REG_MASK(DPORT_PERIP_RST_EN_REG, rst);
  }
}


void APLL_enable(uint32_t sdm0, uint32_t sdm1, uint32_t sdm2, uint32_t o_div)
{
  rtc_clk_apll_enable(true);
  rtc_clk_apll_coeff_set(o_div, sdm0, sdm1, sdm2);
}


void APLL_disable()
{
  rtc_clk_apll_enable(false);
}


void DAC_enableDMA()
{
  dac_ll_pad_set_data_source(DAC_CHAN_0, DAC_DATA_SOURCE_DMA);
  dac_ll_pad_set_data_source(DAC_CHAN_1, DAC_DATA_SOURCE_DMA);
  dac_ll_dma_clk_inv(true);
}


void DAC_disableDMA()
{
  dac_ll_pad_set_data_source(DAC_CHAN_0, DAC_DATA_SOURCE_DIRECT);
  dac_ll_pad_set_data_source(DAC_CHAN_1, DAC_DATA_SOURCE_DIRECT);
  dac_ll_dma_clk_inv(false);
}


void DAC_outputEnable(gpio_num_t gpio)
{
  auto chan = (gpio == GPIO_NUM_25 ? DAC_CHAN_0 : DAC_CHAN_1);
  rtc_gpio_init(gpio);
  rtc_gpio_set_direction(gpio, RTC_GPIO_MODE_DISABLED);
  rtc_gpio_pullup_dis(gpio);
  rtc_gpio_pulldown_dis(gpio);
  dac_ll_pad_power_on(chan);
  dac_ll_sync_by_adc(false);
}


void DAC_outputDisable(gpio_num_t gpio)
{
  auto chan = (gpio == GPIO_NUM_25 ? DAC_CHAN_0 : DAC_CHAN_1);
  dac_ll_pad_power_down(chan);
  rtc_gpio_deinit(gpio);
}

#endif  // FABGL_HAS_VGA



////////////////////////////////////////////////////////////////////////////////////////////
// converts '\' or '/' to newSep

void replacePathSep(char * path, char newSep)
{
  for (; *path; ++path)
    if (*path == '\\' || *path == '/')
      *path = newSep;
}



////////////////////////////////////////////////////////////////////////////////////////////
// Sutherland-Cohen line clipping algorithm

static int clipLine_code(int x, int y, Rect const & clipRect)
{
  int code = 0;
  if (x < clipRect.X1)
    code = 1;
  else if (x > clipRect.X2)
    code = 2;
  if (y < clipRect.Y1)
    code |= 4;
  else if (y > clipRect.Y2)
    code |= 8;
  return code;
}

// false = line is out of clipping rect
// true = line intersects or is inside the clipping rect (x1, y1, x2, y2 are changed if checkOnly=false)
bool clipLine(int & x1, int & y1, int & x2, int & y2, Rect const & clipRect, bool checkOnly)
{
  int newX1 = x1;
  int newY1 = y1;
  int newX2 = x2;
  int newY2 = y2;
  int topLeftCode     = clipLine_code(newX1, newY1, clipRect);
  int bottomRightCode = clipLine_code(newX2, newY2, clipRect);
  while (true) {
    if ((topLeftCode == 0) && (bottomRightCode == 0)) {
      if (!checkOnly) {
        x1 = newX1;
        y1 = newY1;
        x2 = newX2;
        y2 = newY2;
      }
      return true;
    } else if (topLeftCode & bottomRightCode) {
      break;
    } else {
      int x = 0, y = 0;
      int ncode = topLeftCode != 0 ? topLeftCode : bottomRightCode;
      if (ncode & 8) {
        x = newX1 + (newX2 - newX1) * (clipRect.Y2 - newY1) / (newY2 - newY1);
        y = clipRect.Y2;
      } else if (ncode & 4) {
        x = newX1 + (newX2 - newX1) * (clipRect.Y1 - newY1) / (newY2 - newY1);
        y = clipRect.Y1;
      } else if (ncode & 2) {
        y = newY1 + (newY2 - newY1) * (clipRect.X2 - newX1) / (newX2 - newX1);
        x = clipRect.X2;
      } else if (ncode & 1) {
        y = newY1 + (newY2 - newY1) * (clipRect.X1 - newX1) / (newX2 - newX1);
        x = clipRect.X1;
      }
      if (ncode == topLeftCode) {
        newX1 = x;
        newY1 = y;
        topLeftCode = clipLine_code(newX1, newY1, clipRect);
      } else {
        newX2 = x;
        newY2 = y;
        bottomRightCode = clipLine_code(newX2, newY2, clipRect);
      }
    }
  }
  return false;
}


////////////////////////////////////////////////////////////////////////////////////////////
// removeRectangle
// remove "rectToRemove" from "mainRect", pushing remaining rectangles to "rects" stack

void removeRectangle(Stack<Rect> & rects, Rect const & mainRect, Rect const & rectToRemove)
{
  if (!mainRect.intersects(rectToRemove) || rectToRemove.contains(mainRect))
    return;

  // top rectangle
  if (mainRect.Y1 < rectToRemove.Y1)
    rects.push(Rect(mainRect.X1, mainRect.Y1, mainRect.X2, rectToRemove.Y1 - 1));

  // bottom rectangle
  if (mainRect.Y2 > rectToRemove.Y2)
    rects.push(Rect(mainRect.X1, rectToRemove.Y2 + 1, mainRect.X2, mainRect.Y2));

  // left rectangle
  if (mainRect.X1 < rectToRemove.X1)
    rects.push(Rect(mainRect.X1, tmax(rectToRemove.Y1, mainRect.Y1), rectToRemove.X1 - 1, tmin(rectToRemove.Y2, mainRect.Y2)));

  // right rectangle
  if (mainRect.X2 > rectToRemove.X2)
    rects.push(Rect(rectToRemove.X2 + 1, tmax(rectToRemove.Y1, mainRect.Y1), mainRect.X2, tmin(rectToRemove.Y2, mainRect.Y2)));
}


////////////////////////////////////////////////////////////////////////////////////////////
// Rect

Rect IRAM_ATTR Rect::merge(Rect const & rect) const
{
  return Rect(imin(rect.X1, X1), imin(rect.Y1, Y1), imax(rect.X2, X2), imax(rect.Y2, Y2));
}


Rect IRAM_ATTR Rect::intersection(Rect const & rect) const
{
  return Rect(tmax(X1, rect.X1), tmax(Y1, rect.Y1), tmin(X2, rect.X2), tmin(Y2, rect.Y2));
}


///////////////////////////////////////////////////////////////////////////////////
// rgb222_to_hsv
// R, G, B in the 0..3 range
void rgb222_to_hsv(int R, int G, int B, double * h, double * s, double * v)
{
  double r = R / 3.0;
  double g = G / 3.0;
  double b = B / 3.0;
  double cmax = tmax<double>(tmax<double>(r, g), b);
  double cmin = tmin<double>(tmin<double>(r, g), b);
  double diff = cmax - cmin;
  if (cmax == cmin)
    *h = 0;
  else if (cmax == r)
    *h = fmod((60.0 * ((g - b) / diff) + 360.0), 360.0);
  else if (cmax == g)
    *h = fmod((60.0 * ((b - r) / diff) + 120.0), 360.0);
  else if (cmax == b)
    *h = fmod((60.0 * ((r - g) / diff) + 240.0), 360.0);
  *s = cmax == 0 ? 0 : (diff / cmax) * 100.0;
  *v = cmax * 100.0;
}



///////////////////////////////////////////////////////////////////////////////////
// StringList


StringList::StringList()
  : m_items(nullptr),
    m_selMap(nullptr),
    m_ownStrings(false),
    m_count(0),
    m_allocated(0)
{
}


StringList::~StringList()
{
  clear();
}


void StringList::clear()
{
  if (m_ownStrings) {
    for (int i = 0; i < m_count; ++i)
      free((void*) m_items[i]);
  }
  free32(m_items);
  free32(m_selMap);
  m_items  = nullptr;
  m_selMap = nullptr;
  m_count  = m_allocated = 0;
}


void StringList::copyFrom(StringList const & src)
{
  clear();
  m_count = src.m_count;
  checkAllocatedSpace(m_count);
  for (int i = 0; i < m_count; ++i) {
    m_items[i] = nullptr;
    set(i, src.m_items[i]);
  }
  deselectAll();
}


void StringList::copySelectionMapFrom(StringList const & src)
{
  int maskLen = (31 + imin(m_allocated, src.m_allocated)) / 32;
  for (int i = 0; i < maskLen; ++i)
    m_selMap[i] = src.m_selMap[i];
}


void StringList::checkAllocatedSpace(int requiredItems)
{
  if (m_allocated < requiredItems) {
    int const oldAllocated = m_allocated;
    if (m_allocated == 0) {
      // first time allocates exact space
      m_allocated = requiredItems;
    } else {
      // next times allocate double
      while (m_allocated < requiredItems)
        m_allocated *= 2;
    }
    // copy only the old content (realloc32(ptr, size) read "size" bytes past the old buffer)
    m_items  = (char const**) realloc32(m_items, oldAllocated * sizeof(char const *), m_allocated * sizeof(char const *));
    m_selMap = (uint32_t*) realloc32(m_selMap, (31 + oldAllocated) / 32 * sizeof(uint32_t), (31 + m_allocated) / 32 * sizeof(uint32_t));
  }
}


void StringList::insert(int index, char const * str)
{
  ++m_count;
  checkAllocatedSpace(m_count);
  moveItems(m_items + index + 1, m_items + index, m_count - index - 1);
  m_items[index] = nullptr;
  set(index, str);
  deselectAll();
}


int StringList::append(char const * str)
{
  insert(m_count, str);
  return m_count - 1;
}


int StringList::appendFmt(const char *format, ...)
{
  takeStrings();
  va_list ap;
  va_start(ap, format);
  int size = vsnprintf(nullptr, 0, format, ap) + 1;
  if (size > 0) {
    va_end(ap);
    va_start(ap, format);
    char buf[size + 1];
    vsnprintf(buf, size, format, ap);
    insert(m_count, buf);
  }
  va_end(ap);
  return m_count - 1;
}


void StringList::append(char const * strlist[], int count)
{
  for (int i = 0; i < count; ++i)
    insert(m_count, strlist[i]);
}


// separator cannot be "0"
void StringList::appendSepList(char const * strlist, char separator)
{
  if (strlist) {
    takeStrings();
    char const * start = strlist;
    while (*start) {
      auto end = strchr(start, separator);
      if (!end)
        end = strchr(start, 0);
      auto len = end - start;
      char str[len + 1];
      memcpy(str, start, len);
      str[len] = 0;
      insert(m_count, str);
      start += len + (*end == 0 ? 0 : 1);
    }
  }
}


void StringList::set(int index, char const * str)
{
  if (m_ownStrings) {
    free((void*)m_items[index]);
    m_items[index] = (char const*) malloc(strlen(str) + 1);
    strcpy((char*)m_items[index], str);
  } else {
    m_items[index] = str;
  }
}


void StringList::remove(int index)
{
  if (m_ownStrings)
    free((void*)m_items[index]);
  moveItems(m_items + index, m_items + index + 1, m_count - index - 1);
  --m_count;
  deselectAll();
}


void StringList::takeStrings()
{
  if (!m_ownStrings) {
    m_ownStrings = true;
    // take existing strings
    for (int i = 0; i < m_count; ++i) {
      char const * str = m_items[i];
      m_items[i] = nullptr;
      set(i, str);
    }
  }
}


void StringList::deselectAll()
{
  for (int i = 0; i < (31 + m_count) / 32; ++i)
    m_selMap[i] = 0;
}


bool StringList::selected(int index)
{
  return m_selMap[index / 32] & (1 << (index % 32));
}


// -1 = no items selected
int StringList::getFirstSelected()
{
  for (int i = 0; i < m_count; ++i)
    if (selected(i))
      return i;
  return -1;
}


void StringList::select(int index, bool value)
{
  if (value)
    m_selMap[index / 32] |= 1 << (index % 32);
  else
    m_selMap[index / 32] &= ~(1 << (index % 32));
}



// StringList
///////////////////////////////////////////////////////////////////////////////////



///////////////////////////////////////////////////////////////////////////////////
// FileBrowser


char const *   FileBrowser::s_SPIFFSMountPath;
bool           FileBrowser::s_SPIFFSMounted = false;
size_t         FileBrowser::s_SPIFFSMaxFiles;

char const *   FileBrowser::s_SDCardMountPath;
bool           FileBrowser::s_SDCardMounted = false;
size_t         FileBrowser::s_SDCardMaxFiles;
int            FileBrowser::s_SDCardAllocationUnitSize;
int8_t         FileBrowser::s_SDCardMISO;
int8_t         FileBrowser::s_SDCardMOSI;
int8_t         FileBrowser::s_SDCardCLK;
int8_t         FileBrowser::s_SDCardCS;
sdmmc_card_t * FileBrowser::s_SDCard = nullptr;

// true when the SPI bus of the SD card has been initialized by mountSDCard() (and must be freed when unmounting)
static bool s_SDCardSPIBusOwned = false;

// slow down SD card. Using ESP32 core 2.0.0 may crash SD subsystem, having VGA output and WiFi enabled
// @TODO: check again next versions
int            FileBrowser::s_SDCardMaxFreqKHz = 19000;
FileBrowser::SDMMCPins FileBrowser::s_SDMMCPins = { };
bool                   FileBrowser::s_SDMMCPinsSet = false;



FileBrowser::FileBrowser()
  : m_dir(nullptr),
    m_count(0),
    m_items(nullptr),
    m_sorted(true),
    m_includeHiddenFiles(false),
    m_fileFilter(nullptr),
    m_namesStorage(nullptr)
{
}


bool FileBrowser::hasExtension(char const * filename, char const * extensions)
{
  if (extensions == nullptr || extensions[0] == 0)
    return true;
  auto slash = strrchr(filename, '/');
  auto dot   = strrchr(slash ? slash + 1 : filename, '.');
  if (dot == nullptr)
    return false;
  ++dot;
  int extLen = strlen(dot);
  for (auto p = extensions; *p; ) {
    auto end = strchr(p, ';');
    int len = end ? end - p : strlen(p);
    if (len == extLen && strncasecmp(p, dot, len) == 0)
      return true;
    if (!end)
      break;
    p = end + 1;
  }
  return false;
}


FileBrowser::FileBrowser(char const * path)
  : FileBrowser()
{
  setDirectory(path);
}


FileBrowser::~FileBrowser()
{
  clear();

  free(m_dir);
  m_dir = nullptr;
}


void FileBrowser::clear()
{
  free(m_items);
  m_items = nullptr;

  free(m_namesStorage);
  m_namesStorage = nullptr;

  m_count = 0;
}


// set absolute directory (full path must be specified)
bool FileBrowser::setDirectory(const char * path)
{
  if (m_dir == nullptr || strcmp(path, m_dir) != 0) {
    free(m_dir);
    m_dir = strdup(path);
  }
  return reload();
}


// set relative directory:
//   ".." : go to the parent directory
//   "dirname": go inside the specified sub directory
void FileBrowser::changeDirectory(const char * subdir)
{
  if (!m_dir || strlen(subdir) == 0)
    return;
  if (strcmp(subdir, "..") == 0) {
    // go to parent directory
    auto lastSlash = strrchr(m_dir, '/');
    if (lastSlash) {
      if (lastSlash != m_dir)
        lastSlash[0] = 0;
      else
        lastSlash[1] = 0;
      reload();
    }
  } else {
    // go to sub directory
    auto oldLen = strcmp(m_dir, "/") == 0 ? 0 : strlen(m_dir);
    char * newDir = (char*) malloc(oldLen + 1 + strlen(subdir) + 1);  // m_dir + '/' + subdir + 0
    strcpy(newDir, m_dir);
    newDir[oldLen] = '/';
    strcpy(newDir + oldLen + 1, subdir);
    free(m_dir);
    m_dir = newDir;
    reload();
  }
}


int FileBrowser::countDirEntries(int * namesLength)
{
  int c = 0;
  *namesLength = 0;
  if (strcmp(m_dir, "/") == 0) {

    // root dir
    if (s_SPIFFSMounted)
      ++c;
    if (s_SDCardMounted)
      ++c;

  } else {

    if (m_dir) {
      auto dirp = opendir(m_dir);
      while (dirp) {
        auto dp = readdir(dirp);
        if (dp == NULL)
          break;
        if (strcmp(".", dp->d_name) && strcmp("..", dp->d_name) && dp->d_type != DT_UNKNOWN) {
          *namesLength += strlen(dp->d_name) + 1;
          ++c;
        }
      }
      if (dirp)
        closedir(dirp);
    }

  }

  return c;
}


bool FileBrowser::exists(char const * name, bool caseSensitive)
{
  if (caseSensitive) {
    for (int i = 0; i < m_count; ++i)
      if (strcmp(name, m_items[i].name) == 0)
        return true;
  } else {
    for (int i = 0; i < m_count; ++i)
      if (strcasecmp(name, m_items[i].name) == 0)
        return true;
  }
  return false;
}


bool FileBrowser::filePathExists(char const * filepath)
{
  auto f = openFile(filepath, "rb");
  if (f)
    fclose(f);
  return f != nullptr;
}


size_t FileBrowser::fileSize(char const * name)
{
  size_t size = 0;
  char fullpath[strlen(m_dir) + 1 + strlen(name) + 1];
  sprintf(fullpath, "%s/%s", m_dir, name);
  auto fr = fopen(fullpath, "rb");
  if (fr) {
    fseek(fr, 0, SEEK_END);
    size = ftell(fr);
    fclose(fr);
  }
  return size;
}


bool FileBrowser::fileCreationDate(char const * name, int * year, int * month, int * day, int * hour, int * minutes, int * seconds)
{
  char fullpath[strlen(m_dir) + 1 + strlen(name) + 1];
  sprintf(fullpath, "%s/%s", m_dir, name);
  struct stat s;
  if (stat(fullpath, &s))
    return false;
  auto tm  = *localtime((time_t*)&s.st_ctime);  // I know, this is not create date, but status change. Anyway I cannot find "st_birthtimespec"
  *year    = 1900 + tm.tm_year;
  *month   = 1 + tm.tm_mon;
  *day     = tm.tm_mday;
  *hour    = tm.tm_hour;
  *minutes = tm.tm_min;
  *seconds = imin(tm.tm_sec, 59); // [0, 61] (until C99), [0, 60] (since C99)
  return true;
}


bool FileBrowser::fileUpdateDate(char const * name, int * year, int * month, int * day, int * hour, int * minutes, int * seconds)
{
  char fullpath[strlen(m_dir) + 1 + strlen(name) + 1];
  sprintf(fullpath, "%s/%s", m_dir, name);
  struct stat s;
  if (stat(fullpath, &s))
    return false;
  auto tm  = *localtime((time_t*)&s.st_mtime);
  *year    = 1900 + tm.tm_year;
  *month   = 1 + tm.tm_mon;
  *day     = tm.tm_mday;
  *hour    = tm.tm_hour;
  *minutes = tm.tm_min;
  *seconds = imin(tm.tm_sec, 59); // [0, 61] (until C99), [0, 60] (since C99)
  return true;
}


bool FileBrowser::fileAccessDate(char const * name, int * year, int * month, int * day, int * hour, int * minutes, int * seconds)
{
  char fullpath[strlen(m_dir) + 1 + strlen(name) + 1];
  sprintf(fullpath, "%s/%s", m_dir, name);
  struct stat s;
  if (stat(fullpath, &s))
    return false;
  auto tm  = *localtime((time_t*)&s.st_atime);
  *year    = 1900 + tm.tm_year;
  *month   = 1 + tm.tm_mon;
  *day     = tm.tm_mday;
  *hour    = tm.tm_hour;
  *minutes = tm.tm_min;
  *seconds = imin(tm.tm_sec, 59); // [0, 61] (until C99), [0, 60] (since C99)
  return true;
}



int DirComp(const void * i1, const void * i2)
{
  DirItem * d1 = (DirItem*)i1;
  DirItem * d2 = (DirItem*)i2;
  if (d1->isDir != d2->isDir) // directories first
    return d1->isDir ? -1 : +1;
  else
    return strcmp(d1->name, d2->name);
}


bool FileBrowser::reload()
{
  bool retval = true;

  clear();
  int namesAlloc;
  int c = countDirEntries(&namesAlloc);
  m_items = (DirItem*) malloc(sizeof(DirItem) * (c + 1));
  m_namesStorage = (char*) malloc(namesAlloc);
  char * sname = m_namesStorage;

  if (strcmp(m_dir, "/") == 0) {

    // root dir
    if (s_SPIFFSMounted) {
      m_items[m_count].name  = s_SPIFFSMountPath + 1; // +1 to bypass "/"
      m_items[m_count].isDir = true;
      ++m_count;
    }
    if (s_SDCardMounted) {
      m_items[m_count].name  = s_SDCardMountPath + 1; // +1 to bypass "/"
      m_items[m_count].isDir = true;
      ++m_count;
    }

  } else {

    // first item is always ".."
    m_items[0].name  = "..";
    m_items[0].isDir = true;
    ++m_count;

    int hiddenFilesCount = 0;
    auto dirp = opendir(m_dir);
    while (dirp) {
      auto dp = readdir(dirp);
      if (dp == NULL)
        break;
      if (strcmp(".", dp->d_name) && strcmp("..", dp->d_name) && dp->d_type != DT_UNKNOWN) {
        DirItem * di = m_items + m_count;
        // check if this is a simulated directory (like in SPIFFS)
        auto slashPos = strchr(dp->d_name, '/');
        if (slashPos) {
          // yes, this is a simulated dir. Trunc and avoid to insert it twice
          auto len = slashPos - dp->d_name;
          strncpy(sname, dp->d_name, len);
          sname[len] = 0;
          if (!exists(sname)) {
            di->name  = sname;
            di->isDir = true;
            sname += len + 1;
            ++m_count;
          }
        } else {
          bool isHidden = dp->d_name[0] == '.';
          bool filtered = dp->d_type != DT_DIR && !hasExtension(dp->d_name, m_fileFilter);
          if ((!isHidden || m_includeHiddenFiles) && !filtered) {
            strcpy(sname, dp->d_name);
            di->name  = sname;
            di->isDir = (dp->d_type == DT_DIR);
            sname += strlen(sname) + 1;
            ++m_count;
          }
          if (isHidden)
            ++hiddenFilesCount;
        }
      }
    }
    if (dirp)
      closedir(dirp);
    else
      retval = false;

    // for SPIFFS "opendir" returns always true, even for not existing dirs. An hidden file means there is the SPIFFS directory placeholder
    if (m_count == 1 && hiddenFilesCount == 0 && getDriveType(m_dir) == DriveType::SPIFFS)
      retval = false; // no hidden files, so the directory doesn't exist

  }

  if (m_sorted)
    qsort(m_items, m_count, sizeof(DirItem), DirComp);

  return retval;
}


// note: for SPIFFS this creates an empty ".dirname" file. The SPIFFS path is detected when path starts with "/spiffs" or s_SPIFFSMountPath
// "dirname" is not a path, just a directory name created inside "m_dir"
void FileBrowser::makeDirectory(char const * dirname)
{
  auto dirnameLen = strlen(dirname);
  if (dirnameLen > 0) {
    if (getCurrentDriveType() == DriveType::SPIFFS) {
      // simulated directory, puts an hidden placeholder
      char fullpath[strlen(m_dir) + 3 + 2 * dirnameLen + 1];
      auto name = dirname;
      while (*name) {
        auto next = name + 1;
        while (*next && *next != '\\' && *next != '/')
          ++next;
        strcpy(fullpath, m_dir);
        if (dirname != name) {
          strcat(fullpath, "/");
          strncat(fullpath, dirname, name - dirname - 1);
        }
        strcat(fullpath, "/");
        strncat(fullpath, name, next - name);
        strcat(fullpath, "/.");
        strncat(fullpath, name, next - name);
        replacePathSep(fullpath, '/');
        FILE * f = fopen(fullpath, "wb");
        fclose(f);
        if (*next == 0)
          break;
        name = next + 1;
      }

    } else {
      char fullpath[strlen(m_dir) + 1 + dirnameLen + 1];
      sprintf(fullpath, "%s/%s", m_dir, dirname);
      replacePathSep(fullpath, '/');
      mkdir(fullpath, ACCESSPERMS);
    }
  }
}


// removes a file or a directory (and all files inside it)
// The SPIFFS path is detected when path starts with "/spiffs" or s_SPIFFSMountPath
// "name" is not a path, just a file or directory name inside "m_dir"
void FileBrowser::remove(char const * name)
{
  char fullpath[strlen(m_dir) + 1 + strlen(name) + 1];
  sprintf(fullpath, "%s/%s", m_dir, name);
  int r = unlink(fullpath);

  if (r != 0) {
    // failed, try to remove directory
    r = rmdir(fullpath);
  }

  if (r != 0) {
    // failed, try simulated directory in SPIFFS
    if (getCurrentDriveType() == DriveType::SPIFFS) {
      // simulated directory
      // maybe this is a directory, remove ".dir" file
      char hidpath[strlen(m_dir) + 3 + 2 * strlen(name) + 1];
      sprintf(hidpath, "%s/%s/.%s", m_dir, name, name);
      unlink(hidpath);
      // maybe the directory contains files, remove all
      auto dirp = opendir(fullpath);
      while (dirp) {
        auto dp = readdir(dirp);
        if (dp == NULL)
          break;
        if (strcmp(".", dp->d_name) && strcmp("..", dp->d_name) && dp->d_type != DT_UNKNOWN) {
          char sfullpath[strlen(fullpath) + 1 + strlen(dp->d_name) + 1];
          sprintf(sfullpath, "%s/%s", fullpath, dp->d_name);
          unlink(sfullpath);
        }
      }
      closedir(dirp);
    }
  }
}


// works only for files
void FileBrowser::rename(char const * oldName, char const * newName)
{
  char oldfullpath[strlen(m_dir) + 1 + strlen(oldName) + 1];
  sprintf(oldfullpath, "%s/%s", m_dir, oldName);

  char newfullpath[strlen(m_dir) + 1 + strlen(newName) + 1];
  sprintf(newfullpath, "%s/%s", m_dir, newName);

  ::rename(oldfullpath, newfullpath);
}


// return a full path
char * FileBrowser::createTempFilename()
{
  constexpr int FLEN = 6;
  auto ret = (char*) malloc(strlen(m_dir) + 1 + FLEN + 4 + 1);
  while (true) {
    char name[FLEN + 1] = { 0 };
    for (int i = 0; i < FLEN; ++i)
      name[i] = 65 + (rand() % 26);
    sprintf(ret, "%s/%s.TMP", m_dir, name);
    if (!exists(name, false))
      return ret;
  }
}


bool FileBrowser::truncate(char const * name, size_t size)
{
  constexpr size_t BUFLEN = 512;

  char fullpath[strlen(m_dir) + 1 + strlen(name) + 1];
  sprintf(fullpath, "%s/%s", m_dir, name);

  // native truncate: in place, no copy (FAT shrinks and extends with zeros, SPIFFS shrinks)
  if (::truncate(fullpath, size) == 0)
    return true;

  // fallback: copy the first "size" bytes into a new file
  bool retval = false;

  void * buf = malloc(BUFLEN);
  char * tempFilename = buf ? createTempFilename() : nullptr;
  if (tempFilename && ::rename(fullpath, tempFilename) == 0) {
    auto fr = fopen(tempFilename, "rb");
    if (fr) {
      auto fw = fopen(fullpath, "wb");
      if (fw) {

        while (size > 0) {
          auto l = fread(buf, 1, tmin(size, BUFLEN), fr);
          if (l == 0)
            break;
          if (fwrite(buf, 1, l, fw) != l)
            break;
          size -= l;
        }

        // just in case truncate is used to expand the file
        if (size > 0) {
          memset(buf, 0, BUFLEN);
          while (size > 0) {
            auto l = tmin(size, BUFLEN);
            if (fwrite(buf, 1, l, fw) != l)
              break;
            size -= l;
          }
        }

        retval = (size == 0);
        if (fclose(fw) != 0)
          retval = false;
      }
      fclose(fr);
    }
    if (retval) {
      unlink(tempFilename);
    } else {
      // failed: put the original file back
      unlink(fullpath);
      ::rename(tempFilename, fullpath);
    }
  }
  free(tempFilename);
  free(buf);
  return retval;
}


// concatenates current directory and specified name and store result into fullpath
// Specifying outPath=nullptr returns required length
int FileBrowser::getFullPath(char const * name, char * outPath, int maxlen)
{
  return (outPath ? snprintf(outPath, maxlen, "%s/%s", m_dir, name) : snprintf(nullptr, 0, "%s/%s", m_dir, name)) + 1;
}


FILE * FileBrowser::openFile(char const * filename, char const * mode)
{
  char fullpath[strlen(m_dir) + 1 + strlen(filename) + 1];
  strcpy(fullpath, m_dir);
  strcat(fullpath, "/");
  strcat(fullpath, filename);

  replacePathSep(fullpath, '/');

  return fopen(fullpath, mode);
}


DriveType FileBrowser::getCurrentDriveType()
{
  return getDriveType(m_dir);
}


DriveType FileBrowser::getDriveType(char const * path)
{
  if (strncmp(path, "/spiffs", 7) == 0 || (s_SPIFFSMounted && strncmp(path, s_SPIFFSMountPath, strlen(s_SPIFFSMountPath)) == 0)) {
    return DriveType::SPIFFS;
  } else if (s_SDCardMounted && strncmp(path, s_SDCardMountPath, strlen(s_SDCardMountPath)) == 0) {
    return DriveType::SDCard;
  } else {
    return DriveType::None;
  }
}



// Reconfigures the task watchdog with the specified timeout (0 = timeout specified in sdkconfig).
// The idle tasks mask is always the one specified in sdkconfig: changing it would unsubscribe and subscribe again
// the idle tasks, racing with their idle hooks ("esp_task_wdt_reset: task not found").
static void configTaskWDT(int timeout_ms)
{
#if CONFIG_ESP_TASK_WDT_INIT
  esp_task_wdt_config_t wdtConfig = { };
  wdtConfig.timeout_ms     = timeout_ms ? timeout_ms : CONFIG_ESP_TASK_WDT_TIMEOUT_S * 1000;
  wdtConfig.idle_core_mask = 0;
  #if CONFIG_ESP_TASK_WDT_CHECK_IDLE_TASK_CPU0
  wdtConfig.idle_core_mask |= 1 << 0;
  #endif
  #if CONFIG_ESP_TASK_WDT_CHECK_IDLE_TASK_CPU1
  wdtConfig.idle_core_mask |= 1 << 1;
  #endif
  #if CONFIG_ESP_TASK_WDT_PANIC
  wdtConfig.trigger_panic  = (timeout_ms == 0);
  #endif
  esp_task_wdt_reconfigure(&wdtConfig);
#endif
}


bool FileBrowser::format(DriveType driveType, int drive)
{
  bool r = false;

  // formatting may take a long time: relax the task watchdog
  configTaskWDT(120000);

  if (driveType == DriveType::SDCard && s_SDCardMounted) {

    // create a single FAT partition and make filesystem
    r = (esp_vfs_fat_sdcard_format(s_SDCardMountPath, s_SDCard) == ESP_OK);

    remountSDCard();

  } else if (driveType == DriveType::SPIFFS && s_SPIFFSMounted) {

    r = (esp_spiffs_format(nullptr) == ESP_OK);

    remountSPIFFS();

  }

  configTaskWDT(0);

  return r;
}




bool FileBrowser::mountSDCard(bool formatOnFail, char const * mountPath, size_t maxFiles, int allocationUnitSize, int MISO, int MOSI, int CLK, int CS)
{
  // already mounted: unmount first
  unmountSDCard();

  switch (getChipPackage()) {
    case ChipPackage::ESP32PICOD4:
      MISO = 2;
      MOSI = 12;
      break;
    case ChipPackage::ESP32D0WDQ5:
      MISO = 35;
      MOSI = 12;
      break;
    default:
      break;
  }

  #if FABGL_HAS_SDMMC
  // default of the board: FNK0115 SD card on SPI (pins of the board), others SDMMC (FNK0104 pins)
  if (!s_SDMMCPinsSet) {
    bool FNK0115 = Board::model() == BoardModel::FreenoveFNK0115;
    s_SDMMCPins = FNK0115 ? SDMMCPins::none() : SDMMCPins::FreenoveFNK0104();
    if (FNK0115) {
      MISO = 13;
      MOSI = 11;
      CLK  = 12;
      CS   = 10;
    }
  }
  #endif

  s_SDCardMountPath          = mountPath;
  s_SDCardMaxFiles           = maxFiles;
  s_SDCardAllocationUnitSize = allocationUnitSize;
  s_SDCardMISO               = MISO;
  s_SDCardMOSI               = MOSI;
  s_SDCardCLK                = CLK;
  s_SDCardCS                 = CS;

  #if FABGL_HAS_SDMMC
  if (s_SDMMCPins.width > 0) {
    sdmmc_host_t host = SDMMC_HOST_DEFAULT();
    host.max_freq_khz = SDMMC_FREQ_HIGHSPEED;   // 40 MHz
    sdmmc_slot_config_t slot = SDMMC_SLOT_CONFIG_DEFAULT();
    slot.width = s_SDMMCPins.width;
    slot.clk   = int2gpio(s_SDMMCPins.CLK);
    slot.cmd   = int2gpio(s_SDMMCPins.CMD);
    slot.d0    = int2gpio(s_SDMMCPins.D0);
    if (s_SDMMCPins.width == 4) {
      slot.d1  = int2gpio(s_SDMMCPins.D1);
      slot.d2  = int2gpio(s_SDMMCPins.D2);
      slot.d3  = int2gpio(s_SDMMCPins.D3);
    }
    slot.flags |= SDMMC_SLOT_FLAG_INTERNAL_PULLUP;   // the boards usually have external pull-ups too

    esp_vfs_fat_sdmmc_mount_config_t mount_config = { };
    mount_config.format_if_mount_failed = formatOnFail;
    mount_config.max_files              = maxFiles;
    mount_config.allocation_unit_size   = allocationUnitSize;

    s_SDCardMounted = (esp_vfs_fat_sdmmc_mount(mountPath, &host, &slot, &mount_config, &s_SDCard) == ESP_OK);
    if (!s_SDCardMounted) {
      // some cards don't work at 40 MHz on long traces: retry at 20 MHz
      host.max_freq_khz = SDMMC_FREQ_DEFAULT;
      s_SDCardMounted = (esp_vfs_fat_sdmmc_mount(mountPath, &host, &slot, &mount_config, &s_SDCard) == ESP_OK);
    }
    if (!s_SDCardMounted && slot.width == 4) {
      // some cards answer the commands but fail the 4 bit data transfers (first one: SSR read): 1 bit bus at 20 MHz
      slot.width = 1;
      s_SDCardMounted = (esp_vfs_fat_sdmmc_mount(mountPath, &host, &slot, &mount_config, &s_SDCard) == ESP_OK);
      if (s_SDCardMounted)
        ESP_LOGW("FabGL", "SD card: 4 bit bus failed, mounted with 1 bit bus (slower)");
    }
    return s_SDCardMounted;
  }
  #endif

  sdmmc_host_t host = SDSPI_HOST_DEFAULT();
  host.slot = SPI2_HOST;


  host.max_freq_khz = s_SDCardMaxFreqKHz;

  spi_bus_config_t bus_cfg = { };
  bus_cfg.mosi_io_num      = int2gpio(MOSI);
  bus_cfg.miso_io_num      = int2gpio(MISO);
  bus_cfg.sclk_io_num      = int2gpio(CLK);
  bus_cfg.quadwp_io_num    = -1;
  bus_cfg.quadhd_io_num    = -1;
  bus_cfg.data4_io_num = -1;
  bus_cfg.data5_io_num = -1;
  bus_cfg.data6_io_num = -1;
  bus_cfg.data7_io_num = -1;
  bus_cfg.max_transfer_sz  = 4000;
  esp_err_t r = ESP_ERR_INVALID_STATE;  // bus already initialized by us (or by the application)
  if (!s_SDCardSPIBusOwned) {
    r = spi_bus_initialize((spi_host_device_t)host.slot, &bus_cfg, SPI_DMA_CH_AUTO);
    s_SDCardSPIBusOwned = (r == ESP_OK);
  }

  if (r == ESP_OK || r == ESP_ERR_INVALID_STATE) {  // ESP_ERR_INVALID_STATE: bus already initialized
    // The SD card leaves MISO floating when it is not selected. The IDF SDSPI driver waits (up to 40 ms) for MISO
    // to be high before each command: without a pull-up every command times out and every sector read takes ~80 ms.
    // GPIO 34..39 (e.g. MISO = 35 on the FabGL boards) are input only, without internal pull-up.
    if (GPIO_IS_VALID_OUTPUT_GPIO(int2gpio(MISO)))
      gpio_pullup_en(int2gpio(MISO));

    sdspi_device_config_t slot_config = SDSPI_DEVICE_CONFIG_DEFAULT();
    slot_config.gpio_cs = int2gpio(CS);
    slot_config.host_id = (spi_host_device_t) host.slot;
    // TTGO VGA32 (ESP32-PICO-D4): MISO stays low while the card is not selected, even with the pull-up, so waiting
    // for MISO high times out (40 ms) twice per sector read: do not wait. Busy states are still handled after each
    // command.
    // Other boards keep the wait: the 0xFF bytes it clocks with CS high resync the card after another device used
    // the bus. On the ESP32-SBC-FabGL the MCP23S17 probe (Machine::init() of PCEmulator) shares CS with the SD card:
    // without the wait the next sector read failed. There MISO idles high, so the wait ends after two bytes.
    if (getChipPackage() == ChipPackage::ESP32PICOD4)
      slot_config.wait_for_miso = -1;

    esp_vfs_fat_sdmmc_mount_config_t mount_config = { };
    mount_config.format_if_mount_failed = formatOnFail;
    mount_config.max_files              = maxFiles;
    mount_config.allocation_unit_size   = allocationUnitSize;

    r = esp_vfs_fat_sdspi_mount(mountPath, &host, &slot_config, &mount_config, &s_SDCard);

    s_SDCardMounted = (r == ESP_OK);
  }

  if (!s_SDCardMounted && s_SDCardSPIBusOwned) {
    spi_bus_free((spi_host_device_t)host.slot);
    s_SDCardSPIBusOwned = false;
  }


  return s_SDCardMounted;
}




void FileBrowser::unmountSDCard()
{
  if (s_SDCardMounted) {
    esp_vfs_fat_sdcard_unmount(s_SDCardMountPath, s_SDCard);
    s_SDCardMounted = false;
  }
  if (s_SDCardSPIBusOwned) {
    spi_bus_free(SPI2_HOST);
    s_SDCardSPIBusOwned = false;
  }
}



bool FileBrowser::remountSDCard()
{
  unmountSDCard();
  return mountSDCard(false, s_SDCardMountPath, s_SDCardMaxFiles, s_SDCardAllocationUnitSize, s_SDCardMISO, s_SDCardMOSI, s_SDCardCLK, s_SDCardCS);
}



bool FileBrowser::mountSPIFFS(bool formatOnFail, char const * mountPath, size_t maxFiles)
{
  if (s_SPIFFSMounted) {
    // already mounted: the IDF would return an error
    if (strcmp(s_SPIFFSMountPath, mountPath) == 0)
      return true;
    unmountSPIFFS();
  }
  s_SPIFFSMountPath = mountPath;
  s_SPIFFSMaxFiles  = maxFiles;
  esp_vfs_spiffs_conf_t conf = {
      .base_path              = mountPath,
      .partition_label        = nullptr,
      .max_files              = maxFiles,
      .format_if_mount_failed = formatOnFail
  };
  s_SPIFFSMounted = (esp_vfs_spiffs_register(&conf) == ESP_OK);
  return s_SPIFFSMounted;
}




void FileBrowser::unmountSPIFFS()
{
  if (s_SPIFFSMounted) {
    esp_vfs_spiffs_unregister(nullptr);
    s_SPIFFSMounted = false;
  }
}



bool FileBrowser::remountSPIFFS()
{
  unmountSPIFFS();
  return mountSPIFFS(false, s_SPIFFSMountPath, s_SPIFFSMaxFiles);
}


bool FileBrowser::getFSInfo(DriveType driveType, int drive, int64_t * total, int64_t * used)
{

  *total = *used = 0;

  if (driveType == DriveType::SDCard) {

    FATFS * fs;
    DWORD free_clusters;
    char drv[3] = {(char)('0' + drive), ':', 0};
    if (f_getfree(drv, &free_clusters, &fs) != FR_OK)
      return false;
    int64_t total_sectors = (fs->n_fatent - 2) * fs->csize;
    int64_t free_sectors = free_clusters * fs->csize;
    *total = total_sectors * fs->ssize;
    *used = *total - free_sectors * fs->ssize;

    return true;

  } else if (driveType == DriveType::SPIFFS) {

    size_t stotal = 0, sused = 0;
    if (esp_spiffs_info(NULL, &stotal, &sused) != ESP_OK)
      return false;
    *total = stotal;
    *used  = sused;
    return true;

  } else
    return false;
    
}


// FileBrowser
///////////////////////////////////////////////////////////////////////////////////




///////////////////////////////////////////////////////////////////////////////////
// LightMemoryPool


void LightMemoryPool::mark(int pos, int16_t size, bool allocated)
{
  m_mem[pos]     = size & 0xff;
  m_mem[pos + 1] = ((size >> 8) & 0x7f) | (allocated ? 0x80 : 0);
}


int16_t LightMemoryPool::getSize(int pos)
{
  return m_mem[pos] | ((m_mem[pos + 1] & 0x7f) << 8);
}


bool LightMemoryPool::isFree(int pos)
{
  return (m_mem[pos + 1] & 0x80) == 0;
}


LightMemoryPool::LightMemoryPool(int poolSize)
{
  m_poolSize = poolSize + 2;
  m_mem = (uint8_t*) heap_caps_malloc(m_poolSize, MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL);
  mark(0, m_poolSize - 2, false);
}


LightMemoryPool::~LightMemoryPool()
{
  heap_caps_free(m_mem);
}


void * LightMemoryPool::alloc(int size)
{
  for (int pos = 0; pos < m_poolSize; ) {
    int16_t blockSize = getSize(pos);
    if (isFree(pos)) {
      if (blockSize == size) {
        // found a block having the same size
        mark(pos, size, true);
        return m_mem + pos + 2;
      } else if (blockSize > size) {
        // found a block having larger size
        int remainingSize = blockSize - size - 2;
        if (remainingSize > 0)
          mark(pos + 2 + size, remainingSize, false);  // create new free block at the end of this block
        else
          size = blockSize; // to avoid to waste last block
        mark(pos, size, true);  // reduce size of this block and mark as allocated
        return m_mem + pos + 2;
      } else {
        // this block hasn't enough space
        // can merge with next block?
        int nextBlockPos = pos + 2 + blockSize;
        if (nextBlockPos < m_poolSize && isFree(nextBlockPos)) {
          // join blocks and stay at this pos
          mark(pos, blockSize + getSize(nextBlockPos) + 2, false);
        } else {
          // move to the next block
          pos += blockSize + 2;
        }
      }
    } else {
      // move to the next block
      pos += blockSize + 2;
    }
  }
  return nullptr;
}


bool LightMemoryPool::memCheck()
{
  int pos = 0;
  while (pos < m_poolSize) {
    int16_t blockSize = getSize(pos);
    pos += blockSize + 2;
  }
  return pos == m_poolSize;
}


int LightMemoryPool::totFree()
{
  int r = 0;
  for (int pos = 0; pos < m_poolSize; ) {
    int16_t blockSize = getSize(pos);
    if (isFree(pos))
      r += blockSize;
    pos += blockSize + 2;
  }
  return r;
}


int LightMemoryPool::totAllocated()
{
  int r = 0;
  for (int pos = 0; pos < m_poolSize; ) {
    int16_t blockSize = getSize(pos);
    if (!isFree(pos))
      r += blockSize;
    pos += blockSize + 2;
  }
  return r;
}


int LightMemoryPool::largestFree()
{
  int r = 0;
  for (int pos = 0; pos < m_poolSize; ) {
    int16_t blockSize = getSize(pos);
    if (isFree(pos) && blockSize > r)
      r = blockSize;
    pos += blockSize + 2;
  }
  return r;
}


// LightMemoryPool
///////////////////////////////////////////////////////////////////////////////////



///////////////////////////////////////////////////////////////////////////////////
// CoreUsage


int CoreUsage::s_busiestCore = FABGLIB_VIDEO_CPUINTENSIVE_TASKS_CORE;


// CoreUsage
///////////////////////////////////////////////////////////////////////////////////



///////////////////////////////////////////////////////////////////////////////////
// CurrentVideoMode


VideoMode CurrentVideoMode::s_videoMode = VideoMode::None;


// CurrentVideoMode
///////////////////////////////////////////////////////////////////////////////////



///////////////////////////////////////////////////////////////////////////////////
// APLLCalcParams


// Must be:
//   maxDen > 1
//   value >= 0
#if FABGLIB_USE_APLL_AB_COEF
void floatToFraction(double value, int maxDen, int * num, int * den)
{
  int64_t a, h[3] = { 0, 1, 0 }, k[3] = { 1, 0, 0 };
  int64_t x, d, n = 1;
  while (value != floor(value)) {
    n <<= 1;
    value *= 2;
  }
  d = value;
  for (int i = 0; i < 64; ++i) {
    a = n ? d / n : 0;
    if (i && !a)
      break;
    x = d;
    d = n;
    n = x % n;
    x = a;
    if (k[1] * a + k[0] >= maxDen) {
      x = (maxDen - k[0]) / k[1];
      if (x * 2 >= a || k[1] >= maxDen)
        i = 65;
      else
        break;
    }
    h[2] = x * h[1] + h[0];
    h[0] = h[1];
    h[1] = h[2];
    k[2] = x * k[1] + k[0];
    k[0] = k[1];
    k[1] = k[2];
  }
  *den = k[1];
  *num = h[1];
}
#endif


// definitions:
//   apll_clk = XTAL * (4 + sdm2 + sdm1 / 256 + sdm0 / 65536) / (2 * o_div + 4)
//     dividend = XTAL * (4 + sdm2 + sdm1 / 256 + sdm0 / 65536)
//     divisor  = (2 * o_div + 4)
//   freq = apll_clk / (2 + b / a)        => assumes  tx_bck_div_num = 1 and clkm_div_num = 2
// Other values range:
//   sdm0  0..255
//   sdm1  0..255
//   sdm2  0..63
//   o_div 0..31
// Assume xtal = FABGLIB_XTAL (40MHz)
// The dividend should be in the range of 350 - 500 MHz (350000000-500000000), so these are the
// actual parameters ranges (so the minimum apll_clk is 5303030 Hz and maximum is 125000000Hz):
//  MIN 87500000Hz - sdm0 = 0 sdm1 = 192 sdm2 = 4 o_div = 0
//  MAX 125000000Hz - sdm0 = 0 sdm1 = 128 sdm2 = 8 o_div = 0
//
//  MIN 58333333Hz - sdm0 = 0 sdm1 = 192 sdm2 = 4 o_div = 1
//  MAX 83333333Hz - sdm0 = 0 sdm1 = 128 sdm2 = 8 o_div = 1
//
//  MIN 43750000Hz - sdm0 = 0 sdm1 = 192 sdm2 = 4 o_div = 2
//  MAX 62500000Hz - sdm0 = 0 sdm1 = 128 sdm2 = 8 o_div = 2
//
//  MIN 35000000Hz - sdm0 = 0 sdm1 = 192 sdm2 = 4 o_div = 3
//  MAX 50000000Hz - sdm0 = 0 sdm1 = 128 sdm2 = 8 o_div = 3
//
//  MIN 29166666Hz - sdm0 = 0 sdm1 = 192 sdm2 = 4 o_div = 4
//  MAX 41666666Hz - sdm0 = 0 sdm1 = 128 sdm2 = 8 o_div = 4
//
//  MIN 25000000Hz - sdm0 = 0 sdm1 = 192 sdm2 = 4 o_div = 5
//  MAX 35714285Hz - sdm0 = 0 sdm1 = 128 sdm2 = 8 o_div = 5
//
//  MIN 21875000Hz - sdm0 = 0 sdm1 = 192 sdm2 = 4 o_div = 6
//  MAX 31250000Hz - sdm0 = 0 sdm1 = 128 sdm2 = 8 o_div = 6
//
//  MIN 19444444Hz - sdm0 = 0 sdm1 = 192 sdm2 = 4 o_div = 7
//  MAX 27777777Hz - sdm0 = 0 sdm1 = 128 sdm2 = 8 o_div = 7
//
//  MIN 17500000Hz - sdm0 = 0 sdm1 = 192 sdm2 = 4 o_div = 8
//  MAX 25000000Hz - sdm0 = 0 sdm1 = 128 sdm2 = 8 o_div = 8
//
//  MIN 15909090Hz - sdm0 = 0 sdm1 = 192 sdm2 = 4 o_div = 9
//  MAX 22727272Hz - sdm0 = 0 sdm1 = 128 sdm2 = 8 o_div = 9
//
//  MIN 14583333Hz - sdm0 = 0 sdm1 = 192 sdm2 = 4 o_div = 10
//  MAX 20833333Hz - sdm0 = 0 sdm1 = 128 sdm2 = 8 o_div = 10
//
//  MIN 13461538Hz - sdm0 = 0 sdm1 = 192 sdm2 = 4 o_div = 11
//  MAX 19230769Hz - sdm0 = 0 sdm1 = 128 sdm2 = 8 o_div = 11
//
//  MIN 12500000Hz - sdm0 = 0 sdm1 = 192 sdm2 = 4 o_div = 12
//  MAX 17857142Hz - sdm0 = 0 sdm1 = 128 sdm2 = 8 o_div = 12
//
//  MIN 11666666Hz - sdm0 = 0 sdm1 = 192 sdm2 = 4 o_div = 13
//  MAX 16666666Hz - sdm0 = 0 sdm1 = 128 sdm2 = 8 o_div = 13
//
//  MIN 10937500Hz - sdm0 = 0 sdm1 = 192 sdm2 = 4 o_div = 14
//  MAX 15625000Hz - sdm0 = 0 sdm1 = 128 sdm2 = 8 o_div = 14
//
//  MIN 10294117Hz - sdm0 = 0 sdm1 = 192 sdm2 = 4 o_div = 15
//  MAX 14705882Hz - sdm0 = 0 sdm1 = 128 sdm2 = 8 o_div = 15
//
//  MIN 9722222Hz - sdm0 = 0 sdm1 = 192 sdm2 = 4 o_div = 16
//  MAX 13888888Hz - sdm0 = 0 sdm1 = 128 sdm2 = 8 o_div = 16
//
//  MIN 9210526Hz - sdm0 = 0 sdm1 = 192 sdm2 = 4 o_div = 17
//  MAX 13157894Hz - sdm0 = 0 sdm1 = 128 sdm2 = 8 o_div = 17
//
//  MIN 8750000Hz - sdm0 = 0 sdm1 = 192 sdm2 = 4 o_div = 18
//  MAX 12500000Hz - sdm0 = 0 sdm1 = 128 sdm2 = 8 o_div = 18
//
//  MIN 8333333Hz - sdm0 = 0 sdm1 = 192 sdm2 = 4 o_div = 19
//  MAX 11904761Hz - sdm0 = 0 sdm1 = 128 sdm2 = 8 o_div = 19
//
//  MIN 7954545Hz - sdm0 = 0 sdm1 = 192 sdm2 = 4 o_div = 20
//  MAX 11363636Hz - sdm0 = 0 sdm1 = 128 sdm2 = 8 o_div = 20
//
//  MIN 7608695Hz - sdm0 = 0 sdm1 = 192 sdm2 = 4 o_div = 21
//  MAX 10869565Hz - sdm0 = 0 sdm1 = 128 sdm2 = 8 o_div = 21
//
//  MIN 7291666Hz - sdm0 = 0 sdm1 = 192 sdm2 = 4 o_div = 22
//  MAX 10416666Hz - sdm0 = 0 sdm1 = 128 sdm2 = 8 o_div = 22
//
//  MIN 7000000Hz - sdm0 = 0 sdm1 = 192 sdm2 = 4 o_div = 23
//  MAX 10000000Hz - sdm0 = 0 sdm1 = 128 sdm2 = 8 o_div = 23
//
//  MIN 6730769Hz - sdm0 = 0 sdm1 = 192 sdm2 = 4 o_div = 24
//  MAX 9615384Hz - sdm0 = 0 sdm1 = 128 sdm2 = 8 o_div = 24
//
//  MIN 6481481Hz - sdm0 = 0 sdm1 = 192 sdm2 = 4 o_div = 25
//  MAX 9259259Hz - sdm0 = 0 sdm1 = 128 sdm2 = 8 o_div = 25
//
//  MIN 6250000Hz - sdm0 = 0 sdm1 = 192 sdm2 = 4 o_div = 26
//  MAX 8928571Hz - sdm0 = 0 sdm1 = 128 sdm2 = 8 o_div = 26
//
//  MIN 6034482Hz - sdm0 = 0 sdm1 = 192 sdm2 = 4 o_div = 27
//  MAX 8620689Hz - sdm0 = 0 sdm1 = 128 sdm2 = 8 o_div = 27
//
//  MIN 5833333Hz - sdm0 = 0 sdm1 = 192 sdm2 = 4 o_div = 28
//  MAX 8333333Hz - sdm0 = 0 sdm1 = 128 sdm2 = 8 o_div = 28
//
//  MIN 5645161Hz - sdm0 = 0 sdm1 = 192 sdm2 = 4 o_div = 29
//  MAX 8064516Hz - sdm0 = 0 sdm1 = 128 sdm2 = 8 o_div = 29
//
//  MIN 5468750Hz - sdm0 = 0 sdm1 = 192 sdm2 = 4 o_div = 30
//  MAX 7812500Hz - sdm0 = 0 sdm1 = 128 sdm2 = 8 o_div = 30
//
//  MIN 5303030Hz - sdm0 = 0 sdm1 = 192 sdm2 = 4 o_div = 31
//  MAX 7575757Hz - sdm0 = 0 sdm1 = 128 sdm2 = 8 o_div = 31
void APLLCalcParams(double freq, APLLParams * params, uint8_t * a, uint8_t * b, double * out_freq, double * error)
{
  double FXTAL = FABGLIB_XTAL;

  *error = 999999999;

  double apll_freq = freq * 2;

  for (int o_div = 0; o_div <= 31; ++o_div) {

    int idivisor = (2 * o_div + 4);

    for (int sdm2 = 4; sdm2 <= 8; ++sdm2) {

      // from tables above
      int minSDM1 = (sdm2 == 4 ? 192 : 0);
      int maxSDM1 = (sdm2 == 8 ? 128 : 255);
      // apll_freq = XTAL * (4 + sdm2 + sdm1 / 256) / divisor   ->   sdm1 = (apll_freq * divisor - XTAL * 4 - XTAL * sdm2) * 256 / XTAL
      int startSDM1 = ((apll_freq * idivisor - FXTAL * 4.0 - FXTAL * sdm2) * 256.0 / FXTAL);
#if FABGLIB_USE_APLL_AB_COEF
      for (int isdm1 = tmax(minSDM1, startSDM1); isdm1 <= maxSDM1; ++isdm1) {
#else
      int isdm1 = startSDM1; {
#endif

        int sdm1 = isdm1;
        sdm1 = tmax(minSDM1, sdm1);
        sdm1 = tmin(maxSDM1, sdm1);

        // apll_freq = XTAL * (4 + sdm2 + sdm1 / 256 + sdm0 / 65536) / divisor   ->   sdm0 = (apll_freq * divisor - XTAL * 4 - XTAL * sdm2 - XTAL * sdm1 / 256) * 65536 / XTAL
        int sdm0 = ((apll_freq * idivisor - FXTAL * 4.0 - FXTAL * sdm2 - FXTAL * sdm1 / 256.0) * 65536.0 / FXTAL);
        // from tables above
        sdm0 = (sdm2 == 8 && sdm1 == 128 ? 0 : tmin(255, sdm0));
        sdm0 = tmax(0, sdm0);

        // dividend inside 350-500Mhz?
        double dividend = FXTAL * (4.0 + sdm2 + sdm1 / 256.0 + sdm0 / 65536.0);
        if (dividend >= 350000000 && dividend <= 500000000) {
          // adjust output frequency using "b/a"
          double oapll_freq = dividend / idivisor;

          // Calculates "b/a", assuming tx_bck_div_num = 1 and clkm_div_num = 2:
          //   freq = apll_clk / (2 + clkm_div_b / clkm_div_a)
          //     abr = clkm_div_b / clkm_div_a
          //     freq = apll_clk / (2 + abr)    =>    abr = apll_clk / freq - 2
          uint8_t oa = 1, ob = 0;
#if FABGLIB_USE_APLL_AB_COEF
          double abr = oapll_freq / freq - 2.0;
          if (abr > 0 && abr < 1) {
            int num, den;
            floatToFraction(abr, 63, &num, &den);
            ob = tclamp(num, 0, 63);
            oa = tclamp(den, 0, 63);
          }
#endif

          // is this the best?
          double ofreq = oapll_freq / (2.0 + (double)ob / oa);
          double err = freq - ofreq;
          if (abs(err) < abs(*error)) {
            *params = (APLLParams){(uint8_t)sdm0, (uint8_t)sdm1, (uint8_t)sdm2, (uint8_t)o_div};
            *a = oa;
            *b = ob;
            *out_freq = ofreq;
            *error = err;
            if (err == 0.0)
              return;
          }
        }
      }

    }
  }
}




// derived from: https://linuxos.sk/blog/mirecove-dristy/detail/esp32-dynamicka-zmena-vzorkovacej-frekvencie-/
// A    : 1..63
// B    : 0..63
// N    : 2..254
// M    : 1..63
// ret: actual sample rate
int calcI2STimingParams(int sampleRate, int * outA, int * outB, int * outN, int * outM)
{
  *outM = 1;

  double N = (double)APB_CLK_FREQ / sampleRate;
  while (N >= 255) {
    ++(*outM);
    N = (double)APB_CLK_FREQ / sampleRate / *outM;
  }

  double min_error = 1.0;
  *outN = N;
  *outB = 0;
  *outA = 1;

  for (int a = 1; a < 64; ++a) {
    int b = (N - (double)(*outN)) * (double)a;
    if (b > 63)
      continue;

    double divisor = (double)(*outN) + (double)b / (double)a;
    double error = divisor > N ? divisor - N : N - divisor;
    if (error < min_error) {
      min_error = error;
      *outA = a;
      *outB = b;
    }

    ++b;
    if (b > 63)
      continue;
    divisor = (double)(*outN) + (double)b / (double)a;
    error = divisor > N ? divisor - N : N - divisor;
    if (error < min_error) {
      min_error = error;
      *outA = a;
      *outB = b;
    }
  }

  return APB_CLK_FREQ / ((double)(*outN) + (double)(*outB) / (*outA)) / *outM;
}




char const * midiNoteName(int note, char * str, size_t len)
{
  static char const * names[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
  snprintf(str, len, "%s%d", names[((note % 12) + 12) % 12], note / 12 - 1);
  return str;
}



}
