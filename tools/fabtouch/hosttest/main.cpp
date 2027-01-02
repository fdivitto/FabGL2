// FabTouch on the Mac: pictures at the sizes of the three boards and checks. See run.sh

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include <thread>
#include <algorithm>

#define private public
#define protected public
#include "demopage.h"
#undef private
#undef protected

using namespace fabgl::touch;

#include "memoryoutput.h"

// part = "pages" (pictures), "random" or nullptr = both
static void board(std::string const & name, int w, int h, float scale, Kind kind, int capacity, char const * part)
{
  printf("%s %dx%d\n", name.c_str(), w, h);
  MemoryOutput out(w, h, scale, kind, capacity);
  App app;
  app.setOutput(&out);
  auto & home = buildDemoPage(app);
  app.frame(now);
  settle(app);
  out.save(name + "_1");
  CHECK(home.maxPosition() > 0);
  CHECK(!app.frame(now += 16));                 // nothing moves: nothing to draw
  app.resetStats();
  app.frame(now += 16);
  CHECK(app.stats().frames == 0);
  auto wanted = [&] (char const * p) { return !part || !strcmp(part, p); };

  int const low = home.screenArea().bottom() - 10;      // above the bar
  if (wanted("pages")) {
  // fling: the page goes on alone, then stops
  drag(app, 0, w * 3 / 4, low, w * 3 / 4, h / 4, 6);
  int p = home.position();
  CHECK(p > 0);
  app.frame(now += 16);
  out.save(name + "_2");
  settle(app);
  CHECK(home.position() > p);
  // a finger near the arc but not on it moves the arc, not the page
  home.scrollTo(0, false); settle(app);
  { int cx = int(w * (app.wide() ? .175f : .256f)), cy = int(h * (app.wide() ? .39f : .45f)), heating = demoValues.heating;
    int best, x = cx - int(56 * scale); while (x > 0 && app.findWidget(&home, x, cy, app.dp(12), &(best = INT32_MAX)) != &home) --x;
    drag(app, 0, x + 2, cy, x + 2, cy - int(30 * scale), 10); settle(app);
    CHECK(home.position() == 0 && demoValues.heating != heating);
    demoValues.heating = heating; settle(app); }
  // beyond the end: it comes back
  for (int i = 0; i < 12; ++i) { drag(app, 0, w / 2, low, w / 2, 20, 4); app.frame(now += 16); }
  settle(app);
  CHECK(home.position() == home.maxPosition());
  out.save(name + "_3");
  home.scrollTo(0);
  settle(app);
  CHECK(home.position() == 0);

  // every theme
  for (int i = 1; i <= Themes::Count; ++i) {
    demoValues.theme = i % Themes::Count;
    int frames = settle(app);
    CHECK(kind == Kind::VGA || frames > 8);      // the colors change gradually
    out.save(name + "_" + Themes::get(i % Themes::Count).name);
  }
  home.scrollTo(home.maxPosition(), false);
  app.setTheme(Themes::Porcelain, 0xff7a1a);
  settle(app);
  out.save(name + "_accent");
  home.scrollTo(0, false);

  // the other pages and what opens over them
  auto show = [&] (char const * n) { for (int i = 0; i < 40; ++i) app.frame(now += 16); out.save(name + "_" + n); };
  auto press = [&] (char const * text) {
    std::vector<Widget *> list = { app.inputRoot() };
    for (size_t i = 0; i < list.size(); ++i) {
      auto b = dynamic_cast<Button *>(list[i]);
      if (b && b->m_text == text && b->shown()) {
        for (auto w = b->parent(); w; w = w->parent())
          if (w->asScroll() && w->asScroll()->maxPosition() > 0) { w->asScroll()->reveal(*b); break; }
        for (int i = 0; i < 60; ++i) app.frame(now += 16);
        auto a = b->screenArea();
        app.touch(0, TouchAction::Down, a.x + a.w / 2, a.y + a.h / 2, now); app.frame(now += 16); app.touch(0, TouchAction::Up, a.x + a.w / 2, a.y + a.h / 2, now);
        return true;
      }
      for (auto c = list[i]->m_child; c; c = c->m_next) if (c->m_visible) list.push_back(c);
    }
    ++errors; printf("  button \"%s\" not found\n", text);
    return false;
  };
  auto section = [&] { Widget * p = &home; for (int i = 0; i < demoValues.section; ++i) p = p->m_next; return p->asScroll(); };
  for (int k : { 0, 1 }) {
    if (k) demoValues.theme = 1;
    std::string t = k ? "b" : "";
    demoValues.level = 85;
    demoValues.section = 1; show(("controls" + t).c_str()); section()->scrollTo(section()->maxPosition(), false); show(("controls2" + t).c_str());
    demoValues.section = 2; show(("values" + t).c_str()); section()->scrollTo(h * 2 / 3, false); show(("values2" + t).c_str());
    section()->scrollTo(section()->maxPosition(), false); show(("values3" + t).c_str());
    demoValues.section = 3; show(("panels" + t).c_str());
    press("Dialog"); show(("dialog" + t).c_str()); CHECK(app.isModal()); press("Delete"); show(("toast" + t).c_str()); CHECK(!app.isModal());
    press("Bottom sheet"); show(("sheet" + t).c_str()); app.key(Key::Escape, true); app.key(Key::Escape, false); show("panels");  CHECK(!app.isModal() && app.m_layers.size() <= 1);
    press("Drawer"); show(("drawer" + t).c_str()); app.touch(0, TouchAction::Down, w - 5, h / 2, now); app.touch(0, TouchAction::Up, w - 5, h / 2, now); show("x"); CHECK(!app.isModal());
    press("Menu"); show(("menu" + t).c_str()); press("Copy"); show("x"); CHECK(!app.isModal());
    section()->scrollTo(section()->maxPosition() / 2, false); show(("panels2" + t).c_str()); section()->scrollTo(section()->maxPosition(), false); show(("panels3" + t).c_str());
    section()->scrollTo(0, false);
  }
  // text, charts, calendar, list
  for (int k = 0; k < Themes::Count; ++k) {
    demoValues.theme = k;
    std::string t = k ? std::string(1, "abcdef"[k]) : "";
    auto touchAt = [&] (Widget & o, int x = -1, int y = -1) { if (o.asTextField() && !app.isModal()) { section()->reveal(o); show("x"); } auto a = o.screenArea(); x = a.x + (x < 0 ? a.w / 2 : x); y = a.y + (y < 0 ? a.h / 2 : y);
      app.touch(0, TouchAction::Down, x, y, now); app.frame(now += 16); app.touch(0, TouchAction::Up, x, y, now); for (int i = 0; i < 60; ++i) app.frame(now += 16); };
    auto fields = [&] (Widget * root) { std::vector<Widget *> list; app.collectFocusable(root, list); std::vector<TextField *> f; for (auto x : list) if (x->asTextField()) f.push_back(x->asTextField()); return f; };
    demoValues.section = 4; show(("text" + t).c_str());
    auto all = fields(section());
    CHECK(all.size() == 5);
    touchAt(*all[0]); CHECK(app.editor() == all[0] && app.keyboardShown());
    auto type = [&] (char const * name) { auto & keys = app.m_keyboard->keyboard(); for (auto & c : keys.m_caps) if (c.text == name || (c.text.empty() && (int) c.action == atoi(name))) { touchAt(keys, c.area.x + c.area.w / 2, c.area.y + c.area.h / 2); return; } ++errors; printf("  key %s not found\n", name); };
    type("1"); type("l"); type("u"); type("c"); show(("keyboard" + t).c_str());
    CHECK(all[0]->text() == "Luc" && demoValues.name.get() == "Luc");
    { auto a = all[0]->screenArea(), b = app.m_keyboard->m_panel->screenArea(); CHECK(a.y >= 0 && a.bottom() <= b.y); }
    // other characters of "a"
    for (auto & c : app.m_keyboard->keyboard().m_caps) if (c.text == "a") {
      auto & keys = app.m_keyboard->keyboard(); auto a = keys.screenArea(); int x = a.x + c.area.x + c.area.w / 2, y = a.y + c.area.y + c.area.h / 2;
      app.touch(0, TouchAction::Down, x, y, now); app.frame(now += 16); out.save(name + "_preview" + t);
      for (int i = 0; i < 40; ++i) app.frame(now += 16);
      out.save(name + "_alternatives" + t); app.touch(0, TouchAction::Move, x + 2 * app.dp(34), y, now); app.touch(0, TouchAction::Up, x, y, now); break; }
    CHECK(all[0]->text() == "Lucâ");
    type("3"); show("x"); CHECK(app.editor() == all[1]);                  // Enter: the next field
    type("a"); type("b"); show(("password" + t).c_str());
    touchAt(*all[3]); show(("numbers" + t).c_str()); CHECK(app.editor() == all[3]); type("1"); type("."); type("8"); CHECK(all[3]->text() == "1.8");
    touchAt(*all[4]); app.editor()->insert("A text on more lines, long enough to be wrapped at the end of the field.\nSecond line\nThird\nFourth"); app.editor()->select(7, 22); show(("notes" + t).c_str());
    { auto a = all[4]->screenArea(), b = app.m_keyboard->m_panel->screenArea(); CHECK(a.bottom() <= b.y); }
    type("5"); show("x"); CHECK(!app.editor() && !app.keyboardShown());   // hide
    if (!k) { press("Rename..."); show("x"); auto d = fields(app.inputRoot()); CHECK(d.size() == 1); touchAt(*d[0]); show("rename"); CHECK(app.editor() == d[0] && d[0]->screenArea().bottom() < app.m_keyboard->m_panel->screenArea().y);
      type("z"); press("OK"); show("x"); CHECK(demoValues.name.get() == "Lucâz" && !app.editor() && !app.keyboardShown()); }
    for (auto f : all) { f->setText(""); f->setError(""); }
    demoValues.name = ""; press("Save"); show(("errors" + t).c_str()); all[0]->setError(""); all[1]->setError("");
    demoValues.section = 5;
    for (int i = 0; i < 70; ++i) { demoValues.level = 50 + (int) (45 * sin(i * .3) * cos(i * .07)); app.frame(now += 16); }
    show(("data" + t).c_str()); section()->scrollTo(h / 2, false); show(("data2" + t).c_str()); section()->scrollTo(section()->maxPosition(), false); show(("data3" + t).c_str()); section()->scrollTo(0, false);
    demoValues.section = 6; show(("list" + t).c_str());
    auto f = fields(section())[0]; touchAt(*f); app.editor()->insert("sky"); show(("search" + t).c_str()); app.editor()->insert("-"); app.editor()->editKey(Key::Backspace, false); app.edit(nullptr); show("x");
    auto list = (ListView *) f->parent()->next(); CHECK(list->count() == 66);
    f->select(0, 3); f->insert(""); show("x"); CHECK(list->count() == 22 * 48);
    auto a = list->screenArea();
    app.touch(0, TouchAction::Down, a.right() - 8, a.y + a.h / 2, now); app.frame(now += 16); app.touch(0, TouchAction::Move, a.right() - 8, a.y + a.h / 2 + 20, now); show(("fast" + t).c_str()); app.touch(0, TouchAction::Up, a.right() - 8, a.y + a.h / 2 + 20, now);
    drag(app, 0, a.x + a.w / 2, a.y + 30, a.x + a.w / 2 - app.dp(60), a.y + 30, 6); out.save(name + "_swipe" + t); show("x"); CHECK(list->count() == 22 * 48);
    drag(app, 0, a.x + a.w / 2 + 100, a.y + 30, a.x + 20, a.y + 30, 6); show("x"); CHECK(list->count() == (kind == Kind::VGA || w > 0 ? 22 * 48 - 1 : 0));
    f->setText("x"); app.edit(f); f->select(0, 1); f->insert(""); app.edit(nullptr); show("x");
    list->setSelection(-1); list->scrollTo(0, false);
    while (!app.m_layers.empty()) app.frame(now += 16);           // the message about the removed row
    if (kind != Kind::VGA) {
      demoValues.section = 5; show("x"); demoValues.section = 6; do app.frame(now += 16); while (list->screenArea().x > w / 6); CHECK(list->screenArea().x > 0);
      drag(app, 0, a.x + a.w / 2, a.bottom() - 20, a.x + a.w / 2, a.y + 40, 10); CHECK(list->position() > 50 && list->screenArea().x == 0); show("x"); list->scrollTo(0, false);
    }
    // with the focus left in a page that isn't on the screen the rows can move anyway
    app.setFocus(*all[4]); app.edit(nullptr); show("x"); auto motions = out.motions; drag(app, 0, a.x + a.w / 2, a.bottom() - 20, a.x + a.w / 2, a.y + 40, 10); CHECK(kind == Kind::SPI || out.motions >= motions + 8); show("x"); list->scrollTo(0, false);
  }
  demoValues.theme = 0; demoValues.section = 0; demoValues.level = 0;
  for (int i = 0; i < 400; ++i) app.frame(now += 16);
  CHECK(app.m_layers.empty());

  }
  if (!wanted("random"))
    return;

  // random fingers: the screen updated in pieces must be identical to a complete drawing
  srand(1);
  app.resetStats();
  for (int i = 0; i < 400; ++i) {
    bool two = rand() % 3 == 0;
    int x[2] = { rand() % w, rand() % w }, y[2] = { rand() % h, rand() % h };
    for (int f = 0; f <= two; ++f) app.touch(f, TouchAction::Down, x[f], y[f], now);
    for (int k = rand() % 12; k > 0; --k) {
      for (int f = 0; f <= two; ++f) {
        x[f] += rand() % 41 - 20; y[f] += rand() % 61 - 30;
        app.touch(f, TouchAction::Move, x[f], y[f], now);
      }
      if (kind != Kind::SPI) app.movePointer(x[0], y[0]);
      app.frame(now += 5 + rand() % 40);
    }
    for (int f = 0; f <= two; ++f) app.touch(f, TouchAction::Up, x[f], y[f], now);
    for (int k = rand() % 20; k > 0; --k) app.frame(now += 16);
    if (rand() % 4 == 0) {
      auto k = (Key) (rand() % 18);
      for (int n = rand() % 4; n >= 0; --n) { app.key(k, true, rand() % 3 == 0); app.frame(now += 16); app.key(k, false); }
      if (rand() % 3 == 0) app.type("aà 1\n");
    }
    if (rand() % 10 == 0) demoValues.theme = rand() % Themes::Count;
    if (rand() % 10 == 0) app.hidePointer();
    if (rand() % 8 == 0) {
      int kind = rand() % 6;
      if (kind == 0) app.show<Dialog>("Title", "Some text, long enough to need more than one line in the window").addButton("Close");
      if (kind == 1) app.show<BottomSheet>("Sheet").add<Roller>(20, [] (int i) { return std::to_string(i); });
      if (kind == 2) app.show<Drawer>("Drawer").addItem("Item", Icon::Star, [] { });
      if (kind == 3) app.show<Menu>(home).addItem("Item", [] { });
      if (kind == 4) app.toast("Message", 300, "Action");
      if (kind == 5) { home.setTooltip("Help"); app.showTip(&home); }
    }
    if (rand() % 8 == 0) demoValues.section = rand() % 7;
    if (rand() % 3 == 0) demoValues.level = rand() % 101;
    if (rand() % 10 == 0) demoValues.volume = rand() % 101;
    if (rand() % 4 == 0) demoValues.brightness = rand() % 101;
    if (rand() % 20 == 0) {
      auto & c = home.add<Card>();
      c.add<Button>("New", ButtonStyle::Outline).onClick([&c] { c.remove(); });
    }
    app.frame(now += 16);
    if (!app.keyboardShown()) { app.frame(now += 16); CHECK(!app.m_insetScroll || !app.m_insetScroll->m_inset); }
    if (i % 4 == 0) {
      // closed at the end of that frame: on a VGA it leaves the screen at the next one
      for (auto & o : app.m_layers) if (o.layer->m_closing) { app.frame(now += 16); break; }
      auto shown = out.picture();
      app.page().invalidate();
      app.frame(now);                 // without advancing the time
      auto right = out.picture();
      if (kind == Kind::SPI) right.assign((uint8_t *) out.raw.data(), (uint8_t *) (out.raw.data() + w * h));
      if (shown != right) {
        int n = 0, first = 0;
        for (size_t k = 0; k < right.size(); ++k) if (shown[k] != right[k] && !n++) first = k;
        int line = kind == Kind::VGA ? w / 2 : w * 2;
        printf("  step %d: %d different bytes, first at byte %d of row %d\n", i, n, first % line, first / line);
        int x1 = line, x2 = 0, last = 0;
        for (size_t k = 0; k < right.size(); ++k) if (shown[k] != right[k]) { x1 = std::min(x1, int(k % line)); x2 = std::max(x2, int(k % line)); last = k / line; }
        printf("    bytes %d..%d, rows %d..%d, page %d, layers %d, editor %d, keyboard %d\n", x1, x2, first / line, last, demoValues.section.get(), (int) app.m_layers.size(), app.editor() != nullptr, app.keyboardShown());
        ++errors;
        if (errors > 5) return;
      }
      // the same picture over another color: every pixel is drawn
      auto first = out.raw;
      out.blank ^= 0xffff;
      app.page().invalidate();
      app.frame(now);
      if (out.raw != first) { ++errors; printf("  pixel not drawn\n"); }
    }
  }
  while (app.isModal()) { app.topModal()->close(); app.frame(now += 16); }
  // the end of a touch has been lost: the control before doesn't stay pressed
  {
    app.touch(0, TouchAction::Up, 0, 0, now);
    int clicks = 0;
    auto & box = app.show<Dialog>("Lost");
    auto & b1 = box.add<Button>("1"), & b2 = box.add<Button>("2");
    b1.onClick([&clicks] { ++clicks; });
    settle(app);
    auto a1 = b1.screenArea(), a2 = b2.screenArea();
    app.touch(0, TouchAction::Down, a1.x + 9, a1.y + 9, now);
    CHECK(b1.m_down);
    app.touch(0, TouchAction::Down, a2.x + 9, a2.y + 9, now);
    CHECK(!b1.m_down && b2.m_down);
    app.touch(0, TouchAction::Up, a2.x + 9, a2.y + 9, now);
    CHECK(!b2.m_down && clicks == 0);
    box.close();
    settle(app);
  }
  if (kind == Kind::VGA) {
    auto has = [&] (uint32_t c) { return memchr(out.palette, VGAQuantizer::pack(rgb(c)), 16) != nullptr; };
    CHECK(!has(0xaa55ff));
    app.setExtraColors({ 0xaa55ff, 0x55aaff });
    CHECK(has(0xaa55ff) && has(0x55aaff));
    app.setExtraColors({ });
    CHECK(!has(0xaa55ff));
  }
  demoValues.theme = 0;
  demoValues.section = 0;
  app.setTheme(Themes::Midnight);
  auto s = app.stats();
  printf("  random: %u frames, mean %u%% of the screen, strips %u, drawing %u us per frame on the Mac\n", s.frames, (unsigned) (100ull * s.pixels / s.frames / (w * h)), s.strips, s.drawUS / s.frames);
  printf("  frames that moved the rows: %lu\n", out.motions);
  settle(app);

  // cost of each kind of update
  auto cost = [&] (char const * what, auto action) {
    home.scrollTo(0, false);
    settle(app);
    app.resetStats();
    out.sent = 0;
    action();
    auto s = app.stats();
    if (s.frames) printf("  %-16s %4u frames, %5.1f%% of the screen per frame, %5u us\n", what, s.frames, 100.0 * s.pixels / s.frames / (w * h), s.drawUS / s.frames);
    if (kind == Kind::SPI) printf("  %-16s sent %5.1f%% of the screen per frame\n", "", 100.0 * out.sent / s.frames / (w * h));
  };
  int ax = int(w * (app.wide() ? .175f : .256f)), ay = int(h * (app.wide() ? .39f : .45f));   // center of the arc
  cost("arc", [&] { int r = int(56 * scale); drag(app, 0, ax - r, ay, ax - r + 8, ay - int(30 * scale), 20); settle(app); });
  cost("scroll", [&] { drag(app, 0, w * 3 / 4, low, w * 3 / 4, 30, 15); settle(app); });
}

// contrast between two colors, 1..21 (WCAG)
static float contrast(uint32_t a, uint32_t b)
{
  auto light = [] (uint32_t c) {
    float v[3];
    for (int i = 0; i < 3; ++i) { float x = ((c >> (16 - 8 * i)) & 255) / 255.0f; v[i] = x <= .03928f ? x / 12.92f : powf((x + .055f) / 1.055f, 2.4f); }
    return .2126f * v[0] + .7152f * v[1] + .0722f * v[2];
  };
  float x = light(a), y = light(b);
  return (std::max(x, y) + .05f) / (std::min(x, y) + .05f);
}

// containers, values, gestures, keyboard, timers
static void features()
{
  printf("features\n");
  for (int i = 0; i < Themes::Count; ++i)
    for (auto p : { &Themes::get(i).tft, &Themes::get(i).vga }) {
      auto c = [&] (Role r) { return p->colors[(int) r]; };
      auto least = [&] (char const * what, Role a, Role b, float min) {
        float v = contrast(c(a), c(b));
        if (v < min) { ++errors; printf("  %s %s: %s %.1f, at least %.1f\n", Themes::get(i).name, p == &Themes::get(i).vga ? "VGA" : "TFT", what, v, min); }
      };
      least("text on card", Role::Text, Role::Card, 7);
      least("text on background", Role::Text, Role::Background, 7);
      least("text on raised", Role::Text, Role::Raised, 4.5f);
      least("dim on card", Role::Dim, Role::Card, 4.5f);
      least("text on accent", Role::OnAccent, Role::Accent, 4.5f);
      least("accent on card", Role::Accent, Role::Card, 3);
      for (auto r : { Role::Ok, Role::Warning, Role::Danger }) least("signal on card", r, Role::Card, 2);
      if (p == &Themes::get(i).vga)
        for (auto v : p->colors) for (int k = 0; k < 24; k += 8) CHECK(((v >> k) & 255) % 85 == 0);
    }

  static Value<int> number = 10;
  static Value<bool> flag = false;
  static Value<std::string> words = std::string("abc");
  MemoryOutput out(480, 320, 1, Kind::RGB, 480 * 12);
  App app;
  app.setOutput(&out);
  auto & page = app.page();
  auto run = [&] (int ms) { for (int t = 0; t < ms; t += 16) app.frame(now += 16); };
  auto center = [] (Widget & w) { auto a = w.screenArea(); return std::pair<int, int>(a.x + a.w / 2, a.y + a.h / 2); };
  auto tap = [&] (Widget & w, int ms = 48) {
    auto [x, y] = center(w);
    app.touch(0, TouchAction::Down, x, y, now); run(ms); app.touch(0, TouchAction::Up, x, y, now); app.frame(now += 16);
  };

  // containers
  auto & row = page.add<Row>();
  auto & a = row.add<Button>("A"); row.add<Spacer>(); auto & b = row.add<Button>("B");
  auto & between = page.add<Row>();
  between.setJustify(Justify::Between);
  auto & c1 = between.add<Button>("1"); auto & c2 = between.add<Button>("2"); auto & c3 = between.add<Button>("3");
  auto & stack = page.add<Stack>();
  auto & under = stack.add<Button>("Under"); auto & over = stack.add<Button>("Over");
  stack.setSize(0, 60); over.setPlace(Place::End, Place::Start);
  auto & flow = page.add<Flow>();
  std::vector<Button *> many;
  for (int i = 0; i < 12; ++i) many.push_back(&flow.add<Button>("Button"));
  run(50);
  CHECK(a.area().x == 0 && b.area().right() == row.area().w);
  CHECK(c1.area().x == 0 && c3.area().right() == between.area().w && abs(c2.area().x - c1.area().right() - (c3.area().x - c2.area().right())) <= 1);
  CHECK(under.area().w == stack.area().w && over.area().right() == stack.area().w && over.area().y == 0 && over.area().h < 60);
  CHECK(many[11]->area().y > many[0]->area().y && flow.area().h == many[11]->area().bottom());
  for (auto m : many) CHECK(m->area().right() <= flow.area().w);
  int overs = 0, unders = 0;
  over.onClick([&] { ++overs; }); under.onClick([&] { ++unders; });
  tap(over); CHECK(overs == 1 && unders == 0);
  page.clear();
  run(50);

  // values
  auto & slider = page.add<Slider>(0, 100); slider.bind(number);
  auto & label = page.add<Label>(); label.bind(number, "%d!");
  auto & check = page.add<Button>("Check"); check.bind(flag);
  auto & text = page.add<Label>(); text.bind(words);
  CHECK(slider.value() == 10 && !strcmp(label.text(), "10!") && !strcmp(text.text(), "abc"));
  number = 30;
  CHECK(slider.value() == 30 && !strcmp(label.text(), "30!"));
  run(1000);
  tap(check);
  CHECK(flag && check.checked());
  auto [sx, sy] = center(slider);
  drag(app, 0, sx, sy, sx + 100, sy, 10);
  CHECK(number > 50 && number == slider.value());
  slider.setStep(25); tap(slider); CHECK(number == 50);
  // other tasks: nothing happens until the next frame, then only the last value is seen
  int changes = 0;
  number.listen(&label, [&] { ++changes; });
  std::thread([] { for (int i = 0; i <= 1000; ++i) number = i % 78; words = std::string("other"); flag = false; }).join();
  CHECK(!strcmp(label.text(), "50!") && changes == 0);
  app.frame(now += 16);
  CHECK(!strcmp(label.text(), "64!") && changes == 1 && !check.checked() && !strcmp(text.text(), "other"));
  { std::vector<std::thread> t;
    for (int k = 0; k < 4; ++k) t.emplace_back([k] { for (int i = 0; i < 20000; ++i) { number = i * (k + 1); words = std::string(i % 40, 'x'); } });
    for (int i = 0; i < 200; ++i) app.frame(now += 16);
    for (auto & x : t) x.join();
    run(50); CHECK(std::to_string(number) + "!" == label.text()); }
  { Value<int> gone = 1; std::thread([&] { gone = 2; }).join(); }     // deleted while it is waiting
  app.frame(now += 16);
  label.remove(); app.frame(now += 16); changes = 0; number = 5; CHECK(changes == 0);
  page.clear(); run(50);

  // gestures
  std::string log;
  auto & card = page.add<Card>(); card.setSize(0, 120);
  auto & inner = card.add<Button>("Inner");
  card.onTap([&] { log += "t"; }); card.onDoubleTap([&] { log += "d"; }); card.onLongPress([&] { log += "l"; });
  card.onSwipe([&] (Swipe s) { log += "LRUD"[(int) s]; });
  inner.onClick([&] { log += "c"; });
  run(50);
  auto touchAt = [&] (int x1, int y1, int x2, int y2, int ms) {
    app.touch(0, TouchAction::Down, x1, y1, now);
    for (int t = 0; t <= ms; t += 16) { app.frame(now += 16); app.touch(0, TouchAction::Move, x1 + (x2 - x1) * t / std::max(ms, 1), y1 + (y2 - y1) * t / std::max(ms, 1), now); }
    app.touch(0, TouchAction::Up, x2, y2, now); app.frame(now += 16);
  };
  auto expect = [&] (char const * s) { if (log != s) { ++errors; printf("  gestures: \"%s\" instead of \"%s\"\n", log.c_str(), s); } log.clear(); };
  touchAt(240, 100, 240, 100, 40); expect("t"); run(400);
  touchAt(240, 100, 240, 100, 40); run(60); touchAt(240, 100, 240, 100, 40); expect("ttd"); run(400);
  touchAt(240, 100, 240, 100, 700); expect("l");
  touchAt(240, 100, 140, 100, 100); expect("L");
  touchAt(140, 100, 240, 105, 100); expect("R");
  touchAt(240, 110, 240, 40, 100); expect("U");
  tap(inner); expect("c");
  { auto [x, y] = center(inner); touchAt(x, y, x, y, 700); expect("l"); touchAt(x, y, x - 90, y, 100); expect("L"); }
  app.contextClick(240, 100); expect("l");
  page.clear(); run(50);

  // a callback removes the control that calls it, also with a long press and with the keyboard
  for (int how = 0; how < 3; ++how) {
    auto & box = page.add<Card>();
    auto & victim = box.add<Button>("Remove");
    victim.onClick([&] { page.clear(); }); victim.onLongPress([&] { page.clear(); });
    run(50);
    if (how < 2) tap(victim, how ? 700 : 48);
    else { app.setFocus(victim); app.key(Key::Enter, true); app.frame(now += 16); app.key(Key::Enter, false); }
    run(50);
    CHECK(app.focus() == nullptr);
  }

  // keyboard
  auto & grid = page.add<Grid>(3);
  std::vector<Button *> k; int clicked = -1;
  for (int i = 0; i < 60; ++i) { k.push_back(&grid.add<Button>("K")); k[i]->onClick([&clicked, i] { clicked = i; }); }
  k[1]->setEnabled(false);
  auto & ks = page.add<Slider>(0, 100, 50);
  run(50);
  auto press = [&] (Key key) { app.key(key, true); app.frame(now += 16); app.key(key, false); app.frame(now += 16); };
  press(Key::Tab); CHECK(app.focus() == k[0]);
  press(Key::Tab); CHECK(app.focus() == k[2]);
  press(Key::Down); CHECK(app.focus() == k[5]);
  press(Key::Left); CHECK(app.focus() == k[4]);
  press(Key::Enter); CHECK(clicked == 4);
  press(Key::BackTab); CHECK(app.focus() == k[3]);
  press(Key::BackTab); press(Key::BackTab); press(Key::BackTab); CHECK(app.focus() == &ks);
  settle(app);
  auto seen = ks.screenArea(); CHECK(seen.y >= 0 && seen.bottom() <= 320);
  press(Key::Right); CHECK(ks.value() == 52);
  press(Key::Up); CHECK(app.focus() == k[58]);
  press(Key::Home); settle(app); CHECK(page.position() == 0);
  press(Key::PageDown); settle(app); CHECK(page.position() > 100);
  int backs = 0; app.onBack([&] { ++backs; });
  press(Key::Escape); CHECK(!app.focus() && backs == 0); press(Key::Escape); CHECK(backs == 1);
  press(Key::Down); CHECK(app.focus() == k[58]);
  app.touch(0, TouchAction::Down, 5, 5, now); CHECK(!app.focus()); app.touch(0, TouchAction::Up, 5, 5, now);
  page.clear(); settle(app);

  // shortcuts of the application
  {
    auto & field = page.add<TextField>("Name"); run(50);
    KeyPress space { Key::Space }, f1 { Key::F1 }, a { Key::Character, "a" }, ctrlA { Key::Character, "a", false, true };
    CHECK(a.is('a') && !a.is('b') && !ctrlA.is('a') && !space.is(' '));
    CHECK(!app.shortcut(space));
    int keys = 0;
    app.onKey([&] (KeyPress const & k) { ++keys; return k.key != Key::F1; });
    CHECK(app.shortcut(space) && app.shortcut(a) && keys == 2 && !app.shortcut(f1) && keys == 3);
    app.edit(&field, false); run(50);
    CHECK(!app.shortcut(space) && !app.shortcut(a) && keys == 3); app.shortcut(f1); CHECK(keys == 4);
    app.edit(nullptr); run(50); CHECK(app.shortcut(a) && keys == 5);
    auto & d = app.show<Dialog>("Title", "Text"); settle(app);
    CHECK(!app.shortcut(space) && !app.shortcut(f1) && keys == 5);
    d.close(); settle(app); CHECK(app.shortcut(space) && keys == 6);
    app.toast("Message"); run(300); CHECK(app.shortcut(space) && keys == 7); settle(app);
    // it may replace itself
    app.onKey([&] (KeyPress const &) { app.onKey(nullptr); return true; });
    CHECK(app.shortcut(space) && !app.shortcut(space));
    page.clear(); settle(app);
  }

  // keys released: also while a dialog is open
  {
    int up = 0; app.onKeyUp([&] (KeyPress const & k) { up += k.is('a'); });
    KeyPress a { Key::Character, "a" };
    app.keyUp(a); CHECK(up == 1);
    auto & d = app.show<Dialog>("Title", "Text"); settle(app); app.keyUp(a); CHECK(up == 2);
    d.close(); settle(app); app.onKeyUp(nullptr); app.keyUp(a); CHECK(up == 2);
  }

  // piano
  {
    std::string notes;
    auto & p = page.add<Piano>(25, 60);
    p.onNote([&] (int n, bool on) { notes += (on ? "+" : "-") + std::to_string(n); });
    run(50);
    auto is = [&] (char const * s) { bool ok = notes == s; if (!ok) printf("  notes %s instead of %s\n", notes.c_str(), s); notes.clear(); return ok; };
    auto r = p.screenArea();
    auto x = [&] (int n) { auto k = p.keyArea(n - 60); return r.x + k.x + k.w / 2; };
    int low = r.bottom() - 5, high = r.y + 5;
    // every key under its own point, and nothing outside
    for (int i = 0; i < 25; ++i) { auto k = p.keyArea(i); CHECK(p.keyAt(k.x + k.w / 2, k.bottom() - 2) == i); }
    CHECK(p.m_whites == 15 && p.keyArea(24).right() == r.w && p.keyAt(-1, 5) == -1 && p.keyAt(5, r.h) == -1);
    // two fingers, then one slides
    app.touch(0, TouchAction::Down, x(60), low, now); CHECK(is("+60"));
    app.touch(1, TouchAction::Down, x(64), low, now); CHECK(is("+64") && p.isDown(60) && p.isDown(64));
    app.touch(0, TouchAction::Move, x(61), high, now); CHECK(is("+61-60"));
    app.touch(1, TouchAction::Move, x(64), r.bottom() + 40, now); CHECK(is("-64"));
    app.touch(1, TouchAction::Move, x(65), low, now); CHECK(is("+65"));
    app.touch(0, TouchAction::Up, x(61), high, now); CHECK(is("-61"));
    app.touch(1, TouchAction::Up, x(65), low, now); CHECK(is("-65") && !p.isDown(65));
    // the same key held by more than one
    app.touch(0, TouchAction::Down, x(67), low, now); p.press(67, 1); p.press(67, 1); CHECK(is("+67"));
    app.touch(1, TouchAction::Down, x(67), low, now); CHECK(is(""));
    app.touch(0, TouchAction::Up, x(67), low, now); p.release(67, 1); CHECK(is("") && p.isDown(67));
    app.touch(1, TouchAction::Up, x(67), low, now); CHECK(is("-67"));
    // shown, not played
    p.setLit(62, true); CHECK(p.isDown(62) && is("")); p.press(62); p.release(62); CHECK(is("+62-62") && p.isDown(62));
    p.press(30); p.press(200); CHECK(is(""));
    // another octave: everything is released, the finger starts again when it moves to another key
    app.touch(0, TouchAction::Down, x(60), low, now); p.press(72, 1); CHECK(is("+60+72"));
    p.setNote(36); CHECK(is("-60-72") && p.note() == 36 && !p.isDown(62)); app.touch(0, TouchAction::Up, x(60), low, now); CHECK(is(""));
    // something opens: the notes end
    app.touch(0, TouchAction::Down, x(60), low, now); app.touch(1, TouchAction::Down, x(64), low, now); CHECK(is("+36+40"));
    auto & d = app.show<Dialog>("Title", "Text"); CHECK(is("-36-40")); d.close(); settle(app);
    app.touch(0, TouchAction::Up, 1, 1, now); app.touch(1, TouchAction::Up, 1, 1, now); CHECK(is(""));
    // only the key is drawn again
    settle(app); p.setLabels({ "A", "W", "S" }); settle(app);
    app.resetStats(); p.press(40); app.frame(now += 16); CHECK(app.stats().pixels > 0 && app.stats().pixels < (unsigned) (r.w * r.h / 5));
    auto before = out.picture(); page.invalidate(); app.frame(now += 16); CHECK(before == out.picture());
    page.clear(); settle(app);
  }

  // drum pads
  {
    std::string hits;
    auto & p = page.add<Pads>(4, 2);
    for (int i = 0; i < 8; ++i) { p.setText(i, i & 1 ? "Closed\nhat" : "Bass"); p.setLabel(i, "Q"); }
    p.onPress([&] (int i) { hits += "+" + std::to_string(i); });
    p.onRelease([&] (int i) { hits += "-" + std::to_string(i); });
    run(50);
    auto is = [&] (char const * s) { bool ok = hits == s; if (!ok) printf("  pads %s instead of %s\n", hits.c_str(), s); hits.clear(); return ok; };
    auto r = p.screenArea();
    auto x = [&] (int i) { auto a = p.padArea(i); return r.x + a.x + a.w / 2; };
    auto y = [&] (int i) { auto a = p.padArea(i); return r.y + a.y + a.h / 2; };
    for (int i = 0; i < 8; ++i) { app.touch(0, TouchAction::Down, x(i), y(i), now); CHECK(p.isDown(i)); app.touch(0, TouchAction::Up, x(i), y(i), now); }
    CHECK(is("+0-0+1-1+2-2+3-3+4-4+5-5+6-6+7-7") && p.padArea(3).right() == r.w && p.padArea(7).bottom() == r.h);
    // every point plays something
    app.touch(0, TouchAction::Down, r.x, r.y, now); app.touch(1, TouchAction::Down, r.right() - 1, r.bottom() - 1, now); CHECK(is("+0+7"));
    app.touch(1, TouchAction::Move, x(2), y(2), now); app.touch(1, TouchAction::Up, x(2), y(2), now); CHECK(is("-7"));
    p.press(0); app.touch(0, TouchAction::Up, r.x, r.y, now); CHECK(is("") && p.isDown(0)); p.release(0); CHECK(is("-0"));
    p.setLit(1, true); CHECK(!p.isDown(1)); p.setMuted(2, true); p.setSelection(3); p.press(-1); p.press(8); CHECK(is(""));
    settle(app); auto before = out.picture(); page.invalidate(); app.frame(now += 16); CHECK(before == out.picture());
    app.resetStats(); p.press(5); app.frame(now += 16); CHECK(app.stats().pixels > 0 && app.stats().pixels < (unsigned) (r.w * r.h / 5)); p.release(5);
    app.touch(0, TouchAction::Down, x(1), y(1), now); hits.clear(); auto & d = app.show<Dialog>("Title", "Text"); CHECK(is("-1")); d.close();
    app.touch(0, TouchAction::Up, x(1), y(1), now);
    page.clear(); settle(app);
  }

  // step grid
  {
    std::string log;
    auto & g = page.add<StepGrid>(16, 16);
    g.setSize(0, 200);
    for (int i = 0; i < 16; ++i) g.setLabel(i, ("Row " + std::to_string(i)).c_str());
    g.onChange([&] (int r, int c, int v) { log += std::to_string(r) + "," + std::to_string(c) + "=" + std::to_string(v) + " "; });
    g.onLabel([&] (int r) { log += "L" + std::to_string(r) + " "; });
    g.onLabelHold([&] (int r) { log += "H" + std::to_string(r) + " "; });
    run(50);
    auto is = [&] (char const * s) { bool ok = log == s; if (!ok) printf("  grid %s instead of %s\n", log.c_str(), s); log.clear(); return ok; };
    auto same = [&] { settle(app); auto before = out.picture(); page.invalidate(); app.frame(now += 16); return before == out.picture(); };
    auto r = g.screenArea();
    auto x = [&] (int c) { auto a = g.cellArea(g.m_first, c); return r.x + a.x + a.w / 2; };
    auto y = [&] (int i) { auto a = g.rowArea(i); return r.y + a.y + a.h / 2; };
    auto down = [&] (int c, int i) { app.touch(0, TouchAction::Down, x(c), y(i), now); };
    auto move = [&] (int c, int i) { app.touch(0, TouchAction::Move, x(c), y(i), now); };
    auto up = [&] (int c, int i) { app.touch(0, TouchAction::Up, x(c), y(i), now); };
    for (int i : { 0, 7, 15 }) for (int c : { 0, 8, 15 }) { int a, b; CHECK(g.cellAt(x(c) - r.x, y(i) - r.y, a, b) && a == i && b == c); }
    CHECK(g.cellArea(15, 15).right() == r.w && g.rowArea(15).bottom() == r.h);
    // tap: normal, then empty
    down(3, 2); CHECK(is("2,3=2 ")); up(3, 2); CHECK(is("")); down(3, 2); CHECK(is("")); up(3, 2); CHECK(is("2,3=0 "));
    // slide: also the cells that were jumped, on the same row
    down(3, 2); move(6, 3); CHECK(is("2,3=2 2,4=2 2,5=2 2,6=2 ")); move(5, 2); up(5, 2); CHECK(is(""));
    down(4, 2); move(5, 2); up(5, 2); CHECK(is("2,4=0 2,5=0 "));
    // long press and right button
    down(6, 2); now += 600; app.frame(now); CHECK(is("2,6=3 ")); up(6, 2); CHECK(is(""));
    app.contextClick(x(6), y(2)); app.contextClick(x(6), y(2)); app.contextClick(x(9), y(2)); CHECK(is("2,6=1 2,6=2 2,9=2 "));
    down(10, 2); now += 600; app.frame(now); up(10, 2); CHECK(is("2,10=2 2,10=3 "));
    app.wheel(x(10), y(2), 1); app.wheel(x(10), y(2), 2); app.wheel(x(10), y(2), 1); app.wheel(x(10), y(2), -1); CHECK(is("2,10=2 2,10=0 2,10=1 "));
    // names
    app.touch(0, TouchAction::Down, r.x + 9, y(5), now); CHECK(is("L5 ")); now += 600; app.frame(now); app.touch(0, TouchAction::Up, r.x + 9, y(5), now); CHECK(is("H5 "));
    app.contextClick(r.x + 9, y(6)); CHECK(is("H6 "));
    CHECK(same());
    // what follows the music draws only its part
    g.setPlayhead(4); app.frame(now += 16); app.resetStats(); g.setPlayhead(5); app.frame(now += 16);
    CHECK(app.stats().pixels > 0 && app.stats().pixels < (unsigned) (r.w * r.h / 5)); CHECK(same());
    g.setLit(2, true); g.setMuted(2, true); g.setSelection(3); g.setValue(3, 3, 3); g.setValue(2, 1, 1); CHECK(same() && is(""));
    // fewer rows, shorter pattern
    g.setVisibleRows(8, 8); CHECK(g.rowArea(2).empty() && g.rowArea(8).h > 20 && same());
    g.setValue(2, 7, 2); CHECK(g.value(2, 7) == 2); down(0, 8); up(0, 8); CHECK(is("8,0=2 "));
    g.setVisibleRows(12, 8); CHECK(g.firstRow() == 8);
    g.setActiveColumns(12); g.setFirstNumber(17); down(13, 9); up(13, 9); CHECK(is("")); down(10, 9); move(15, 9); up(15, 9); CHECK(is("9,10=2 9,11=2 ") && same());
    for (int i = 0; i < 400; ++i) { app.touch(rand() % 2, (TouchAction) (rand() % 3), r.x + rand() % r.w, r.y + rand() % r.h, now); app.frame(now += rand() % 200); if (i % 50 == 0) g.setVisibleRows(rand() % 16, 1 + rand() % 16); }
    for (int f = 0; f < 2; ++f) app.touch(f, TouchAction::Up, 0, 0, now);
    CHECK(same());
    page.clear(); settle(app);
  }

  // knob with its texts
  {
    auto & k = page.add<Knob>(0, 100, 50); run(50);
    int h = k.area().h;
    k.setCaption("Cutoff"); k.onText([] (int v) { return std::to_string(v) + " %"; }); run(50);
    CHECK(k.area().h > h && k.discArea().h == h && k.discArea().y > 0);
    page.clear(); settle(app);
  }

  // button that acts when touched
  {
    int down = 0, click = 0;
    auto & b = page.add<Button>("Play"); auto & c = page.add<Button>("Clear");
    b.onPress([&] { ++down; }); b.onClick([&] { ++click; });
    c.onPress([&] { page.clear(); });
    run(50);
    auto r = b.screenArea();
    app.touch(0, TouchAction::Down, r.x + 5, r.y + 5, now); CHECK(down == 1 && click == 0);
    app.touch(0, TouchAction::Up, r.x + 5, r.y + 5, now); CHECK(down == 1 && click == 1); run(300);
    app.touch(0, TouchAction::Down, r.x + 5, r.y + 5, now); app.touch(0, TouchAction::Move, r.x + 5, r.y + 200, now); app.touch(0, TouchAction::Up, r.x + 5, r.y + 200, now);
    CHECK(down == 2 && click == 1); run(300);
    app.setFocus(b); app.key(Key::Enter, true); CHECK(down == 3 && click == 1); app.key(Key::Enter, false); CHECK(down == 3 && click == 2);
    b.setEnabled(false); tap(b); CHECK(down == 3 && click == 2);
    // the function removes the button under the finger
    r = c.screenArea();
    app.touch(0, TouchAction::Down, r.x + 5, r.y + 5, now); run(50); app.touch(0, TouchAction::Move, r.x + 9, r.y + 5, now); app.touch(0, TouchAction::Up, r.x + 9, r.y + 5, now); run(300);
    CHECK(!page.hasChildren());
  }

  // exclusive choices
  static Value<int> choice = 1;
  auto & group = page.add<RadioGroup>(); auto & o0 = group.addOption("a"); auto & o1 = group.addOption("b"); auto & o2 = group.addOption("c");
  group.bind(choice);
  auto & seg = page.add<Segmented>(std::initializer_list<char const *> { "a", "b", "c" }); seg.bind(choice);
  auto & drop = page.add<Dropdown>(std::vector<std::string> { "a", "b", "c" }); drop.bind(choice);
  run(50);
  CHECK(o1.checked() && !o0.checked() && seg.index() == 1 && drop.index() == 1);
  tap(o2); CHECK(choice == 2 && !o1.checked() && o2.checked() && seg.index() == 2 && drop.index() == 2);
  tap(o2); CHECK(choice == 2 && o2.checked());
  { auto r = seg.screenArea(); app.touch(0, TouchAction::Down, r.x + 5, r.y + 5, now); app.touch(0, TouchAction::Up, r.x + 5, r.y + 5, now); run(300); }
  CHECK(choice == 0 && o0.checked() && drop.index() == 0);
  tap(drop); run(300); CHECK(app.isModal());
  { auto m = app.topModal(); auto item = m->m_panel->m_child->m_next; CHECK(item); tap(*item); } run(300);
  CHECK(!app.isModal() && choice == 1 && seg.index() == 1);
  app.setFocus(drop); press(Key::Enter); CHECK(app.isModal()); run(50); press(Key::Down); press(Key::Enter); run(300); CHECK(choice == 2 && app.focus() == &drop);
  tap(drop); run(100); page.clear(); run(300); CHECK(!app.isModal() && app.m_layers.empty());     // deleted with its menu open

  // switch, settings
  auto & list = page.add<SettingsList>();
  int links = 0;
  auto & sw = list.addSwitch(Icon::Wifi, "Name", "Detail"); auto & link = list.addLink(Icon::Gear, "Link", "", [&] { ++links; });
  run(50);
  tap(*sw.parent()); CHECK(sw.checked()); tap(sw); CHECK(!sw.checked()); tap(link); CHECK(links == 1);
  page.clear(); run(50);

  // numbers
  auto & range = page.add<RangeSlider>(0, 100, 20, 80); auto & step = page.add<Stepper>(0, 10, 5); auto & knob = page.add<Knob>(0, 100, 30);
  auto & vs = page.add<VSlider>(0, 100, 50); vs.setPlace(Place::Start, Place::Fill);
  run(50);
  { auto r = range.screenArea(); int x = r.x + (int) range.knobX(0), y = r.y + r.h / 2; drag(app, 0, x, y, r.right(), y, 10); CHECK(range.low() == 80 && range.high() == 80); run(200);
    x = r.x + (int) range.knobX(0); drag(app, 0, x, y, r.x + r.w / 2, y, 10); run(200); CHECK(range.low() < 60 && range.high() == 80); }
  { auto r = step.screenArea(); auto at = [&] (int x, int ms) { app.touch(0, TouchAction::Down, x, r.y + 9, now); run(ms); app.touch(0, TouchAction::Up, x, r.y + 9, now); run(32); };
    at(r.right() - 9, 48); CHECK(step.value() == 6); at(r.x + 9, 48); CHECK(step.value() == 5); at(r.x + r.w / 2, 48); CHECK(step.value() == 5); at(r.x + 9, 1500); CHECK(step.value() == 0); }
  { auto [x, y] = center(knob); drag(app, 0, x, y, x, y - 60, 10); CHECK(knob.value() > 50); run(400); tap(knob); CHECK(knob.value() > 50); tap(knob); CHECK(knob.value() == 30); }
  { auto r = vs.screenArea(); int y = r.y + (int) vs.knobAt(vs.position()); page.scrollTo(0, false); drag(app, 0, r.x + r.w / 2, y, r.x + r.w / 2, y - 40, 10); CHECK(vs.value() > 70 && page.position() == 0); }
  page.clear(); run(50);

  // rollers
  auto & roller = page.add<Roller>(10, [] (int i) { return std::to_string(i); }); int rolled = -1; roller.onChange([&] (int v) { rolled = v; });
  auto & date = page.add<DatePicker>(2027, 1, 31); auto & clock = page.add<TimePicker>();
  static Value<int> minutes = 23 * 60 + 59; clock.bind(minutes);
  run(50);
  { auto [x, y] = center(roller); drag(app, 0, x, y, x, y - 64, 20); run(50); drag(app, 0, x, y, x, y, 20); settle(app); CHECK(rolled > 0 && roller.value() == rolled && roller.m_shown.value == rolled);
    roller.select(0, false); drag(app, 0, x, y, x, y + 90, 4); settle(app); CHECK(roller.value() == 0 && roller.m_shown.value == 0);
    int v = roller.value(); app.touch(0, TouchAction::Down, x, y + 32, now); app.touch(0, TouchAction::Up, x, y + 32, now); settle(app); CHECK(roller.value() == v + 1); }
  CHECK(clock.hour() == 23 && clock.minute() == 59);
  app.setFocus(*clock.m_minute); press(Key::Down); settle(app); CHECK(clock.minute() == 0 && minutes == 23 * 60);
  app.setFocus(*date.m_month); press(Key::Down); settle(app); CHECK(date.month() == 2 && date.day() == 28);
  date.setDate(2028, 2, 29); settle(app); CHECK(date.day() == 29 && date.month() == 2 && date.year() == 2028);
  CHECK(DatePicker::daysOf(2000, 2) == 29 && DatePicker::daysOf(2100, 2) == 28 && DatePicker::daysOf(2027, 4) == 30);
  page.clear(); run(50);
  { auto & picker = page.add<ColorPicker>(); run(50);
    for (uint32_t c : { 0x000000u, 0xffffffu, 0xff0000u, 0x00ff00u, 0x0000ffu, 0x123456u, 0x808080u, 0xfedcbau, 0xff00ffu, 0x010203u }) { picker.setColor(c); uint32_t d = picker.color(); for (int k = 0; k < 24; k += 8) CHECK(abs((int) ((c >> k) & 255) - (int) ((d >> k) & 255)) <= 1); }
    picker.setColor(0xff0000); auto b = picker.bar(), a = picker.screenArea(); int x = a.x + b.x + b.w / 2, y = a.y + b.y + b.h / 2;
    app.touch(0, TouchAction::Down, x, y, now); app.touch(0, TouchAction::Up, x, y, now); { auto c = picker.color(); CHECK((c >> 16) < 8 && ((c >> 8) & 255) > 247 && (c & 255) > 247); } }
  page.clear(); run(50);

  // text on more lines
  { auto & p = page.add<Paragraph>("one two three\nfour averyveryveryveryverylongword end"); auto const & f = app.font(TextStyle::Body);
    CHECK(p.measure(1000).h == 2 * f.lineHeight); CHECK(p.measure(f.textWidth("one two")).w <= f.textWidth("one two")); CHECK(p.measure(1).h > 20 * f.lineHeight);
    char const * n; CHECK(f.lineLength("one two", f.textWidth("one two"), &n) == 7 && !n); CHECK(f.lineLength("one two", f.textWidth("one two") - 1, &n) == 3 && !strcmp(n, "two")); }
  page.clear(); run(50);

  // pages side by side, one inside the other
  int seenPage = -1;
  auto & pager = page.add<Pager>(); pager.setSize(0, 250); pager.onChange([&] (int i) { seenPage = i; });
  auto & p0 = pager.addPage(); auto & p1 = pager.addPage(); pager.addPage();
  auto & ps = p0.add<Slider>(0, 100, 50); auto & pb = p0.add<Button>("B"); int pressed = 0; pb.onClick([&] { ++pressed; });
  for (int i = 0; i < 20; ++i) p0.add<Label>("x");
  auto & sub = p1.add<Pager>(); sub.setSize(0, 100); sub.addPage(); sub.addPage();
  run(50);
  { auto [x, y] = center(pb); drag(app, 0, x, y, x - 200, y + 20, 10); settle(app); CHECK(pager.index() == 1 && seenPage == 1 && pressed == 0 && p0.position() == 0);
    drag(app, 0, 300, 200, 300, 230, 10); settle(app); CHECK(pager.index() == 1);
    drag(app, 0, 100, 200, 300, 200, 10); settle(app); CHECK(pager.index() == 0);
    drag(app, 0, 100, 200, 400, 200, 10); settle(app); CHECK(pager.index() == 0 && pager.m_shown.value == 0);      // before the first
    drag(app, 0, x, y + 90, x, y, 10); CHECK(pager.index() == 0 && p0.position() > 0); settle(app); p0.scrollTo(0, false); }
  { auto [x, y] = center(ps); drag(app, 0, x, y, x - 100, y, 10); settle(app); CHECK(pager.index() == 0 && ps.value() < 40); }
  drag(app, 0, 400, 200, 100, 200, 10); settle(app); CHECK(pager.index() == 1);
  { auto [x, y] = center(sub); drag(app, 0, x, y, x - 200, y, 10); settle(app); CHECK(pager.index() == 1 && sub.index() == 1);
    drag(app, 0, x, y, x - 200, y, 10); settle(app); CHECK(pager.index() == 2 && sub.index() == 1); }
  pager.setIndex(0); settle(app);
  drag(app, 0, 400, 200, 380, 200, 3); app.touch(0, TouchAction::Down, 400, 200, now); app.touch(0, TouchAction::Move, 300, 200, now += 16); pager.remove(); app.frame(now += 16); app.touch(0, TouchAction::Move, 200, 200, now); app.touch(0, TouchAction::Up, 200, 200, now);
  page.clear(); run(50);

  // accordion
  { auto & acc = page.add<Accordion>(); auto & s1 = acc.addSection("1"); auto & s2 = acc.addSection("2"); s1.add<Label>("a"); auto & inside = s2.add<Button>("b");
    run(50); int closed = s1.area().h; tap(*s1.m_title); settle(app); CHECK(s1.isOpen() && s1.area().h > closed); tap(*s2.m_title); settle(app); CHECK(!s1.isOpen() && s2.isOpen() && s1.area().h == closed && inside.shown()); }
  page.clear(); run(50);

  // over the page
  auto & back = page.add<Button>("Back"); int backClicks = 0, closes = 0, yes = 0; back.onClick([&] { ++backClicks; });
  run(50); app.setFocus(back);
  { app.key(Key::Right, true); app.key(Key::Right, false);
    auto & d = app.show<Dialog>("T", "text"); auto & b1 = d.addButton("No"); auto & b2 = d.addButton("Yes", [&] { ++yes; }); d.onClose([&] { ++closes; });
    run(400); CHECK(app.isModal()); tap(back); run(400); CHECK(backClicks == 0 && closes == 1 && !app.isModal());        // outside: closed
    (void) b1; (void) b2; }
  { auto & d = app.show<Dialog>("T"); auto & b = d.addButton("Yes", [&] { ++yes; }); d.setDismissable(false); d.add<Slider>(); run(400);
    app.touch(0, TouchAction::Down, 3, 3, now); app.touch(0, TouchAction::Up, 3, 3, now); press(Key::Escape); run(100); CHECK(app.isModal()); tap(b); CHECK(yes == 1); run(400); CHECK(!app.isModal()); }
  app.setFocus(back); press(Key::Tab);
  { app.setFocus(back); auto & d = app.show<Dialog>("T"); d.addButton("1"); d.addButton("2"); run(400); CHECK(app.focus() && app.focus() != &back); for (int i = 0; i < 5; ++i) { press(Key::Tab); CHECK(app.focus() && app.focus()->isInside(&d)); }
    press(Key::Escape); run(400); CHECK(!app.isModal() && app.focus() == &back); }
  { auto & s = app.show<BottomSheet>("S"); run(400); auto a = s.m_panel->screenArea(); drag(app, 0, a.x + 50, a.y + 8, a.x + 50, a.y + 20, 5); run(400); CHECK(app.isModal()); CHECK(s.m_panel->screenArea().y == a.y);
    drag(app, 0, a.x + 50, a.y + 8, a.x + 50, a.y + 200, 5); run(400); CHECK(!app.isModal()); }
  { app.show<Drawer>("D"); run(400); drag(app, 0, 200, 200, 20, 200, 5); run(400); CHECK(!app.isModal()); }
  { auto & d = app.show<Dialog>("long"); for (int i = 0; i < 30; ++i) d.add<Label>("line"); run(400); CHECK(d.m_panel->maxPosition() > 0 && d.m_panel->area().h <= 300); drag(app, 0, 240, 200, 240, 100, 5); CHECK(d.m_panel->position() > 0); settle(app);
    page.clear(); run(50); d.close(); run(400); CHECK(!app.isModal() && !app.focus()); }          // the page changes under it
  { app.toast("a", 200); app.toast("b", 300, "Act", [&] { ++yes; }); run(150); CHECK(!app.isModal()); run(700); CHECK(app.m_layers.empty() && !app.m_toast); }
  { auto & b = page.add<Button>("Tip"); b.setTooltip("Help"); run(50); auto [x, y] = center(b); app.movePointer(x, y); run(400); CHECK(!app.m_tip); run(400); CHECK(app.m_tip); app.movePointer(470, 300); run(200); CHECK(!app.m_tip); app.hidePointer();
    tap(b, 800); CHECK(app.m_tip); run(4000); CHECK(!app.m_tip && app.m_layers.empty()); }
  // an endless animation stops when it isn't on the screen
  { page.clear(); auto & sp = page.add<Spinner>(); for (int i = 0; i < 60; ++i) page.add<Label>("x"); run(100); CHECK(app.frame(now += 16)); page.scrollTo(500, false); CHECK(settle(app) < 300); page.scrollTo(0, false); run(3000); CHECK(app.frame(now += 16)); sp.setVisible(false); CHECK(settle(app) < 300); }
  page.clear(); settle(app);

  // fields, with a real keyboard
  { auto & f1 = page.add<TextField>("a"); auto & f2 = page.add<TextField>("b", TextKind::Decimal); auto & f3 = page.add<TextField>("c"); f3.setLines(2); auto & bt = page.add<Button>("b");
    Value<std::string> v("x"); f1.bind(v); int submits = 0, changes = 0; f1.onChange([&] (std::string const &) { ++changes; });
    run(50); app.setFocus(f1); CHECK(app.editor() == &f1 && !app.keyboardShown());
    app.type("è"); app.type("q"); CHECK(v.get() == "xèq" && changes == 2);
    press(Key::Left); press(Key::Backspace); CHECK(v.get() == "xq"); press(Key::Home); press(Key::Delete); CHECK(v.get() == "q"); press(Key::End); app.type(" two words"); CHECK(v.get() == "q two words");
    app.key(Key::SelectAll, true); app.key(Key::Copy, true); press(Key::Right); app.key(Key::Paste, true); CHECK(v.get() == "q two wordsq two words"); CHECK(app.clipboard() == "q two words");
    app.key(Key::Home, true, true); app.key(Key::Cut, true); CHECK(v.get().empty()); v = "other"; run(20); CHECK(f1.text() == "other" && f1.m_caret == 5);
    f1.setMaxLength(6); app.type("123"); CHECK(f1.text() == "other1"); app.type("\n"); CHECK(f1.text() == "other1");
    press(Key::Enter); CHECK(app.editor() == &f2 && app.focus() == &f2); app.type("-12,5.x6-"); CHECK(f2.text() == "-12.56"); f2.select(0, 6); app.type("7"); CHECK(f2.text() == "7"); press(Key::Home); app.type("-"); CHECK(f2.text() == "-7");
    press(Key::Down); CHECK(app.editor() == &f3); app.type("one"); press(Key::Enter); app.type("two"); CHECK(f3.text() == "one\ntwo" && f3.m_lines.size() == 2); press(Key::Up); CHECK(f3.m_caret == 3 && app.editor() == &f3); press(Key::Up); CHECK(app.editor() == &f2);
    press(Key::Escape); CHECK(!app.editor() && !app.focus()); app.type("z"); CHECK(f2.text() == "-7");
    f1.onSubmit([&] (std::string const & t) { CHECK(t == "other1"); ++submits; }); app.setFocus(f1); press(Key::Enter); CHECK(submits == 1 && app.editor() == &f1);
    press(Key::Tab); press(Key::Tab); press(Key::Tab); CHECK(app.focus() == &bt && !app.editor());
    press(Key::Escape); tap(f1); CHECK(app.editor() == &f1 && !app.focus()); press(Key::Tab); CHECK(app.editor() == &f2 && app.focus() == &f2); press(Key::Escape); run(400);
    // with the finger
    f1.onSubmit(nullptr); tap(f1); CHECK(app.editor() == &f1 && app.keyboardShown()); run(400); tap(f3); CHECK(app.editor() == &f3 && app.keyboardShown()); run(400);
    auto & k = app.m_keyboard->keyboard(); auto key = [&] (char const * t) { for (auto & c : k.m_caps) if (c.text == t) { auto a = k.screenArea(); return std::pair(a.x + c.area.x + c.area.w / 2, a.y + c.area.y + c.area.h / 2); } CHECK(false); return std::pair(0, 0); };
    f3.setText(""); auto [x1, y1] = key("h"); auto [x2, y2] = key("i");       // two fingers: the first key is typed when the second one arrives
    app.touch(0, TouchAction::Down, x1, y1, now); run(20); app.touch(1, TouchAction::Down, x2, y2, now); CHECK(f3.text() == "h"); run(20); app.touch(0, TouchAction::Up, x1, y1, now); app.touch(1, TouchAction::Up, x2, y2, now); CHECK(f3.text() == "hi");
    for (auto & c : k.m_caps) if (c.action == Keyboard::Action::Back) { auto a = k.screenArea(); int x = a.x + c.area.x + 9, y = a.y + c.area.y + 9; f3.setText("abcdefghij"); app.touch(0, TouchAction::Down, x, y, now); run(700); app.touch(0, TouchAction::Up, x, y, now); CHECK(f3.text().size() < 8 && f3.text().size() > 3); break; }
    for (auto & c : k.m_caps) if (c.action == Keyboard::Action::Space) { auto a = k.screenArea(); int x = a.x + c.area.x + c.area.w / 2, y = a.y + c.area.y + 9; f3.setText("abcdefghij"); drag(app, 0, x, y, x - 60, y, 10); CHECK(f3.text() == "abcdefghij" && f3.m_caret < 8); break; }
    app.setKeyboards({ &KeyboardLayouts::Italian, &KeyboardLayouts::German }); tap(f3); CHECK(k.keys().name == KeyboardLayouts::Italian.name);
    for (auto & c : k.m_caps) if (c.action == Keyboard::Action::Space) { auto a = k.screenArea(); int x = a.x + c.area.x + c.area.w / 2, y = a.y + c.area.y + 9; app.touch(0, TouchAction::Down, x, y, now); run(600); app.touch(0, TouchAction::Up, x, y, now); break; }
    CHECK(k.keys().name == KeyboardLayouts::German.name && f3.text() == "abcdefghij");
    auto lang = [&] { return app.m_keyboard->keyboard().keys().name; }; app.edit(nullptr); run(400); tap(f3); CHECK(lang() == KeyboardLayouts::German.name);       // the choice of the user stays
    app.edit(nullptr); run(400); app.setKeyboards({ &KeyboardLayouts::Italian, &KeyboardLayouts::English }); tap(f3); CHECK(lang() == KeyboardLayouts::Italian.name); app.setKeyboards({});
    app.type("x"); CHECK(!app.keyboardShown() && app.editor() == &f3);        // a real key: the keyboard leaves the screen
    run(400); f3.select(0, 2); tap(f3, 700);       // the page was moving: a finger would only stop it
    CHECK(app.isModal() && app.editor() == &f3); press(Key::Escape); run(400); CHECK(app.editor() == &f3 && !app.isModal()); CHECK(app.keyboardShown());
    page.reveal(bt); run(400); CHECK(bt.screenArea().bottom() < app.m_keyboard->m_panel->screenArea().y); tap(bt); CHECK(!app.editor() && !app.keyboardShown()); run(400);
    tap(f1); CHECK(app.editor()); f1.remove(); CHECK(!app.editor()); run(400); tap(f2); page.clear(); run(400); CHECK(!app.editor() && app.m_layers.empty());
    auto & f4 = page.add<TextField>("x"); run(50); tap(f4); run(300); f4.setVisible(false); run(400); CHECK(!app.editor() && app.m_layers.empty());
    page.clear(); auto & pad = page.add<Keyboard>(KeyboardLayouts::Integer); std::string typed; pad.onKey([&] (char const * t) { typed += t; }); run(50);
    for (auto & c : pad.m_caps) if (c.text == "7" || c.action == Keyboard::Action::Enter) { auto a = pad.screenArea(); app.touch(0, TouchAction::Down, a.x + c.area.x + 9, a.y + c.area.y + 9, now); app.touch(0, TouchAction::Up, a.x + c.area.x + 9, a.y + c.area.y + 9, now); } CHECK(typed == "7\n");
    page.clear(); run(50); }

  // list: only the rows on the screen are asked
  { page.setPadding(0); auto & list = page.add<ListView>(); list.setGrow(1); int fills = 0, chosen = -1, held = -1; std::vector<bool> asked(100000);
    list.setRows(100000, [&] (int i, ListRow & r) { ++fills; asked[i] = true; CHECK(r.text.empty()); r.text = std::to_string(i); r.header = i % 10 == 0; }); list.onSelect([&] (int i) { chosen = i; }); list.onHold([&] (int i) { held = i; });
    run(50); CHECK(fills <= 8); int h = list.rowHeight(); auto at = [&] (int y, int ms) { app.touch(0, TouchAction::Down, 100, y, now); run(ms); app.touch(0, TouchAction::Up, 100, y, now); };
    at(h * 2 + 5, 50); CHECK(chosen == 2); at(5, 50); CHECK(chosen == 2); at(h * 3 + 5, 700); CHECK(chosen == 2 && held == 3);
    list.setCount(50); list.showRow(49, false); run(50); CHECK(list.position() == 50 * h - list.area().h); list.setCount(100000); list.showRow(70000, false); run(50);
    CHECK(list.position() == 70001 * h - list.area().h); list.setCount(100000); list.showRow(10, false); list.scrollTo(0, false); run(50); CHECK(list.position() == 0);
    list.setVisible(false); run(50); list.setCount(100000); list.setVisible(true); list.showRow(500, false); run(50); CHECK(list.position() == 501 * h - list.area().h);
    asked.assign(100000, false); list.showRow(99999, false); run(50); CHECK(list.position() == 100000 * h - list.area().h && asked[99999]); CHECK(std::count(asked.begin(), asked.end(), true) < 20);
    drag(app, 0, 475, 300, 475, 5, 20); run(50); CHECK(list.position() == 0);
    chosen = -1; app.setFocus(list); for (int i = 0; i < 12; ++i) press(Key::Down); press(Key::Enter); CHECK(chosen == 15);           // 2 + 12, and one title CHECK(chosen * h >= list.m_target && (chosen + 1) * h <= list.m_target + list.area().h); press(Key::Escape);
    run(500); list.scrollTo(0, false); drag(app, 0, 100, 250, 100, 100, 5); CHECK(list.position() > 100); settle(app); list.setCount(3); run(300); CHECK(list.position() == 0); list.setCount(0); run(50); at(20, 50); page.clear(); page.setPadding(10); run(50); }

  // chart and dates
  { auto & c = page.add<Chart>(5); auto & s = c.addSeries("s"); run(50); for (int i = 0; i < 8; ++i) s.push(i); CHECK(s.count() == 5 && s.at(0) == 3 && s.at(4) == 7); CHECK(c.m_low <= 3 && c.m_high >= 7); run(50);
    s.set({ 1 }); run(50); s.push(NAN); s.push(1e9f); s.push(-1e9f); run(50); s.clear(); run(400); s.set({ 5, 5, 5 }); run(400); auto [x, y] = center(c); app.touch(0, TouchAction::Down, x, y, now); run(50); CHECK(c.m_touched >= 0); app.touch(0, TouchAction::Up, x, y, now); CHECK(c.m_touched < 0);
    auto & many = page.add<Chart>(); std::vector<float> v; for (int i = 0; i < 5000; ++i) v.push_back(sinf(i * .01f)); many.addSeries().set(v); run(500); page.clear(); }
  CHECK((Date { 2027, 1, 1 }.weekday() == 4) && (Date { 2024, 2, 29 }.weekday() == 3) && (Date { 2000, 1, 1 }.weekday() == 5));
  CHECK((Date { 2027, 1, 1 }.plus(-1) == Date { 2026, 12, 31 }) && (Date { 2024, 2, 28 }.plus(2) == Date { 2024, 3, 1 }) && (Date { 2027, 1, 1 }.plus(365) == Date { 2028, 1, 1 }));
  { auto & c = page.add<Calendar>(Date { 2027, 1, 15 }); Value<Date> d(Date { 2027, 1, 20 }); c.bind(d); CHECK(c.date() == d.get()); run(50);
    auto part = [&] (int p) { auto r = c.partArea(p); auto a = c.screenArea(); app.touch(0, TouchAction::Down, a.x + r.x + r.w / 2, a.y + r.y + r.h / 2, now); run(20); app.touch(0, TouchAction::Up, a.x + r.x + r.w / 2, a.y + r.y + r.h / 2, now); run(50); };
    CHECK(c.cellDate(0) == (Date { 2026, 12, 28 })); part(4); CHECK(d.get() == (Date { 2027, 1, 1 })); part(0); CHECK(d.get() == (Date { 2026, 12, 28 }) && c.m_month == 12); part(Calendar::Next); CHECK(c.m_month == 1 && c.m_year == 2027); part(Calendar::Title); CHECK(c.m_months); part(1); CHECK(!c.m_months && c.m_month == 2);
    c.setLimits({ 2027, 2, 5 }, { 2027, 3, 5 }); auto before = d.get(); part(0); CHECK(d.get() == before); part(Calendar::Previous); CHECK(c.m_month == 2);
    c.setPeriodMode(true); part(7); part(9); CHECK(c.date() == (Date { 2027, 2, 8 }) && c.endDate() == (Date { 2027, 2, 10 }) && d.get() == c.date()); part(8); CHECK(c.date() == (Date { 2027, 2, 9 }) && c.endDate() == c.date());
    auto a = c.screenArea(); drag(app, 0, a.x + 250, a.y + 100, a.x + 150, a.y + 100, 5); CHECK(c.m_month == 3 && c.date() == (Date { 2027, 2, 9 }));
    app.setFocus(c); press(Key::Right); press(Key::Down); press(Key::Enter); CHECK(c.endDate() == (Date { 2027, 2, 17 })); page.clear(); }
  page.clear(); settle(app);

  // timers and animations
  int ticks = 0, once = 0, ends = 0; float last = -1; bool grows = true;
  int id = app.every(100, [&] { ++ticks; });
  app.after(250, [&] { ++once; });
  app.frame(now += 16);
  CHECK(app.nextTimer() == 100);
  for (int i = 0; i < 100; ++i) app.frame(now += 10);
  CHECK(ticks == 10 && once == 1);
  app.stop(id); run(300); CHECK(ticks == 10 && app.nextTimer() == -1);
  app.animate(200, [&] (float v) { grows = grows && v >= last; last = v; }, Ease::InOut, [&] { ++ends; });
  int frames = settle(app); CHECK(grows && last == 1 && ends == 1 && frames >= 12 && frames <= 15);
  Spring spring; spring.target = 1; float top = 0; int steps = 0;
  while (spring.step(.016f) && steps < 1000) { ++steps; top = std::max(top, spring.value); }
  CHECK(spring.value == 1 && top > 1 && top < 1.05f && steps < 60);
  Spring late; late.target = 1; for (int i = 0; i < 30; ++i) late.step(.1f); CHECK(late.value == 1);

  // curves: the same pixels drawn at once or in strips, and the coverage of each pixel
  {
    int const W = 70, H = 90;
    float top[W], bottom[W];
    for (int i = 0; i < W; ++i) { top[i] = 45 + 50 * sinf(i * .31f); bottom[i] = top[i] + 30 * cosf(i * .17f); }
    for (int kind = 0; kind < 4; ++kind) {
      auto paint = kind & 1 ? Paint::vertically(0xffff, 0x001f, -5, 80) : Paint(0xffff);
      auto drawing = [&] (Painter & p) {
        p.translate(3, -4);
        if (kind < 2) p.columns(0, top, bottom, W, paint);
        else { p.curve(0, top, W, 2.5f, paint); p.fillBelow(0, bottom, W, 70.5f, paint); }
        p.pixels(Area(50, 60, 10, 12), [] (int x, int y, int n, RGB565 * c) { for (int i = 0; i < n; ++i) c[i] = (x + i) * 100 + y; });
      };
      std::vector<RGB565> whole(W * H, 0), parts(W * H, 0);
      Painter all(whole.data(), Area(0, 0, W, H));
      drawing(all);
      for (int y = 0; y < H; y += 7) { int h = std::min(7, H - y); Painter p(&parts[y * W], Area(0, y, W, h)); drawing(p); }
      CHECK(whole == parts);
      if (kind == 0)
        for (int y = 0; y < H; ++y) for (int x = 3; x < W; ++x) {
          int wx = x - 3, wy = y + 4;
          if (wx >= 50 && wx < 60 && wy >= 60 && wy < 72) { CHECK(whole[y * W + x] == wx * 100 + wy); continue; }
          float c = std::clamp(std::min(bottom[wx], wy + 1.f) - std::max(top[wx], (float) wy), 0.f, 1.f);
          CHECK(std::abs((whole[y * W + x] & 31) - c * 31) <= 1.6f);
        }
    }
  }

  // mouse wheel: for the control under the pointer, else for the page that contains it
  {
    struct Wheel : Widget {
      int turned = 0; bool takes = true;
      Size measure(int w) override { return Size { w, 60 }; }
      void draw(Painter & p) override { p.fill(Area(0, 0, m_area.w, m_area.h), app().color(Role::Card)); }
      int touchDistance(int x, int y) const override { return rectDistance(x, y); }
      bool wheelTurned(int steps) override { if (takes) turned += steps; return takes; }
    };
    MemoryOutput o2(480, 320, 1, Kind::RGB, 480 * 12);
    App a2;
    a2.setOutput(&o2);
    auto & s = a2.page();
    auto & w = s.add<Wheel>();
    for (int i = 0; i < 12; ++i) s.add<Wheel>();
    settle(a2);
    auto r = w.screenArea();
    a2.wheel(r.x + 20, r.y + 20, 2);
    settle(a2);
    CHECK(w.turned == 2 && s.position() == 0);
    w.takes = false;
    a2.wheel(r.x + 20, r.y + 20, 1);
    settle(a2);
    CHECK(w.turned == 2 && s.position() > 0);
  }
}

int main(int argc, char * * argv)
{
  auto wanted = [&] (char const * n) { return argc < 2 || !strcmp(argv[1], n); };
  if (wanted("features")) features();
  if (wanted("fnk0104")) board("fnk0104", 480, 320, 1.0f, Kind::SPI, 480 * 12, argc > 2 ? argv[2] : nullptr);
  if (wanted("vga")) board("vga", 640, 480, 1.3f, Kind::VGA, 640 * 8, argc > 2 ? argv[2] : nullptr);
  if (wanted("fnk0115")) board("fnk0115", 800, 480, 1.42f, Kind::RGB, 800 * 12, argc > 2 ? argv[2] : nullptr);
  printf(errors ? "%d ERRORS\n" : "OK\n", errors);
  return errors != 0;
}
