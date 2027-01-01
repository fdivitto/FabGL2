#include "fabgl.h"
#include "devdrivers/songplayer.h"

// il banco di suoni e il brano, dentro il firmware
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

// calcola il suono: write() aspetta quando non c'è posto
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
    printf("Banco o brano non valido\n");
    return;
  }
  synth.begin(SampleRate, 24);                     // 24 voci
  synth.setFont(&bank);
  player.setFile(&file);

  // traccia 3 (canale 2): piu' piano, con piu' riverbero e un filtro passa basso
  auto & strip = player.strip(2);
  strip.gain   = 0.6f;
  strip.reverb = 90;                               // 0..127, -1 = come nel brano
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
    printf("%.1f s, battuta %d tempo %d, %d voci\n",
           player.position(), bar + 1, beat + 1, synth.activeVoices());
    vTaskDelay(pdMS_TO_TICKS(1000));
  }
}
