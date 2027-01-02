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


/*
 * FabGL Synth: polyphonic synthesizer with 8 voices, resonant filter, LFO, arpeggiator and 64 presets.
 * It is played with the touch screen, with the mouse, with a PS/2 keyboard and with a MIDI keyboard (Bluetooth LE).
 *
 * VGA boards (ESP32) and ESP32-S3 boards with a touch screen (Freenove FNK0104 and FNK0115).
 *
 *   pages.h     user interface, made with FabTouch
 *   views.h     controls made for this application: waveforms, envelopes, filter
 *   player.h    from the presets to fabgl::PolySynth, and the notes
 *   presets.h   the factory sounds
 */


#include <atomic>

#include "esp_heap_caps.h"
#include "esp_log.h"

#include "fabgl.h"
#include "comdrivers/blemidi.h"

#include "pages.h"


static const char * TAG = "Synth";


// presets saved in the flash memory (NVS)
class FlashBank : public Bank {

public:

  void load()
  {
    // the presets of version 1 have no arpeggiator
    m_bank.acceptVersion(1, PRESET_V1_SIZE);
    m_bank.onLoad = [this] (int index, int version) {
      if (version == 1)
        items[index].arp = PresetArp();
      items[index].name[PRESET_NAME_SIZE - 1] = 0;
    };
    m_bank.load();
  }

  bool save(int index) override           { return m_bank.save(index); }

private:

  static constexpr int VERSION = 2;       // to be changed with the layout of Preset (2: arpeggiator)

  fabgl::PresetBank m_bank { "synth", VERSION, items, sizeof(Preset), PRESETS_COUNT, FactoryPresets };
};


static fabgl::SoundGenerator soundGenerator;
static fabgl::PolySynth      synth(8);
static fabgl::BLEMIDI        midi;

static ft::App   app;
static FlashBank bank;
static Player    player(synth);
static Pages     pages(player, bank);

// the Bluetooth task has asked to read the messages
static std::atomic<bool> midiPending { false };


// any channel. Like the other notes they are played by the task of the user interface
static void readMIDI()
{
  midiPending = false;
  fabgl::MIDIMessage msg;
  while (midi.getMessage(&msg))
    switch (msg.status & 0xF0) {
      case 0x90:
        pages.midiNote(msg.data1, msg.data2 > 0);       // velocity 0 = note off
        break;
      case 0x80:
        pages.midiNote(msg.data1, false);
        break;
      case 0xB0:
        if (msg.data1 == 120 || msg.data1 == 123)       // all sound off, all notes off
          pages.midiAllOff();
        break;
    }
}


extern "C" void app_main()
{
#if FABGL_HAS_VGA
  // the internal memory reserved for classic Bluetooth, that BLE-MIDI doesn't use
  fabgl::BLEMIDI::releaseClassicBTMemory();
#endif

  bank.load();

  if (!app.begin()) {
    ESP_LOGE(TAG, "not enough memory");
    return;
  }

  // DAC at 16 * 16 KHz with noise shaping: the 16 bit mix keeps its resolution on the 8 bit DAC
  soundGenerator.setOversampling(16);
  synth.begin(&soundGenerator);

  pages.onVolume = [] (int value) { soundGenerator.setVolume(value); };
  Pages::setTheme(app);
  pages.build(app);
  app.every(40, [] { pages.update(midi.connected()); });

  midi.onMessages = [] {
    if (!midiPending.exchange(true) && !app.post(readMIDI))
      midiPending = false;       // queue full: the next message asks again
  };
  midi.begin("FabGL Synth");

  ESP_LOGI(TAG, "%dx%d, free internal memory %d KB", app.width(), app.height(),
           (int) heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT) / 1024);
  app.run();
}
