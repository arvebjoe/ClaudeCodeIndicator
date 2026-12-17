// ClaudeCodeIndicatorRound — 1.28" round GC9A01 displays: ESP32-2424S012
// (ESP32-C3) and Spotpear Ball (ESP32-S3)
// ---------------------------------------------------------------------------
// Pairs with the Windows tray app (ClaudeCodeIndicator), same HTTP API as the
// matrix firmware plus Codex fields:
//
//   GET http://<esp-ip>/state?value=<working|waiting|done>&rgb=<hex>
//         [&spent=<usd>&limit=<usd>]          Claude monthly usage credits
//           [&allowed=<usd>]                  budget through today (daily pace)
//         [&codex=<working|waiting|done>]     Codex state (from Codex hooks)
//         [&cused=<0-100>]                    Codex usage, percent used
//           [&cleft=<usd>]                    dollars left for a USD budget
//           [&callowed=<0-100>]               Codex budget through today, percent
//
// Twin Rally ’68 (twin_rally.h): Claude left, Codex right. Red hands show
// remaining budgets, black hands today's targets. Bulbs glow warm white while
// working, red while waiting, and stay dark when idle.
//
// Original screen (set USE_TWIN_RALLY to 0; see render.h for details):
//   left half ring  = Claude budget left (orange), right half ring = Codex
//   budget left (light blue); both drain from the top as budget is spent and
//   go dim when unknown. A white arrow inside each ring marks the daily pace
//   (`allowed` for Claude, `callowed` for Codex): lit ring above it = under
//   budget, below = over.
//   In the middle, Clawd (Claude) and the Codex cloud, each animated by its
//   own state:
//     done    → idle     Clawd blinks now and then; Codex floats, cursor blinks
//     working → working  Clawd scuttles with legs walking; Codex "types"
//     waiting → waiting  both hop with a "!" bubble — they need you
//   Under them: dollars left, or percent left for Codex without a USD budget.
//
// Boards (the pins are picked from the chip you build for, see BOARD below):
//   - ESP32-2424S012 ("ESP32-C3 1.28 inch 240x240 round display", with or
//     without CST816 touch — touch is not used).
//   - Spotpear Ball (ESP32-S3 N16R8, the round XiaoZhi AI chat ball). Mic,
//     speaker, touch and the RGB LED are not used.
//   The pins are the commonly reported ones; check them against your board if
//   the screen stays dark.
//
// Arduino IDE setup:
//   1. Boards Manager: "esp32" by Espressif (2.0.x or 3.x)
//   2. Library Manager: install "GFX Library for Arduino" (Arduino_GFX, by
//      moononournation)
//   3. Tools > Board > esp32 > "ESP32C3 Dev Module" (ESP32-2424S012) or
//      "ESP32S3 Dev Module" (Spotpear Ball; also Flash Size 16MB and
//      PSRAM "OPI PSRAM")
//   4. Tools > USB CDC On Boot: "Enabled"   (Serial monitor over USB-C)
//   5. Tools > Flash Size: 4MB (ESP32-2424S012) or 16MB (Spotpear Ball)
//   6. Flash. With no saved network the board opens a Wi-Fi network
//      "Claude-XXXX" (shown on screen): join it from a phone, pick your
//      network on the page that opens and type the password. It's saved on
//      the board. The same happens when the saved network can't be reached
//      for 30 s. (Optional: secrets.h with WIFI_SSID_VALUE/WIFI_PASS_VALUE
//      seeds the first network; copy secrets.example.h.)
//   7. The IP shows at the bottom of the screen for a minute (and on Serial
//      @115200); enter it in the tray app's "Set ESP32 address…".
// ---------------------------------------------------------------------------

#include <WiFi.h>
#include <WebServer.h>
#include <Arduino_GFX_Library.h>
#include "render.h"
#include "wifi_setup.h"

// ----------------------------------------------------------------- CONFIG ---
// 1 = Twin Rally ’68 gauges, 0 = original animated avatars and budget rings.
#define USE_TWIN_RALLY 1
#if USE_TWIN_RALLY
#include "twin_rally.h"
#endif

// Wi-Fi is set up from a phone through the board's setup portal (see
// wifi_setup.h) and saved on the board. secrets.h is optional: if present
// (gitignored, copy secrets.example.h), its network is used until one has
// been saved from the portal.
#if __has_include("secrets.h")
#include "secrets.h"
#endif
#ifndef WIFI_SSID_VALUE
#define WIFI_SSID_VALUE ""
#define WIFI_PASS_VALUE ""
#endif

// BOARD: display wiring (GC9A01 over SPI), picked from the target chip.
#if defined(CONFIG_IDF_TARGET_ESP32S3)
// Spotpear Ball. Pins from the community ESPHome config for Ball v2
// (github.com/RealDeco/xiaozhi-esphome, devices/Spotpear Balls/Ball_v2.yaml);
// v3 is assumed to match. The backlight is active low.
#define PIN_SCLK  4
#define PIN_MOSI  2
#define PIN_DC    47
#define PIN_CS    5
#define PIN_RST   38
#define PIN_BL    42
#define BL_ACTIVE_LOW true
#else
// ESP32-2424S012 (ESP32-C3), no reset line.
#define PIN_SCLK  6
#define PIN_MOSI  7
#define PIN_DC    2
#define PIN_CS    10
#define PIN_RST   GFX_NOT_DEFINED
#define PIN_BL    3
#define BL_ACTIVE_LOW false
#endif

// Backlight 0–255 (PWM). Full brightness is glaring on a desk; ~120 is calm.
const uint8_t BRIGHTNESS = 120;

// 0–3 quarter turns. Pick the one that puts the USB-C port where you want it.
const uint8_t ROTATION = 0;

// Animation frame interval (ms). ~30 fps.
const uint32_t FRAME_MS = 33;

// How long the IP stays on screen after connecting (ms).
const uint32_t SHOW_IP_MS = 60000;

const char* MDNS_HOSTNAME = "claude-indicator";
// ----------------------------------------------------------------------------

Arduino_DataBus* bus = new Arduino_ESP32SPI(PIN_DC, PIN_CS, PIN_SCLK, PIN_MOSI, GFX_NOT_DEFINED);
Arduino_GFX* gfx = new Arduino_GC9A01(bus, PIN_RST, ROTATION, true /* IPS */);
WebServer server(80);

// Pushes render.h's off-screen rectangles to the panel.
struct GfxSink : ui::Sink {
  void blit(int x, int y, const uint16_t* buf, int w, int h) override {
    gfx->draw16bitRGBBitmap(x, y, const_cast<uint16_t*>(buf), w, h);
  }
} sink;

// Rally caches both bulb images in Display and uses stripBuf for fade frames.
#if USE_TWIN_RALLY
static rally::Display gauges;
static uint16_t stripBuf[ui::SCREEN * rally::STRIP_H];
#else
static uint16_t stageBuf[ui::STAGE_W * ui::STAGE_H];
static uint16_t stripBuf[ui::SCREEN * 16];
static uint16_t labelBuf[ui::STATUS_W * ui::LABEL_H];
#endif

// What the tray app last told us. Everything here is touched only from
// loop() (the WebServer handler runs inside server.handleClient()).
ui::Activity g_claude = ui::Activity::Idle;
ui::Activity g_codex  = ui::Activity::Idle;
ui::RGB      g_waitColor = ui::WAIT_DEFAULT;
float g_spent = 0, g_limit = 0;      // limit <= 0 → unknown
float g_allowed = -1;                // < 0 → not sent, no pace arrow
float g_codexUsed = -1;              // < 0 → unknown
float g_codexDollars = -1;           // < 0 → show percent instead
float g_codexAllowed = -1;           // < 0 → not sent, no Codex pace arrow

char  g_status[24] = "";
#if !USE_TWIN_RALLY
// What's currently drawn, to redraw rings/labels only when they change.
bool  g_ringsDirty = true;
float g_drawnSpent = -2, g_drawnLimit = -2, g_drawnAllowed = -2, g_drawnCodex = -2,
      g_drawnCodexAllowed = -2, g_drawnCodexDollars = -2;
char  g_drawnStatus[24] = "-";
#endif

ui::Activity parseActivity(const String& v) {
  if (v == "working") return ui::Activity::Working;
  if (v == "waiting") return ui::Activity::Waiting;
  return ui::Activity::Idle;   // done / idle / unknown
}

// Parse one hex byte from s[i..i+1]; -1 on bad input.
int hexByte(const String& s, int i) {
  auto nib = [](char c) -> int {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
  };
  int hi = nib(s.charAt(i)), lo = nib(s.charAt(i + 1));
  return (hi < 0 || lo < 0) ? -1 : (hi << 4) | lo;
}

void handleState() {
  String value = server.arg("value");
  g_claude = parseActivity(value);

  // The tray sends its "waiting" red with the waiting state; use it for the
  // "!" bubbles so the colour follows the tray palette.
  String rgb = server.arg("rgb");
  if (value == "waiting" && rgb.length() >= 6) {
    int r = hexByte(rgb, 0), g = hexByte(rgb, 2), b = hexByte(rgb, 4);
    if (r >= 0 && g >= 0 && b >= 0) g_waitColor = ui::RGB{(uint8_t)r, (uint8_t)g, (uint8_t)b};
  }

  // Missing fields mean "unknown" (tracking off / no reading yet).
  g_codex = server.hasArg("codex") ? parseActivity(server.arg("codex")) : ui::Activity::Idle;
  g_limit = ui::parseBudget(server.arg("limit").c_str(), ui::MAX_DOLLARS);
  g_spent = ui::parseBudget(server.arg("spent").c_str(), ui::MAX_DOLLARS);
  g_allowed = ui::parseBudget(server.arg("allowed").c_str(), ui::MAX_DOLLARS);
  g_codexUsed = ui::parseBudget(server.arg("cused").c_str(), 100);
  g_codexDollars = ui::parseBudget(server.arg("cleft").c_str(), ui::MAX_DOLLARS);
  g_codexAllowed = ui::parseBudget(server.arg("callowed").c_str(), 100);

  Serial.printf("[/state] value=%s codex=%s spent=%.2f limit=%.2f allowed=%.2f cused=%.1f cleft=%.2f callowed=%.1f\n",
                value.c_str(), server.arg("codex").c_str(), g_spent, g_limit, g_allowed, g_codexUsed,
                g_codexDollars, g_codexAllowed);
  server.send(200, "text/plain", "ok");
}

void handleRoot() {
  if (net::inPortal()) { net::sendPage(); return; }   // setup portal
  String html =
    "<html><body style='font-family:sans-serif'>"
    "<h2>Claude Code Indicator (round display)</h2>"
    "<p><a href='/wifi'>Change Wi-Fi network</a></p>"
    "<p>Endpoint: <code>/state?value=&lt;working|waiting|done&gt;&amp;rgb=&lt;hex&gt;"
    "[&amp;spent=&lt;usd&gt;&amp;limit=&lt;usd&gt;[&amp;allowed=&lt;usd&gt;]][&amp;codex=&lt;working|waiting|done&gt;]"
    "[&amp;cused=&lt;percent&gt;[&amp;cleft=&lt;usd&gt;][&amp;callowed=&lt;percent&gt;]]</code></p>"
    "</body></html>";
  server.send(200, "text/html", html);
}

#if !USE_TWIN_RALLY
// Redraws rings, labels and status line if anything they show has changed.
void drawStatic() {
  bool valuesChanged = g_spent != g_drawnSpent || g_limit != g_drawnLimit ||
                       g_allowed != g_drawnAllowed || g_codexUsed != g_drawnCodex ||
                       g_codexAllowed != g_drawnCodexAllowed || g_codexDollars != g_drawnCodexDollars;
  if (g_ringsDirty || valuesChanged) {
    // Rings blank the middle too, so labels and status follow.
    ui::drawRings(sink, stripBuf, 16, ui::claudeLeft(g_spent, g_limit), ui::codexLeft(g_codexUsed),
                  ui::paceLeft(g_limit, g_allowed), ui::codexPaceLeft(g_codexUsed, g_codexAllowed));
    ui::drawLabels(sink, labelBuf, g_spent, g_limit, g_codexUsed, g_codexDollars);
    g_drawnSpent = g_spent; g_drawnLimit = g_limit; g_drawnAllowed = g_allowed;
    g_drawnCodex = g_codexUsed; g_drawnCodexAllowed = g_codexAllowed;
    g_drawnCodexDollars = g_codexDollars;
    g_ringsDirty = false;
    g_drawnStatus[0] = '-'; g_drawnStatus[1] = 0;   // force status redraw
  }
  if (strcmp(g_status, g_drawnStatus) != 0) {
    ui::drawStatus(sink, labelBuf, g_status);
    strcpy(g_drawnStatus, g_status);
  }
}

#endif

// Status line: Wi-Fi progress, the setup network while the portal is up, and
// the IP for a while after connecting. The font only has capitals.
void updateStatus() {
  uint32_t now = millis();
  char buf[sizeof g_status] = "";
  if (net::joinedFromPortal() || (net::online() && now - net::onlineSince() < SHOW_IP_MS))
    strncpy(buf, WiFi.localIP().toString().c_str(), sizeof buf - 1);
  else if (net::joining())
    strcpy(buf, "JOINING...");
  else if (net::inPortal())   // alternate: the network to join, and the page's address
    snprintf(buf, sizeof buf, (now / 3000) % 2 ? "192.168.4.1" : "SETUP: %s", net::apName());
  else if (!net::online())
    strcpy(buf, "WIFI...");
  for (char* c = buf; *c; c++) *c = toupper((unsigned char)*c);
  strcpy(g_status, buf);
}

void setup() {
  Serial.begin(115200);
  delay(200);

  if (!gfx->begin(80000000)) Serial.println("gfx->begin() failed");
  gfx->fillScreen(0x0000);
  pinMode(PIN_BL, OUTPUT);
  analogWrite(PIN_BL, BL_ACTIVE_LOW ? 255 - BRIGHTNESS : BRIGHTNESS);

  server.on("/", handleRoot);
  server.on("/state", handleState);
  server.onNotFound([]() {
    if (!net::captiveRedirect()) server.send(404, "text/plain", "not found");
  });
  net::begin(server, MDNS_HOSTNAME, WIFI_SSID_VALUE, WIFI_PASS_VALUE);
  server.begin();
}

void loop() {
  server.handleClient();
  net::tick();
  updateStatus();
#if USE_TWIN_RALLY
  gauges.draw(sink, stripBuf, rally::claudeDial(g_spent, g_limit, g_allowed),
              rally::codexDial(g_codexUsed, g_codexDollars, g_codexAllowed),
              g_claude, g_codex, millis(), g_status);
#else
  drawStatic();

  static uint32_t lastFrame = 0;
  uint32_t now = millis();
  if (now - lastFrame >= FRAME_MS) {
    lastFrame = now;
    ui::Canvas cv{ui::STAGE_X, ui::STAGE_Y, ui::STAGE_W, ui::STAGE_H, stageBuf};
    ui::drawStage(cv, g_claude, g_codex, now, g_waitColor, ui::paceLeft(g_limit, g_allowed),
                  ui::codexPaceLeft(g_codexUsed, g_codexAllowed));
    cv.push(sink);
  }
#endif
}
