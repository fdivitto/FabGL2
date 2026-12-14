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


#include <string.h>
#include <stdlib.h>

#include "sdkconfig.h"
#include "esp_log.h"
#include "esp_heap_caps.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"

#include "blehidhost.h"
#include "ps2controller.h"

// Bluetooth input needs NimBLE as central (scanning) with the security manager
#if CONFIG_BT_NIMBLE_ENABLED && CONFIG_BT_NIMBLE_ROLE_CENTRAL && CONFIG_BT_NIMBLE_ROLE_OBSERVER && CONFIG_BT_NIMBLE_SECURITY_ENABLE
  #define BLEHID_ENABLED 1
#else
  #define BLEHID_ENABLED 0
#endif

#if BLEHID_ENABLED
  #include "nvs_flash.h"
  #include "esp_bt.h"
  #include "nimble/nimble_port.h"
  #include "nimble/nimble_port_freertos.h"
  #include "host/ble_hs.h"
  #include "host/ble_store.h"
  #if CONFIG_BT_NIMBLE_GATT_SERVER
    #include "services/gap/ble_svc_gap.h"
    #include "services/gatt/ble_svc_gatt.h"
  #endif
  extern "C" void ble_store_config_init(void);
#endif


#pragma GCC optimize ("O2")


namespace fabgl {


static const char * TAG = "BLEHID";

bool BLEHIDHost::s_gamepadEnabled = false;


#if BLEHID_ENABLED



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// HID report descriptor


#define HID_MAX_SERVICES      2
#define HID_MAX_FIELDS        48
#define HID_MAX_REPORTS       16
#define HID_MAX_FIELD_USAGES  8
#define HID_REPORTMAP_MAXSIZE 512

#define HID_REPORTTYPE_INPUT  1   // as in the Report Reference descriptor
#define HID_REPORTTYPE_OUTPUT 2

#define HID_FIELD_VARIABLE    0x01
#define HID_FIELD_RELATIVE    0x02
#define HID_FIELD_CONSTANT    0x04
#define HID_FIELD_GAMEPAD     0x08    // inside a Joystick or Game Pad application collection

#define HID_PAGE_GENERICDESKTOP 0x01
#define HID_PAGE_KEYBOARD       0x07
#define HID_PAGE_LED            0x08
#define HID_PAGE_SIMULATION     0x02
#define HID_PAGE_BUTTON         0x09
#define HID_PAGE_CONSUMER       0x0C

#define HID_USAGE_JOYSTICK    0x04
#define HID_USAGE_GAMEPAD     0x05
#define HID_USAGE_X           0x30
#define HID_USAGE_Y           0x31
#define HID_USAGE_Z           0x32
#define HID_USAGE_RX          0x33
#define HID_USAGE_RY          0x34
#define HID_USAGE_RZ          0x35
#define HID_USAGE_WHEEL       0x38
#define HID_USAGE_HAT         0x39
#define HID_USAGE_DPAD_UP     0x90
#define HID_USAGE_DPAD_DOWN   0x91
#define HID_USAGE_DPAD_RIGHT  0x92
#define HID_USAGE_DPAD_LEFT   0x93

#define HID_USAGE_ACCELERATOR 0xC4    // simulation page: right trigger
#define HID_USAGE_BRAKE       0xC5    // simulation page: left trigger

#define HID_USAGE_AC_HOME     0x0223  // consumer page
#define HID_USAGE_AC_BACK     0x0224


// a main item (Input or Output) of the report descriptor
struct HIDField {
  uint8_t  service;       // HID service instance
  uint8_t  reportID;      // 0 = no report IDs
  uint8_t  type;          // HID_REPORTTYPE_INPUT or HID_REPORTTYPE_OUTPUT
  uint8_t  flags;         // HID_FIELD_...
  uint8_t  size;          // bits per item
  uint8_t  count;         // items
  uint16_t bitPos;        // position in the report (report ID byte excluded)
  uint16_t usagePage;
  uint16_t usageMin;      // range (usageCount = 0)
  uint16_t usageMax;
  uint8_t  usageCount;    // usages listed one by one
  uint16_t usages[HID_MAX_FIELD_USAGES];
  int32_t  logicalMin;
  int32_t  logicalMax;

  // usage of the item 'index' (variable fields) or of the value 'value' (array fields)
  uint16_t usage(int index) const {
    if (usageCount)
      return usages[index < usageCount ? index : usageCount - 1];
    return usageMin + index;
  }

  // the field lists usage 'u'
  bool hasUsage(uint16_t u) const {
    if (usageCount == 0)
      return u >= usageMin && u <= usageMax;
    for (int i = 0; i < usageCount; ++i)
      if (usages[i] == u)
        return true;
    return false;
  }
};


// a Report characteristic of the HID service
struct HIDReport {
  uint8_t  service;
  uint8_t  reportID;
  uint8_t  type;
  uint8_t  properties;
  uint16_t valHandle;
};


struct HIDConnection {
  bool       active;          // connected
  bool       ready;           // reports subscribed
  uint16_t   connHandle;
  ble_addr_t addr;
  char       name[24];
  HIDField * fields;
  int        fieldCount;
  HIDReport  reports[HID_MAX_REPORTS];
  int        reportCount;
  bool       hasKeyboard;
  bool       hasMouse;
  bool       hasGamepad;
  bool       gamepadRightZ;   // right stick on Z/Rz (Rx/Ry are then the triggers), else on Rx/Ry
  int        ledReport;       // index of the LED output report in reports[], -1 = none
};


// HID descriptor parser: fills conn->fields
static void parseReportMap(HIDConnection * conn, int service, uint8_t const * map, int len)
{
  struct Globals {
    uint16_t usagePage;
    int32_t  logicalMin;
    int32_t  logicalMax;
    uint32_t logicalMaxU;   // logical maximum read as unsigned
    uint8_t  reportSize;
    uint8_t  reportCount;
    uint8_t  reportID;
  };
  Globals g = { };
  Globals stack[4];
  int sp = 0;

  // locals
  uint16_t usages[HID_MAX_FIELD_USAGES];
  uint32_t usagePages[HID_MAX_FIELD_USAGES];   // extended usages (page in the high word) or 0
  int      usageCount = 0;
  uint32_t usageMin = 0, usageMax = 0;
  bool     hasRange = false;

  // collections: depth and depth of the Joystick/Game Pad application collection (0 = outside)
  int collectionDepth = 0;
  int gamepadDepth    = 0;

  // bit position of each report ID / type
  struct Pos { uint8_t reportID, type; uint16_t bits; };
  Pos pos[HID_MAX_REPORTS * 2];
  int posCount = 0;

  int i = 0;
  while (i < len) {
    uint8_t prefix = map[i++];
    if (prefix == 0xFE) {
      // long item
      if (i + 1 >= len)
        break;
      i += 2 + map[i];
      continue;
    }
    int size = prefix & 3;
    if (size == 3)
      size = 4;
    if (i + size > len)
      break;
    uint32_t udata = 0;
    for (int b = 0; b < size; ++b)
      udata |= (uint32_t) map[i + b] << (8 * b);
    int32_t sdata = udata;
    if (size == 1)
      sdata = (int8_t) udata;
    else if (size == 2)
      sdata = (int16_t) udata;
    i += size;

    int type = (prefix >> 2) & 3;
    int tag  = prefix >> 4;

    if (type == 0) {
      // main item
      if (tag == 0xA) {
        // Collection
        ++collectionDepth;
        if (udata == 0x01 && !gamepadDepth && usageCount) {
          // application collection: a joystick or a game pad?
          uint32_t page = usagePages[0] ? usagePages[0] : g.usagePage;
          if (page == HID_PAGE_GENERICDESKTOP && (usages[0] == HID_USAGE_JOYSTICK || usages[0] == HID_USAGE_GAMEPAD))
            gamepadDepth = collectionDepth;
        }
      } else if (tag == 0xC) {
        // End Collection
        if (collectionDepth == gamepadDepth)
          gamepadDepth = 0;
        if (collectionDepth > 0)
          --collectionDepth;
      } else if (tag == 0x8 || tag == 0x9) {
        // Input or Output
        uint8_t rtype = (tag == 0x8 ? HID_REPORTTYPE_INPUT : HID_REPORTTYPE_OUTPUT);
        Pos * p = nullptr;
        for (int k = 0; k < posCount; ++k)
          if (pos[k].reportID == g.reportID && pos[k].type == rtype)
            p = &pos[k];
        if (!p && posCount < HID_MAX_REPORTS * 2) {
          p = &pos[posCount++];
          p->reportID = g.reportID;
          p->type     = rtype;
          p->bits     = 0;
        }
        if (p) {
          if (!(udata & 1) && conn->fieldCount < HID_MAX_FIELDS) {
            // not constant (padding)
            HIDField * f = &conn->fields[conn->fieldCount++];
            memset(f, 0, sizeof(HIDField));
            f->service    = service;
            f->reportID   = g.reportID;
            f->type       = rtype;
            f->flags      = ((udata & 2) ? HID_FIELD_VARIABLE : 0) | ((udata & 4) ? HID_FIELD_RELATIVE : 0) |
                            (gamepadDepth ? HID_FIELD_GAMEPAD : 0);
            f->size       = g.reportSize;
            f->count      = g.reportCount;
            f->bitPos     = p->bits;
            f->logicalMin = g.logicalMin;
            // a positive range written with the high bit set (e.g. 0..65535 as 16 bits) is unsigned
            f->logicalMax = (g.logicalMin >= 0 && g.logicalMax < 0) ? (int32_t) g.logicalMaxU : g.logicalMax;
            f->usagePage  = g.usagePage;
            if (hasRange) {
              if (usageMin >> 16)
                f->usagePage = usageMin >> 16;
              f->usageMin = usageMin & 0xFFFF;
              f->usageMax = usageMax & 0xFFFF;
            } else if (usageCount) {
              if (usagePages[0])
                f->usagePage = usagePages[0];
              f->usageCount = usageCount;
              memcpy(f->usages, usages, sizeof(uint16_t) * usageCount);
            }
          }
          p->bits += g.reportSize * g.reportCount;
        }
      }
      // locals are cleared after every main item
      usageCount = 0;
      hasRange   = false;
    } else if (type == 1) {
      // global item
      switch (tag) {
        case 0x0: g.usagePage   = udata; break;
        case 0x1: g.logicalMin  = sdata; break;
        case 0x2: g.logicalMax  = sdata; g.logicalMaxU = udata; break;
        case 0x7: g.reportSize  = udata; break;
        case 0x8: g.reportID    = udata; break;
        case 0x9: g.reportCount = udata; break;
        case 0xA: if (sp < 4) stack[sp++] = g; break;
        case 0xB: if (sp > 0) g = stack[--sp]; break;
      }
    } else if (type == 2) {
      // local item
      switch (tag) {
        case 0x0:
          if (usageCount < HID_MAX_FIELD_USAGES) {
            usages[usageCount]     = udata & 0xFFFF;
            usagePages[usageCount] = (size == 4 ? udata >> 16 : 0);
            ++usageCount;
          }
          break;
        case 0x1: usageMin = udata; hasRange = true; break;
        case 0x2: usageMax = udata; hasRange = true; break;
      }
    }
  }
}


// extracts 'size' bits at 'bitPos' (little endian), sign extended if 'isSigned'
static int32_t getBits(uint8_t const * data, int len, int bitPos, int size, bool isSigned)
{
  uint32_t v = 0;
  for (int b = 0; b < size; ++b) {
    int p = bitPos + b;
    if ((p >> 3) < len && (data[p >> 3] & (1 << (p & 7))))
      v |= 1u << b;
  }
  if (isSigned && size < 32 && (v & (1u << (size - 1))))
    v |= ~0u << size;
  return (int32_t) v;
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// connections


#define MAX_CONNECTIONS  MYNEWT_VAL(BLE_MAX_CONNECTIONS)

// events for the host worker task
enum {
  EVT_SYNC,
  EVT_CONNECTED,
  EVT_DISCONNECTED,
  EVT_SCAN,
  EVT_LEDS,
};

struct HostEvent {
  uint8_t  type;
  uint16_t connHandle;
};


static HIDConnection     s_conns[MAX_CONNECTIONS];
static SemaphoreHandle_t s_mutex     = nullptr;
static QueueHandle_t     s_events    = nullptr;
static uint8_t           s_ownAddrType;
static volatile bool     s_scanning  = false;
static volatile bool     s_connecting = false;
static volatile uint8_t  s_LEDs      = 0;     // bit 0 num, 1 caps, 2 scroll
static BLEGamepadState   s_gamepad;            // state of the gamepad (protected by s_mutex)
static uint16_t          s_gamepadConn = 0xFFFF;  // connection that feeds s_gamepad

// blocking GATT procedures (used only by the worker task)
static SemaphoreHandle_t s_gattDone  = nullptr;
static volatile int      s_gattStatus;
static volatile int      s_encStatus;
static SemaphoreHandle_t s_encDone   = nullptr;
static uint16_t          s_encConn;

// discovery results
struct Chr { uint16_t defHandle, valHandle, uuid; uint8_t properties; };
struct Svc { uint16_t start, end; };
static Svc      s_svcs[HID_MAX_SERVICES];
static int      s_svcCount;
static Chr      s_chrs[24];
static int      s_chrCount;
static uint16_t s_dscHandle[4];
static uint16_t s_dscUUID[4];
static int      s_dscCount;
static uint8_t  s_readBuf[HID_REPORTMAP_MAXSIZE];
static int      s_readLen;


static int gapEvent(ble_gap_event * event, void * arg);


static void postEvent(uint8_t type, uint16_t connHandle = 0)
{
  HostEvent e = { type, connHandle };
  xQueueSendToBack(s_events, &e, 0);
}


static HIDConnection * findConnection(uint16_t connHandle)
{
  for (int i = 0; i < MAX_CONNECTIONS; ++i)
    if (s_conns[i].active && s_conns[i].connHandle == connHandle)
      return &s_conns[i];
  return nullptr;
}


static int activeConnections()
{
  int r = 0;
  for (int i = 0; i < MAX_CONNECTIONS; ++i)
    if (s_conns[i].active)
      ++r;
  return r;
}


// devices still needed: a keyboard and a mouse for the emulators, a gamepad when enabled (a connection still in setup
// counts as each kind)
static void neededDevices(bool * needKeyboard, bool * needMouse, bool * needGamepad)
{
  *needKeyboard = PS2Controller::virtualKeyboard() != nullptr;
  *needMouse    = PS2Controller::virtualMouse() != nullptr;
  *needGamepad  = BLEHIDHost::gamepadEnabled();
  for (int i = 0; i < MAX_CONNECTIONS; ++i)
    if (s_conns[i].active) {
      if (s_conns[i].hasKeyboard || !s_conns[i].ready)
        *needKeyboard = false;
      if (s_conns[i].hasMouse || !s_conns[i].ready)
        *needMouse = false;
      if (s_conns[i].hasGamepad || !s_conns[i].ready)
        *needGamepad = false;
    }
}


// true when the connected devices don't give yet everything needed
static bool needMoreDevices()
{
  bool needKeyboard, needMouse, needGamepad;
  neededDevices(&needKeyboard, &needMouse, &needGamepad);
  return (needKeyboard || needMouse || needGamepad) && activeConnections() < MAX_CONNECTIONS;
}


static void startScan()
{
  if (s_scanning || s_connecting || !needMoreDevices())
    return;
  ble_gap_disc_params params = { };
  params.itvl              = 0x50;   // 50 ms
  params.window            = activeConnections() ? 0x10 : 0x30;   // 10 ms with a device connected, else 30 ms
  params.passive           = 0;      // active: names are often in the scan response
  params.filter_duplicates = 0;
  int rc = ble_gap_disc(s_ownAddrType, BLE_HS_FOREVER, &params, gapEvent, nullptr);
  if (rc == 0 || rc == BLE_HS_EALREADY) {
    if (!s_scanning)
      ESP_LOGI(TAG, "scanning for HID devices");
    s_scanning = true;
  } else
    ESP_LOGE(TAG, "ble_gap_disc failed (%d)", rc);
}


static void stopScan()
{
  if (s_scanning) {
    ble_gap_disc_cancel();
    s_scanning = false;
  }
}


static bool isBonded(ble_addr_t const * addr)
{
  ble_store_key_sec   key = { };
  ble_store_value_sec value;
  key.peer_addr = *addr;
  return ble_store_read_peer_sec(&key, &value) == 0;
}


static bool isConnectedTo(ble_addr_t const * addr)
{
  for (int i = 0; i < MAX_CONNECTIONS; ++i)
    if (s_conns[i].active && ble_addr_cmp(&s_conns[i].addr, addr) == 0)
      return true;
  return false;
}


// an advertising report: connects a bonded device (undirected or directed advertising) or an HID device in pairing
// mode (discoverable)
static void advertisingReceived(ble_gap_disc_desc const * desc)
{
  if (s_connecting || isConnectedTo(&desc->addr))
    return;

  bool connect = false;
  char name[24] = "";

  if (desc->event_type == BLE_HCI_ADV_RPT_EVTYPE_DIR_IND) {
    // a device reconnecting to us: only if still bonded (after forgetDevices() it must be paired again)
    connect = isBonded(&desc->addr);
  } else if (desc->event_type == BLE_HCI_ADV_RPT_EVTYPE_ADV_IND || desc->event_type == BLE_HCI_ADV_RPT_EVTYPE_SCAN_RSP) {
    ble_hs_adv_fields fields;
    if (ble_hs_adv_parse_fields(&fields, desc->data, desc->length_data) != 0)
      return;
    if (fields.name && fields.name_len) {
      int n = fields.name_len < sizeof(name) - 1 ? fields.name_len : sizeof(name) - 1;
      memcpy(name, fields.name, n);
      name[n] = 0;
    }
    if (isBonded(&desc->addr)) {
      connect = true;
    } else {
      // appearance: 0x03C0 generic HID, 0x03C1 keyboard, 0x03C2 mouse, 0x03C3 joystick, 0x03C4 gamepad
      bool isHID = fields.appearance_is_present && fields.appearance >= 0x03C0 && fields.appearance <= 0x03C4;
      for (int i = 0; i < fields.num_uuids16; ++i)
        if (ble_uuid_u16(&fields.uuids16[i].u) == 0x1812)
          isHID = true;
      if (fields.appearance_is_present && (fields.appearance == 0x03C3 || fields.appearance == 0x03C4)) {
        // a joystick or gamepad in pairing mode takes a connection only when a gamepad is needed
        bool needKeyboard, needMouse, needGamepad;
        neededDevices(&needKeyboard, &needMouse, &needGamepad);
        if (!needGamepad)
          isHID = false;
      }
      bool discoverable = fields.flags & (BLE_HS_ADV_F_DISC_LTD | BLE_HS_ADV_F_DISC_GEN);
      connect = isHID && discoverable;
    }
  }

  if (!connect)
    return;

  stopScan();
  ESP_LOGI(TAG, "connecting to %s %02X:%02X:%02X:%02X:%02X:%02X", name,
           desc->addr.val[5], desc->addr.val[4], desc->addr.val[3], desc->addr.val[2], desc->addr.val[1], desc->addr.val[0]);
  s_connecting = true;
  int rc = ble_gap_connect(s_ownAddrType, &desc->addr, 10000, nullptr, gapEvent, nullptr);
  if (rc != 0) {
    ESP_LOGE(TAG, "ble_gap_connect failed (%d)", rc);
    s_connecting = false;
    postEvent(EVT_SCAN);
  } else {
    // keep the name for the new connection
    for (int i = 0; i < MAX_CONNECTIONS; ++i)
      if (!s_conns[i].active) {
        strcpy(s_conns[i].name, name);
        break;
      }
  }
}


// raw value in [lo, hi] -> -32767..32767
static int16_t normalizeAxis(int32_t v, int32_t lo, int32_t hi)
{
  if (hi <= lo)
    return 0;
  if (v <= lo)
    return -32767;
  if (v >= hi)
    return 32767;
  return (int16_t) (((int64_t) (v - lo) * 65534) / ((int64_t) hi - lo) - 32767);
}


// raw value in [lo, hi] -> 0..32767
static uint16_t normalizeTrigger(int32_t v, int32_t lo, int32_t hi)
{
  if (hi <= lo || v <= lo)
    return 0;
  if (v >= hi)
    return 32767;
  return (uint16_t) (((int64_t) (v - lo) * 32767) / ((int64_t) hi - lo));
}


// hat switch value -> BLEGamepadState::dpad bits (8 or 4 positions clockwise from up, out of range = centered)
static uint8_t hatToDPad(int32_t v, int32_t lo, int32_t hi)
{
  static const uint8_t hat8[8] = { GamepadUp, GamepadUp | GamepadRight, GamepadRight, GamepadDown | GamepadRight,
                                   GamepadDown, GamepadDown | GamepadLeft, GamepadLeft, GamepadUp | GamepadLeft };
  static const uint8_t hat4[4] = { GamepadUp, GamepadRight, GamepadDown, GamepadLeft };
  if (v < lo || v > hi)
    return 0;
  if (hi - lo == 3)
    return hat4[v - lo];
  return v - lo < 8 ? hat8[v - lo] : 0;
}


static void gamepadConsumerField(HIDField const * f, uint8_t const * data, int len, BLEGamepadState * state);


// a field of a Joystick/Game Pad collection: updates 'state' (only the values the report contains)
static void gamepadField(HIDConnection const * conn, HIDField const * f, uint8_t const * data, int len, BLEGamepadState * state)
{
  bool isSigned = f->logicalMin < 0;
  if (f->usagePage == HID_PAGE_CONSUMER) {
    gamepadConsumerField(f, data, len, state);
    return;
  }
  if (!(f->flags & HID_FIELD_VARIABLE))
    return;
  if (f->usagePage == HID_PAGE_BUTTON) {
    for (int k = 0; k < f->count; ++k) {
      int b = f->usage(k);
      if (b >= 1 && b <= 32) {
        uint32_t mask = 1u << (b - 1);
        if (getBits(data, len, f->bitPos + k * f->size, f->size, false))
          state->buttons |= mask;
        else
          state->buttons &= ~mask;
      }
    }
  } else if (f->usagePage == HID_PAGE_GENERICDESKTOP) {
    for (int k = 0; k < f->count; ++k) {
      int32_t v = getBits(data, len, f->bitPos + k * f->size, f->size, isSigned);
      int32_t lo = f->logicalMin, hi = f->logicalMax;
      switch (f->usage(k)) {
        case HID_USAGE_X:  state->x = normalizeAxis(v, lo, hi); break;
        case HID_USAGE_Y:  state->y = normalizeAxis(v, lo, hi); break;
        case HID_USAGE_Z:  if (conn->gamepadRightZ) state->rx = normalizeAxis(v, lo, hi); break;
        case HID_USAGE_RZ: if (conn->gamepadRightZ) state->ry = normalizeAxis(v, lo, hi); break;
        case HID_USAGE_RX:
          if (conn->gamepadRightZ)
            state->leftTrigger = normalizeTrigger(v, lo, hi);
          else
            state->rx = normalizeAxis(v, lo, hi);
          break;
        case HID_USAGE_RY:
          if (conn->gamepadRightZ)
            state->rightTrigger = normalizeTrigger(v, lo, hi);
          else
            state->ry = normalizeAxis(v, lo, hi);
          break;
        case HID_USAGE_HAT:
          state->dpad = hatToDPad(v, lo, hi);
          break;
        case HID_USAGE_DPAD_UP:    state->dpad = v ? (state->dpad | GamepadUp)    : (state->dpad & ~GamepadUp);    break;
        case HID_USAGE_DPAD_DOWN:  state->dpad = v ? (state->dpad | GamepadDown)  : (state->dpad & ~GamepadDown);  break;
        case HID_USAGE_DPAD_RIGHT: state->dpad = v ? (state->dpad | GamepadRight) : (state->dpad & ~GamepadRight); break;
        case HID_USAGE_DPAD_LEFT:  state->dpad = v ? (state->dpad | GamepadLeft)  : (state->dpad & ~GamepadLeft);  break;
      }
    }
  } else if (f->usagePage == HID_PAGE_SIMULATION) {
    for (int k = 0; k < f->count; ++k) {
      int32_t v = getBits(data, len, f->bitPos + k * f->size, f->size, isSigned);
      switch (f->usage(k)) {
        case HID_USAGE_BRAKE:       state->leftTrigger  = normalizeTrigger(v, f->logicalMin, f->logicalMax); break;
        case HID_USAGE_ACCELERATOR: state->rightTrigger = normalizeTrigger(v, f->logicalMin, f->logicalMax); break;
      }
    }
  }
}


// a consumer page field of a gamepad (Home, Back): variable (one bit per usage) or array (usage indexes)
static void gamepadConsumerField(HIDField const * f, uint8_t const * data, int len, BLEGamepadState * state)
{
  bool hasHome = false, hasBack = false, home = false, back = false;
  for (int k = 0; k < f->count; ++k) {
    int32_t v = getBits(data, len, f->bitPos + k * f->size, f->size, f->logicalMin < 0);
    if (f->flags & HID_FIELD_VARIABLE) {
      uint16_t u = f->usage(k);
      if (u == HID_USAGE_AC_HOME) {
        hasHome = true;
        home    = v != 0;
      } else if (u == HID_USAGE_AC_BACK) {
        hasBack = true;
        back    = v != 0;
      }
    } else {
      if (v >= f->logicalMin && v <= f->logicalMax) {
        uint16_t u = f->usage(v - f->logicalMin);
        home = home || u == HID_USAGE_AC_HOME;
        back = back || u == HID_USAGE_AC_BACK;
      }
    }
  }
  if (!(f->flags & HID_FIELD_VARIABLE)) {
    // an array field reports only the usages it can contain
    hasHome = f->hasUsage(HID_USAGE_AC_HOME);
    hasBack = f->hasUsage(HID_USAGE_AC_BACK);
  }
  if (hasHome)
    state->home = home;
  if (hasBack)
    state->back = back;
}


// an input report: decoded and sent to the keyboard and/or mouse emulator, gamepad fields update s_gamepad
static void inputReport(HIDConnection * conn, HIDReport const * report, uint8_t const * data, int len)
{
  uint8_t modifiers = 0;
  uint8_t keys[16];
  int     keyCount  = 0;
  bool    isKeyboard = false;
  bool    rollOver   = false;

  int  buttons = 0;
  int  dx = 0, dy = 0, wheel = 0;
  bool isMouse = false;

  for (int fi = 0; fi < conn->fieldCount; ++fi) {
    HIDField const * f = &conn->fields[fi];
    if (f->service != report->service || f->reportID != report->reportID || f->type != HID_REPORTTYPE_INPUT)
      continue;
    bool isSigned = f->logicalMin < 0;
    if (f->flags & HID_FIELD_GAMEPAD) {
      if (conn->connHandle == s_gamepadConn)
        gamepadField(conn, f, data, len, &s_gamepad);
      continue;
    }
    if (f->usagePage == HID_PAGE_CONSUMER && conn->connHandle == s_gamepadConn) {
      gamepadConsumerField(f, data, len, &s_gamepad);
      continue;
    }
    if (f->usagePage == HID_PAGE_KEYBOARD) {
      isKeyboard = true;
      for (int k = 0; k < f->count; ++k) {
        int32_t v = getBits(data, len, f->bitPos + k * f->size, f->size, isSigned);
        if (f->flags & HID_FIELD_VARIABLE) {
          if (v) {
            uint16_t u = f->usage(k);
            if (u >= 0xE0 && u <= 0xE7)
              modifiers |= 1 << (u - 0xE0);
            else if (keyCount < (int) sizeof(keys))
              keys[keyCount++] = u;
          }
        } else {
          uint16_t u = f->usage(v - f->logicalMin);
          if (u == 0x01)
            rollOver = true;
          else if (u >= 0xE0 && u <= 0xE7)
            modifiers |= 1 << (u - 0xE0);
          else if (u > 0x03 && keyCount < (int) sizeof(keys))
            keys[keyCount++] = u;
        }
      }
    } else if (f->usagePage == HID_PAGE_BUTTON && (f->flags & HID_FIELD_VARIABLE)) {
      isMouse = true;
      for (int k = 0; k < f->count; ++k) {
        int b = f->usage(k);   // 1 = left, 2 = right, 3 = middle
        if (b >= 1 && b <= 3 && getBits(data, len, f->bitPos + k * f->size, f->size, false))
          buttons |= 1 << (b - 1);
      }
    } else if (f->usagePage == HID_PAGE_GENERICDESKTOP && (f->flags & HID_FIELD_VARIABLE) && (f->flags & HID_FIELD_RELATIVE)) {
      for (int k = 0; k < f->count; ++k) {
        int32_t v = getBits(data, len, f->bitPos + k * f->size, f->size, isSigned);
        switch (f->usage(k)) {
          case HID_USAGE_X:     dx = v;    isMouse = true; break;
          case HID_USAGE_Y:     dy = v;    isMouse = true; break;
          case HID_USAGE_WHEEL: wheel = v; isMouse = true; break;
        }
      }
    }
  }

  if (isKeyboard && !rollOver) {
    if (auto kbd = PS2Controller::virtualKeyboard())
      kbd->setKeys(modifiers, keys, keyCount);
  }
  if (isMouse) {
    if (auto mouse = PS2Controller::virtualMouse())
      mouse->report(buttons, dx, dy, wheel);
  }
}


// builds and sends the LED output report to a keyboard
static void sendLEDs(HIDConnection * conn)
{
  if (!conn->ready || conn->ledReport < 0)
    return;
  HIDReport const * report = &conn->reports[conn->ledReport];
  uint8_t data[8] = { };
  int     len     = 0;
  for (int fi = 0; fi < conn->fieldCount; ++fi) {
    HIDField const * f = &conn->fields[fi];
    if (f->service != report->service || f->reportID != report->reportID || f->type != HID_REPORTTYPE_OUTPUT)
      continue;
    for (int k = 0; k < f->count; ++k) {
      int p = f->bitPos + k * f->size;
      if ((p >> 3) >= (int) sizeof(data))
        continue;
      len = (p >> 3) + 1 > len ? (p >> 3) + 1 : len;
      if (f->usagePage != HID_PAGE_LED || !(f->flags & HID_FIELD_VARIABLE))
        continue;
      uint16_t u = f->usage(k);
      bool on = (u == 1 && (s_LEDs & 1)) || (u == 2 && (s_LEDs & 2)) || (u == 3 && (s_LEDs & 4));
      if (on)
        data[p >> 3] |= 1 << (p & 7);
    }
  }
  if (len == 0)
    return;
  if (report->properties & BLE_GATT_CHR_PROP_WRITE_NO_RSP)
    ble_gattc_write_no_rsp_flat(conn->connHandle, report->valHandle, data, len);
  else
    ble_gattc_write_flat(conn->connHandle, report->valHandle, data, len, nullptr, nullptr);
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// GAP events (NimBLE host task)


static int gapEvent(ble_gap_event * event, void * arg)
{
  switch (event->type) {

    case BLE_GAP_EVENT_DISC:
      advertisingReceived(&event->disc);
      break;

    case BLE_GAP_EVENT_DISC_COMPLETE:
      s_scanning = false;
      break;

    case BLE_GAP_EVENT_CONNECT:
      s_connecting = false;
      if (event->connect.status == 0) {
        ble_gap_conn_desc desc;
        ble_gap_conn_find(event->connect.conn_handle, &desc);
        BLEHIDHost::lock();
        for (int i = 0; i < MAX_CONNECTIONS; ++i)
          if (!s_conns[i].active) {
            HIDConnection * conn = &s_conns[i];
            conn->active      = true;
            conn->ready       = false;
            conn->connHandle  = event->connect.conn_handle;
            conn->addr        = desc.peer_id_addr;
            conn->fieldCount  = 0;
            conn->reportCount = 0;
            conn->hasKeyboard = false;
            conn->hasMouse    = false;
            conn->hasGamepad  = false;
            conn->gamepadRightZ = false;
            conn->ledReport   = -1;
            break;
          }
        BLEHIDHost::unlock();
        ble_gattc_exchange_mtu(event->connect.conn_handle, nullptr, nullptr);
        postEvent(EVT_CONNECTED, event->connect.conn_handle);
      } else {
        ESP_LOGW(TAG, "connection failed (%d)", event->connect.status);
        postEvent(EVT_SCAN);
      }
      break;

    case BLE_GAP_EVENT_DISCONNECT:
    {
      ESP_LOGI(TAG, "disconnected, reason 0x%03X", event->disconnect.reason);
      // NimBLE reports a link that fails while it reads the remote features/version (e.g. 0x23E) only with this
      // event, without BLE_GAP_EVENT_CONNECT: end the connection attempt here, or scanning never restarts
      if (!ble_gap_conn_active())
        s_connecting = false;
      BLEHIDHost::lock();
      HIDConnection * conn = findConnection(event->disconnect.conn.conn_handle);
      if (conn) {
        // releases keys and buttons of the device
        if (conn->hasKeyboard)
          if (auto kbd = PS2Controller::virtualKeyboard())
            kbd->releaseAll();
        if (conn->hasMouse)
          if (auto mouse = PS2Controller::virtualMouse())
            mouse->releaseAll();
        if (conn->connHandle == s_gamepadConn) {
          memset(&s_gamepad, 0, sizeof(s_gamepad));
          s_gamepadConn = 0xFFFF;
        }
        conn->active = false;
        if (conn->ready) {
          // during the setup the worker task owns the fields
          free(conn->fields);
          conn->fields = nullptr;
        }
        conn->ready = false;
      }
      BLEHIDHost::unlock();
      if (s_encConn == event->disconnect.conn.conn_handle) {
        s_encStatus = BLE_HS_ENOTCONN;
        xSemaphoreGive(s_encDone);
      }
      postEvent(EVT_DISCONNECTED, event->disconnect.conn.conn_handle);
      break;
    }

    case BLE_GAP_EVENT_ENC_CHANGE:
      if (event->enc_change.conn_handle == s_encConn) {
        s_encStatus = event->enc_change.status;
        xSemaphoreGive(s_encDone);
      }
      break;

    case BLE_GAP_EVENT_REPEAT_PAIRING:
    {
      // the device lost our keys (paired again): delete the old bond and pair again
      ble_gap_conn_desc desc;
      if (ble_gap_conn_find(event->repeat_pairing.conn_handle, &desc) == 0)
        ble_store_util_delete_peer(&desc.peer_id_addr);
      return BLE_GAP_REPEAT_PAIRING_RETRY;
    }

    case BLE_GAP_EVENT_PASSKEY_ACTION:
      if (event->passkey.params.action == BLE_SM_IOACT_NUMCMP) {
        ble_sm_io io = { };
        io.action        = BLE_SM_IOACT_NUMCMP;
        io.numcmp_accept = 1;
        ble_sm_inject_io(event->passkey.conn_handle, &io);
      } else
        ESP_LOGW(TAG, "passkey action %d not supported", event->passkey.params.action);
      break;

    case BLE_GAP_EVENT_NOTIFY_RX:
    {
      BLEHIDHost::lock();
      HIDConnection * conn = findConnection(event->notify_rx.conn_handle);
      if (conn && conn->ready) {
        for (int r = 0; r < conn->reportCount; ++r)
          if (conn->reports[r].valHandle == event->notify_rx.attr_handle && conn->reports[r].type == HID_REPORTTYPE_INPUT) {
            uint8_t  data[64];
            uint16_t len = 0;
            ble_hs_mbuf_to_flat(event->notify_rx.om, data, sizeof(data), &len);
            inputReport(conn, &conn->reports[r], data, len);
            break;
          }
      }
      BLEHIDHost::unlock();
      break;
    }

    default:
      break;
  }
  return 0;
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// blocking GATT procedures (worker task)


#define GATT_TIMEOUT_MS 5000


static bool gattWait()
{
  if (xSemaphoreTake(s_gattDone, pdMS_TO_TICKS(GATT_TIMEOUT_MS)) != pdTRUE)
    return false;
  return s_gattStatus == 0;
}


static int svcCallback(uint16_t connHandle, ble_gatt_error const * error, ble_gatt_svc const * svc, void * arg)
{
  if (error->status == 0) {
    if (s_svcCount < HID_MAX_SERVICES) {
      s_svcs[s_svcCount].start = svc->start_handle;
      s_svcs[s_svcCount].end   = svc->end_handle;
      ++s_svcCount;
    }
  } else {
    s_gattStatus = (error->status == BLE_HS_EDONE ? 0 : error->status);
    xSemaphoreGive(s_gattDone);
  }
  return 0;
}


static int chrCallback(uint16_t connHandle, ble_gatt_error const * error, ble_gatt_chr const * chr, void * arg)
{
  if (error->status == 0) {
    if (s_chrCount < (int) (sizeof(s_chrs) / sizeof(s_chrs[0])) && chr->uuid.u.type == BLE_UUID_TYPE_16) {
      s_chrs[s_chrCount].defHandle  = chr->def_handle;
      s_chrs[s_chrCount].valHandle  = chr->val_handle;
      s_chrs[s_chrCount].uuid       = ble_uuid_u16(&chr->uuid.u);
      s_chrs[s_chrCount].properties = chr->properties;
      ++s_chrCount;
    }
  } else {
    s_gattStatus = (error->status == BLE_HS_EDONE ? 0 : error->status);
    xSemaphoreGive(s_gattDone);
  }
  return 0;
}


static int dscCallback(uint16_t connHandle, ble_gatt_error const * error, uint16_t chrValHandle, ble_gatt_dsc const * dsc, void * arg)
{
  if (error->status == 0) {
    if (s_dscCount < 4 && dsc->uuid.u.type == BLE_UUID_TYPE_16) {
      s_dscHandle[s_dscCount] = dsc->handle;
      s_dscUUID[s_dscCount]   = ble_uuid_u16(&dsc->uuid.u);
      ++s_dscCount;
    }
  } else {
    s_gattStatus = (error->status == BLE_HS_EDONE ? 0 : error->status);
    xSemaphoreGive(s_gattDone);
  }
  return 0;
}


// read and long read
static int readCallback(uint16_t connHandle, ble_gatt_error const * error, ble_gatt_attr * attr, void * arg)
{
  bool longRead = (arg != nullptr);
  if (error->status == 0 && attr) {
    uint16_t len = OS_MBUF_PKTLEN(attr->om);
    if (attr->offset + len <= (int) sizeof(s_readBuf)) {
      ble_hs_mbuf_to_flat(attr->om, s_readBuf + attr->offset, len, nullptr);
      if (attr->offset + len > s_readLen)
        s_readLen = attr->offset + len;
    }
    if (!longRead) {
      s_gattStatus = 0;
      xSemaphoreGive(s_gattDone);
    }
  } else {
    s_gattStatus = (error->status == BLE_HS_EDONE ? 0 : error->status);
    xSemaphoreGive(s_gattDone);
  }
  return 0;
}


static int writeCallback(uint16_t connHandle, ble_gatt_error const * error, ble_gatt_attr * attr, void * arg)
{
  s_gattStatus = error->status;
  xSemaphoreGive(s_gattDone);
  return 0;
}


static bool gattRead(uint16_t connHandle, uint16_t handle, bool longRead)
{
  s_readLen = 0;
  int rc = longRead ? ble_gattc_read_long(connHandle, handle, 0, readCallback, (void *) 1)
                    : ble_gattc_read(connHandle, handle, readCallback, nullptr);
  return rc == 0 && gattWait();
}


static bool gattWrite(uint16_t connHandle, uint16_t handle, void const * data, int len)
{
  return ble_gattc_write_flat(connHandle, handle, data, len, writeCallback, nullptr) == 0 && gattWait();
}



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// connection setup (worker task)


#define UUID_HID_SERVICE     0x1812
#define UUID_REPORT_MAP      0x2A4B
#define UUID_REPORT          0x2A4D
#define UUID_PROTOCOL_MODE   0x2A4E
#define UUID_REPORT_REF      0x2908
#define UUID_CCCD            0x2902


// encryption (pairing the first time), HID service discovery, report map, subscriptions
static bool setupConnection(uint16_t connHandle)
{
  // security
  ble_gap_conn_desc desc;
  if (ble_gap_conn_find(connHandle, &desc) != 0)
    return false;
  bool bonded = desc.sec_state.bonded;
  if (!desc.sec_state.encrypted) {
    s_encConn = connHandle;
    xSemaphoreTake(s_encDone, 0);
    int rc = ble_gap_security_initiate(connHandle);
    if (rc != 0 && rc != BLE_HS_EALREADY) {
      ESP_LOGE(TAG, "security initiate failed (%d)", rc);
      return false;
    }
    if (xSemaphoreTake(s_encDone, pdMS_TO_TICKS(30000)) != pdTRUE || s_encStatus != 0) {
      ESP_LOGW(TAG, "encryption failed (%d)", s_encStatus);
      s_encConn = 0xFFFF;
      if (bonded || isBonded(&desc.peer_id_addr)) {
        // the device probably lost our keys: forget it, it will be paired again in pairing mode
        ble_store_util_delete_peer(&desc.peer_id_addr);
      }
      return false;
    }
    s_encConn = 0xFFFF;
    ble_gap_conn_find(connHandle, &desc);
    ESP_LOGI(TAG, "encrypted (%s)", desc.sec_state.bonded ? "bonded" : "not bonded");
  }

  // HID services
  s_svcCount = 0;
  ble_uuid16_t hidUUID = BLE_UUID16_INIT(UUID_HID_SERVICE);
  if (ble_gattc_disc_svc_by_uuid(connHandle, &hidUUID.u, svcCallback, nullptr) != 0 || !gattWait() || s_svcCount == 0) {
    ESP_LOGE(TAG, "HID service not found");
    return false;
  }

  BLEHIDHost::lock();
  HIDConnection * conn = findConnection(connHandle);
  if (conn) {
    free(conn->fields);
    conn->fields     = (HIDField *) malloc(sizeof(HIDField) * HID_MAX_FIELDS);
    conn->fieldCount = 0;
  }
  BLEHIDHost::unlock();
  if (!conn || !conn->fields)
    return false;

  int svcCount = s_svcCount;
  Svc svcs[HID_MAX_SERVICES];
  memcpy(svcs, s_svcs, sizeof(svcs));

  for (int s = 0; s < svcCount; ++s) {

    // characteristics
    s_chrCount = 0;
    if (ble_gattc_disc_all_chrs(connHandle, svcs[s].start, svcs[s].end, chrCallback, nullptr) != 0 || !gattWait())
      return false;
    int chrCount = s_chrCount;
    Chr chrs[24];
    memcpy(chrs, s_chrs, sizeof(Chr) * chrCount);

    for (int c = 0; c < chrCount; ++c) {
      Chr const * chr = &chrs[c];
      uint16_t endHandle = (c + 1 < chrCount ? chrs[c + 1].defHandle - 1 : svcs[s].end);

      if (chr->uuid == UUID_REPORT_MAP) {

        if (!gattRead(connHandle, chr->valHandle, true)) {
          ESP_LOGE(TAG, "report map read failed (%d)", s_gattStatus);
          return false;
        }
        ESP_LOGI(TAG, "report map, %d bytes", s_readLen);
        ESP_LOG_BUFFER_HEX_LEVEL(TAG, s_readBuf, s_readLen, ESP_LOG_DEBUG);
        BLEHIDHost::lock();
        parseReportMap(conn, s, s_readBuf, s_readLen);
        BLEHIDHost::unlock();

      } else if (chr->uuid == UUID_PROTOCOL_MODE) {

        // report protocol (it is the default after the connection, some devices need it anyway)
        uint8_t mode = 1;
        ble_gattc_write_no_rsp_flat(connHandle, chr->valHandle, &mode, 1);

      } else if (chr->uuid == UUID_REPORT) {

        s_dscCount = 0;
        if (endHandle > chr->valHandle) {
          if (ble_gattc_disc_all_dscs(connHandle, chr->valHandle, endHandle, dscCallback, nullptr) != 0 || !gattWait())
            return false;
        }
        int dscCount = s_dscCount;
        uint16_t dscHandle[4], dscUUID[4];
        memcpy(dscHandle, s_dscHandle, sizeof(dscHandle));
        memcpy(dscUUID, s_dscUUID, sizeof(dscUUID));

        uint8_t reportID = 0, reportType = 0;
        uint16_t cccd = 0;
        for (int d = 0; d < dscCount; ++d) {
          if (dscUUID[d] == UUID_REPORT_REF && gattRead(connHandle, dscHandle[d], false) && s_readLen >= 2) {
            reportID   = s_readBuf[0];
            reportType = s_readBuf[1];
          } else if (dscUUID[d] == UUID_CCCD)
            cccd = dscHandle[d];
        }

        if (conn->reportCount < HID_MAX_REPORTS && (reportType == HID_REPORTTYPE_INPUT || reportType == HID_REPORTTYPE_OUTPUT)) {
          HIDReport * report  = &conn->reports[conn->reportCount++];
          report->service     = s;
          report->reportID    = reportID;
          report->type        = reportType;
          report->properties  = chr->properties;
          report->valHandle   = chr->valHandle;
          if (reportType == HID_REPORTTYPE_INPUT && cccd) {
            uint16_t notify = 1;
            if (!gattWrite(connHandle, cccd, &notify, 2))
              ESP_LOGW(TAG, "subscription of report %d failed (%d)", reportID, s_gattStatus);
          }
        }

      }
    }
  }

  // what is it?
  BLEHIDHost::lock();
  if (!conn->active || conn->connHandle != connHandle) {
    // disconnected during the setup
    BLEHIDHost::unlock();
    return false;
  }
  for (int r = 0; r < conn->reportCount; ++r) {
    HIDReport const * report = &conn->reports[r];
    for (int fi = 0; fi < conn->fieldCount; ++fi) {
      HIDField const * f = &conn->fields[fi];
      if (f->service != report->service || f->reportID != report->reportID || f->type != report->type)
        continue;
      if (report->type == HID_REPORTTYPE_INPUT && (f->flags & HID_FIELD_GAMEPAD)) {
        conn->hasGamepad = true;
        if (f->usagePage == HID_PAGE_GENERICDESKTOP)
          for (int k = 0; k < f->count; ++k)
            if (f->usage(k) == HID_USAGE_Z || f->usage(k) == HID_USAGE_RZ)
              conn->gamepadRightZ = true;
        continue;
      }
      if (report->type == HID_REPORTTYPE_INPUT && f->usagePage == HID_PAGE_KEYBOARD)
        conn->hasKeyboard = true;
      if (report->type == HID_REPORTTYPE_INPUT && f->usagePage == HID_PAGE_GENERICDESKTOP && (f->flags & HID_FIELD_RELATIVE))
        conn->hasMouse = true;
      if (report->type == HID_REPORTTYPE_OUTPUT && f->usagePage == HID_PAGE_LED)
        conn->ledReport = r;
    }
  }
  if (conn->hasGamepad && s_gamepadConn == 0xFFFF) {
    // the first gamepad feeds the state
    s_gamepadConn = connHandle;
    memset(&s_gamepad, 0, sizeof(s_gamepad));
    s_gamepad.connected = true;
  }
  conn->ready = true;
  BLEHIDHost::unlock();

  ESP_LOGI(TAG, "%s ready:%s%s%s, %d reports, %d fields", conn->name, conn->hasKeyboard ? " keyboard" : "",
           conn->hasMouse ? " mouse" : "", conn->hasGamepad ? " gamepad" : "", conn->reportCount, conn->fieldCount);
  ESP_LOGI(TAG, "free internal RAM %d bytes, largest block %d", heap_caps_get_free_size(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL),
           heap_caps_get_largest_free_block(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL));

  // current LED state
  sendLEDs(conn);

  return true;
}


static void workerTask(void * arg)
{
  while (true) {
    HostEvent e;
    xQueueReceive(s_events, &e, portMAX_DELAY);
    switch (e.type) {

      case EVT_SYNC:
        ble_hs_id_infer_auto(0, &s_ownAddrType);
        startScan();
        break;

      case EVT_CONNECTED:
        if (!setupConnection(e.connHandle)) {
          ESP_LOGW(TAG, "device setup failed, disconnecting");
          ble_gap_terminate(e.connHandle, BLE_ERR_REM_USER_CONN_TERM);
        } else
          startScan();
        break;

      case EVT_DISCONNECTED:
      case EVT_SCAN:
        startScan();
        break;

      case EVT_LEDS:
        BLEHIDHost::lock();
        for (int i = 0; i < MAX_CONNECTIONS; ++i)
          if (s_conns[i].active)
            sendLEDs(&s_conns[i]);
        BLEHIDHost::unlock();
        break;
    }
  }
}


static void hostSynced()
{
  postEvent(EVT_SYNC);
}


static void hostReset(int reason)
{
  ESP_LOGE(TAG, "host reset, reason %d", reason);
}


static void hostTask(void * arg)
{
  nimble_port_run();   // returns when nimble_port_stop() is called
  nimble_port_freertos_deinit();
}


#endif  // BLEHID_ENABLED



////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// BLEHIDHost


bool BLEHIDHost::begin()
{
  #if BLEHID_ENABLED

  if (s_mutex)
    return true;

  s_mutex    = xSemaphoreCreateRecursiveMutex();
  s_events   = xQueueCreate(8, sizeof(HostEvent));
  s_gattDone = xSemaphoreCreateBinary();
  s_encDone  = xSemaphoreCreateBinary();
  s_encConn  = 0xFFFF;
  memset(s_conns, 0, sizeof(s_conns));

  ESP_LOGI(TAG, "free internal RAM before Bluetooth %d bytes", heap_caps_get_free_size(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL));

  // NimBLE uses NVS (bonds), the application may have already initialized it
  if (nvs_flash_init() == ESP_ERR_NVS_NO_FREE_PAGES) {
    nvs_flash_erase();
    nvs_flash_init();
  }

  // classic Bluetooth is not used
  esp_bt_controller_mem_release(ESP_BT_MODE_CLASSIC_BT);

  if (nimble_port_init() != ESP_OK) {
    ESP_LOGE(TAG, "nimble_port_init failed (BLEMIDI already running?)");
    return false;
  }

  // the radio calibration may restart a PS/2 mouse (Bluetooth fallback with PS/2 devices and gamepads)
  PS2Controller::recoverMouse();

  ble_hs_cfg.sync_cb         = hostSynced;
  ble_hs_cfg.reset_cb        = hostReset;
  ble_hs_cfg.store_status_cb = ble_store_util_status_rr;

  // Just Works pairing with bonding, keys distributed both ways (the identity key resolves random private addresses)
  ble_hs_cfg.sm_io_cap         = BLE_HS_IO_NO_INPUT_OUTPUT;
  ble_hs_cfg.sm_bonding        = 1;
  ble_hs_cfg.sm_mitm           = 0;
  ble_hs_cfg.sm_sc             = 1;
  ble_hs_cfg.sm_our_key_dist   = BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID;
  ble_hs_cfg.sm_their_key_dist = BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID;

  // GATT server with the GAP and GATT services: HID devices read them (an unanswered ATT request disconnects the
  // device after 30 seconds)
  #if CONFIG_BT_NIMBLE_GATT_SERVER
  ble_svc_gap_init();
  ble_svc_gatt_init();
  ble_svc_gap_device_name_set("FabGL");
  #endif

  ble_store_config_init();

  xTaskCreatePinnedToCore(workerTask, "blehid", 3072, nullptr, 5, nullptr, 0);
  nimble_port_freertos_init(hostTask);

  return true;

  #else

  ESP_LOGE(TAG, "Bluetooth input needs NimBLE with the central role (components/fabgl/sdkconfig.bluetooth)");
  return false;

  #endif
}


int BLEHIDHost::connectedDevices()
{
  int r = 0;
  #if BLEHID_ENABLED
  if (s_mutex) {
    lock();
    for (int i = 0; i < MAX_CONNECTIONS; ++i)
      if (s_conns[i].active && s_conns[i].ready)
        ++r;
    unlock();
  }
  #endif
  return r;
}


void BLEHIDHost::forgetDevices()
{
  #if BLEHID_ENABLED
  if (s_mutex) {
    ble_store_clear();
    lock();
    for (int i = 0; i < MAX_CONNECTIONS; ++i)
      if (s_conns[i].active)
        ble_gap_terminate(s_conns[i].connHandle, BLE_ERR_REM_USER_CONN_TERM);
    unlock();
  }
  #endif
}


void BLEHIDHost::setKeyboardLEDs(bool numLock, bool capsLock, bool scrollLock)
{
  #if BLEHID_ENABLED
  // the caller may hold the keyboard emulator lock: the worker task sends the report
  s_LEDs = (numLock ? 1 : 0) | (capsLock ? 2 : 0) | (scrollLock ? 4 : 0);
  if (s_events)
    postEvent(EVT_LEDS);
  #endif
}


void BLEHIDHost::setGamepadEnabled(bool value)
{
  s_gamepadEnabled = value;
  #if BLEHID_ENABLED
  if (s_events && value)
    postEvent(EVT_SCAN);   // the host is running: look for a gamepad
  #endif
}


bool BLEHIDHost::getGamepadState(BLEGamepadState * state)
{
  memset(state, 0, sizeof(BLEGamepadState));
  #if BLEHID_ENABLED
  if (s_mutex) {
    lock();
    *state = s_gamepad;
    unlock();
  }
  #endif
  return state->connected;
}


void BLEHIDHost::lock()
{
  #if BLEHID_ENABLED
  if (s_mutex)
    xSemaphoreTakeRecursive(s_mutex, portMAX_DELAY);
  #endif
}


void BLEHIDHost::unlock()
{
  #if BLEHID_ENABLED
  if (s_mutex)
    xSemaphoreGiveRecursive(s_mutex);
  #endif
}



} // end of namespace
