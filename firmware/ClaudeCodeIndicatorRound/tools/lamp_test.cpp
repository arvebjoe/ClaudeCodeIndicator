// Host-only Twin Rally regression test. No display or Arduino libraries needed.
#include <cassert>
#include <cstdio>
#include <initializer_list>
#include "../twin_rally.h"

using ui::Activity;

struct Screen : ui::Sink {
  uint16_t pixels[ui::SCREEN * ui::SCREEN] = {};
  int writes = 0;
  bool lampsOnly = false;

  void blit(int x, int y, const uint16_t* src, int w, int h) override {
    assert(x >= 0 && y >= 0 && x+w <= ui::SCREEN && y+h <= ui::SCREEN);
    if (lampsOnly) assert(x == 87 && y == 39 && w == 66 && h == 40);
    for (int row = 0; row < h; ++row)
      memcpy(pixels + (y+row)*ui::SCREEN + x, src + row*w, w*sizeof(*src));
    ++writes;
  }

  ui::RGB bulb(int x) const { return ui::from565(pixels[rally::LAMP_Y*ui::SCREEN + x]); }
};

int main() {
  static Screen screen;
  static uint16_t strip[ui::SCREEN * rally::STRIP_H];
  rally::Display face;
  auto draw = [&](unsigned t, Activity left, Activity right, float spent = 0) {
    screen.writes = 0;
    face.draw(screen, strip, rally::claudeDial(spent,800,0), rally::codexDial(0,800,0),
              left, right, t, "");
  };
  draw(0, Activity::Idle, Activity::Idle);
  screen.lampsOnly = true;
  draw(200, Activity::Working, Activity::Waiting);
  assert(screen.writes == 1);
  auto white = screen.bulb(107), red = screen.bulb(133);
  assert(white.r >= 240 && white.r > white.g && white.g > white.b && white.b >= 150);
  assert(red.r > 220 && red.g < 120 && red.b < 100);
  draw(300, Activity::Working, Activity::Waiting);
  assert(screen.writes == 0);
  int last = white.r;
  for (unsigned t = 580; t <= 660; t += 20) {
    draw(t, Activity::Working, Activity::Waiting);
    assert(screen.writes == 1 && screen.bulb(107).r < last);
    last = screen.bulb(107).r;
  }
  draw(900, Activity::Working, Activity::Waiting);
  assert(screen.writes == 0);
  for (unsigned t = 1020; t <= 1100; t += 20) {
    draw(t, Activity::Working, Activity::Waiting);
    assert(screen.writes == 1 && screen.bulb(107).r > last);
    last = screen.bulb(107).r;
  }
  draw(1100, Activity::Waiting, Activity::Working);
  assert(screen.writes == 1 && screen.bulb(133).b == white.b && screen.bulb(107).g == red.g);
  draw(1100, Activity::Idle, Activity::Idle);
  draw(1800, Activity::Idle, Activity::Idle);
  assert(screen.writes == 0);

  // Compare reused frames with a freshly painted display as hands cross the halo.
  static Screen fresh;
  for (int n=0; n<=40; ++n) {
    float spent = n * 20.f;
    screen.lampsOnly = false;
    draw(0, Activity::Working, Activity::Waiting, spent);
    screen.lampsOnly = true;
    for (unsigned t : {600u, 660u, 1060u, 1100u}) {
      draw(t, Activity::Working, Activity::Waiting, spent);
      assert(screen.writes == 1);
      rally::Display other;
      other.draw(fresh, strip, rally::claudeDial(spent,800,0), rally::codexDial(0,800,0),
                 Activity::Working, Activity::Waiting, t, "");
      assert(!memcmp(screen.pixels, fresh.pixels, sizeof screen.pixels));
    }
  }
  puts("PASS: single lamp writes, colors, fades, idle, state and needle changes");
}
