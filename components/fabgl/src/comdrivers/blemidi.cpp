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

#include "sdkconfig.h"
#include "esp_log.h"

#include "blemidi.h"
#include "ps2controller.h"

#if CONFIG_BT_NIMBLE_ENABLED
  #include "nvs_flash.h"
  #include "esp_bt.h"
  #include "nimble/nimble_port.h"
  #include "nimble/nimble_port_freertos.h"
  #include "host/ble_hs.h"
  #include "services/gap/ble_svc_gap.h"
  #include "services/gatt/ble_svc_gatt.h"
#endif



namespace fabgl {


static const char * TAG = "BLEMIDI";

static BLEMIDI * s_instance = nullptr;


#if CONFIG_BT_NIMBLE_ENABLED


// BLE-MIDI service 03B80E5A-EDE8-4B33-A751-6CE34EC4C700
static const ble_uuid128_t MIDI_SERVICE_UUID = BLE_UUID128_INIT(0x00, 0xC7, 0xC4, 0x4E, 0xE3, 0x6C, 0x51, 0xA7,
                                                                 0x33, 0x4B, 0xE8, 0xED, 0x5A, 0x0E, 0xB8, 0x03);

// BLE-MIDI I/O characteristic 7772E5DB-3868-4112-A1A9-F2669D106BF3
static const ble_uuid128_t MIDI_CHAR_UUID = BLE_UUID128_INIT(0xF3, 0x6B, 0x10, 0x9D, 0x66, 0xF2, 0xA9, 0xA1,
                                                              0x12, 0x41, 0x68, 0x38, 0xDB, 0xE5, 0x72, 0x77);

static uint16_t          s_charHandle;
static uint8_t           s_ownAddrType;
static ble_gatt_chr_def  s_chars[2];
static ble_gatt_svc_def  s_services[2];


static void startAdvertising();


// MIDI characteristic: the central writes MIDI packets, a read returns an empty payload (BLE-MIDI specification)
static int characteristicAccess(uint16_t connHandle, uint16_t attrHandle, ble_gatt_access_ctxt * ctxt, void * arg)
{
  if (ctxt->op == BLE_GATT_ACCESS_OP_WRITE_CHR && s_instance) {
    uint8_t  packet[256];   // a write fits in the ATT MTU (at most 251 on the ESP32)
    uint16_t len = 0;
    if (ble_hs_mbuf_to_flat(ctxt->om, packet, sizeof(packet), &len) == 0)
      s_instance->packetReceived(packet, len);
  }
  return 0;
}


static int gapEvent(ble_gap_event * event, void * arg)
{
  switch (event->type) {
    case BLE_GAP_EVENT_CONNECT:
      if (event->connect.status == 0) {
        ESP_LOGI(TAG, "connected");
        if (s_instance)
          s_instance->setConnected(true);
      } else
        startAdvertising();
      break;
    case BLE_GAP_EVENT_DISCONNECT:
      ESP_LOGI(TAG, "disconnected, reason 0x%03X", event->disconnect.reason);
      if (s_instance)
        s_instance->setConnected(false);
      startAdvertising();
      break;
    case BLE_GAP_EVENT_ADV_COMPLETE:
      startAdvertising();
      break;
    default:
      break;
  }
  return 0;
}


// advertising data: flags + MIDI service UUID (21 of 31 bytes), scan response: device name
static void startAdvertising()
{
  ble_hs_adv_fields fields = { };
  fields.flags                = BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP;
  fields.uuids128             = (ble_uuid128_t *) &MIDI_SERVICE_UUID;
  fields.num_uuids128         = 1;
  fields.uuids128_is_complete = 1;
  ble_gap_adv_set_fields(&fields);

  ble_hs_adv_fields response = { };
  const char * name = ble_svc_gap_device_name();
  response.name             = (uint8_t *) name;
  response.name_len         = strlen(name);
  response.name_is_complete = 1;
  ble_gap_adv_rsp_set_fields(&response);

  ble_gap_adv_params params = { };
  params.conn_mode = BLE_GAP_CONN_MODE_UND;
  params.disc_mode = BLE_GAP_DISC_MODE_GEN;
  int rc = ble_gap_adv_start(s_ownAddrType, nullptr, BLE_HS_FOREVER, &params, gapEvent, nullptr);
  if (rc != 0 && rc != BLE_HS_EALREADY)
    ESP_LOGE(TAG, "ble_gap_adv_start failed (%d)", rc);
}


static void hostSynced()
{
  ble_hs_id_infer_auto(0, &s_ownAddrType);
  startAdvertising();
}


static void hostTask(void * arg)
{
  nimble_port_run();   // returns when nimble_port_stop() is called
  nimble_port_freertos_deinit();
}


#endif  // CONFIG_BT_NIMBLE_ENABLED



BLEMIDI::BLEMIDI()
  : m_queue(nullptr),
    m_connected(false),
    m_dropped(0),
    m_putCount(0),
    m_runningStatus(0),
    m_inSysEx(false)
{
}


BLEMIDI::~BLEMIDI()
{
  // the Bluetooth stack keeps running: the instance must live as long as the application
  if (s_instance == this)
    s_instance = nullptr;
}


void BLEMIDI::releaseClassicBTMemory()
{
  #if CONFIG_BT_NIMBLE_ENABLED
  static bool released = false;
  if (!released) {
    esp_bt_controller_mem_release(ESP_BT_MODE_CLASSIC_BT);
    released = true;
  }
  #endif
}


bool BLEMIDI::begin(char const * deviceName, int queueSize)
{
  #if CONFIG_BT_NIMBLE_ENABLED

  if (s_instance) {
    ESP_LOGE(TAG, "already started");
    return false;
  }

  m_queue = xQueueCreate(queueSize, sizeof(MIDIMessage));
  if (!m_queue)
    return false;
  s_instance = this;

  // NimBLE uses NVS (the application may have already initialized it)
  nvs_flash_init();

  // releases the classic Bluetooth memory if the application didn't (it can be released only before the init)
  releaseClassicBTMemory();

  if (nimble_port_init() != ESP_OK) {
    ESP_LOGE(TAG, "nimble_port_init failed");
    s_instance = nullptr;
    vQueueDelete(m_queue);
    m_queue = nullptr;
    return false;
  }

  // the radio calibration may restart a PS/2 mouse
  PS2Controller::recoverMouse();

  ble_hs_cfg.sync_cb = hostSynced;

  ble_svc_gap_init();
  ble_svc_gatt_init();

  memset(s_chars, 0, sizeof(s_chars));
  memset(s_services, 0, sizeof(s_services));
  s_chars[0].uuid          = &MIDI_CHAR_UUID.u;
  s_chars[0].access_cb     = characteristicAccess;
  s_chars[0].flags         = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_WRITE | BLE_GATT_CHR_F_WRITE_NO_RSP | BLE_GATT_CHR_F_NOTIFY;
  s_chars[0].val_handle    = &s_charHandle;
  s_services[0].type            = BLE_GATT_SVC_TYPE_PRIMARY;
  s_services[0].uuid            = &MIDI_SERVICE_UUID.u;
  s_services[0].characteristics = s_chars;
  ble_gatts_count_cfg(s_services);
  ble_gatts_add_svcs(s_services);

  ble_svc_gap_device_name_set(deviceName);

  nimble_port_freertos_init(hostTask);
  return true;

  #else

  ESP_LOGE(TAG, "NimBLE is not enabled in sdkconfig (CONFIG_BT_NIMBLE_ENABLED)");
  return false;

  #endif
}


bool BLEMIDI::getMessage(MIDIMessage * msg)
{
  return m_queue && xQueueReceive(m_queue, msg, 0) == pdTRUE;
}


void BLEMIDI::putMessage(uint8_t status, uint8_t data1, uint8_t data2)
{
  MIDIMessage msg = { status, data1, data2 };
  if (xQueueSendToBack(m_queue, &msg, 0) == pdTRUE)
    ++m_putCount;
  else
    ++m_dropped;
}


void BLEMIDI::setConnected(bool value)
{
  m_connected     = value;
  m_runningStatus = 0;
  m_inSysEx       = false;
  if (!value) {
    // notes held on the disconnected device would never receive their Note Off
    for (int channel = 0; channel < 16; ++channel)
      putMessage(0xB0 | channel, 123, 0);
    onMessages();
  }
}


int BLEMIDI::dataBytes(uint8_t status)
{
  switch (status & 0xF0) {
    case 0xC0:   // program change
    case 0xD0:   // channel pressure
      return 1;
    case 0xF0:   // system messages
      return status == 0xF2 ? 2 : (status == 0xF1 || status == 0xF3 ? 1 : 0);
    default:     // note off/on, poly pressure, control change, pitch bend
      return 2;
  }
}


// BLE-MIDI packet: a header byte (bit 7 set, high bits of the timestamp), then messages. Every status byte is
// preceded by a timestamp byte (bit 7 set). Running status: data bytes without status, with or without a timestamp.
// System exclusive messages can span packets (continuation packets start with data bytes after the header) and end
// with a timestamp + F7. Real-time messages (F8..FF) can appear anywhere, preceded by a timestamp.
void BLEMIDI::packetReceived(uint8_t const * data, int len)
{
  if (len < 2 || !(data[0] & 0x80))
    return;

  int putCount = m_putCount;

  int i = 1;
  while (i < len) {
    uint8_t b = data[i];

    if (b & 0x80) {
      // timestamp byte
      if (++i >= len)
        break;
      b = data[i];
      if (!(b & 0x80))
        continue;   // timestamp + data bytes (running status or system exclusive continuation)
      // timestamp + status byte
      ++i;
      if (b >= 0xF8) {
        // real-time: doesn't change the running status, can be inside a system exclusive
        if (b != 0xFE)   // Active Sensing discarded
          putMessage(b, 0, 0);
        continue;
      }
      if (b == 0xF0) {
        m_inSysEx       = true;
        m_runningStatus = 0;
        continue;
      }
      m_inSysEx = false;
      if (b == 0xF7)
        continue;   // end of system exclusive
      // system common messages cancel the running status
      m_runningStatus = b < 0xF0 ? b : 0;
      int n = dataBytes(b);
      if (n == 0) {
        putMessage(b, 0, 0);
        continue;
      }
      if (b >= 0xF0) {
        // system common with data bytes
        if (i + n <= len && !(data[i] & 0x80) && (n == 1 || !(data[i + 1] & 0x80)))
          putMessage(b, data[i], n == 2 ? data[i + 1] : 0);
        while (i < len && !(data[i] & 0x80))
          ++i;
        continue;
      }
    }

    // data bytes of the running status
    if (m_inSysEx || !m_runningStatus) {
      ++i;
      continue;
    }
    int n = dataBytes(m_runningStatus);
    if (i + n > len || (data[i] & 0x80) || (n == 2 && (data[i + 1] & 0x80))) {
      // incomplete message: skip its data bytes
      while (i < len && !(data[i] & 0x80))
        ++i;
      continue;
    }
    putMessage(m_runningStatus, data[i], n == 2 ? data[i + 1] : 0);
    i += n;
  }

  if (m_putCount != putCount)
    onMessages();
}


} // end of namespace
