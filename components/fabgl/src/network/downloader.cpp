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



#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>
#include <sys/stat.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "esp_timer.h"
#include "esp_log.h"
#include "esp_heap_caps.h"
#include "esp_wifi.h"

#include "fabutils.h"
#include "fabui.h"
#include "inputbox.h"
#include "downloader.h"



namespace fabgl {


static const char * TAG = "download";



////////////////////////////////////////////////////////////////////////////////////////////////////
// Downloader


Downloader::Downloader()
  : m_URL(nullptr),
    m_partPath(nullptr),
    m_file(nullptr),
    m_SDCard(false),
    m_received(0),
    m_total(-1),
    m_retries(0),
    m_abort(false),
    m_resumed(false),
    m_result(DownloadResult::OK),
    m_resume(true),
    m_progressInterval(250),
    m_done(nullptr)
{
}


Downloader::~Downloader()
{
}


bool Downloader::isURL(char const * str)
{
  return str && (strncasecmp(str, "http://", 7) == 0 || strncasecmp(str, "https://", 8) == 0);
}


char const * Downloader::fileNameFromURL(char const * URL)
{
  if (!URL)
    return "";
  char const * slash = strrchr(URL, '/');
  return slash ? slash + 1 : URL;
}


static int hexDigit(char c)
{
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}


char * Downloader::fileNameFromURL(char const * URL, char * dest, size_t destSize)
{
  if (destSize == 0)
    return dest;
  char const * s = fileNameFromURL(URL);
  size_t len = 0;
  for (; *s && *s != '?' && *s != '#' && len + 1 < destSize; ++s) {
    int h, l;
    if (s[0] == '%' && (h = hexDigit(s[1])) >= 0 && (l = hexDigit(s[2])) >= 0) {
      dest[len++] = (char) (h * 16 + l);
      s += 2;
    } else
      dest[len++] = *s;
  }
  dest[len] = 0;
  return dest;
}


char const * Downloader::resultText(DownloadResult result)
{
  switch (result) {
    case DownloadResult::OK:             return "Download completed";
    case DownloadResult::Aborted:        return "Download aborted";
    case DownloadResult::InvalidURL:     return "Invalid URL";
    case DownloadResult::CreateFailed:   return "Unable to create the file";
    case DownloadResult::NotFound:       return "File not found on the server";
    case DownloadResult::Refused:        return "Download refused by the server";
    case DownloadResult::ConnectionLost: return "Connection lost";
    case DownloadResult::NoSpace:        return "Not enough free space";
    case DownloadResult::WriteFailed:    return "Write failed";
    case DownloadResult::RenameFailed:   return "Unable to rename the file";
    case DownloadResult::OutOfMemory:    return "Out of memory";
  }
  return "";
}


DownloadResult Downloader::download(char const * URL, char const * path)
{
  return run(URL, path, onProgress);
}


DownloadResult Downloader::run(char const * URL, char const * path, Delegate<> & progress)
{
  m_URL      = URL;
  m_received = 0;
  m_total    = -1;
  m_retries  = 0;
  m_abort    = false;
  m_resumed  = false;
  m_result   = DownloadResult::OK;

  if (!isURL(URL) || !fileNameFromURL(URL)[0]) {
    ESP_LOGW(TAG, "invalid URL \"%s\"", URL ? URL : "");
    return DownloadResult::InvalidURL;
  }

  int pathLen = strlen(path);
  char partPath[pathLen + 6];
  strcpy(partPath, path);
  strcat(partPath, ".part");
  m_partPath = partPath;
  m_SDCard   = (FileBrowser::getDriveType(path) == DriveType::SDCard);

  // a partial file left by a previous download is resumed
  struct stat st;
  if (m_resume && stat(partPath, &st) == 0 && st.st_size > 0) {
    m_file = fopen(partPath, "r+b");
    if (m_file && fseek(m_file, 0, SEEK_END) == 0) {
      m_received = ftell(m_file);
      m_resumed  = (m_received > 0);
    }
  } else
    m_file = fopen(partPath, "wb");
  if (!m_file)
    return DownloadResult::CreateFailed;
  if (m_received < 0)
    m_received = 0;

  const int64_t startTime     = esp_timer_get_time();
  const int64_t startReceived = m_received;

  // the transfer runs on the core not used by the video interrupt, this task shows the progress
  auto done = xSemaphoreCreateBinary();
  m_done = done;
  int core = CoreUsage::quietCore() < 0 ? 0 : CoreUsage::quietCore();
  if (!done || xTaskCreatePinnedToCore(downloadTask, "download", 8192, this, 5, nullptr, core) != pdPASS) {
    m_result = DownloadResult::OutOfMemory;
  } else {
    while (xSemaphoreTake(done, pdMS_TO_TICKS(m_progressInterval)) == pdFALSE)
      progress();
    progress();
  }
  if (done)
    vSemaphoreDelete(done);
  m_done = nullptr;

  if (m_file)
    fclose(m_file);   // reopened after an SD card error (nullptr if that failed)
  m_file = nullptr;

  if (m_result == DownloadResult::OK) {
    // the partial file becomes the final file
    remove(path);
    if (rename(partPath, path) != 0) {
      ESP_LOGE(TAG, "unable to rename %s (errno %d)", partPath, errno);
      m_result = DownloadResult::RenameFailed;
    }
  } else if (!m_resume)
    remove(partPath);

  double secs = (esp_timer_get_time() - startTime) / 1000000.0;
  ESP_LOGI(TAG, "%s: %lld bytes in %.1f s (%.1f KB/s), minimum free heap %d bytes", resultText(m_result),
           (long long) (m_received - startReceived), secs, secs > 0 ? (m_received - startReceived) / 1024.0 / secs : 0.0,
           (int) heap_caps_get_minimum_free_size(MALLOC_CAP_8BIT));

  m_partPath = nullptr;
  return m_result;
}


void Downloader::downloadTask(void * arg)
{
  auto downloader = (Downloader *) arg;
  downloader->transfer();
  xSemaphoreGive((SemaphoreHandle_t) downloader->m_done);
  vTaskDelete(nullptr);
}


// the SD card stopped working: remount it (initializes the card again), reopen the partial file and continue from
// its size (the data after the last sync may be lost: it is downloaded again)
bool Downloader::recoverSD(int64_t & lastSync)
{
  fclose(m_file);
  m_file = nullptr;
  if (!FileBrowser::remountSDCard())
    return false;
  m_file = fopen(m_partPath, "r+b");
  if (!m_file)
    return false;
  setvbuf(m_file, nullptr, _IONBF, 0);
  if (fseek(m_file, 0, SEEK_END) != 0)
    return false;
  int64_t size = ftell(m_file);
  if (size < 0)
    return false;
  if (size < m_received)
    m_received = size;
  if (fseek(m_file, m_received, SEEK_SET) != 0)
    return false;
  lastSync = m_received;
  return true;
}


// Downloads m_URL into m_file starting at m_received (a previous partial download is resumed with HTTP Range).
// A connection that stalls or drops is reopened and the download continues from the received bytes. The file is
// synced every MB, so after a reset or a power loss the next download resumes from the last sync.
// An SD card write error (the card may stop answering until it is initialized again) remounts the card, reopens
// the file and continues from its size.
void Downloader::transfer()
{
  constexpr int     MAXRETRIES      = 10;               // consecutive reconnections without receiving data
  constexpr int     MAXSDRECOVERIES = 8;                // SD card remounts after write errors
  constexpr int64_t SYNCEVERY       = 1024 * 1024;      // flush data and file size every 1 MB

  // Receive buffer in internal DMA-capable RAM. The SD card is written through SPI DMA: from a PSRAM buffer the SPI
  // driver allocates a temporary internal DMA buffer for every transaction, and with WiFi and TLS using most of the
  // internal RAM that allocation fails.
  int bufSize = 8192;
  auto buf = (uint8_t *) heap_caps_malloc(bufSize, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
  if (!buf) {
    bufSize = 4096;
    buf = (uint8_t *) heap_caps_malloc(bufSize, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
  }
  if (!buf) {
    bufSize = 8192;
    buf = (uint8_t *) heap_caps_malloc(bufSize, MALLOC_CAP_8BIT);
  }
  if (!buf) {
    m_result = DownloadResult::OutOfMemory;
    return;
  }
  ESP_LOGI(TAG, "receive buffer %d bytes, free heap %d bytes", bufSize, (int) heap_caps_get_free_size(MALLOC_CAP_8BIT));

  bool    fromStart    = false;   // request the whole file even if there is a partial one
  bool    spaceOK      = false;   // free space already checked
  int     failures     = 0;
  int     sdRecoveries = 0;
  bool    sdError      = false;   // a write failed: recover before continuing
  bool    success      = false;
  int64_t lastSync     = m_received;
  DownloadResult error = DownloadResult::ConnectionLost;

  // discard the partial file and start again from the beginning
  auto truncateFile = [&]() {
    fflush(m_file);
    if (ftruncate(fileno(m_file), 0) != 0 || fseek(m_file, 0, SEEK_SET) != 0)
      return false;
    m_received = 0;
    lastSync   = 0;
    return true;
  };

  // WiFi power save (modem sleep) limits the download speed
  wifi_ps_type_t savedPS = WIFI_PS_MIN_MODEM;
  bool psChanged = (esp_wifi_get_ps(&savedPS) == ESP_OK && esp_wifi_set_ps(WIFI_PS_NONE) == ESP_OK);

  // no stdio buffer: fwrite() passes buf to FatFs as it is
  setvbuf(m_file, nullptr, _IONBF, 0);

  HTTPRequest http;
  while (!m_abort) {
    if (sdError) {
      sdError = false;
      m_retries = m_retries + 1;
      ESP_LOGW(TAG, "write error at %lld", (long long) m_received);
      if (!m_SDCard || ++sdRecoveries > MAXSDRECOVERIES || !recoverSD(lastSync)) {
        ESP_LOGE(TAG, "write recovery failed");
        error = DownloadResult::WriteFailed;
        break;
      }
      ESP_LOGI(TAG, "SD card remounted, continuing from %lld", (long long) m_received);
    }
    if (failures > MAXRETRIES) {
      error = DownloadResult::ConnectionLost;
      break;
    }
    if (failures > 0) {
      m_retries = m_retries + 1;
      vTaskDelay(pdMS_TO_TICKS(1000));
    }
    int64_t offset = fromStart ? 0 : m_received;
    int status = http.open(m_URL, offset);
    int64_t length = http.contentLength();    // whole file (200) or remaining part (206), -1 = unknown
    if (status != 200 && status != 206)
      ESP_LOGW(TAG, "open at %lld: HTTP status %d", (long long) offset, status);
    if (status == 200) {
      m_total = length;
      if (m_received > 0) {
        if (fromStart && length >= 0 && length == m_received) {
          // the partial file was already complete (reset before the rename)
          http.close();
          success = true;
          break;
        }
        // the server ignores Range, or the partial file doesn't match: restart from the beginning
        ESP_LOGW(TAG, "restarting from the beginning (had %lld bytes)", (long long) m_received);
        if (!truncateFile()) {
          http.close();
          error = DownloadResult::WriteFailed;
          break;
        }
      }
      fromStart = false;
    } else if (status == 206 && offset > 0) {
      // resumed
      m_total = length >= 0 ? offset + length : m_total;
    } else if (status == 416 && offset > 0 && !fromStart) {
      // range not satisfiable: the partial file is already complete or bigger than the remote file.
      // Request the whole file to know its size.
      http.close();
      fromStart = true;
      continue;
    } else if (status >= 400 && status < 500 && status != 408 && status != 429) {
      // permanent error (not found, forbidden...)
      error = status == 404 ? DownloadResult::NotFound : DownloadResult::Refused;
      http.close();
      break;
    } else {
      ++failures;
      http.close();
      continue;
    }
    // check the free space once the size is known
    if (!spaceOK && m_total >= 0) {
      int64_t total, used;
      auto driveType = FileBrowser::getDriveType(m_partPath);
      if (driveType != DriveType::None && FileBrowser::getFSInfo(driveType, 0, &total, &used) && total - used < m_total - m_received) {
        ESP_LOGE(TAG, "not enough space: need %lld, free %lld", (long long) (m_total - m_received), (long long) (total - used));
        error = DownloadResult::NoSpace;
        http.close();
        break;
      }
      spaceOK = true;
    }
    // Read until the connection fails or ends. Data is collected in buf and written in blocks that end on a sector
    // boundary of the file: FatFs then writes whole sectors straight from buf, without temporary DMA buffers in the
    // SD driver.
    bool cleanEnd = false;
    int  fill     = 0;      // bytes in buf, not written yet
    auto writeBuf = [&]() {
      if (fill > 0 && fwrite(buf, 1, fill, m_file) != fill) {
        ESP_LOGE(TAG, "write failed at %lld (errno %d, free heap %d, largest %d)", (long long) m_received, errno,
                 (int) heap_caps_get_free_size(MALLOC_CAP_8BIT), (int) heap_caps_get_largest_free_block(MALLOC_CAP_8BIT));
        sdError = true;
        fill    = 0;      // downloaded again after the recovery
        return false;
      }
      m_received = m_received + fill;
      fill = 0;
      if (m_received - lastSync >= SYNCEVERY) {
        fflush(m_file);
        fsync(fileno(m_file));
        lastSync = m_received;
      }
      return true;
    };
    while (!m_abort) {
      int target = bufSize - (int) (m_received % 512);   // the block ends on a sector boundary
      int c = http.read(buf + fill, target - fill);
      if (c <= 0) {
        cleanEnd = (c == 0);
        if (c < 0 || (m_total >= 0 && m_received + fill < m_total))
          ESP_LOGW(TAG, "read returned %d at %lld", c, (long long) (m_received + fill));
        break;
      }
      if (m_total >= 0 && m_received + fill + c > m_total)
        c = m_total - m_received - fill;   // never write more than the declared size
      fill += c;
      failures = 0;
      bool complete = m_total >= 0 && m_received + fill >= m_total;
      if ((fill == target || complete) && !writeBuf())
        break;
      if (complete)
        break;
    }
    // data received before the connection ended
    if (!sdError)
      writeBuf();
    http.close();
    if (sdError)
      continue;   // recover, then reconnect from the received bytes
    if (m_abort)
      break;
    // complete only when the declared size has been received. With an unknown size (no Content-Length) a clean end
    // of the content is the only indication available.
    if (m_total >= 0 ? m_received >= m_total : (cleanEnd && m_received > 0)) {
      if (fflush(m_file) != 0 || fsync(fileno(m_file)) != 0) {
        ESP_LOGE(TAG, "sync failed at %lld", (long long) m_received);
        sdError = true;
        continue;
      }
      success = true;
      break;
    }
    ++failures;
  }

  m_result = success ? DownloadResult::OK : (m_abort ? DownloadResult::Aborted : error);

  heap_caps_free(buf);
  if (psChanged)
    esp_wifi_set_ps(savedPS);
}


// sets the size of a dialog and centers it on the screen
static void centerWindow(uiApp * app, uiWindow * window, int width, int height)
{
  Size rs = app->rootWindow()->size();
  app->reshapeWindow(window, Rect((rs.width - width) / 2, (rs.height - height) / 2, (rs.width - width) / 2 + width - 1, (rs.height - height) / 2 + height - 1));
}


// progress text: "Downloading name (1.25 / 8.00 MB)"
static void progressText(Downloader * downloader, char const * filename, char * text, int size)
{
  int64_t received = downloader->received();
  int64_t total    = downloader->total();
  int len;
  if (total > 0)
    len = snprintf(text, size, "Downloading %s (%.2f / %.2f MB)", filename, received / 1048576.0, total / 1048576.0);
  else
    len = snprintf(text, size, "Downloading %s (%.2f MB)", filename, received / 1048576.0);
  if (downloader->retries() > 0 && len < size)
    snprintf(text + len, size - len, " retry %d", downloader->retries());
}


DownloadResult Downloader::download(InputBox * inputBox, char const * URL, char const * path, bool showError)
{
  char filename[64];
  fileNameFromURL(URL, filename, sizeof(filename));
  DownloadResult result = DownloadResult::Aborted;
  inputBox->progressBox("", "Abort", true, 380, [&](ProgressForm * form) {
    form->update(0, "Preparing to download %s", filename);
    Delegate<> progress = [&]() {
      char text[96];
      progressText(this, filename, text, sizeof(text));
      int64_t total = m_total;
      if (!form->update(total > 0 ? (int) (m_received * 100 / total) : 0, "%s", text))
        abort();
    };
    result = run(URL, path, progress);
  });
  if (result != DownloadResult::OK && showError) {
    char const * text = resultText(result);
    if (m_resume && result != DownloadResult::InvalidURL && result != DownloadResult::CreateFailed && result != DownloadResult::NotFound && result != DownloadResult::Refused)
      inputBox->messageFmt("Download failed", nullptr, "OK", "%s. It will be resumed next time.", text);
    else
      inputBox->message("Download failed", text);
  }
  return result;
}


DownloadResult Downloader::download(uiApp * app, char const * URL, char const * path, char const * title, bool showError)
{
  auto const & styles = app->appProps().dialogStyleClasses;
  char filename[64];
  fileNameFromURL(URL, filename, sizeof(filename));
  auto root = app->rootWindow();

  int width  = imin(320, root->clientSize().width - 8);
  int height = 112;
  auto frame = new uiFrame(root, title, UIWINDOW_PARENTCENTER, Size(width, height), false, styles.frame);
  frame->frameProps().resizeable        = false;
  frame->frameProps().hasMaximizeButton = false;
  frame->frameProps().hasMinimizeButton = false;
  frame->frameProps().hasCloseButton    = false;
  frame->onKeyUp = [&](uiKeyEventInfo const & key) {
    if (key.VK == VK_ESCAPE)
      frame->exitModal(0);
  };

  constexpr int BW = 70;
  constexpr int BH = 22;

  // the frame adds its title bar and borders to the client area: size it from the content
  Point cp = frame->clientPos();
  Size  cs = Size(frame->clientSize().width, 48 + BH + 12);
  centerWindow(app, frame, width, height - frame->clientSize().height + cs.height);
  int   x  = cp.X + 8;
  int   w  = cs.width - 16;

  char text[96] = "Connecting...";   // uiStaticLabel keeps the pointer
  auto label = new uiStaticLabel(frame, text, Point(x, cp.Y + 6), true, styles.label);
  auto bar   = new uiProgressBar(frame, Point(x, cp.Y + 26), Size(w, 14), true, styles.progressBar);
  bar->progressBarProps().showPercentage = true;

  int panelY = cp.Y + 48;
  auto panel = new uiPanel(frame, Point(cp.X, panelY), Size(cs.width, cp.Y + cs.height - panelY), true, styles.panel);
  if (!styles.panel) {
    panel->windowStyle().borderColor    = RGB888(128, 128, 128);
    panel->panelStyle().backgroundColor = frame->frameStyle().backgroundColor;
  }
  auto button = new uiButton(panel, "Abort", Point(cs.width - BW - 8, (cp.Y + cs.height - panelY - BH) / 2), Size(BW, BH), uiButtonKind::Button, true, styles.button);
  button->onClick = [&]() { frame->exitModal(0); };

  auto modalState = app->initModalWindow(frame);
  app->processModalWindowEvents(modalState, 0);

  bool closed = false;
  Delegate<> progress = [&]() {
    if (!closed && !app->processModalWindowEvents(modalState, 0)) {
      closed = true;
      abort();
    }
    progressText(this, filename, text, sizeof(text));
    label->update();
    int64_t total = m_total;
    bar->setPercentage(total > 0 ? (int) (m_received * 100 / total) : 0);
  };
  int savedInterval = m_progressInterval;
  m_progressInterval = imin(m_progressInterval, 100);   // keep the Abort button responsive
  auto result = run(URL, path, progress);
  m_progressInterval = savedInterval;

  app->endModalWindow(modalState);
  app->destroyWindow(frame);

  if (result != DownloadResult::OK && showError) {
    strlcpy(text, resultText(result), sizeof(text));
    if (m_resume && result != DownloadResult::InvalidURL && result != DownloadResult::CreateFailed && result != DownloadResult::NotFound && result != DownloadResult::Refused)
      strlcat(text, ". It will be resumed next time.", sizeof(text));
    app->messageBox("Download failed", text, "OK", nullptr, nullptr, uiMessageBoxIcon::Error);
  }
  return result;
}



////////////////////////////////////////////////////////////////////////////////////////////////////
// WiFiManager


WiFiManager::WiFiManager(Preferences * oldPreferences)
  : m_oldPreferences(oldPreferences)
{
}


// up to FabGL 2.1 every application kept the credentials in its own namespace: moves them to the shared one
void WiFiManager::importOldCredentials()
{
  char SSID[33], psw[65];
  if (!m_oldPreferences || m_oldPreferences->getString("SSID", SSID, sizeof(SSID)) == 0)
    return;
  if (SSID[0]) {
    Preferences shared;
    if (!shared.begin(Namespace))
      return;
    if (!shared.isKey("SSID")) {
      if (m_oldPreferences->getString("WiFiPsw", psw, sizeof(psw)) == 0)
        psw[0] = 0;
      // the name is written last: without it the password is ignored
      if (!shared.putString("WiFiPsw", psw) || !shared.putString("SSID", SSID))
        return;
    }
  }
  m_oldPreferences->remove("SSID");
  m_oldPreferences->remove("WiFiPsw");
}


bool WiFiManager::getSSID(char * SSID, int size)
{
  importOldCredentials();
  SSID[0] = 0;
  Preferences shared;
  return shared.begin(Namespace, true) && shared.getString("SSID", SSID, size) > 0 && SSID[0];
}


bool WiFiManager::getPassword(char * password, int size)
{
  password[0] = 0;
  Preferences shared;
  return shared.begin(Namespace, true) && shared.getString("WiFiPsw", password, size) > 0;
}


bool WiFiManager::hasCredentials()
{
  char SSID[33];
  return getSSID(SSID, sizeof(SSID));
}


void WiFiManager::setCredentials(char const * SSID, char const * password)
{
  Preferences shared;
  if (shared.begin(Namespace)) {
    shared.putString("SSID", SSID);
    shared.putString("WiFiPsw", password ? password : "");
  }
}


// stores the network chosen in a configuration dialog: the password field starts empty, so an empty password for the
// network already saved keeps its saved password (before, reconnecting to the same network erased it)
void WiFiManager::setNetwork(char const * SSID, char const * password)
{
  char savedSSID[33];
  if ((!password || !password[0]) && getSSID(savedSSID, sizeof(savedSSID)) && strcmp(savedSSID, SSID) == 0)
    return;
  setCredentials(SSID, password);
}


void WiFiManager::forget()
{
  Preferences shared;
  if (shared.begin(Namespace)) {
    shared.remove("SSID");
    shared.remove("WiFiPsw");
  }
  if (m_oldPreferences) {
    m_oldPreferences->remove("SSID");
    m_oldPreferences->remove("WiFiPsw");
  }
}


void WiFiManager::disconnect()
{
  m_connection.disconnect();
}


// starts the connection with the saved credentials (doesn't wait)
bool WiFiManager::startConnection()
{
  char SSID[33], psw[65];
  if (!getSSID(SSID, sizeof(SSID)))
    return false;
  getPassword(psw, sizeof(psw));
  m_connection.disconnect();
  m_connection.connect(SSID, psw, 0);
  return true;
}


bool WiFiManager::connect(int timeOutMS)
{
  if (connected())
    return true;
  if (!startConnection())
    return false;
  TimeOut timeout;
  while (!connected() && !timeout.expired(timeOutMS))
    vTaskDelay(pdMS_TO_TICKS(100));
  if (!connected())
    m_connection.disconnect();
  return connected();
}


bool WiFiManager::connect(char const * SSID, char const * password, int timeOutMS)
{
  for (int i = 0; i < 2; ++i) {
    m_connection.disconnect();
    if (m_connection.connect(SSID, password, timeOutMS) == WiFiConnectionState::Connected) {
      setCredentials(SSID, password);
      return true;
    }
  }
  m_connection.disconnect();
  return false;
}


bool WiFiManager::connect(InputBox * inputBox)
{
  if (connected())
    return true;
  char SSID[33];
  if (!getSSID(SSID, sizeof(SSID)))
    return false;
  inputBox->progressBox("", "Abort", true, 200, [&](ProgressForm * form) {
    startConnection();
    for (int i = 0; i < 32 && !connected(); ++i) {
      if (!form->update(i * 100 / 32, "Connecting to %s...", SSID))
        break;
      vTaskDelay(pdMS_TO_TICKS(500));
    }
  });
  if (!connected()) {
    m_connection.disconnect();
    inputBox->message("", "WiFi connection failed!");
  }
  return connected();
}


bool WiFiManager::connect(uiApp * app)
{
  if (connected())
    return true;
  char SSID[33];
  if (!getSSID(SSID, sizeof(SSID)))
    return false;

  auto const & styles = app->appProps().dialogStyleClasses;
  auto root = app->rootWindow();
  constexpr int BW = 70;
  constexpr int BH = 22;
  int width = imin(260, root->clientSize().width - 8);
  auto frame = new uiFrame(root, "WiFi", UIWINDOW_PARENTCENTER, Size(width, 90), false, styles.frame);
  frame->frameProps().resizeable        = false;
  frame->frameProps().hasMaximizeButton = false;
  frame->frameProps().hasMinimizeButton = false;
  frame->frameProps().hasCloseButton    = false;
  frame->onKeyUp = [&](uiKeyEventInfo const & key) {
    if (key.VK == VK_ESCAPE)
      frame->exitModal(0);
  };
  Point cp = frame->clientPos();
  Size  cs = Size(frame->clientSize().width, 30 + BH + 12);
  centerWindow(app, frame, width, 90 - frame->clientSize().height + cs.height);
  char text[64];
  snprintf(text, sizeof(text), "Connecting to %s...", SSID);
  new uiStaticLabel(frame, text, Point(cp.X + 8, cp.Y + 8), true, styles.label);
  int panelY = cp.Y + 30;
  auto panel = new uiPanel(frame, Point(cp.X, panelY), Size(cs.width, cp.Y + cs.height - panelY), true, styles.panel);
  if (!styles.panel) {
    panel->windowStyle().borderColor    = RGB888(128, 128, 128);
    panel->panelStyle().backgroundColor = frame->frameStyle().backgroundColor;
  }
  auto button = new uiButton(panel, "Cancel", Point(cs.width - BW - 8, (cp.Y + cs.height - panelY - BH) / 2), Size(BW, BH), uiButtonKind::Button, true, styles.button);
  button->onClick = [&]() { frame->exitModal(0); };

  auto modalState = app->initModalWindow(frame);
  app->processModalWindowEvents(modalState, 0);
  startConnection();
  TimeOut timeout;
  while (!connected() && !timeout.expired(16000)) {
    if (!app->processModalWindowEvents(modalState, 100))
      break;
  }
  app->endModalWindow(modalState);
  app->destroyWindow(frame);

  if (!connected()) {
    m_connection.disconnect();
    app->messageBox("WiFi", "WiFi connection failed", "OK", nullptr, nullptr, uiMessageBoxIcon::Error);
  }
  return connected();
}


bool WiFiManager::configure(InputBox * inputBox)
{
  bool success = false;
  do {

    // scan for networks showing a progress box
    int networksCount = 0;
    WiFiScanner scanner;
    m_connection.disconnect();
    inputBox->progressBox("", nullptr, false, 200, [&](ProgressForm * form) {
      form->update(0, "Scanning WiFi networks...");
      if (scanner.scan(16))
        networksCount = scanner.count();
    });

    if (networksCount == 0) {
      inputBox->message("WiFi Configuration", "No WiFi network found!");
      break;
    }

    // select a network
    StringList list;
    for (int i = 0; i < networksCount; ++i)
      list.appendFmt("%s (%d dBm)", (char const *) scanner.get(i)->ssid, scanner.get(i)->rssi);
    int s = inputBox->menu("WiFi Configuration", "Please select a WiFi network", &list);
    if (s < 0)
      break;

    // password
    char psw[65] = "";
    if (inputBox->textInput("WiFi Configuration", "Insert WiFi password", psw, sizeof(psw) - 1, "Cancel", "OK", true) != InputResult::Enter)
      break;

    setNetwork((char const *) scanner.get(s)->ssid, psw);
    scanner.cleanUp();
    success = connect(inputBox);
    if (success)
      inputBox->message("WiFi Configuration", "Connection succeeded!");

  } while (!success);

  return success;
}


bool WiFiManager::configure(uiApp * app)
{
  auto const & styles = app->appProps().dialogStyleClasses;
  auto root = app->rootWindow();
  bool success = false;

  char SSID[33];
  getSSID(SSID, sizeof(SSID));

  while (!success) {

    int width  = imin(300, root->clientSize().width - 8);
    int height = imin(230, root->clientSize().height - 8);
    auto frame = new uiFrame(root, "WiFi Configuration", UIWINDOW_PARENTCENTER, Size(width, height), false, styles.frame);
    frame->frameProps().resizeable        = false;
    frame->frameProps().hasMaximizeButton = false;
    frame->frameProps().hasMinimizeButton = false;
    frame->onKeyUp = [&](uiKeyEventInfo const & key) {
      if (key.VK == VK_RETURN || key.VK == VK_KP_ENTER)
        frame->exitModal(1);
      else if (key.VK == VK_ESCAPE)
        frame->exitModal(0);
    };

    Point cp = frame->clientPos();
    Size  cs = frame->clientSize();
    constexpr int BW   = 70;
    constexpr int BH   = 22;
    constexpr int EH   = 20;
    constexpr int LW   = 64;   // labels column
    const int     x    = cp.X + 8;
    const int     ex   = x + LW;
    const int     ew   = cs.width - 16 - LW;
    const int     panelH = BH + 12;
    const int     panelY = cp.Y + cs.height - panelH;

    // network list (filled after the scan)
    int y = cp.Y + 8;
    new uiStaticLabel(frame, "Networks", Point(x, y + 3), true, styles.label);
    int listH = panelY - y - 2 * (EH + 6) - 8;
    auto list = new uiListBox(frame, Point(ex, y), Size(ew, listH), true, styles.listBox);
    y += listH + 6;
    new uiStaticLabel(frame, "Network", Point(x, y + 3), true, styles.label);
    auto SSIDEdit = new uiTextEdit(frame, SSID, Point(ex, y), Size(ew, EH), true, styles.textEdit);
    y += EH + 6;
    new uiStaticLabel(frame, "Password", Point(x, y + 3), true, styles.label);
    auto pswEdit = new uiTextEdit(frame, "", Point(ex, y), Size(ew, EH), true, styles.textEdit);
    pswEdit->textEditProps().passwordMode = true;

    auto panel = new uiPanel(frame, Point(cp.X, panelY), Size(cs.width, panelH), true, styles.panel);
    if (!styles.panel) {
      panel->windowStyle().borderColor    = RGB888(128, 128, 128);
      panel->panelStyle().backgroundColor = frame->frameStyle().backgroundColor;
    }
    int by = (panelH - BH) / 2;
    auto scanButton = new uiButton(panel, "Scan", Point(8, by), Size(BW, BH), uiButtonKind::Button, true, styles.button);
    auto connectButton = new uiButton(panel, "Connect", Point(cs.width - 2 * BW - 16, by), Size(BW, BH), uiButtonKind::Button, true, styles.button);
    connectButton->onClick = [&]() { frame->exitModal(1); };
    auto cancelButton = new uiButton(panel, "Cancel", Point(cs.width - BW - 8, by), Size(BW, BH), uiButtonKind::Button, true, styles.button);
    cancelButton->onClick = [&]() { frame->exitModal(0); };

    // the networks found: selecting one sets the network name
    WiFiScanner scanner;
    int networksCount = 0;
    list->onChange = [&]() {
      int s = list->firstSelectedItem();
      if (s >= 0 && s < networksCount) {
        SSIDEdit->setText((char const *) scanner.get(s)->ssid);
        SSIDEdit->repaint();
      }
    };
    // the scan runs from the modal loop below, after "Scanning..." has been painted
    bool scanRequested = true;
    auto requestScan = [&]() {
      list->items().clear();
      list->items().append("Scanning...");
      list->repaint();
      scanRequested = true;
    };
    auto doScan = [&]() {
      networksCount = scanner.scan(16) ? scanner.count() : 0;
      list->items().clear();
      for (int i = 0; i < networksCount; ++i)
        list->items().appendFmt("%s  (%d dBm)", (char const *) scanner.get(i)->ssid, scanner.get(i)->rssi);
      if (networksCount == 0)
        list->items().append("No network found");
      list->repaint();
    };
    scanButton->onClick = [&]() { requestScan(); };
    frame->onShow = [&]() { app->setFocusedWindow(SSIDEdit->text()[0] ? pswEdit : (uiWindow *) list); };

    m_connection.disconnect();
    list->items().append("Scanning...");
    auto modalState = app->initModalWindow(frame);
    while (app->processModalWindowEvents(modalState, scanRequested ? 0 : 50)) {
      if (scanRequested) {
        scanRequested = false;
        doScan();
      }
    }
    int r = app->endModalWindow(modalState);
    if (r == 1 && SSIDEdit->text()[0]) {
      strlcpy(SSID, SSIDEdit->text(), sizeof(SSID));
      setNetwork(SSID, pswEdit->text());
    }
    app->destroyWindow(frame);
    scanner.cleanUp();

    if (r != 1 || !SSID[0])
      break;
    success = connect(app);
  }

  return success;
}


bool WiFiManager::check(InputBox * inputBox)
{
  if (connected())
    return true;
  if (hasCredentials() && connect(inputBox))
    return true;
  if (inputBox->message("WiFi Configuration", "Configure WiFi?", "No", "Yes") == InputResult::Enter)
    return configure(inputBox);
  return false;
}


bool WiFiManager::check(uiApp * app)
{
  if (connected())
    return true;
  if (hasCredentials()) {
    if (connect(app))
      return true;
    if (app->messageBox("WiFi", "Configure WiFi?", "Yes", "No", nullptr, uiMessageBoxIcon::Question) != uiMessageBoxResult::Button1)
      return false;
  }
  return configure(app);
}



} // end of namespace
