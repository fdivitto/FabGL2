#include "fabgl.h"
#include "devdrivers/songplayer.h"

// the bank of sounds and the song, inside the firmware
alignas(4) static const uint8_t bankData[] = {
#embed "gm_small.sf2"
};
static const uint8_t songData[] = {
#embed "night_drive.mid"
};

static const int SampleRate = 22050;

fabgl::SoundGenerator  soundGenerator(SampleRate);
fabgl::StreamGenerator stream;
fabgl::SoundFont       bank;
fabgl::SampleSynth     synth;
fabgl::MIDIFile        file;
fabgl::MIDIPlayer      player(&synth);

// calculates the sound: write() waits when there is no room
static void soundTask(void *)
{
  int16_t samples[fabgl::SampleSynth::BLOCK];
  while (true) {
    player.render(samples);
    stream.write(samples, fabgl::SampleSynth::BLOCK);
  }
}

extern "C" void app_main()
{
  if (!bank.open(bankData, sizeof(bankData)) || !file.open(songData, sizeof(songData))) {
    printf("Bank or song not valid\n");
    return;
  }
  synth.begin(SampleRate, 24);                     // 24 voices
  synth.setFont(&bank);
  player.setFile(&file);

  // track 3 (channel 2): softer, with more reverb and a low pass filter
  auto & strip = player.strip(2);
  strip.gain   = 0.6f;
  strip.reverb = 90;                               // 0..127, -1 = as in the song
  strip.filter.set(fabgl::TrackFilterType::LowPass, 1500, 1.5f);

  stream.begin(2048);
  soundGenerator.setOversampling(16);
  soundGenerator.attach(&stream);
  stream.enable(true);
  soundGenerator.play(true);
  xTaskCreatePinnedToCore(soundTask, "sound", 6144, nullptr, 18, nullptr, 0);

  player.play();
  while (true) {
    int bar, beat;
    file.barAt(player.tick(), &bar, &beat);
    printf("%.1f s, bar %d beat %d, %d voices\n",
           player.position(), bar + 1, beat + 1, synth.activeVoices());
    vTaskDelay(pdMS_TO_TICKS(1000));
  }
}
