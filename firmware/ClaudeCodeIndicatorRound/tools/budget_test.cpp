// Desktop regression tests: compile this file alone, not the Arduino sketch.
#include <cstdio>
#include <cstdlib>
#include <initializer_list>
#include <limits>
#include "../twin_rally.h"

static void check(bool ok, const char* message) {
  if (!ok) { fprintf(stderr, "FAIL: %s\n", message); exit(1); }
}

int main() {
  char text[12];
  ui::formatDollars(text, 10000000.f);
  check(!strcmp(text, "--"), "out-of-range amounts must not exceed the display width");
  ui::formatDollars(text, 9999.5f);
  check(!strcmp(text, "$10k"), "switch to thousands");
  ui::formatDollars(text, 712.38f);
  check(!strcmp(text, "$712"), "round balance");
  ui::formatDollars(text, -2);
  check(!strcmp(text, "$0"), "over budget");
  for (float value : {std::numeric_limits<float>::max(), std::numeric_limits<float>::infinity(),
                      std::numeric_limits<float>::quiet_NaN()}) {
    ui::formatDollars(text, value);
    check(!strcmp(text, "--"), "invalid USD amount");
    ui::formatPercent(text, value);
    check(!strcmp(text, "--"), "invalid percent");
  }
  ui::formatPercent(text, 36);
  check(!strcmp(text, "64%"), "percentage fallback");
  check(ui::parseBudget("712.38", ui::MAX_DOLLARS) == 712.38f, "parse decimal");
  check(ui::parseBudget("0", 100) == 0, "zero is a valid reading");
  for (const char* s : {"", "-1", "nan", "inf", "1e80", "43junk", "100.1"})
    check(ui::parseBudget(s, 100) < 0, "reject invalid reading");
  check(rally::claudeDial(0, 10000000.f, 50).left < 0, "no hand for oversized scale");
  check(rally::claudeDial(-1, 800, 50).left < 0, "no full gauge for unknown spending");
  check(rally::claudeDial(801, 800, 50).left == 0, "over budget is empty");
  puts("PASS: budget formatting");
}
