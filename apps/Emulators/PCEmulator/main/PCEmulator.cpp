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


 /* Instructions:

    - to run this application you need an ESP32 with PSRAM installed and an SD-CARD slot (ie TTGO VGA32 v1.4 or FabGL Development Board with WROVER)
    - PSRAM is mapped by ESP-IDF (CONFIG_SPIRAM_USE_MEMMAP=y, see sdkconfig.defaults) and accessed directly by the emulator
    - ESP32-S3 with a TFT display (Freenove FNK0104 480x320, FNK0115 800x480), Bluetooth keyboard and mouse:
      idf.py set-target esp32s3 build flash (see sdkconfig.defaults.esp32s3)
    - the partition table is provided (partitions.csv, large app partition)
    - build and flash with: idf.py build flash monitor

 */


#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "esp_system.h"
#include <memory>
#include <unistd.h>

extern "C" {
#include "esp_psram.h"
}
#include "esp_sntp.h"


#include "fabgl.h"
#include "network/downloader.h"

#include "mconf.h"
#include "machine.h"


// 1 = restart the board after the date and time are taken from SNTP (the old behavior: the WiFi memory is given
//     back completely). 0 = turn the WiFi off and go on (about 6 KB of internal RAM stay in use: the lwIP task).
#define RESTART_AFTER_TIME_SET 0



// UART Pins for USB serial (COM1, ESP32 only)
#define UART_URX 3
#define UART_UTX 1



using std::unique_ptr;

using fabgl::StringList;
using fabgl::imin;
using fabgl::imax;



Preferences   preferences;
InputBox      ibox;
Machine     * machine;

#if !FABGL_HAS_VGA
// TFT display (ESP32-S3): the whole panel, shared by the user interface (16 colors frame buffer) and the PC screen
// (fabgl::ScanlineView of the graphics adapter, shown with setExternalFrame())
static fabgl::TFT16Controller tft;
#endif

// theme of the user interface (launcher, dialogs, configuration editor)
fabgl::uiDarkTheme theme(fabgl::uiThemeAccent::Orange);

// header of the screens
static constexpr char const * Title   = "PC Emulator";
static constexpr char const * Credits = "www.fabgl.com - Fabrizio Di Vittorio";


// user interface resolution (VGA). 16 colors need 96 KB of RAM for the frame buffer. The menu shown while the emulator
// runs (SYSREQ) uses 4 colors: the machine needs the memory. TFT: the whole panel, 16 colors, frame buffer in PSRAM
#define UI_WIDTH      512
#define UI_HEIGHT     384
#define UI_COLORS     16
#define SYSREQ_WIDTH  500
#define SYSREQ_HEIGHT 400
#define SYSREQ_COLORS 4


// starts the display used by the user interface and sets the theme palette
static void beginUI(int width, int height, int colors)
{
#if FABGL_HAS_VGA
  ibox.begin(VGA_640x480_60Hz, width, height, colors);
  if (colors == 16)
    theme.setupPalette(static_cast<fabgl::VGA16Controller *>(ibox.getDisplayController()));
  else
    theme.setupPalette(static_cast<fabgl::VGA4Controller *>(ibox.getDisplayController()));
#else
  // the panel shows the frame buffer of the controller again (not the PC screen)
  tft.setExternalFrame(nullptr);
  ibox.begin(&tft);
  theme.setupPalette(&tft);
  PS2Controller::keyboard()->enableVirtualKeys(true, true);
#endif
  ibox.setBackgroundColor(theme.ink(fabgl::uiThemeInk::Desktop));
  // every dialog gets the theme, with the header on top
  theme.apply(&ibox, Title, Credits);
}


// noinit! Used to maintain datetime between reboots
__NOINIT_ATTR static timeval savedTimeValue;


// WiFi credentials, shared by the FabGL apps (moved from the app preferences of the old versions)
static fabgl::WiFiManager wifi(&preferences);
static bool wifiConnected = false;
static bool downloadOK    = false;


// connects with the saved credentials, or asks to configure the WiFi
bool checkWiFi()
{
  wifiConnected = wifi.check(&ibox);
  return wifiConnected;
}


// handle soft restart
void shutdownHandler()
{
  // save current datetime into Preferences
  gettimeofday(&savedTimeValue, nullptr);
}


void updateDateTime()
{
  // Set timezone
  setenv("TZ", "CET-1CEST,M3.5.0,M10.5.0/3", 1);
  tzset();

  // get datetime from savedTimeValue? (noinit section)
  if (esp_reset_reason() == ESP_RST_SW) {
    // adjust time taking account elapsed time since ESP32 started
    savedTimeValue.tv_usec += (int) esp_timer_get_time();
    savedTimeValue.tv_sec  += savedTimeValue.tv_usec / 1000000;
    savedTimeValue.tv_usec %= 1000000;
    settimeofday(&savedTimeValue, nullptr);
    return;
  }

  if (checkWiFi()) {

    // we need time right now
    ibox.progressBox("", nullptr, true, 200, [&](fabgl::ProgressForm * form) {
      esp_sntp_setoperatingmode(SNTP_OPMODE_POLL);
      esp_sntp_setservername(0, "pool.ntp.org");
      esp_sntp_init();
      for (int i = 0; i < 12 && sntp_get_sync_status() != SNTP_SYNC_STATUS_COMPLETED; ++i) {
        form->update(i * 100 / 12, "Getting date-time from SNTP...");
        vTaskDelay(pdMS_TO_TICKS(500));
      }
      esp_sntp_stop();
      #if RESTART_AFTER_TIME_SET
      ibox.setAutoOK(2);
      ibox.message("", "Date and Time updated. Restarting...");
      esp_restart();
      #endif
    });
    // WiFi deinitialized (its memory goes back to the heap, except the lwIP task)
    wifi.disconnect();
    wifiConnected = false;

  } else {

    // set default time
    struct tm tm = { };
    tm.tm_hour = 8;
    tm.tm_mday = 14;
    tm.tm_mon  = 7;
    tm.tm_year = 84;
    timeval now = { };
    now.tv_sec = mktime(&tm);
    settimeofday(&now, nullptr);

  }
}


// returns the file name of a disk image. When url is an URL the image is downloaded to the SD card, unless it is
// already there (fabgl::Downloader: "<name>.part" renamed when complete, resumed after a failure, an abort or a reset).
// The name of a downloaded image is its decoded last part of the URL, stored in filename
char const * getDisk(char const * url, char * filename, size_t filenameSize)
{
  if (!url)
    return nullptr;
  FileBrowser fb(SD_MOUNT_PATH);
  if (!fabgl::Downloader::isURL(url))
    return fb.filePathExists(url) ? url : nullptr;
  fabgl::Downloader::fileNameFromURL(url, filename, filenameSize);
  if (!fb.exists(filename, false)) {
#if FABGL_HAS_VGA
    // the 16 color frame buffer (96 KB) leaves too little internal RAM for WiFi + TLS (the handshake with the 4096 bit
    // RSA chain of www.fabglib.org ran out of memory with 52 KB free): 4 colors while downloading (same video mode).
    // The UI is not restored: after the downloads the app restarts, after a failure too
    static bool UI4Colors = false;
    if (!UI4Colors) {
      UI4Colors = true;
      ibox.end();
      beginUI(UI_WIDTH, UI_HEIGHT, SYSREQ_COLORS);
    }
#endif
    if (!checkWiFi())
      return nullptr;
    char path[strlen(SD_MOUNT_PATH) + 1 + strlen(filename) + 1];
    sprintf(path, "%s/%s", SD_MOUNT_PATH, filename);
    fabgl::Downloader downloader;
    if (downloader.download(&ibox, url, path) != fabgl::DownloadResult::OK) {
      downloadOK = false;
      return nullptr;
    }
  }
  return filename;
}


// user pressed SYSREQ (ALT + PRINTSCREEN)
void sysReqCallback()
{
  machine->graphicsAdapter()->enableVideo(false);
  beginUI(SYSREQ_WIDTH, SYSREQ_HEIGHT, SYSREQ_COLORS);

  int s = ibox.menu("", "Select a command", "Restart Emulator;Restart Machine;Mount Disk;Continue");
  switch (s) {

    // Restart Emulator
    case 0:
      esp_restart();
      break;
      
    // Restart Machine
    case 1:
      machine->trigReset();
      break;

    // Mount Disk
    case 2:
    {
      int s = ibox.menu("", "Select Drive", "Floppy A (fd0);Floppy B (fd1)");
      if (s > -1) {
        constexpr int MAXNAMELEN = 256;
        unique_ptr<char[]> dir(new char[MAXNAMELEN + 1] { '/', 'S', 'D', 0 } );
        unique_ptr<char[]> filename(new char[MAXNAMELEN + 1] { 0 } );
        if (machine->diskFilename(s))
          strcpy(filename.get(), machine->diskFilename(s));
        if (ibox.fileSelector("Select Disk Image", "Image Filename", dir.get(), MAXNAMELEN, filename.get(), MAXNAMELEN) == InputResult::Enter) {
          machine->setDriveImage(s, filename.get());
        }
      }
      break;
    }

    // Continue
    default:
      break;
  }

  ibox.end();
  PS2Controller::keyboard()->enableVirtualKeys(false, false); // don't use virtual keys
  machine->graphicsAdapter()->enableVideo(true);
}


// what the launcher shows of a configuration
static void describeMachine(fabgl::MachineLauncherItem * item)
{
  static char const * DriveName[DISKCOUNT]   = { "Floppy A", "Floppy B", "Hard Disk C", "Hard Disk D" };
  static char const * DriveLetter[DISKCOUNT] = { "A:", "B:", "C:", "D:" };

  auto conf = item->conf;
  int  boot = conf->choice("boot");
  item->icon = boot < 2 ? fabgl::LauncherIcon::Floppy : fabgl::LauncherIcon::HardDisk;
  item->addField("Boot from", DriveName[boot]);
  bool fpu = conf->choice("fpu") == 1;
  item->addField("CPU", conf->choice("cpu") ? (fpu ? "80286 + 80287" : "80286") : (fpu ? "8086 + 8087" : "8086"));
  item->addField("Video", conf->choice("video") ? "VGA" : "CGA / Hercules");
  for (int i = 0; i < DISKCOUNT; ++i) {
    int chs[3] = { };
    char geometry[40] = "";
    if (CHSTag[i] && conf->getInts(CHSTag[i], chs, 3) == 3 && chs[0] && chs[1] && chs[2])
      snprintf(geometry, sizeof(geometry), "CHS %d / %d / %d", chs[0], chs[1], chs[2]);
    item->addImage(DriveLetter[i], i == boot, conf->get(DriveTag[i]), geometry[0] ? geometry : nullptr);
  }
}


// WiFi network shown by the launcher
static void setWiFiStatus(fabgl::MachineLauncher * launcher)
{
  char SSID[33];
  char status[48] = "WiFi: not configured";
  if (wifi.getSSID(SSID, sizeof(SSID)))
    snprintf(status, sizeof(status), "WiFi: %s", SSID);
  launcher->setStatusText(status);
}


void setup()
{
  vTaskDelay(pdMS_TO_TICKS(500)); printf("\n\n\nReset\n\n");// DEBUG ONLY



  preferences.begin("PCEmulator", false);

  // uncomment to clear preferences
  //preferences.clear();
  
  // save some space reducing UI queue
  fabgl::BitmappedDisplayController::queueSize = 128;

#if !FABGL_HAS_VGA
  // Bluetooth keyboard and mouse (no PS/2 ports on ESP32-S3)
  PS2Controller::begin(fabgl::PS2Preset::KeyboardPort0_MousePort1, fabgl::KbdMode::GenerateVirtualKeys);
  // the whole panel: 480x320 (FNK0104) or 800x480 (FNK0115). Frame buffer in PSRAM: the internal RAM is for Bluetooth,
  // WiFi and the emulated video memory
  tft.setFrameBufferCaps(MALLOC_CAP_8BIT | MALLOC_CAP_SPIRAM);
  fabgl::beginDisplay16(&tft, nullptr);
#endif

  beginUI(UI_WIDTH, UI_HEIGHT, UI_COLORS);

  // This app requires PSRAM. ESP32: PSRAM is just mapped into the address space (CONFIG_SPIRAM_USE_MEMMAP=y) at
  // SOC_EXTRAM_DATA_LOW, and it is directly accessed by the app. Compiler workaround for PSRAM bug
  // (CONFIG_SPIRAM_CACHE_WORKAROUND) is disabled because it slows down CPU too much (see sdkconfig.defaults).
  // ESP32-S3: the emulated memory is allocated from the PSRAM heap.
  if (!esp_psram_is_initialized())
    ibox.message("Error!", "This app requires a board with PSRAM!", nullptr, nullptr);

  if (!FileBrowser::mountSDCard(false, SD_MOUNT_PATH, 12))   // two handles for each disk image (see Machine::diskRead())
    ibox.message("Error!", "This app requires a SD-CARD!", nullptr, nullptr);

  // uncomment to format SD!
  //FileBrowser::format(fabgl::DriveType::SDCard, 0);

  esp_register_shutdown_handler(shutdownHandler);

  updateDateTime();


  // the launcher: select a machine configuration, edit them, browse files, configure WiFi
  fabgl::MachineConf mconf(MachineConfFields, sizeof(MachineConfFields) / sizeof(MachineConfFields[0]), SD_MOUNT_PATH, MACHINE_CONF_FILENAME, DefaultConfFile);
  fabgl::MachineLauncher launcher(&ibox, &theme, &mconf, Title, Credits);
  launcher.onLoadItem = describeMachine;
  launcher.setDiskImageFormats(DiskImageFormats, sizeof(DiskImageFormats) / sizeof(DiskImageFormats[0]), "newimage.img");
  launcher.addCommand("WiFi", VirtualKey::VK_F4, "F4", [&]() {
    // only to save the credentials: the network is used when a disk must be downloaded
    wifi.configure(&ibox);
    wifi.disconnect();
    setWiFiStatus(&launcher);
  });
  setWiFiStatus(&launcher);

  auto conf = launcher.run(preferences.getInt("dconf", 0));
  preferences.putInt("dconf", launcher.selectedIndex());

  // setup selected configuration
  char const * diskFilename[DISKCOUNT] = { };
  static char  downloadedName[DISKCOUNT][128];
  downloadOK = true;
  for (int i = 0; i < DISKCOUNT && downloadOK; ++i)
    diskFilename[i] = getDisk(conf->get(DriveTag[i]), downloadedName[i], sizeof(downloadedName[i]));

  if (!downloadOK || (!diskFilename[0] && !diskFilename[2])) {
    // unable to get boot disks
    ibox.message("Error!", "Unable to get system disks!");
    esp_restart();
  }

  if (wifiConnected) {
    // disk downloaded from the Internet, need to reboot to fully disable wifi
    ibox.setAutoOK(2);
    ibox.message("", "Disks downloaded. Restarting...");
    esp_restart();
  }

  ibox.end();
  
  // without WiFi it is possible to increase SD card speed
  FileBrowser::setSDCardMaxFreqKHz(SDMMC_FREQ_DEFAULT);
  FileBrowser::remountSDCard();

  machine = new Machine;

  machine->setBaseDirectory(SD_MOUNT_PATH);
  for (int i = 0; i < DISKCOUNT; ++i) {
    int chs[3] = { };
    if (CHSTag[i])
      conf->getInts(CHSTag[i], chs, 3);
    machine->setDriveImage(i, diskFilename[i], chs[0], chs[1], chs[2]);
  }

  machine->setBootDrive(conf->choice("boot"));
  machine->setCPU286(conf->choice("cpu") == 1);
  machine->setFPU(conf->choice("fpu") == 1);
  machine->setVGA(conf->choice("video") == 1);
  
#if PC_HAS_COM
  auto serial1 = new SerialPort;
  serial1->setSignals(UART_URX, UART_UTX);
  machine->setCOM1(serial1);
#endif

#if !FABGL_HAS_VGA
  // the PC screen on the panel used by the user interface
  machine->graphicsAdapter()->setDisplay(&tft);
#endif

  /*
  printf("MALLOC_CAP_32BIT : %d bytes (largest %d bytes)\r\n", heap_caps_get_free_size(MALLOC_CAP_32BIT), heap_caps_get_largest_free_block(MALLOC_CAP_32BIT));
  printf("MALLOC_CAP_8BIT  : %d bytes (largest %d bytes)\r\n", heap_caps_get_free_size(MALLOC_CAP_8BIT), heap_caps_get_largest_free_block(MALLOC_CAP_8BIT));
  printf("MALLOC_CAP_DMA   : %d bytes (largest %d bytes)\r\n\n", heap_caps_get_free_size(MALLOC_CAP_DMA), heap_caps_get_largest_free_block(MALLOC_CAP_DMA));

  heap_caps_dump_all();
  */

  machine->setSysReqCallback(sysReqCallback);

  machine->run();
}



#if FABGLIB_VGAXCONTROLLER_PERFORMANCE_CHECK
namespace fabgl {
  extern volatile uint64_t s_vgapalctrlcycles;
}
using fabgl::s_vgapalctrlcycles;
#endif



void loop()
{

#if FABGLIB_VGAXCONTROLLER_PERFORMANCE_CHECK
  static uint32_t tcpu = 0, s1 = 0, count = 0;
  tcpu = machine->ticksCounter();
  s_vgapalctrlcycles = 0;
  s1 = fabgl::getCycleCount();
  vTaskDelay(pdMS_TO_TICKS(1000));
  printf("%d\tCPU: %d", count, machine->ticksCounter() - tcpu);
  printf("   Graph: %lld / %d   (%d%%)\n", s_vgapalctrlcycles, fabgl::getCycleCount() - s1, (int)((double)s_vgapalctrlcycles/240000000*100));
  ++count;
#else

  vTaskDelete(NULL);

#endif
}


extern "C" void app_main()
{
  setup();
  while (true)
    loop();
}
