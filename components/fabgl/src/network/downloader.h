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
 * @brief This file contains fabgl::Downloader (file download with resume, retries and progress dialogs) and
 *        fabgl::WiFiManager (saved WiFi credentials, connection and configuration dialogs).
 */


#include <stdint.h>
#include <stdio.h>

#include "fabutils.h"
#include "preferences.h"
#include "netutils.h"



namespace fabgl {


class InputBox;
class uiApp;



/** \ingroup Enumerations
 * @brief Result of Downloader::download()
 */
enum class DownloadResult : uint8_t {
  OK,               /**< The file has been downloaded */
  Aborted,          /**< Aborted by Downloader::abort() (or by the user in the progress dialogs) */
  InvalidURL,       /**< The URL is not valid */
  CreateFailed,     /**< Unable to create the file */
  NotFound,         /**< The server replied 404 */
  Refused,          /**< The server refused the request (other 4xx replies) */
  ConnectionLost,   /**< Connection failed or lost too many times */
  NoSpace,          /**< Not enough space on the destination drive */
  WriteFailed,      /**< Unable to write the file */
  RenameFailed,     /**< Unable to rename the partial file to its final name */
  OutOfMemory,      /**< Not enough memory */
};



/**
 * @brief Downloads a file from HTTP or HTTPS to a file system (SD card, SPIFFS...)
 *
 * The download is made robust for big files over WiFi:
 * - the network and file system work runs in a task on the core not used by the video interrupt
 *   (CoreUsage::quietCore()), so the screen doesn't flicker;
 * - the data goes to "<path>.part", renamed to path when complete: a file with its final name is never partial;
 * - a connection that stalls or drops is reopened and the download continues where it stopped (HTTP Range);
 * - with resume enabled (default) a ".part" left by a failure, an abort or a reset is resumed by the next download;
 * - the free space is checked when the size is known;
 * - on an SD card write error the card is remounted (FileBrowser::remountSDCard()) and the download continues;
 * - WiFi power save is disabled during the transfer (much faster).
 *
 * download() blocks the calling task and calls onProgress periodically, from the same task.
 * The two ready-made overloads show a progress dialog (InputBox or uiApp) with an Abort button and the error
 * message.
 *
 * HTTPS downloads of big files need the mbedTLS and WiFi memory settings of the PCEmulator app (see its
 * sdkconfig.defaults).
 *
 * Example:
 *
 *     fabgl::Downloader downloader;
 *     downloader.onProgress = [&]() {
 *       printf("%lld of %lld bytes\n", downloader.received(), downloader.total());
 *     };
 *     if (downloader.download("https://www.fabglib.org/downloads/hd8_FREEDOS.img", "/SD/hd8_FREEDOS.img") == fabgl::DownloadResult::OK)
 *       printf("done\n");
 *
 * @ingroup network
 */
class Downloader {

public:

  Downloader();
  ~Downloader();

  /**
   * @brief Downloads URL into the file path (blocking)
   *
   * The data is written to "<path>.part" and renamed to path when complete (an existing path is replaced).
   *
   * @param URL HTTP or HTTPS URL
   * @param path Full path of the destination file (e.g. "/SD/disk.img")
   *
   * @return DownloadResult::OK on success
   */
  DownloadResult download(char const * URL, char const * path);

  /**
   * @brief Downloads URL into path showing an InputBox progress box (Abort button) and, on failure, a message
   *
   * @param inputBox The InputBox (already started)
   * @param URL HTTP or HTTPS URL
   * @param path Full path of the destination file
   * @param showError If true a message box shows the reason of a failure
   *
   * @return DownloadResult::OK on success
   */
  DownloadResult download(InputBox * inputBox, char const * URL, char const * path, bool showError = true);

  /**
   * @brief Downloads URL into path showing a modal progress window (Abort button) and, on failure, a message box
   *
   * The window uses the uiAppProps::dialogStyleClasses of the application.
   *
   * @param app The running application
   * @param URL HTTP or HTTPS URL
   * @param path Full path of the destination file
   * @param title Title of the window
   * @param showError If true a message box shows the reason of a failure
   *
   * @return DownloadResult::OK on success
   */
  DownloadResult download(uiApp * app, char const * URL, char const * path, char const * title = "Download", bool showError = true);

  /**
   * @brief Enables the resume of interrupted downloads (default true)
   *
   * When enabled the partial file ("<path>.part") is kept on failure and resumed by the next download of the same
   * path. When disabled it is deleted.
   */
  void setResume(bool value)                  { m_resume = value; }

  /**
   * @brief Sets how often onProgress is called, in milliseconds (default 250)
   */
  void setProgressInterval(int ms)            { m_progressInterval = ms; }

  /**
   * @brief Aborts the download in progress (call it from onProgress)
   *
   * The download ends after the current read (at most the network timeout).
   */
  void abort()                                { m_abort = true; }

  /**
   * @brief Bytes in the destination file (including the part downloaded before a resume)
   */
  int64_t received()                          { return m_received; }

  /**
   * @brief Size of the file, -1 when not known yet
   */
  int64_t total()                             { return m_total; }

  /**
   * @brief Reconnections done (stalled or dropped connections, SD card recoveries)
   */
  int retries()                               { return m_retries; }

  /**
   * @brief True when the download resumed a partial file
   */
  bool resumed()                              { return m_resumed; }

  /**
   * @brief Called every few milliseconds (setProgressInterval()) while download(URL, path) runs, from the task that called it
   *
   * Not called by the overloads with a progress dialog.
   */
  Delegate<> onProgress;

  /**
   * @brief Text describing a download result
   */
  static char const * resultText(DownloadResult result);

  /**
   * @brief True when the string begins with "http://" or "https://"
   */
  static bool isURL(char const * str);

  /**
   * @brief The last part of the URL (after the last "/"), as it is in the URL
   */
  static char const * fileNameFromURL(char const * URL);

  /**
   * @brief The local file name of a URL: its last part, percent-decoded ("%20" -> space), without query or fragment
   *
   * For example "https://www.fabglib.org/downloads/mac/System%203.2.dsk" gives "System 3.2.dsk".
   *
   * @param URL The URL
   * @param dest Destination buffer
   * @param destSize Size of dest (the name is truncated to fit)
   *
   * @return dest
   */
  static char * fileNameFromURL(char const * URL, char * dest, size_t destSize);

private:

  DownloadResult run(char const * URL, char const * path, Delegate<> & progress);
  static void downloadTask(void * arg);
  void transfer();
  bool recoverSD(int64_t & lastSync);

  char const *      m_URL;
  char const *      m_partPath;
  FILE *            m_file;
  bool              m_SDCard;
  volatile int64_t  m_received;
  volatile int64_t  m_total;
  volatile int      m_retries;
  volatile bool     m_abort;
  bool              m_resumed;
  DownloadResult    m_result;
  bool              m_resume;
  int               m_progressInterval;
  void *            m_done;   // SemaphoreHandle_t
};



/**
 * @brief Saved WiFi credentials, connection and configuration dialogs
 *
 * The network name and the password are kept in the NVS namespace WiFiManager::Namespace ("wifi", keys "SSID" and
 * "WiFiPsw"), the same for every application: a network configured in one application is used by all the others
 * written later to the same board (unless the flash is erased).
 * check() connects with them, or asks the user to configure the network; configure() scans the networks and asks
 * for the password. Both have an InputBox and a uiApp version.
 *
 * Example:
 *
 *     fabgl::WiFiManager wifi;
 *     if (wifi.check(&inputBox)) {
 *       // ...use the network
 *       wifi.disconnect();
 *     }
 *
 * @ingroup network
 */
class WiFiManager {

public:

  /** @brief NVS namespace of the credentials, shared by all the applications */
  static constexpr char const * Namespace = "wifi";

  /**
   * @brief Creates the manager
   *
   * @param oldPreferences Preferences of the application, where the credentials were kept up to FabGL 2.1. Credentials
   *                       found there are moved to the shared namespace (dropped when it already has a network).
   *                       It must be open when the manager is used, not when it is created. New applications don't need it.
   */
  WiFiManager(Preferences * oldPreferences = nullptr);

  /**
   * @brief True when a network name is saved
   */
  bool hasCredentials();

  /**
   * @brief Copies the saved network name into SSID (empty when none)
   *
   * @return True when a network name is saved
   */
  bool getSSID(char * SSID, int size);

  /**
   * @brief Saves the network name and the password
   */
  void setCredentials(char const * SSID, char const * password);

  /**
   * @brief Removes the saved network name and password
   */
  void forget();

  /**
   * @brief Connects with the saved credentials, without UI
   *
   * @param timeOutMS Maximum time to wait for the connection
   *
   * @return True when connected
   */
  bool connect(int timeOutMS = 16000);

  /**
   * @brief Connects to the specified network, without UI
   *
   * Leaves the current network, then tries twice. The credentials are saved only when the connection succeeds: a wrong
   * password doesn't replace the network used by the other applications.
   *
   * @param SSID Network name
   * @param password Password (empty for open networks)
   * @param timeOutMS Maximum time to wait for each attempt
   *
   * @return True when connected
   */
  bool connect(char const * SSID, char const * password, int timeOutMS = 10000);

  /**
   * @brief Connects with the saved credentials showing an InputBox progress box (Abort button) and an error message
   *
   * @return True when connected
   */
  bool connect(InputBox * inputBox);

  /**
   * @brief Connects with the saved credentials showing a modal window (Cancel button) and an error message box
   *
   * @return True when connected
   */
  bool connect(uiApp * app);

  /**
   * @brief Scans the networks, asks to select one and its password, then connects (InputBox dialogs)
   *
   * Repeats until connected or canceled. The credentials are saved; an empty password for the network already saved
   * keeps its saved password.
   *
   * @return True when connected
   */
  bool configure(InputBox * inputBox);

  /**
   * @brief Shows a dialog with the networks found and the password, then connects (uiApp dialogs)
   *
   * The network name can also be typed (hidden networks). Repeats until connected or canceled. The credentials are
   * saved; an empty password for the network already saved keeps its saved password. The dialog uses the
   * uiAppProps::dialogStyleClasses of the application.
   *
   * @return True when connected
   */
  bool configure(uiApp * app);

  /**
   * @brief Makes sure that the network is connected (InputBox dialogs)
   *
   * Connects with the saved credentials. Without credentials, or when the connection fails, asks the user whether to
   * configure the network.
   *
   * @return True when connected
   */
  bool check(InputBox * inputBox);

  /**
   * @brief Makes sure that the network is connected (uiApp dialogs)
   *
   * @return True when connected
   */
  bool check(uiApp * app);

  /**
   * @brief Disconnects from the network
   */
  void disconnect();

  /**
   * @brief True when connected
   */
  bool connected()                            { return m_connection.state() == WiFiConnectionState::Connected; }

  /**
   * @brief The connection (IP address, SSID...)
   */
  WiFiConnection & connection()               { return m_connection; }

private:

  void importOldCredentials();
  bool getPassword(char * password, int size);
  void setNetwork(char const * SSID, char const * password);
  bool startConnection();

  Preferences *    m_oldPreferences;
  WiFiConnection   m_connection;
};



} // end of namespace
