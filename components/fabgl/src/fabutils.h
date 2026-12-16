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
 * @brief This file contains utility classes and functions
 *
 */


#include <cstring>
#include <new>
#include <utility>

#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

#include "esp_system.h"
#include "esp_timer.h"
#include "esp_heap_caps.h"
#include "esp_intr_alloc.h"
#include "driver/gpio.h"
#include "sdmmc_cmd.h"
#include "soc/soc.h"
#include "fabglconf.h"
#if CONFIG_IDF_TARGET_ESP32
  #include "soc/frc_timer_reg.h"
  #include "esp32/rom/lldesc.h"
#elif CONFIG_IDF_TARGET_ESP32S3
  #include "esp32s3/rom/lldesc.h"
#endif
#include "esp_rom_gpio.h"
#include "esp_rom_sys.h"
#include "soc/gpio_sig_map.h"
#include "soc/io_mux_reg.h"



namespace fabgl {


// FabGL2 requires ESP-IDF 6.1 or newer
#if !defined(FABGL_EMULATED)
  #include "esp_idf_version.h"
  #if ESP_IDF_VERSION < ESP_IDF_VERSION_VAL(6, 1, 0)
    #error "FabGL2 requires ESP-IDF v6.1 or newer"
  #endif
#endif



#define GPIO_UNUSED (GPIO_NUM_MAX)
#define GPIO_AUTO   ((gpio_num_t)(GPIO_NUM_MAX + 1))


//////////////////////////////////////////////////////////////////////////////////////////////
// PSRAM_HACK
// ESP32 Revision 1 has following bug: "When the CPU accesses external SRAM through cache, under certain conditions read and write errors occur"
// A workaround is done by the compiler, so whenever PSRAM is enabled the workaround is automatically applied (-mfix-esp32-psram-cache-issue compiler option).
// Unfortunately this workaround reduces performance, even when SRAM is not access, like in VGAXController interrupt handler. This is unacceptable for the interrupt routine.
// In order to confuse the compiler and prevent the workaround from being applied, a "nop" is added between load and store instructions (PSRAM_HACK).

  #ifdef CONFIG_SPIRAM_CACHE_WORKAROUND
    #define FABGL_NEED_PSRAM_DISABLE_HACK
  #endif

#ifdef FABGL_NEED_PSRAM_DISABLE_HACK
  #define PSRAM_HACK asm(" nop")
#else
  #define PSRAM_HACK
#endif


#ifdef FABGL_EMULATED

  #define ASM_MEMW
  #define ASM_NOP
  #define PSRAM_WORKAROUND1
  #define PSRAM_WORKAROUND2

#else

  // ESP32 PSRAM bug workaround (use when the library is NOT compiled with PSRAM hack enabled)
  // Place between a write and a read PSRAM operation (write->ASM_MEMW->read), not vice versa
  #define ASM_MEMW asm(" MEMW");

  #define ASM_NOP asm(" NOP");

  #define PSRAM_WORKAROUND1 asm(" nop;nop;nop;nop");
  #define PSRAM_WORKAROUND2 asm(" memw");

#endif



//////////////////////////////////////////////////////////////////////////////////////////////


#define TORAD(a) ((a) * M_PI / 180.)


// Integer square root by Halleck's method, with Legalize's speedup
int isqrt (int x);


template <typename T>
const T & tmax(const T & a, const T & b)
{
  return (a < b) ? b : a;
}


constexpr auto imax = tmax<int>;


template <typename T>
const T & tmin(const T & a, const T & b)
{
  return !(b < a) ? a : b;
}


constexpr auto imin = tmin<int>;



template <typename T>
const T & tclamp(const T & v, const T & lo, const T & hi)
{
  return (v < lo ? lo : (v > hi ? hi : v));
}


constexpr auto iclamp = tclamp<int>;


template <typename T>
const T & twrap(const T & v, const T & lo, const T & hi)
{
  return (v < lo ? hi : (v > hi ? lo : v));
}


template <typename T>
void tswap(T & v1, T & v2)
{
  T t = v1;
  v1 = v2;
  v2 = t;
}


constexpr auto iswap = tswap<int>;


template <typename T>
T moveItems(T dest, T src, size_t n)
{
  T pd = dest;
  T ps = src;
  if (pd != ps) {
    if (ps < pd)
      for (pd += n, ps += n; n--;)
        *--pd = *--ps;
    else
      while (n--)
        *pd++ = *ps++;
  }
  return dest;
}


void rgb222_to_hsv(int R, int G, int B, double * h, double * s, double * v);


inline uint16_t changeEndiannesWord(uint16_t value)
{
  return ((value & 0xff00) >> 8) | ((value & 0x00ff) << 8);
}


inline uint32_t changeEndiannesDWord(uint32_t value)
{
  return ((value & 0xff) << 24) | ((value & 0xff00) << 8) | ((value & 0xff0000) >> 8) | ((value & 0xff000000) >> 24);
}


struct APLLParams {
  uint8_t sdm0;
  uint8_t sdm1;
  uint8_t sdm2;
  uint8_t o_div;
};

void APLLCalcParams(double freq, APLLParams * params, uint8_t * a, uint8_t * b, double * out_freq, double * error);

int calcI2STimingParams(int sampleRate, int * outA, int * outB, int * outN, int * outM);


inline void taskExit()
{
  vTaskDelete(NULL);
}


//////////////////////////////////////////////////////////////////////////////////////////////


/**
 * @brief Represents the coordinates of a point.
 *
 * Coordinates start from 0.
 *
 * @ingroup graphics
 */
struct Point {
  int16_t X;    /**< Horizontal coordinate */
  int16_t Y;    /**< Vertical coordinate */

  Point() : X(0), Y(0) { }
  Point(int X_, int Y_) : X(X_), Y(Y_) { }
  
  Point add(Point const & p) const { return Point(X + p.X, Y + p.Y); }
  Point sub(Point const & p) const { return Point(X - p.X, Y - p.Y); }
  Point neg() const                { return Point(-X, -Y); }
  bool operator==(Point const & r) { return X == r.X && Y == r.Y; }
  bool operator!=(Point const & r) { return X != r.X || Y != r.Y; }
} __attribute__ ((packed));


/**
 * @brief Represents a two-dimensional size.
 *
 * @ingroup graphics
 */
struct Size {
  int16_t width;   /**< Horizontal size */
  int16_t height;  /**< Vertical size */

  Size() : width(0), height(0) { }
  Size(int width_, int height_) : width(width_), height(height_) { }
  bool operator==(Size const & r) { return width == r.width && height == r.height; }
  bool operator!=(Size const & r) { return width != r.width || height != r.height; }
} __attribute__ ((packed));



/**
 * @brief Represents a rectangle.
 *
 * Top and Left coordinates start from 0.
 *
 * @ingroup graphics
 */
struct Rect {
  int16_t X1;   /**< Horizontal top-left coordinate */
  int16_t Y1;   /**< Vertical top-left coordinate */
  int16_t X2;   /**< Horizontal bottom-right coordinate */
  int16_t Y2;   /**< Vertical bottom-right coordinate */

  Rect() : X1(0), Y1(0), X2(0), Y2(0) { }
  Rect(int X1_, int Y1_, int X2_, int Y2_) : X1(X1_), Y1(Y1_), X2(X2_), Y2(Y2_) { }
  Rect(Rect const & r) = default;
  Rect & operator=(Rect const & r) = default;

  bool operator==(Rect const & r)                { return X1 == r.X1 && Y1 == r.Y1 && X2 == r.X2 && Y2 == r.Y2; }
  bool operator!=(Rect const & r)                { return X1 != r.X1 || Y1 != r.Y1 || X2 != r.X2 || Y2 != r.Y2; }
  Point pos() const                              { return Point(X1, Y1); }
  Size size() const                              { return Size(X2 - X1 + 1, Y2 - Y1 + 1); }
  int width() const                              { return X2 - X1 + 1; }
  int height() const                             { return Y2 - Y1 + 1; }
  Rect translate(int offsetX, int offsetY) const { return Rect(X1 + offsetX, Y1 + offsetY, X2 + offsetX, Y2 + offsetY); }
  Rect translate(Point const & offset) const     { return Rect(X1 + offset.X, Y1 + offset.Y, X2 + offset.X, Y2 + offset.Y); }
  Rect move(Point const & position) const        { return Rect(position.X, position.Y, position.X + width() - 1, position.Y + height() - 1); }
  Rect move(int x, int y) const                  { return Rect(x, y, x + width() - 1, y + height() - 1); }
  Rect shrink(int value) const                   { return Rect(X1 + value, Y1 + value, X2 - value, Y2 - value); }
  Rect hShrink(int value) const                  { return Rect(X1 + value, Y1, X2 - value, Y2); }
  Rect vShrink(int value) const                  { return Rect(X1, Y1 + value, X2, Y2 - value); }
  Rect resize(int width, int height) const       { return Rect(X1, Y1, X1 + width - 1, Y1 + height - 1); }
  Rect resize(Size size) const                   { return Rect(X1, Y1, X1 + size.width - 1, Y1 + size.height - 1); }
  Rect intersection(Rect const & rect) const;
  bool intersects(Rect const & rect) const       { return X1 <= rect.X2 && X2 >= rect.X1 && Y1 <= rect.Y2 && Y2 >= rect.Y1; }
  bool contains(Rect const & rect) const         { return (rect.X1 >= X1) && (rect.Y1 >= Y1) && (rect.X2 <= X2) && (rect.Y2 <= Y2); }
  bool contains(Point const & point) const       { return point.X >= X1 && point.Y >= Y1 && point.X <= X2 && point.Y <= Y2; }
  bool contains(int x, int y) const              { return x >= X1 && y >= Y1 && x <= X2 && y <= Y2; }
  Rect merge(Rect const & rect) const;
} __attribute__ ((packed));



/**
 * @brief Describes the state of the mouse buttons.
 *
 * @ingroup input
 */
struct MouseButtons {
  uint8_t left   : 1;   /**< Set to 1 when the left button is pressed. */
  uint8_t middle : 1;   /**< Set to 1 when the middle button is pressed. */
  uint8_t right  : 1;   /**< Set to 1 when the right button is pressed. */

  MouseButtons() : left(0), middle(0), right(0) { }
};



/**
 * @brief Describes the absolute mouse position, the scroll wheel delta and the state of the buttons.
 *
 * @ingroup input
 */
struct MouseStatus {
  int16_t      X;           /**< Absolute horizontal mouse position. */
  int16_t      Y;           /**< Absolute vertical mouse position. */
  int8_t       wheelDelta;  /**< Scroll wheel delta. */
  MouseButtons buttons;     /**< State of the mouse buttons. */

  MouseStatus() : X(0), Y(0), wheelDelta(0) { }
};



#define FONTINFOFLAGS_ITALIC    1
#define FONTINFOFLAGS_UNDERLINE 2
#define FONTINFODLAFS_STRIKEOUT 4
#define FONTINFOFLAGS_VARWIDTH  8


/**
 * @brief Describes a bitmapped font
 *
 * The predefined fonts (FONT_8x8, FONT_8x16, FONT_std_12, ...) are FontInfo objects. Pass a pointer to one of them to
 * Canvas::selectFont() or Terminal::loadFont(). Fixed-width fonts have FONTINFOFLAGS_VARWIDTH cleared in flags.
 *
 * @ingroup graphics
 */
struct FontInfo {
  uint8_t  pointSize;
  uint8_t  width;   // used only for fixed width fonts (FONTINFOFLAGS_VARWIDTH = 0)
  uint8_t  height;
  uint8_t  ascent;
  uint8_t  inleading;
  uint8_t  exleading;
  uint8_t  flags;
  uint16_t weight;
  uint16_t charset;
  // when FONTINFOFLAGS_VARWIDTH = 0:
  //   data[] contains 256 items each one representing a single character
  // when FONTINFOFLAGS_VARWIDTH = 1:
  //   data[] contains 256 items each one representing a single character. First byte contains the
  //   character width. "chptr" is filled with an array of pointers to the single characters.
  uint8_t const *  data;
  uint32_t const * chptr;  // used only for variable width fonts (FONTINFOFLAGS_VARWIDTH = 1)
  uint16_t codepage;
};



///////////////////////////////////////////////////////////////////////////////////
// Print



/**
 * @brief Abstract output class with Arduino-like print methods
 *
 * Derived classes implement write(); Print adds print(), println() and printf().
 *
 * @ingroup comm
 */
struct Print {
  virtual ~Print() { }
  virtual size_t write(uint8_t) = 0;
  virtual size_t write(const uint8_t * buffer, size_t size) = 0;
  size_t write(const char *str) {
    if (str == NULL)
      return 0;
    return write((const uint8_t *)str, strlen(str));
  }
  size_t print(const char * str)   { return write(str); }
  size_t print(char c)             { return write((uint8_t) c); }
  size_t println(const char * str) { return write(str) + println(); }
  size_t println()                 { return write((const uint8_t *)"\r\n", 2); }
  void printf(const char * format, ...) {
    va_list ap;
    va_start(ap, format);
    int size = vsnprintf(nullptr, 0, format, ap) + 1;
    if (size > 0) {
      va_end(ap);
      va_start(ap, format);
      char buf[size + 1];
      auto l = vsnprintf(buf, size, format, ap);
      write((uint8_t*)buf, l);
    }
    va_end(ap);
  }
};




///////////////////////////////////////////////////////////////////////////////////
// Stream



/**
 * @brief Abstract byte stream with Arduino-like read and print methods
 *
 * Implemented by fabgl::Terminal and fabgl::UARTStream. Besides the methods of fabgl::Print (write(), print(),
 * println(), printf()), a Stream provides available(), read(), peek() and readBytes().
 *
 * @ingroup comm
 */
struct Stream : public Print {
  virtual int available() = 0;
  virtual int read() = 0;
  virtual int peek() = 0;

  /**
   * @brief Sets the timeout used by readBytes()
   *
   * @param timeOutMS Timeout in milliseconds (default is 1000)
   */
  void setTimeout(int timeOutMS) { m_timeOutMS = timeOutMS; }

  /**
   * @brief Reads up to length bytes, waiting until all bytes have been received or the timeout expires
   *
   * @return Number of received bytes
   */
  size_t readBytes(uint8_t * buffer, size_t length);
  size_t readBytes(char * buffer, size_t length) { return readBytes((uint8_t *) buffer, length); }

protected:
  int m_timeOutMS = 1000;
};




///////////////////////////////////////////////////////////////////////////////////
// TimeOut


struct TimeOut {
  TimeOut();

  // -1 means "infinite", never times out
  bool expired(int valueMS);

private:
  int64_t m_start;
};



///////////////////////////////////////////////////////////////////////////////////
// Stack


template <typename T>
struct StackItem {
  StackItem * next;
  T           item;
  StackItem(StackItem * next_, T const & item_) : next(next_), item(item_) { }
};

template <typename T>
class Stack {
public:
  Stack() : m_items(nullptr) { }
  bool isEmpty() { return m_items == nullptr; }
  void push(T const & value) {
    m_items = new StackItem<T>(m_items, value);
  }
  T pop() {
    if (m_items) {
      StackItem<T> * iptr = m_items;
      m_items = iptr->next;
      T r = iptr->item;
      delete iptr;
      return r;
    } else
      return T();
  }
  int count() {
    int r = 0;
    for (auto i = m_items; i; i = i->next)
      ++r;
    return r;
  }
private:
  StackItem<T> * m_items;
};



///////////////////////////////////////////////////////////////////////////////////
// Delegate

template <typename ...Params>
struct Delegate {

  // empty constructor
  Delegate() : m_func(nullptr) {
  }

  // denied copy
  Delegate(const Delegate & c) = delete;

  // construct from lambda
  template <typename Func>
  Delegate(Func f) : Delegate() {
    *this = f;
  }

  ~Delegate() {
    cleanUp();
  }

  // assignment operator from Func
  template <typename Func>
  void operator=(Func f) {
    cleanUp();
    // the callable is move-constructed into a heap block (byte-addressable internal RAM): copying it as raw words
    // would break C++ object semantics and strict aliasing rules, and the compiler may then skip the initialization
    // of the captured variables
    void * mem = heap_caps_aligned_alloc(alignof(Func) < 4 ? 4 : alignof(Func), sizeof(Func), MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL);
    if (mem) {
      new (mem) Func(std::move(f));
      m_closure = [] (void * func, const Params & ...params) -> void { (*(Func *)func)(params...); };
      m_destroy = [] (void * func) { ((Func *)func)->~Func(); };
      m_func    = mem;
    }
  }

  // denied assignment from Delegate
  void operator=(const Delegate&) = delete;

  void operator()(const Params & ...params) {
    if (m_func)
      m_closure(m_func, params...);
  }

  // true if a callable is assigned
  explicit operator bool() const {
    return m_func != nullptr;
  }

  // removes the callable (the delegate does nothing until assigned again)
  void clear() {
    cleanUp();
  }

private:

  void (*m_closure)(void * func, const Params & ...params);
  void (*m_destroy)(void * func);
  void * m_func;

  void cleanUp() {
    if (m_func) {
      m_destroy(m_func);
      heap_caps_free(m_func);
      m_func = nullptr;
    }
  }
};



///////////////////////////////////////////////////////////////////////////////////
// StringList

class StringList {

public:
  StringList();
  ~StringList();
  int append(char const * str);
  int appendFmt(const char *format, ...);
  void append(char const * strlist[], int count);
  void appendSepList(char const * strlist, char separator);
  void insert(int index, char const * str);
  void set(int index, char const * str);
  void remove(int index);
  int count()                 { return m_count; }
  char const * get(int index) { return m_items[index]; }
  void clear();
  void takeStrings();
  void select(int index, bool value);
  void deselectAll();
  bool selected(int index);
  int getFirstSelected();
  void copyFrom(StringList const & src);
  void copySelectionMapFrom(StringList const & src);

private:
  void checkAllocatedSpace(int requiredItems);

  char const * * m_items;

  // each 32 bit word can select up to 32 items, one bit per item
  uint32_t *     m_selMap;

  // If true (default is false) all strings added (append/insert/set) are copied.
  // Strings will be released when no more used (destructor, clear(), etc.).
  // This flag is permanently switched to True by takeStrings() call.
  bool           m_ownStrings;

  uint16_t       m_count;     // actual items
  uint16_t       m_allocated; // allocated items

};


///////////////////////////////////////////////////////////////////////////////////
// LightMemoryPool
// Each allocated block starts with a two bytes header (int16_t). Bit 15 is allocation flag (0=free, 1=allocated).
// Bits 14..0 represent the block size.
// The maximum size of a block is 32767 bytes.
// free() just marks the block header as free.

class LightMemoryPool {
public:
  LightMemoryPool(int poolSize);
  ~LightMemoryPool();
  void * alloc(int size);
  void free(void * mem) { if (mem) markFree((uint8_t*)mem - m_mem - 2); }

  bool memCheck();
  int totFree();      // get total free memory
  int totAllocated(); // get total allocated memory
  int largestFree();

private:

  void mark(int pos, int16_t size, bool allocated);
  void markFree(int pos) { m_mem[pos + 1] &= 0x7f; }
  int16_t getSize(int pos);
  bool isFree(int pos);

  uint8_t * m_mem;
  int       m_poolSize;
};



///////////////////////////////////////////////////////////////////////////////////
// FileBrowser


/**
 * @brief FileBrowser item specifier
 *
 * @ingroup storage
 */
struct DirItem {
  bool isDir;          /**< True if this is a directory, false if this is an ordinary file */
  char const * name;   /**< File or directory name */
};


/** \ingroup Enumerations
* @brief Drive types (SPIFFS or SD Card)
*/
enum class DriveType {
  None,    /**< Unspecified */
  SPIFFS,  /**< SPIFFS (Flash) */
  SDCard,  /**< SD Card */
};


/**
 * @brief FileBrowser provides basic file system operations (directory listing, mkdir, remove and rename)
 *
 * Note: SPIFFS file names (including the full path) cannot exceed SPIFFS_OBJ_NAME_LEN (32 bytes).
 *
 * @ingroup storage
 */
class FileBrowser {
public:

  FileBrowser();

  FileBrowser(char const * path);

  ~FileBrowser();

  /**
   * @brief Sets the absolute directory path
   *
   * @param path Absolute directory path (e.g. "/spiffs")
   *
   * @return True on success
   */
  bool setDirectory(const char * path);

  /**
   * @brief Changes to a directory relative to the current one
   *
   * @param subdir Relative directory path (e.g. "subdir")
   */
  void changeDirectory(const char * subdir);

  /**
   * @brief Reloads the directory content
   *
   * @return True on success.
   */
  bool reload();

  /**
   * @brief Determines the absolute path of the current directory
   *
   * @return Absolute path of the current directory
   */
  char const * directory() { return m_dir; }

  /**
   * @brief Determines the number of items in the current directory
   *
   * @return Number of directory items, including the parent directory ".."
   */
  int count() { return m_count; }

  /**
   * @brief Gets the file or directory at the specified index
   *
   * @param index File or directory index. Index 0 is always the parent directory
   *
   * @return File or directory specifier
   */
  DirItem const * get(int index) { return m_items + index; }

  /**
   * @brief Determines whether a file or directory exists
   *
   * Compares the specified name with the names of the items in the current directory.
   *
   * @param name Relative file or directory name
   * @param caseSensitive If true (default), the comparison is case-sensitive
   *
   * @return True if the file exists
   */
  bool exists(char const * name, bool caseSensitive = true);

  /**
   * @brief Determines whether a file exists
   *
   * Tries to open the specified file and returns true on success.
   *
   * @param filepath File path (directory + filename) to test for existence
   *
   * @return True if the file exists
   */
  bool filePathExists(char const * filepath);

  /**
   * @brief Determines the size of a file
   *
   * @param name Relative file name
   *
   * @return File size in bytes
   */
  size_t fileSize(char const * name);

  /**
   * @brief Gets the file creation date and time
   *
   * @param name Relative file name
   * @param year Pointer to year
   * @param month Pointer to month (1..12)
   * @param day Pointer to day (1..31)
   * @param hour Pointer to hour (0..23)
   * @param minutes Pointer to minutes (0..59)
   * @param seconds Pointer to seconds (0..59, or 60)
   *
   * @return True on success
   */
  bool fileCreationDate(char const * name, int * year, int * month, int * day, int * hour, int * minutes, int * seconds);

  /**
   * @brief Gets the file modification date and time
   *
   * @param name Relative file name
   * @param year Pointer to year
   * @param month Pointer to month (1..12)
   * @param day Pointer to day (1..31)
   * @param hour Pointer to hour (0..23)
   * @param minutes Pointer to minutes (0..59)
   * @param seconds Pointer to seconds (0..59, or 60)
   *
   * @return True on success
   */
  bool fileUpdateDate(char const * name, int * year, int * month, int * day, int * hour, int * minutes, int * seconds);

  /**
   * @brief Gets the file last access date and time
   *
   * @param name Relative file name
   * @param year Pointer to year
   * @param month Pointer to month (1..12)
   * @param day Pointer to day (1..31)
   * @param hour Pointer to hour (0..23)
   * @param minutes Pointer to minutes (0..59)
   * @param seconds Pointer to seconds (0..59, or 60)
   *
   * @return True on success
   */
  bool fileAccessDate(char const * name, int * year, int * month, int * day, int * hour, int * minutes, int * seconds);

  /**
   * @brief Determines whether the items are sorted
   *
   * @param value If true, items are sorted in ascending order (directories first)
   */
  void setSorted(bool value);

  void setIncludeHiddenFiles(bool value) { m_includeHiddenFiles = value; }

  /**
   * @brief Shows only the files with the specified extensions
   *
   * Directories are always listed. Applied at the next setDirectory() or reload().
   *
   * @param extensions Extensions without the dot, separated by ';' and case insensitive (e.g. "bas" or "jpg;png").
   *                   The string must stay valid while the filter is used. nullptr or empty string lists every file.
   */
  void setFileFilter(char const * extensions) { m_fileFilter = extensions; }

  /**
   * @brief Checks whether a file name has one of the specified extensions
   *
   * @param filename File name (with or without path)
   * @param extensions Extensions without the dot, separated by ';' and case insensitive (e.g. "bas" or "jpg;png").
   *                   nullptr or empty string matches every name.
   *
   * @return True if the name matches
   */
  static bool hasExtension(char const * filename, char const * extensions);

  /**
   * @brief Creates a directory
   *
   * @param dirname Relative directory name
   */
  void makeDirectory(char const * dirname);

  /**
   * @brief Removes a file or directory
   *
   * On SPIFFS this method can also remove a non-empty directory
   *
   * @param name Relative file or directory name
   */
  void remove(char const * name);

  /**
   * @brief Renames a file
   *
   * @param oldName Relative old file name
   * @param newName Relative new file name
   */
  void rename(char const * oldName, char const * newName);

  /**
   * @brief Truncates a file to the specified size
   *
   * @param name Relative file name
   * @param size New size in bytes
   *
   * @return True on success.
   */
  bool truncate(char const * name, size_t size);

  /**
   * @brief Creates a random temporary filename, with absolute path
   *
   * @return Pointer to a newly allocated string, which must be released with free().
   */
  char * createTempFilename();

  /**
   * @brief Builds the full file path of a relative name
   *
   * @param name Relative file name
   * @param outPath Buffer that receives the full path. It can be NULL to calculate the required buffer size.
   * @param maxlen Size of the outPath buffer. It can be 0 when outPath is NULL.
   *
   * @return Required size of outPath.
   */
  int getFullPath(char const * name, char * outPath = nullptr, int maxlen = 0);

  /**
   * @brief Opens a file in the current directory
   *
   * @param filename Name of the file to open
   * @param mode Open mode (same as the fopen() mode)
   *
   * @return The same result as the C fopen() function
   */
  FILE * openFile(char const * filename, char const * mode);

  /**
   * @brief Returns the drive type of the current directory
   *
   * @return Drive type.
   */
  DriveType getCurrentDriveType();

  /**
   * @brief Returns the drive type of the specified path
   *
   * @param path Path
   *
   * @return Drive type.
   */
  static DriveType getDriveType(char const * path);

  /**
   * @brief Formats SPIFFS or SD Card
   *
   * The filesystem must be mounted before calling format().
   * At the end of formatting the filesystem is unmounted, so it must be mounted again.
   *
   * @param driveType Storage type (SPI Flash or SD Card).
   * @param drive Drive number (can be 0 when only one filesystem is mounted)
   *
   * @return True on success.
   *
   * Example:
   *
   *     // Format SPIFFS and remount it
   *     FileBrowser::format(fabgl::DriveType::SPIFFS, 0);
   *     FileBrowser::mountSPIFFS(false, "/spiffs");
   */
  static bool format(DriveType driveType, int drive);

  static void setSDCardMaxFreqKHz(int value) { s_SDCardMaxFreqKHz = value; }

  /**
   * @brief Pins of an SD card connected to the SDMMC peripheral (ESP32-S3)
   */
  struct SDMMCPins {
    int8_t width;   /**< Bus width: 1 or 4 (0 = SDMMC not used: SPI) */
    int8_t CLK;     /**< Clock */
    int8_t CMD;     /**< Command */
    int8_t D0;      /**< Data 0 */
    int8_t D1;      /**< Data 1 (4 bit bus) */
    int8_t D2;      /**< Data 2 (4 bit bus) */
    int8_t D3;      /**< Data 3 (4 bit bus) */

    /** @brief Freenove ESP32-S3 Display (FNK0104): 4 bit, CLK 38, CMD 40, D0 39, D1 41, D2 48, D3 47 */
    static SDMMCPins FreenoveFNK0104() { return { 4, 38, 40, 39, 41, 48, 47 }; }

    /** @brief SDMMC not used (the SD card is on SPI) */
    static SDMMCPins none() { return { 0, -1, -1, -1, -1, -1, -1 }; }
  };

  /**
   * @brief Selects the SDMMC peripheral for the SD card (only when FABGL_HAS_SDMMC is 1)
   *
   * Call it before mountSDCard(): mountSDCard() then ignores its SPI pin parameters. On ESP32-S3 the default depends on
   * the board (fabgl::Board): SDMMCPins::FreenoveFNK0104() (the SPI bus is used by the TFT display), on the Freenove
   * FNK0115 SPI (MISO 13, MOSI 11, CLK 12, CS 10). Pass a width of 0 to use SPI.
   *
   * @param pins SD card pins
   */
  static void setSDMMCPins(SDMMCPins const & pins) { s_SDMMCPins = pins; s_SDMMCPinsSet = true; }

  /**
   * @brief Mounts the filesystem of the SD Card
   *
   * @param formatOnFail If true, the SD Card is formatted when it cannot be mounted.
   * @param mountPath Mount directory (e.g. "/sdcard").
   * @param maxFiles Maximum number of files that can be open at the same time (default 4).
   * @param allocationUnitSize Allocation unit size (default 16K).
   * @param MISO Pin for MISO signal (default 16 for WROOM-32, 2 for PICO-D4).
   * @param MOSI Pin for MOSI signal (default 17 for WROOM-32, 12 for PICO-D4).
   * @param CLK Pin for CLK signal (default 14).
   * @param CS Pin for CS signal (default 13).
   *
   * The SD card is connected to SPI2. On ESP32-S3 (FABGL_HAS_SDMMC) it uses the SDMMC peripheral with the pins given by
   * setSDMMCPins() (default: Freenove FNK0104) and the SPI pin parameters are ignored. On the Freenove FNK0115 the card
   * is on SPI2 with the pins of the board (MISO 13, MOSI 11, CLK 12, CS 10) unless setSDMMCPins() has been called.
   *
   * @return True on success.
   *
   * Example:
   *
   *     // Mount SD Card
   *     FileBrowser::mountSDCard(false, "/sdcard");
   */
  static bool mountSDCard(bool formatOnFail, char const * mountPath, size_t maxFiles = 4, int allocationUnitSize = 16 * 1024, int MISO = 16, int MOSI = 17, int CLK = 14, int CS = 13);

  /**
   * @brief Mounts the SD Card filesystem again, using the same parameters
   *
   * @return True on success.
   */
  static bool remountSDCard();

  static bool mountedSDCard() { return s_SDCardMounted; }

  /**
   * @brief Unmounts the SD Card filesystem
   */
  static void unmountSDCard();

  /**
   * @brief Mounts the SPIFFS (Flash) filesystem
   *
   * @param formatOnFail If true, the SPIFFS partition is formatted when it cannot be mounted.
   * @param mountPath Mount directory (e.g. "/spiffs").
   * @param maxFiles Maximum number of files that can be open at the same time (default 4).
   *
   * @return True on success.
   *
   * Example:
   *
   *     // Mount SPIFFS
   *     FileBrowser::mountSPIFFS(false, "/spiffs");
   */
  static bool mountSPIFFS(bool formatOnFail, char const * mountPath, size_t maxFiles = 4);

  /**
   * @brief Mounts the SPIFFS filesystem again, using the same parameters
   *
   * @return True on success.
   */
  static bool remountSPIFFS();

  /**
   * @brief Unmounts the SPIFFS (Flash) filesystem
   */
  static void unmountSPIFFS();

  /**
   * @brief Gets the total and used space of a filesystem
   *
   * @param driveType Storage type (SPI Flash or SD Card).
   * @param drive Drive number (can be 0 when only one filesystem is mounted).
   * @param total Receives the total space of the filesystem, in bytes.
   * @param used Receives the used space of the filesystem, in bytes.
   *
   * @return True on success.
   *
   * Example:
   *
   *     // print used and free space on SPIFFS (Flash)
   *     int64_t total, used;
   *     FileBrowser::getFSInfo(fabgl::DriveType::SPIFFS, 0, &total, &used);
   *     printf("%lld KiB used, %lld KiB free", used / 1024, (total - used) / 1024);
   *
   *     // print used and free space on SD Card
   *     int64_t total, used;
   *     FileBrowser::getFSInfo(fabgl::DriveType::SDCard, 0, &total, &used);
   *     printf("%lld KiB used, %lld KiB free", used / 1024, (total - used) / 1024);
   */
  static bool getFSInfo(DriveType driveType, int drive, int64_t * total, int64_t * used);

private:

  void clear();
  int countDirEntries(int * namesLength);

  // SPIFFS static infos
  static bool           s_SPIFFSMounted;
  static char const *   s_SPIFFSMountPath;
  static size_t         s_SPIFFSMaxFiles;

  // SD Card static infos
  static bool           s_SDCardMounted;
  static char const *   s_SDCardMountPath;
  static size_t         s_SDCardMaxFiles;
  static int            s_SDCardAllocationUnitSize;
  static int8_t         s_SDCardMISO;
  static int8_t         s_SDCardMOSI;
  static int8_t         s_SDCardCLK;
  static int8_t         s_SDCardCS;
  static sdmmc_card_t * s_SDCard;
  static SDMMCPins      s_SDMMCPins;
  static bool           s_SDMMCPinsSet;   // false = default of the board
  static int            s_SDCardMaxFreqKHz;

  char *    m_dir;
  int       m_count;
  DirItem * m_items;
  bool      m_sorted;
  bool      m_includeHiddenFiles;
  char const * m_fileFilter;
  char *    m_namesStorage;
};




///////////////////////////////////////////////////////////////////////////////////



bool clipLine(int & x1, int & y1, int & x2, int & y2, Rect const & clipRect, bool checkOnly);


void removeRectangle(Stack<Rect> & rects, Rect const & mainRect, Rect const & rectToRemove);


bool calcParity(uint8_t v);

// why these? this is like heap_caps_malloc with MALLOC_CAP_32BIT. Unfortunately
// heap_caps_realloc crashes, so we need this workaround.
void * realloc32(void * ptr, size_t size);
// oldSize = size of the current buffer (bytes, multiple of 4): only that much is copied
void * realloc32(void * ptr, size_t oldSize, size_t size);
void free32(void * ptr);


inline gpio_num_t int2gpio(int gpio)
{
  return gpio == -1 ? GPIO_UNUSED : (gpio_num_t)gpio;
}


// converts 0..9 -> '0'..'9', 10..15 -> 'a'..'f'
inline char digit2hex(int digit)
{
  return digit < 10 ? '0' + digit : 'a' + digit - 10;
}


// converts '0'..'9' -> 0..9, 'a'..'f' -> 10..15
inline int hex2digit(char hex)
{
  return hex < 'a' ? hex - '0' : hex - 'a' + 10;
}


/**
 * @brief Gets the name of a MIDI note
 *
 * @param note MIDI note number (60 = C4, 69 = A4)
 * @param str Destination buffer
 * @param len Size of the destination buffer
 *
 * @return "str", containing the note name and the octave (for example "C4" or "F#2")
 */
char const * midiNoteName(int note, char * str, size_t len);


// milliseconds to FreeRTOS ticks.
// ms = -1 => maximum delay (portMAX_DELAY)
uint32_t msToTicks(int ms);


/** \ingroup Enumerations
* @brief ESP32 module types (packages)
*/
enum class ChipPackage {
  Unknown,
  ESP32D0WDQ6,  /**< Unknown */
  ESP32D0WDQ5,  /**< ESP32D0WDQ5 */
  ESP32D2WDQ5,  /**< ESP32D2WDQ5 */
  ESP32PICOD4,  /**< ESP32PICOD4 */
};


ChipPackage getChipPackage();


#ifdef FABGL_EMULATED

// host: CPU cycles of a 240 MHz ESP32, derived from the host clock
inline uint32_t getCycleCount() {
  return emu_getCycleCount();
}

#else

inline __attribute__((always_inline)) uint32_t getCycleCount() {
  uint32_t ccount;
  __asm__ __volatile__(
    "esync \n\t"
    "rsr %0, ccount \n\t"
    : "=a" (ccount)
  );
  return ccount;
}

#endif


/**
 * @brief Replaces path separators
 *
 * @param path Path with separators to replace
 * @param newSep New separator character
 */
void replacePathSep(char * path, char newSep);


/**
 * @brief Configures an ADC1 channel (uses the ESP-IDF "oneshot" ADC driver)
 *
 * @param gpio GPIO connected to ADC1 (GPIO32...GPIO39)
 * @param bitWidth Resolution in bits (9...12)
 * @param attenuation 0 = 0dB, 1 = 2.5dB, 2 = 6dB, 3 = 12dB
 *
 * @return True on success
 */
bool ADC1_configure(gpio_num_t gpio, int bitWidth, int attenuation);


/**
 * @brief Reads the raw value of an ADC1 channel previously configured with ADC1_configure()
 *
 * @param gpio GPIO connected to ADC1 (GPIO32...GPIO39)
 *
 * @return Raw value, -1 on error
 */
int ADC1_read(gpio_num_t gpio);


void esp_intr_alloc_pinnedToCore(int source, int flags, intr_handler_t handler, void * arg, intr_handle_t * ret_handle, int core);


#if FABGL_HAS_VGA

/**
 * @brief Enables the clock and releases the reset of an I2S peripheral (replaces legacy periph_module_enable())
 *
 * @param i2sNum I2S peripheral number (0 or 1)
 */
void I2S_moduleEnable(int i2sNum);


/**
 * @brief Disables the clock and asserts the reset of an I2S peripheral (replaces legacy periph_module_disable())
 *
 * @param i2sNum I2S peripheral number (0 or 1)
 */
void I2S_moduleDisable(int i2sNum);


/**
 * @brief Enables and configures the audio PLL
 *
 * apll_freq = xtal_freq * (4 + sdm2 + sdm1/256 + sdm0/65536) / ((o_div + 2) * 2)
 */
void APLL_enable(uint32_t sdm0, uint32_t sdm1, uint32_t sdm2, uint32_t o_div);


/**
 * @brief Disables the audio PLL
 */
void APLL_disable();


/**
 * @brief Connects internal DAC channels to I2S0 DMA (replaces legacy dac_i2s_enable())
 */
void DAC_enableDMA();


/**
 * @brief Disconnects internal DAC channels from I2S0 DMA (replaces legacy dac_i2s_disable())
 */
void DAC_disableDMA();


/**
 * @brief Enables the internal DAC output pad (replaces legacy dac_output_enable())
 *
 * @param gpio GPIO_NUM_25 (DAC1) or GPIO_NUM_26 (DAC2)
 */
void DAC_outputEnable(gpio_num_t gpio);


/**
 * @brief Disables the internal DAC output pad (replaces legacy dac_output_disable())
 *
 * @param gpio GPIO_NUM_25 (DAC1) or GPIO_NUM_26 (DAC2)
 */
void DAC_outputDisable(gpio_num_t gpio);

#endif  // FABGL_HAS_VGA


// mode: GPIO_MODE_DISABLE,
//       GPIO_MODE_INPUT,
//       GPIO_MODE_OUTPUT,
//       GPIO_MODE_OUTPUT_OD (open drain),
//       GPIO_MODE_INPUT_OUTPUT_OD (open drain),
//       GPIO_MODE_INPUT_OUTPUT
void configureGPIO(gpio_num_t gpio, gpio_mode_t mode);


uint32_t getApbFrequency();

uint32_t getCPUFrequencyMHz();



///////////////////////////////////////////////////////////////////////////////////////////
///// FRC1 timer


// FRC1 timer has 23 bits (8388608 values)
constexpr int FRC1TimerMax = 8388607;


// The classic ESP32 reads the FRC1 hardware timer. The host emulator and the other targets (no FRC timers) derive it
// from esp_timer (same 80 MHz / prescaler rate).
#if defined(FABGL_EMULATED) || !CONFIG_IDF_TARGET_ESP32

#define FRC_TIMER_PRESCALER_1           1
#define FRC_TIMER_PRESCALER_16          16
#define FRC_TIMER_PRESCALER_256         256

inline int FRC1Timer_prescaler(int prescaler = 0)
{
  static int PRESCALER = 0; // 1, 16, 256
  if (prescaler)
    PRESCALER = prescaler;
  return PRESCALER;
}


// prescaler: FRC_TIMER_PRESCALER_1, FRC_TIMER_PRESCALER_16, FRC_TIMER_PRESCALER_256
// 80Mhz / prescaler = timer frequency
inline void FRC1Timer_init(int prescaler)
{
  FRC1Timer_prescaler(prescaler);
}


inline uint32_t FRC1Timer()
{
  //return esp_timer_get_time() & 0x7fffff;
  return (uint32_t) (esp_timer_get_time() * 1000 / (1000000000 / (80000000 / FRC1Timer_prescaler()))) & 0x7fffff;
}

#else

// prescaler: FRC_TIMER_PRESCALER_1, FRC_TIMER_PRESCALER_16, FRC_TIMER_PRESCALER_256
// 80Mhz / prescaler = timer frequency
inline void FRC1Timer_init(int prescaler)
{
  REG_WRITE(FRC_TIMER_LOAD_REG(0), 0);
  REG_WRITE(FRC_TIMER_CTRL_REG(0), prescaler | FRC_TIMER_ENABLE);
}


inline uint32_t FRC1Timer()
{
  return FRC1TimerMax - REG_READ(FRC_TIMER_COUNT_REG(0)); // make timer count up
}

#endif



///////////////////////////////////////////////////////////////////////////////////
// AutoSemaphore

struct AutoSemaphore {
  AutoSemaphore(SemaphoreHandle_t mutex) : m_mutex(mutex) { xSemaphoreTake(m_mutex, portMAX_DELAY); }
  ~AutoSemaphore()                                        { xSemaphoreGive(m_mutex); }
private:
  SemaphoreHandle_t m_mutex;
};



///////////////////////////////////////////////////////////////////////////////////
// CoreUsage

/**
 * @brief Helps choosing a CPU core for processing-intensive tasks
 */
struct CoreUsage {

  static int busiestCore()                 { return s_busiestCore; }
  static int quietCore()                   { return s_busiestCore != -1 ? s_busiestCore ^ 1 : -1; }
  static void setBusiestCore(int core)     { s_busiestCore = core; }

  private:
    static int s_busiestCore;  // 0 = core 0, 1 = core 1 (default is FABGLIB_VIDEO_CPUINTENSIVE_TASKS_CORE)
};



///////////////////////////////////////////////////////////////////////////////////
// VideoMode

/** \ingroup Enumerations
 * @brief Specifies a video mode
 */
enum class VideoMode {
  None,     /**< Video mode has not been set. */
  VGA,      /**< VGA display. */
  CVBS,     /**< Composite display. */
};


/**
 * @brief Keeps track of the current video output (VGA or Composite)
 */
struct CurrentVideoMode {

  static VideoMode get()           { return s_videoMode; }
  static void set(VideoMode value) { s_videoMode = value; }

  private:
    static VideoMode s_videoMode;
};



///////////////////////////////////////////////////////////////////////////////////


/** \ingroup Enumerations
 * @brief Represents each possible real or derived (SHIFT + real) key.
 */
enum VirtualKey {
  VK_NONE,            /**< No character (marks the first virtual key) */

  VK_SPACE,           /**< Space */
  
  VK_0,               /**< Number 0 */
  VK_1,               /**< Number 1 */
  VK_2,               /**< Number 2 */
  VK_3,               /**< Number 3 */
  VK_4,               /**< Number 4 */
  VK_5,               /**< Number 5 */
  VK_6,               /**< Number 6 */
  VK_7,               /**< Number 7 */
  VK_8,               /**< Number 8 */
  VK_9,               /**< Number 9 */
  VK_KP_0,            /**< Keypad number 0 */
  VK_KP_1,            /**< Keypad number 1 */
  VK_KP_2,            /**< Keypad number 2 */
  VK_KP_3,            /**< Keypad number 3 */
  VK_KP_4,            /**< Keypad number 4 */
  VK_KP_5,            /**< Keypad number 5 */
  VK_KP_6,            /**< Keypad number 6 */
  VK_KP_7,            /**< Keypad number 7 */
  VK_KP_8,            /**< Keypad number 8 */
  VK_KP_9,            /**< Keypad number 9 */

  VK_a,               /**< Lower case letter 'a' */
  VK_b,               /**< Lower case letter 'b' */
  VK_c,               /**< Lower case letter 'c' */
  VK_d,               /**< Lower case letter 'd' */
  VK_e,               /**< Lower case letter 'e' */
  VK_f,               /**< Lower case letter 'f' */
  VK_g,               /**< Lower case letter 'g' */
  VK_h,               /**< Lower case letter 'h' */
  VK_i,               /**< Lower case letter 'i' */
  VK_j,               /**< Lower case letter 'j' */
  VK_k,               /**< Lower case letter 'k' */
  VK_l,               /**< Lower case letter 'l' */
  VK_m,               /**< Lower case letter 'm' */
  VK_n,               /**< Lower case letter 'n' */
  VK_o,               /**< Lower case letter 'o' */
  VK_p,               /**< Lower case letter 'p' */
  VK_q,               /**< Lower case letter 'q' */
  VK_r,               /**< Lower case letter 'r' */
  VK_s,               /**< Lower case letter 's' */
  VK_t,               /**< Lower case letter 't' */
  VK_u,               /**< Lower case letter 'u' */
  VK_v,               /**< Lower case letter 'v' */
  VK_w,               /**< Lower case letter 'w' */
  VK_x,               /**< Lower case letter 'x' */
  VK_y,               /**< Lower case letter 'y' */
  VK_z,               /**< Lower case letter 'z' */
  VK_A,               /**< Upper case letter 'A' */
  VK_B,               /**< Upper case letter 'B' */
  VK_C,               /**< Upper case letter 'C' */
  VK_D,               /**< Upper case letter 'D' */
  VK_E,               /**< Upper case letter 'E' */
  VK_F,               /**< Upper case letter 'F' */
  VK_G,               /**< Upper case letter 'G' */
  VK_H,               /**< Upper case letter 'H' */
  VK_I,               /**< Upper case letter 'I' */
  VK_J,               /**< Upper case letter 'J' */
  VK_K,               /**< Upper case letter 'K' */
  VK_L,               /**< Upper case letter 'L' */
  VK_M,               /**< Upper case letter 'M' */
  VK_N,               /**< Upper case letter 'N' */
  VK_O,               /**< Upper case letter 'O' */
  VK_P,               /**< Upper case letter 'P' */
  VK_Q,               /**< Upper case letter 'Q' */
  VK_R,               /**< Upper case letter 'R' */
  VK_S,               /**< Upper case letter 'S' */
  VK_T,               /**< Upper case letter 'T' */
  VK_U,               /**< Upper case letter 'U' */
  VK_V,               /**< Upper case letter 'V' */
  VK_W,               /**< Upper case letter 'W' */
  VK_X,               /**< Upper case letter 'X' */
  VK_Y,               /**< Upper case letter 'Y' */
  VK_Z,               /**< Upper case letter 'Z' */

  VK_GRAVEACCENT,     /**< Grave accent: \` */
  VK_ACUTEACCENT,     /**< Acute accent: ´ */
  VK_QUOTE,           /**< Quote: ' */
  VK_QUOTEDBL,        /**< Double quote: " */
  VK_EQUALS,          /**< Equals: = */
  VK_MINUS,           /**< Minus: - */
  VK_KP_MINUS,        /**< Keypad minus: - */
  VK_PLUS,            /**< Plus: + */
  VK_KP_PLUS,         /**< Keypad plus: + */
  VK_KP_MULTIPLY,     /**< Keypad multiply: * */
  VK_ASTERISK,        /**< Asterisk: * */
  VK_BACKSLASH,       /**< Backslash: \ */
  VK_KP_DIVIDE,       /**< Keypad divide: / */
  VK_SLASH,           /**< Slash: / */
  VK_KP_PERIOD,       /**< Keypad period: . */
  VK_PERIOD,          /**< Period: . */
  VK_COLON,           /**< Colon: : */
  VK_COMMA,           /**< Comma: , */
  VK_SEMICOLON,       /**< Semicolon: ; */
  VK_AMPERSAND,       /**< Ampersand: & */
  VK_VERTICALBAR,     /**< Vertical bar: | */
  VK_HASH,            /**< Hash: # */
  VK_AT,              /**< At: @ */
  VK_CARET,           /**< Caret: ^ */
  VK_DOLLAR,          /**< Dollar: $ */
  VK_POUND,           /**< Pound: £ */
  VK_EURO,            /**< Euro: € */
  VK_PERCENT,         /**< Percent: % */
  VK_EXCLAIM,         /**< Exclamation mark: ! */
  VK_QUESTION,        /**< Question mark: ? */
  VK_LEFTBRACE,       /**< Left brace: { */
  VK_RIGHTBRACE,      /**< Right brace: } */
  VK_LEFTBRACKET,     /**< Left bracket: [ */
  VK_RIGHTBRACKET,    /**< Right bracket: ] */
  VK_LEFTPAREN,       /**< Left parenthesis: ( */
  VK_RIGHTPAREN,      /**< Right parenthesis: ) */
  VK_LESS,            /**< Less: < */
  VK_GREATER,         /**< Greater: > */
  VK_UNDERSCORE,      /**< Underscore: _ */
  VK_DEGREE,          /**< Degree: ° */
  VK_SECTION,         /**< Section: § */
  VK_TILDE,           /**< Tilde: ~ */
  VK_NEGATION,        /**< Negation: ¬ */

  VK_LSHIFT,          /**< Left SHIFT */
  VK_RSHIFT,          /**< Right SHIFT */
  VK_LALT,            /**< Left ALT */
  VK_RALT,            /**< Right ALT */
  VK_LCTRL,           /**< Left CTRL */
  VK_RCTRL,           /**< Right CTRL */
  VK_LGUI,            /**< Left GUI */
  VK_RGUI,            /**< Right GUI */

  VK_ESCAPE,          /**< ESC */

  VK_PRINTSCREEN,     /**< PRINTSCREEN */
  VK_SYSREQ,          /**< SYSREQ */

  VK_INSERT,          /**< INS */
  VK_KP_INSERT,       /**< Keypad INS */
  VK_DELETE,          /**< DEL */
  VK_KP_DELETE,       /**< Keypad DEL */
  VK_BACKSPACE,       /**< Backspace */
  VK_HOME,            /**< HOME */
  VK_KP_HOME,         /**< Keypad HOME */
  VK_END,             /**< END */
  VK_KP_END,          /**< Keypad END */
  VK_PAUSE,           /**< PAUSE */
  VK_BREAK,           /**< CTRL + PAUSE */
  VK_SCROLLLOCK,      /**< SCROLLLOCK */
  VK_NUMLOCK,         /**< NUMLOCK */
  VK_CAPSLOCK,        /**< CAPSLOCK */
  VK_TAB,             /**< TAB */
  VK_RETURN,          /**< RETURN */
  VK_KP_ENTER,        /**< Keypad ENTER */
  VK_APPLICATION,     /**< APPLICATION / MENU key */
  VK_PAGEUP,          /**< PAGEUP */
  VK_KP_PAGEUP,       /**< Keypad PAGEUP */
  VK_PAGEDOWN,        /**< PAGEDOWN */
  VK_KP_PAGEDOWN,     /**< Keypad PAGEDOWN */
  VK_UP,              /**< Cursor UP */
  VK_KP_UP,           /**< Keypad cursor UP  */
  VK_DOWN,            /**< Cursor DOWN */
  VK_KP_DOWN,         /**< Keypad cursor DOWN */
  VK_LEFT,            /**< Cursor LEFT */
  VK_KP_LEFT,         /**< Keypad cursor LEFT */
  VK_RIGHT,           /**< Cursor RIGHT */
  VK_KP_RIGHT,        /**< Keypad cursor RIGHT */
  VK_KP_CENTER,       /**< Keypad CENTER key */

  VK_F1,              /**< F1 function key */
  VK_F2,              /**< F2 function key */
  VK_F3,              /**< F3 function key */
  VK_F4,              /**< F4 function key */
  VK_F5,              /**< F5 function key */
  VK_F6,              /**< F6 function key */
  VK_F7,              /**< F7 function key */
  VK_F8,              /**< F8 function key */
  VK_F9,              /**< F9 function key */
  VK_F10,             /**< F10 function key */
  VK_F11,             /**< F11 function key */
  VK_F12,             /**< F12 function key */
  
  VK_GRAVE_a,         /**< Grave a: à */
  VK_GRAVE_e,         /**< Grave e: è */
  VK_GRAVE_i,         /**< Grave i: ì */
  VK_GRAVE_o,         /**< Grave o: ò */
  VK_GRAVE_u,         /**< Grave u: ù */
  VK_GRAVE_y,         /**< Grave y: ỳ */

  VK_ACUTE_a,         /**< Acute a: á */
  VK_ACUTE_e,         /**< Acute e: é */
  VK_ACUTE_i,         /**< Acute i: í */
  VK_ACUTE_o,         /**< Acute o: ó */
  VK_ACUTE_u,         /**< Acute u: ú */
  VK_ACUTE_y,         /**< Acute y: ý */

  VK_GRAVE_A,		      /**< Grave A: À */
  VK_GRAVE_E,		      /**< Grave E: È */
  VK_GRAVE_I,		      /**< Grave I: Ì */
  VK_GRAVE_O,		      /**< Grave O: Ò */
  VK_GRAVE_U,		      /**< Grave U: Ù */
  VK_GRAVE_Y,         /**< Grave Y: Ỳ */

  VK_ACUTE_A,		      /**< Acute A: Á */
  VK_ACUTE_E,		      /**< Acute E: É */
  VK_ACUTE_I,		      /**< Acute I: Í */
  VK_ACUTE_O,		      /**< Acute O: Ó */
  VK_ACUTE_U,		      /**< Acute U: Ú */
  VK_ACUTE_Y,         /**< Acute Y: Ý */

  VK_UMLAUT_a,        /**< Diaeresis a: ä */
  VK_UMLAUT_e,        /**< Diaeresis e: ë */
  VK_UMLAUT_i,        /**< Diaeresis i: ï */
  VK_UMLAUT_o,        /**< Diaeresis o: ö */
  VK_UMLAUT_u,        /**< Diaeresis u: ü */
  VK_UMLAUT_y,        /**< Diaeresis y: ÿ */

  VK_UMLAUT_A,        /**< Diaeresis A: Ä */
  VK_UMLAUT_E,        /**< Diaeresis E: Ë */
  VK_UMLAUT_I,        /**< Diaeresis I: Ï */
  VK_UMLAUT_O,        /**< Diaeresis O: Ö */
  VK_UMLAUT_U,        /**< Diaeresis U: Ü */
  VK_UMLAUT_Y,        /**< Diaeresis Y: Ÿ */

  VK_CARET_a,		      /**< Caret a: â */
  VK_CARET_e,		      /**< Caret e: ê */
  VK_CARET_i,		      /**< Caret i: î */
  VK_CARET_o,		      /**< Caret o: ô */
  VK_CARET_u,		      /**< Caret u: û */
  VK_CARET_y,         /**< Caret y: ŷ */

  VK_CARET_A,		      /**< Caret A: Â */
  VK_CARET_E,		      /**< Caret E: Ê */
  VK_CARET_I,		      /**< Caret I: Î */
  VK_CARET_O,		      /**< Caret O: Ô */
  VK_CARET_U,		      /**< Caret U: Û */
  VK_CARET_Y,         /**< Caret Y: Ŷ */

  VK_CEDILLA_c,       /**< Cedilla c: ç */
  VK_CEDILLA_C,       /**< Cedilla C: Ç */
  
  VK_TILDE_a,         /**< Lower case tilde a: ã */
  VK_TILDE_o,         /**< Lower case tilde o: õ */
  VK_TILDE_n,		      /**< Lower case tilde n: ñ */

  VK_TILDE_A,         /**< Upper case tilde A: Ã */
  VK_TILDE_O,         /**< Upper case tilde O: Õ */
  VK_TILDE_N,		      /**< Upper case tilde N: Ñ */

  VK_UPPER_a,          /**< Feminine ordinal indicator: ª */
  VK_ESZETT,          /**< Eszett: ß */
  VK_EXCLAIM_INV,     /**< Inverted exclamation mark: ¡ */
  VK_QUESTION_INV,    /**< Inverted question mark: ¿ */
  VK_INTERPUNCT,	    /**< Interpunct: · */
  VK_DIAERESIS,	  	  /**< Diaeresis: ¨ */
  VK_SQUARE,          /**< Superscript two: ² */
  VK_CURRENCY,        /**< Currency sign: ¤ */
  VK_MU,              /**< Micro sign: µ */
  
  VK_aelig,           /**< Lower case ae ligature: æ */
  VK_oslash,          /**< Lower case o with stroke: ø */
  VK_aring,           /**< Lower case a with ring: å */

  VK_AELIG,           /**< Upper case AE ligature: Æ */
  VK_OSLASH,          /**< Upper case O with stroke: Ø */
  VK_ARING,           /**< Upper case A with ring: Å */
  
  // Japanese layout support
  VK_YEN,             /**< Yen sign: ¥ (Japanese layout) */
  VK_MUHENKAN,        /**< Muhenkan key (Japanese layout) */
  VK_HENKAN,          /**< Henkan key (Japanese layout) */
  VK_KATAKANA_HIRAGANA_ROMAJI,  /**< Katakana/Hiragana/Romaji key (Japanese layout) */
  VK_HANKAKU_ZENKAKU_KANJI,     /**< Hankaku/Zenkaku/Kanji key (Japanese layout) */
  VK_SHIFT_0,         /**< SHIFT + 0 (Japanese layout) */

  VK_ASCII,           /**< Specifies an ASCII code. Used when the virtual key is embedded in a VirtualKeyItem structure and VirtualKeyItem::ASCII is valid */
  VK_LAST,            // marks the last virtual key

};


/**
 * @brief Contains a virtual key, its state and the associated scancode
 *
 * @ingroup input
 */
struct VirtualKeyItem {
  VirtualKey vk;              /**< Virtual key */
  uint8_t    down;            /**< 0 = released, 1 = pressed */
  uint8_t    scancode[8];     /**< Keyboard scancode. Zero-terminated if shorter than 8 bytes, otherwise it fills the whole array (e.g. PAUSE, which is 8 bytes long) */
  uint8_t    ASCII;           /**< ASCII value (0 if the virtual key cannot be translated to ASCII) */
  uint8_t    CTRL       : 1;  /**< CTRL key state at the time of this virtual key event */
  uint8_t    LALT       : 1;  /**< LEFT ALT key state at the time of this virtual key event */
  uint8_t    RALT       : 1;  /**< RIGHT ALT key state at the time of this virtual key event */
  uint8_t    SHIFT      : 1;  /**< SHIFT key state at the time of this virtual key event */
  uint8_t    GUI        : 1;  /**< GUI key state at the time of this virtual key event */
  uint8_t    CAPSLOCK   : 1;  /**< CAPSLOCK key state at the time of this virtual key event */
  uint8_t    NUMLOCK    : 1;  /**< NUMLOCK key state at the time of this virtual key event */
  uint8_t    SCROLLLOCK : 1;  /**< SCROLLLOCK key state at the time of this virtual key event */
};



///////////////////////////////////////////////////////////////////////////////////
// Virtual keys helpers

inline bool isSHIFT(VirtualKey value)
{
  return value == VK_LSHIFT || value == VK_RSHIFT;
}


inline bool isALT(VirtualKey value)
{
  return value == VK_LALT || value == VK_RALT;
}


inline bool isCTRL(VirtualKey value)
{
  return value == VK_LCTRL || value == VK_RCTRL;
}


inline bool isGUI(VirtualKey value)
{
  return value == VK_LGUI || value == VK_RGUI;  
}



///////////////////////////////////////////////////////////////////////////////////
// ASCII control characters

#define ASCII_NUL   0x00   // Null
#define ASCII_SOH   0x01   // Start of Heading
#define ASCII_CTRLA 0x01   // CTRL-A
#define ASCII_STX   0x02   // Start of Text
#define ASCII_CTRLB 0x02   // CTRL-B
#define ASCII_ETX   0x03   // End Of Text
#define ASCII_CTRLC 0x03   // CTRL-C
#define ASCII_EOT   0x04   // End Of Transmission
#define ASCII_CTRLD 0x04   // CTRL-D
#define ASCII_ENQ   0x05   // Enquiry
#define ASCII_CTRLE 0x05   // CTRL-E
#define ASCII_ACK   0x06   // Acknowledge
#define ASCII_CTRLF 0x06   // CTRL-F
#define ASCII_BEL   0x07   // Bell
#define ASCII_CTRLG 0x07   // CTRL-G
#define ASCII_BS    0x08   // Backspace
#define ASCII_CTRLH 0x08   // CTRL-H
#define ASCII_HT    0x09   // Horizontal Tab
#define ASCII_TAB   0x09   // Horizontal Tab
#define ASCII_CTRLI 0x09   // CTRL-I
#define ASCII_LF    0x0A   // Line Feed
#define ASCII_CTRLJ 0x0A   // CTRL-J
#define ASCII_VT    0x0B   // Vertical Tab
#define ASCII_CTRLK 0x0B   // CTRL-K
#define ASCII_FF    0x0C   // Form Feed
#define ASCII_CTRLL 0x0C   // CTRL-L
#define ASCII_CR    0x0D   // Carriage Return
#define ASCII_CTRLM 0x0D   // CTRL-M
#define ASCII_SO    0x0E   // Shift Out
#define ASCII_CTRLN 0x0E   // CTRL-N
#define ASCII_SI    0x0F   // Shift In
#define ASCII_CTRLO 0x0F   // CTRL-O
#define ASCII_DLE   0x10   // Data Link Escape
#define ASCII_CTRLP 0x10   // CTRL-P
#define ASCII_DC1   0x11   // Device Control 1
#define ASCII_CTRLQ 0x11   // CTRL-Q
#define ASCII_XON   0x11   // Transmission On
#define ASCII_DC2   0x12   // Device Control 2
#define ASCII_CTRLR 0x12   // CTRL-R
#define ASCII_DC3   0x13   // Device Control 3
#define ASCII_XOFF  0x13   // Transmission Off
#define ASCII_CTRLS 0x13   // CTRL-S
#define ASCII_DC4   0x14   // Device Control 4
#define ASCII_CTRLT 0x14   // CTRL-T
#define ASCII_NAK   0x15   // Negative Acknowledge
#define ASCII_CTRLU 0x15   // CTRL-U
#define ASCII_SYN   0x16   // Synchronous Idle
#define ASCII_CTRLV 0x16   // CTRL-V
#define ASCII_ETB   0x17   // End-of-Transmission-Block
#define ASCII_CTRLW 0x17   // CTRL-W
#define ASCII_CAN   0x18   // Cancel
#define ASCII_CTRLX 0x18   // CTRL-X
#define ASCII_EM    0x19   // End of Medium
#define ASCII_CTRLY 0x19   // CTRL-Y
#define ASCII_SUB   0x1A   // Substitute
#define ASCII_CTRLZ 0x1A   // CTRL-Z
#define ASCII_ESC   0x1B   // Escape
#define ASCII_FS    0x1C   // File Separator
#define ASCII_GS    0x1D   // Group Separator
#define ASCII_RS    0x1E   // Record Separator
#define ASCII_US    0x1F   // Unit Separator
#define ASCII_SPC   0x20   // Space
#define ASCII_DEL   0x7F   // Delete


} // end of namespace


using fabgl::Stream;


