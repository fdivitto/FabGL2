// Makes the pictures of the FabTouch reference (see tools/build_touch_docs.py): each example builds a page, which is drawn in memory
// by the library compiled for the computer, and saved

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include <new>

#include "touch/fabtouch.h"

using namespace fabgl::touch;


struct PictureOutput : Output {
  int w, h; float s; bool vga;
  std::vector<RGB565> strip, screen;
  std::vector<uint8_t> memory;
  uint8_t palette[16] = { };
  VGAQuantizer quantizer;
  PictureOutput(int w_, int h_, float s_, bool v) : w(w_), h(h_), s(s_), vga(v), strip(w_ * 16), screen(w_ * h_), memory(w_ * h_ / 2) { }
  int width() override                    { return w; }
  int height() override                   { return h; }
  float scale() override                  { return s; }
  bool isVGA() override                   { return vga; }
  RGB565 * buffer(int * pixels) override  { *pixels = strip.size(); return strip.data(); }
  int64_t micros() override               { return 0; }
  void setPalette(uint8_t const * c, int n) override  { memcpy(palette, c, n); quantizer.setPalette(c, n); }
  void push(Area const & a, RGB565 * p) override
  {
    for (int y = 0; y < a.h; ++y) {
      memcpy(&screen[(a.y + y) * w + a.x], p + y * a.w, a.w * 2);
      if (vga)
        quantizer.convert(p + y * a.w, &memory[((a.y + y) * w + a.x) / 2], a.x, a.y + y, a.w);
    }
  }
  void save(char const * name, int lines)
  {
    auto f = fopen((std::string(name) + ".ppm").c_str(), "wb");
    fprintf(f, "P6 %d %d 255\n", w, lines);
    for (int i = 0; i < w * lines; ++i) {
      uint8_t c[3];
      if (vga) {
        int p = palette[i & 1 ? memory[i / 2] & 15 : memory[i / 2] >> 4];
        c[0] = (p & 3) * 85; c[1] = ((p >> 2) & 3) * 85; c[2] = (p >> 4) * 85;
      } else {
        c[0] = (screen[i] >> 11) * 255 / 31; c[1] = ((screen[i] >> 5) & 63) * 255 / 63; c[2] = (screen[i] & 31) * 255 / 31;
      }
      fwrite(c, 1, 3, f);
    }
    fclose(f);
  }
};


struct Peek : Widget {
  static Widget * child(Widget * w)       { return w->*&Peek::m_child; }
};


alignas(App) static char g_app[sizeof(App)];
static App &    app   = reinterpret_cast<App &>(g_app);
static uint32_t g_now = 1000;


[[maybe_unused]] static void wait(int ms)
{
  for (int i = 0; i < ms; i += 16)
    app.frame(g_now += 16);
}


// leaves the finger on a control
[[maybe_unused]] static void hold(Widget & w, int ms = 150)
{
  wait(300);
  auto a = w.screenArea();
  app.touch(0, TouchAction::Down, a.x + a.w / 2, a.y + a.h / 2, g_now);
  wait(ms);
}


[[maybe_unused]] static void tap(Widget & w)
{
  hold(w);
  auto a = w.screenArea();
  app.touch(0, TouchAction::Up, a.x + a.w / 2, a.y + a.h / 2, g_now);
  wait(600);
}


static void make(char const * name, int width, int height, float scale, bool vga, bool crop, Theme const & theme, void (* example)(Page &))
{
  PictureOutput output(width, height, scale, vga);
  new (&app) App;
  app.setOutput(&output);
  app.setTheme(theme);
  app.setPhysicalKeyboard(false);
  auto & page = app.page();
  example(page);
  wait(700);
  int lines = height;
  if (crop) {
    int bottom = 0;
    for (auto w = Peek::child(&page); w; w = w->next())
      if (w->visible() && w->area().bottom() > bottom)
        bottom = w->area().bottom();
    lines = bottom + app.dp(10);
    if (lines > height) {
      fprintf(stderr, "%s: the page is taller than %d pixels\n", name, height);
      exit(1);
    }
  }
  output.save(name, lines);
  app.~App();
}


static void runAll();


int main()
{
  runAll();
  return 0;
}
