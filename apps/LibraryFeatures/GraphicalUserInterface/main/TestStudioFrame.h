#pragma once

#include "esp_timer.h"


/* Pages (uiPageSet with a uiTileSelector as tab bar) with the remaining controls:

  - Mixer:     uiPad (keys 1-6 too), uiFader (vertical and horizontal), uiSegmentDisplay
  - Sequencer: uiStepGrid with a running playhead, tempo fader, step and BPM displays
  - Colors:    uiColorListBox, uiColorComboBox, uiColorBox (the 16 slots of the palette), uiSimpleMenu that selects
               the picture shown by a uiImage
  - Files:     uiFileBrowser (the root lists the mounted drives: insert an SD card)
*/


struct TestStudioFrame : public uiFrame {

  static constexpr int Channels    = 6;
  static constexpr int Steps       = 16;
  static constexpr int PictureSize = 64;
  static constexpr int Pictures    = 3;

  uiTileSelector *   tabs;
  uiPageSet *        pages;

  // mixer
  uiPad *            pads[Channels];
  uiFader *          faders[Channels];
  uiLabel *          faderLabels[Channels];
  uiSegmentDisplay * levelDisplay, * hitsDisplay;
  uiFader *          masterFader;
  int                hits;
  int64_t            litUntil[Channels];

  // sequencer
  uiStepGrid *       grid;
  uiToggleSwitch *   playSwitch;
  uiFader *          tempoFader;
  uiSegmentDisplay * bpmDisplay, * stepDisplay;
  int                step;
  int64_t            nextStepTime;

  // colors
  uiColorListBox *   colorList;
  uiColorComboBox *  colorCombo;
  uiColorBox *       colorBox;
  bool               syncingColors;
  uiSimpleMenu *     pictureMenu;
  uiImage *          image;
  uint8_t *          pictureData[Pictures];
  Bitmap *           pictures[Pictures];

  // files
  uiFileBrowser *    fileBrowser;
  uiLabel *          dirLabel, * fileLabel;

  uiTimerHandle      timer;

  TestStudioFrame(uiFrame * parent)
    : uiFrame(parent, "Studio", Point(24, 10), Size(596, 404), false, uiThemeStyle::Frame),
      hits(0),
      step(-1),
      nextStepTime(0),
      syncingColors(false),
      timer(nullptr)
  {
    for (auto & t : litUntil)
      t = 0;

    int x0 = clientPos().X + 10;
    int y0 = clientPos().Y + 8;
    int w  = clientSize().width - 20;
    int h  = clientSize().height - 8 - 34 - 14;   // 14: strip of the size grip

    // tab bar: empty items, the names are painted in onPaintTile
    static char const * TabNames[] = { "Mixer", "Sequencer", "Colors", "Files" };
    tabs = new uiTileSelector(this, Point(x0, y0), Size(360, 26), true, uiThemeStyle::TileSelector);
    for (int i = 0; i < 4; ++i)
      tabs->items().append("");
    tabs->onPaintTile = [&](int index, Rect const & r, bool selected) {
      auto cv = tabs->canvas();
      cv->setPenColor(selected ? ink(Ink::Accent) : ink(Ink::Text));
      cv->setGlyphOptions(GlyphOptions().FillBackground(false).Bold(selected));
      cv->drawTextAligned(NormalFont, (r.X1 + r.X2) / 2, (r.Y1 + r.Y2 - NormalFont->height) / 2 + 1, TabNames[index], fabgl::TextAlign::Center, selected);
    };

    // one card per page: hiding the card hides its controls
    pages = new uiPageSet(this);
    pages->beginPage();
    createMixerPage(x0, y0 + 34, w, h);
    pages->endPage();
    pages->beginPage();
    createSequencerPage(x0, y0 + 34, w, h);
    pages->endPage();
    pages->beginPage();
    createColorsPage(x0, y0 + 34, w, h);
    pages->endPage();
    pages->beginPage();
    createFilesPage(x0, y0 + 34, w, h);
    pages->endPage();
    pages->setSelector(tabs);
    pages->showPage(0);

    // keys 1..6 hit the pads
    onKeyDown = [&](uiKeyEventInfo const & key) {
      if (key.VK >= fabgl::VK_1 && key.VK <= fabgl::VK_6 && !key.CTRL && !key.LALT)
        hit(key.VK - fabgl::VK_1);
    };

    // the sequencer and the pad lights run only while the window is visible
    onShow = [&]() { timer = app()->setTimer(this, 20); };
    onHide = [&]() {
      if (timer)
        app()->killTimer(timer);
      timer = nullptr;
    };
    onTimer = [&](uiTimerHandle tHandle) { tick(); };
  }

  ~TestStudioFrame() {
    for (int i = 0; i < Pictures; ++i) {
      delete pictures[i];
      free(pictureData[i]);
    }
  }

  uiPanel * createPage(int x, int y, int w, int h) {
    return new uiPanel(this, Point(x, y), Size(w, h), true, uiThemeStyle::Card);
  }

  ////////////////////////////////////////////////////////////////////////////////////
  // Mixer

  void createMixerPage(int x, int y, int w, int h) {
    static char const * Names[Channels] = { "KICK", "SNARE", "HAT", "CLAP", "TOM", "RIDE" };
    auto card = createPage(x, y, w, h);

    for (int i = 0; i < Channels; ++i) {
      int cx = 12 + i * 62;
      char key[2] = { (char) ('1' + i), 0 };
      pads[i] = new uiPad(card, Names[i], Point(cx, 12), Size(54, 44), true, uiThemeStyle::Pad);
      pads[i]->padProps().led = uiPadLed::Top;
      pads[i]->setKeyLabel(key);
      pads[i]->onPress = [this, i]() { hit(i); };

      faders[i] = new uiFader(card, Point(cx + 11, 66), Size(32, h - 66 - 30), true, uiThemeStyle::Fader);
      faderLabels[i] = new uiLabel(card, "", Point(cx, h - 24), Size(54, 16), true, uiThemeStyle::LabelValue);
      faderLabels[i]->labelStyle().textAlign = uiHAlign::Center;
      faders[i]->onChange = [this, i]() {
        faderLabels[i]->setTextFmt("%d", faders[i]->position());
        faderLabels[i]->repaint();
        levelDisplay->setNumber(faders[i]->position());
      };
    }

    int rx = 12 + Channels * 62 + 10;
    int rw = w - rx - 12;
    new uiStaticLabel(card, "Level", Point(rx, 12), true, uiThemeStyle::LabelDim);
    levelDisplay = new uiSegmentDisplay(card, Point(rx, 30), Size(rw, 50), 3, true, uiThemeStyle::SegmentDisplay);

    new uiStaticLabel(card, "Hits", Point(rx, 94), true, uiThemeStyle::LabelDim);
    hitsDisplay = new uiSegmentDisplay(card, Point(rx, 112), Size(rw, 50), 4, true, uiThemeStyle::SegmentDisplay);
    hitsDisplay->segmentDisplayProps().slant = 5;
    hitsDisplay->setNumber(0, true);

    new uiStaticLabel(card, "Master", Point(rx, 176), true, uiThemeStyle::LabelDim);
    masterFader = new uiFader(card, Point(rx, 194), Size(rw, 30), true, uiThemeStyle::Fader);
    masterFader->faderProps().orientation = uiOrientation::Horizontal;
    masterFader->faderProps().showLevel   = true;
    masterFader->onChange = [&]() { levelDisplay->setNumber(masterFader->position()); };

    new uiStaticLabel(card, "Click or press 1-6", Point(rx, 238), true, uiThemeStyle::LabelDim);
    new uiStaticLabel(card, "Double click: default", Point(rx, 254), true, uiThemeStyle::LabelDim);

    for (int i = 0; i < Channels; ++i)
      faders[i]->setup(0, 100, 75 - i * 5);   // calls onChange
    masterFader->setup(0, 100, 80);
  }

  void hit(int channel) {
    ++hits;
    hitsDisplay->setNumber(hits % 10000, true);
    pads[channel]->setLit(true);
    litUntil[channel] = esp_timer_get_time() + 120000;
  }

  ////////////////////////////////////////////////////////////////////////////////////
  // Sequencer

  void createSequencerPage(int x, int y, int w, int h) {
    static char const * Names[Channels] = { "KICK", "SNARE", "HAT", "CLAP", "TOM", "RIDE" };
    static char const * Pattern[Channels] = {
      "3000200030002000",
      "0000300000003000",
      "2121212121212121",
      "0000000000001001",
      "0000000000000230",
      "1000000010000000",
    };
    auto card = createPage(x, y, w, h);

    int gh = h - 80;
    grid = new uiStepGrid(card, Point(10, 10), Size(w - 20, gh), Channels, Steps, true, uiThemeStyle::StepGrid);
    for (int r = 0; r < Channels; ++r) {
      grid->setRowLabel(r, Names[r]);
      for (int c = 0; c < Steps; ++c)
        grid->setCell(r, c, Pattern[r][c] - '0', false);
    }
    grid->selectRow(0);
    grid->onLabelClick = [&](int row, int button) {
      if (button == 3)
        grid->setRowMuted(row, !grid->rowMuted(row));   // right click (or long press): mute
      else
        grid->selectRow(row);
    };

    int cy = gh + 24;
    new uiStaticLabel(card, "Play", Point(10, cy + 4), true, uiThemeStyle::Label);
    playSwitch = new uiToggleSwitch(card, Point(46, cy), Size(66, 22), true, true, uiThemeStyle::ToggleSwitch);
    playSwitch->onChange = [&]() {
      if (!playSwitch->checked()) {
        grid->setPlayhead(-1);
        for (int r = 0; r < Channels; ++r)
          grid->setRowActive(r, false);
      }
    };

    new uiStaticLabel(card, "Tempo", Point(130, cy + 4), true, uiThemeStyle::Label);
    tempoFader = new uiFader(card, Point(180, cy - 2), Size(170, 28), true, uiThemeStyle::Fader);
    tempoFader->faderProps().orientation = uiOrientation::Horizontal;
    tempoFader->faderProps().ticks       = 15;

    new uiStaticLabel(card, "BPM", Point(366, cy - 10), true, uiThemeStyle::LabelDim);
    bpmDisplay  = new uiSegmentDisplay(card, Point(366, cy + 6), Size(66, 32), 3, true, uiThemeStyle::SegmentDisplay);
    new uiStaticLabel(card, "Step", Point(446, cy - 10), true, uiThemeStyle::LabelDim);
    stepDisplay = new uiSegmentDisplay(card, Point(446, cy + 6), Size(46, 32), 2, true, uiThemeStyle::SegmentDisplay);

    tempoFader->onChange = [&]() { bpmDisplay->setNumber(tempoFader->position()); };
    tempoFader->setup(60, 200, 120);
  }

  void tick() {
    int64_t now = esp_timer_get_time();

    // pads lit by a hit
    for (int i = 0; i < Channels; ++i)
      if (litUntil[i] && now >= litUntil[i]) {
        litUntil[i] = 0;
        pads[i]->setLit(false);
      }

    // sequencer: 4 steps per beat
    if (!playSwitch->checked())
      return;
    if (now < nextStepTime)
      return;
    int64_t stepTime = 60000000LL / tempoFader->position() / 4;
    nextStepTime = (nextStepTime && now - nextStepTime < stepTime) ? nextStepTime + stepTime : now + stepTime;
    step = (step + 1) % Steps;
    grid->setPlayhead(step);
    stepDisplay->setNumber(step + 1);
    for (int r = 0; r < Channels; ++r) {
      bool active = grid->cell(r, step) > 0 && !grid->rowMuted(r);
      grid->setRowActive(r, active);
      if (active)
        hit(r);
    }
  }

  ////////////////////////////////////////////////////////////////////////////////////
  // Colors

  void createColorsPage(int x, int y, int w, int h) {
    auto card = createPage(x, y, w, h);

    new uiStaticLabel(card, "Palette", Point(12, 8), true, uiThemeStyle::LabelTitle);
    colorList = new uiColorListBox(card, Point(12, 32), Size(130, h - 44), true, uiThemeStyle::ListBox);

    new uiStaticLabel(card, "Color Combo Box", Point(160, 32), true, uiThemeStyle::LabelDim);
    colorCombo = new uiColorComboBox(card, Point(160, 50), Size(150, 24), 140, true, uiThemeStyle::ComboBox);

    new uiStaticLabel(card, "Color Box", Point(160, 88), true, uiThemeStyle::LabelDim);
    colorBox = new uiColorBox(card, Point(160, 106), Size(150, 70), Color::BrightRed, true);

    // selectItem() calls onChange again: the flag stops the loop between list and combo box
    auto select = [this](Color color) {
      if (syncingColors)
        return;
      syncingColors = true;
      colorList->selectItem((int) color);
      colorCombo->selectColor(color);
      colorBox->setColor(color);
      syncingColors = false;
    };
    colorList->onChange  = [this, select]() { select(colorList->color()); };
    colorCombo->onChange = [this, select]() { select(colorCombo->selectedColor()); };
    select(Color::BrightRed);

    // pictures: RGBA2222 bitmaps drawn with the theme colors
    new uiStaticLabel(card, "Pictures", Point(330, 8), true, uiThemeStyle::LabelTitle);
    pictureMenu = new uiSimpleMenu(card, Point(330, 32), Size(110, 70), true, uiThemeStyle::ListBox);
    pictureMenu->items().appendSepList("Target;Checker;Bars", ';');
    createPictures();
    image = new uiImage(card, pictures[0], Point(460, 32), Size(PictureSize + 2, PictureSize + 2), true);
    image->imageStyle().backgroundColor = ink(Ink::Card);
    image->windowStyle().borderSize  = 1;
    image->windowStyle().borderColor = ink(Ink::Border);
    pictureMenu->onSelect = [&](int index) {
      if (index >= 0)
        image->setBitmap(pictures[index]);
    };
    pictureMenu->items().select(0, true);

    new uiStaticLabel(card, "Click an item of the menu", Point(330, 112), true, uiThemeStyle::LabelDim);
  }

  static uint8_t toRGBA2222(RGB888 const & c) {
    return (c.R >> 6) | ((c.G >> 6) << 2) | ((c.B >> 6) << 4) | (3 << 6);
  }

  void createPictures() {
    uint8_t accent = toRGBA2222(ink(Ink::Accent));
    uint8_t white  = toRGBA2222(ink(Ink::White));
    uint8_t card   = toRGBA2222(ink(Ink::Card));
    uint8_t border = toRGBA2222(ink(Ink::Border));
    uint8_t bars[] = { toRGBA2222(ink(Ink::Accent)), toRGBA2222(ink(Ink::Green)), toRGBA2222(ink(Ink::Red)),
                       toRGBA2222(ink(Ink::Amber)), toRGBA2222(ink(Ink::White)), toRGBA2222(ink(Ink::TextDim)),
                       toRGBA2222(ink(Ink::AccentDark)), toRGBA2222(ink(Ink::Hover)) };
    constexpr int S = PictureSize;
    for (int p = 0; p < Pictures; ++p) {
      pictureData[p] = (uint8_t *) malloc(S * S);
      for (int y = 0; y < S; ++y)
        for (int x = 0; x < S; ++x) {
          uint8_t v = 0;   // transparent
          int dx = 2 * x - S + 1, dy = 2 * y - S + 1;
          int d2 = (dx * dx + dy * dy) / 4;
          switch (p) {
            case 0:   // target: rings, transparent corners
              if (d2 < (S / 2) * (S / 2))
                v = ((int) sqrtf(d2) / 5) % 2 ? accent : white;
              break;
            case 1:   // checker
              v = ((x / 8) + (y / 8)) % 2 ? accent : card;
              if (x == 0 || y == 0 || x == S - 1 || y == S - 1)
                v = border;
              break;
            case 2:   // bars
              v = bars[x * 8 / S];
              break;
          }
          pictureData[p][y * S + x] = v;
        }
      pictures[p] = new Bitmap(S, S, pictureData[p], PixelFormat::RGBA2222);
    }
  }

  ////////////////////////////////////////////////////////////////////////////////////
  // Files

  void createFilesPage(int x, int y, int w, int h) {
    auto card = createPage(x, y, w, h);

    new uiStaticLabel(card, "File Browser", Point(12, 8), true, uiThemeStyle::LabelTitle);
    fileBrowser = new uiFileBrowser(card, Point(12, 32), Size(300, h - 44), true, uiThemeStyle::ListBox);
    fileBrowser->setDirectory("/");

    int rx = 330;
    new uiStaticLabel(card, "Directory", Point(rx, 32), true, uiThemeStyle::LabelDim);
    dirLabel  = new uiLabel(card, "", Point(rx, 50), Size(w - rx - 12, 18), true, uiThemeStyle::Label);
    new uiStaticLabel(card, "Selected", Point(rx, 78), true, uiThemeStyle::LabelDim);
    fileLabel = new uiLabel(card, "", Point(rx, 96), Size(w - rx - 12, 18), true, uiThemeStyle::Label);

    auto refresh = new uiButton(card, "Refresh", Point(rx, 128), Size(90, 26), uiButtonKind::Button, true, uiThemeStyle::Button);
    refresh->onClick = [&]() {
      fileBrowser->update();
      updateFileLabels();
    };

    new uiStaticLabel(card, "The root lists the mounted drives:", Point(rx, 170), true, uiThemeStyle::LabelDim);
    new uiStaticLabel(card, "insert an SD card and restart.", Point(rx, 186), true, uiThemeStyle::LabelDim);
    new uiStaticLabel(card, "Double click or Enter opens", Point(rx, 210), true, uiThemeStyle::LabelDim);
    new uiStaticLabel(card, "a folder.", Point(rx, 226), true, uiThemeStyle::LabelDim);

    fileBrowser->onChange   = [&]() { updateFileLabels(); };
    fileBrowser->onDblClick = [&]() { updateFileLabels(); };
    fileBrowser->onKeyUp    = [&](uiKeyEventInfo const & key) { updateFileLabels(); };
    updateFileLabels();
  }

  void updateFileLabels() {
    dirLabel->setText(fileBrowser->directory());
    auto name = fileBrowser->count() > 0 ? fileBrowser->filename() : nullptr;
    if (name)
      fileLabel->setTextFmt("%s%s", name, fileBrowser->isDirectory() ? "  (folder)" : "");
    else
      fileLabel->setText("-");
    dirLabel->repaint();
    fileLabel->repaint();
  }

};
