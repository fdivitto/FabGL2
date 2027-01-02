// The displays of the three boards in memory, for the tests on the Mac. Included after FabTouch, with its members made public

#pragma once

static int errors = 0;
#define CHECK(c) do { if (!(c)) { ++errors; printf("  FAILED %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

// the three kinds of displays, with the code used on the boards
enum class Kind { SPI, VGA, RGB };

struct MemoryOutput : Output {
  int w, h; float s; Kind kind; int capacity;
  std::vector<RGB565> strip, screen, raw, frames[2];
  std::vector<RGB565 *> rowPointers;
  std::vector<uint8_t> vgaMemory;
  std::vector<uint8_t *> vgaRows, vgaBack;      // on the screen, being drawn
  std::vector<int> phase;
  std::vector<uint32_t> codes;
  uint8_t palette[16] = { };
  VGAQuantizer quantizer;
  DoubleFrame doubleFrame;
  BlockFilter filter;
  RGB565 blank = 0xf81f;
  unsigned long sent = 0, motions = 0;
  MemoryOutput(int w_, int h_, float s_, Kind k, int c)
    : w(w_), h(h_), s(s_), kind(k), capacity(c), strip(c), screen(w_ * h_), raw(w_ * h_), rowPointers(h_ * 2), vgaMemory(w_ * h_), codes(BlockFilter::codesCount(w_, h_)) {
    for (auto & f : frames) f.resize(w * h);
    RGB565 * p[2] = { frames[0].data(), frames[1].data() };
    doubleFrame.begin(p, rowPointers.data(), w, h);
    filter.begin(codes.data(), w);
    for (int y = 0; y < h; ++y) { vgaRows.push_back(&vgaMemory[y * w / 2]); vgaBack.push_back(&vgaMemory[(h + y) * w / 2]); phase.push_back(y & 3); }
    if (kind == Kind::VGA) doubleFrame.begin(vgaBack.data(), vgaRows.data(), 4);
  }
  int width() override { return w; }
  int height() override { return h; }
  float scale() override { return s; }
  bool isVGA() override { return kind == Kind::VGA; }
  Size grid() override { return kind == Kind::SPI ? Size { 16, 4 } : Size { 2, 1 }; }
  bool canScroll(Area const & a) override { return kind != Kind::SPI && a.x == 0 && a.w == w; }
  void beginFrame(Area const * areas, int count, Motion const & m) override {
    if (m.dy) ++motions;
    if (kind != Kind::SPI) doubleFrame.beginFrame(areas, count, m);
    if (kind == Kind::VGA && m.dy) movePattern(phase.data(), m.region.y, m.region.h, m.dy);
  }
  RGB565 * buffer(int * p) override {
    *p = capacity;
    for (auto & c : strip) c = blank;       // what the page doesn't draw is visible
    return strip.data();
  }
  void push(Area const & a, RGB565 * p) override {
    auto g = grid();
    CHECK(a.x >= 0 && a.y >= 0 && a.right() <= w && a.bottom() <= h && a.x % g.w == 0 && a.w % g.w == 0 && a.y % g.h == 0 && a.h % g.h == 0 && a.w * a.h <= capacity);
    for (int y = 0; y < a.h; ++y) memcpy(&raw[(a.y + y) * w + a.x], p + y * a.w, a.w * 2);
    if (kind == Kind::SPI)
      filter.filter(a, p, [&] (Area const & d, RGB565 const * src, int stride) {
        CHECK(a.contains(d));
        sent += d.w * d.h;
        for (int y = 0; y < d.h; ++y) memcpy(&screen[(d.y + y) * w + d.x], src + y * stride, d.w * 2);
      });
    else if (kind == Kind::RGB) doubleFrame.push(a, p);
    else for (int y = 0; y < a.h; ++y) quantizer.convert(p + y * a.w, vgaBack[a.y + y] + a.x / 2, a.x, phase[a.y + y], a.w);
  }
  void endFrame() override {
    if (kind == Kind::VGA) { doubleFrame.endFrame(); vgaRows.swap(vgaBack); }
    if (kind == Kind::RGB) { auto r = doubleFrame.endFrame(); for (int y = 0; y < h; ++y) memcpy(&screen[y * w], r[y], w * 2); }
  }
  std::vector<uint8_t> picture() {
    std::vector<uint8_t> r;
    if (kind == Kind::VGA) for (auto p : vgaRows) r.insert(r.end(), p, p + w / 2);
    else r.assign((uint8_t *) screen.data(), (uint8_t *) (screen.data() + w * h));
    return r;
  }
  void setPalette(uint8_t const * c, int n) override { memcpy(palette, c, n); quantizer.setPalette(c, n); }
  void * currentTask() override { static thread_local char id; return &id; }
  int64_t micros() override { return std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
  void save(std::string const & name) {
    auto f = fopen((name + ".ppm").c_str(), "wb");
    fprintf(f, "P6 %d %d 255\n", w, h);
    for (int i = 0; i < w * h; ++i) {
      uint8_t c[3];
      if (kind == Kind::VGA) {
        int b = vgaRows[i / w][i % w / 2], p = palette[i & 1 ? b & 15 : b >> 4];
        c[0] = (p & 3) * 85; c[1] = ((p >> 2) & 3) * 85; c[2] = (p >> 4) * 85;
      } else {
        c[0] = (screen[i] >> 11) * 255 / 31; c[1] = ((screen[i] >> 5) & 63) * 255 / 63; c[2] = (screen[i] & 31) * 255 / 31;
      }
      fwrite(c, 1, 3, f);
    }
    fclose(f);
  }
};

static uint32_t now = 1000;
static int settle(App & app) { int n = 0; while (app.frame(now += 16) && n < 2000) ++n; return n; }
[[maybe_unused]] static void drag(App & app, int f, int x1, int y1, int x2, int y2, int steps) {
  app.touch(f, TouchAction::Down, x1, y1, now);
  for (int i = 1; i <= steps; ++i) {
    app.frame(now += 16);
    app.touch(f, TouchAction::Move, x1 + (x2 - x1) * i / steps, y1 + (y2 - y1) * i / steps, now);
  }
  app.touch(f, TouchAction::Up, x2, y2, now);
}
