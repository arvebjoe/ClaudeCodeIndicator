# ClaudeCodeIndicatorRound

Firmware for 1.28" 240×240 round GC9A01 displays:

- **ESP32-2424S012**: an ESP32-C3 board. You can buy it with or without touch; touch isn't
  used.
- **Spotpear Ball** (v2/v3): the round ESP32-S3 XiaoZhi AI chat ball. Its mic, speaker,
  touch and LED aren't used. Flashing replaces the XiaoZhi firmware it ships with.

The sketch picks the right pins from the board you build for (ESP32-C3 or ESP32-S3), so
there's nothing to edit when switching between them.

## Twin Rally ’68 (default)

![Twin Rally: idle, Claude working and Codex waiting, then the reverse](twin-rally.gif)

This is face 09 from `docs/display-styles-extended.html`. Claude is on the left,
Codex on the right. Both gauges run from empty at the bottom to full at the top.
The **red hand** shows the balance left; the **black hand** shows how much should
be left on today's spending pace. Red above black means you're under budget.
Missing readings or targets hide the corresponding hand. Each lamp is dark when
idle, pulses warm white while working, and pulses red while waiting for you.
The bulbs fade over 100 ms. Each step blends two cached images and sends the
entire lamp area in one update, without repainting the gauges.

Claude's scale follows `limit`. The tray sends Codex dollars remaining and percent
used, not the original limit. `CODEX_SCALE` in `twin_rally.h` is $800 as in the
design. Change that constant if your Codex cap changes. If `cleft` is missing or
doesn't agree with the configured scale, the right dial uses percentages instead.
The Wi-Fi setup message and temporary IP appear across the lower dial.

## Original avatar face

Set `#define USE_TWIN_RALLY 0` in `ClaudeCodeIndicatorRound.ino` before uploading
to switch back to the animated rings. Set it to `1` for the gauges.

![preview: idle, working, waiting](preview.gif)

- **Left half ring:** Claude usage budget left, in orange. **Right half ring:** Codex budget
  left, in light blue. Each ring drains from the top down as the budget is spent, and goes
  dim when there's no reading.
- **Pace arrows:** a white arrow inside each ring shows where the ring would end if you
  were spending exactly on your daily pace. For Claude this is the same `allowed` value
  that colours the matrix LEDs green and orange: the monthly limit spread over the month's
  work days, counted through today. For Codex it's `callowed`, the same idea in percent of
  the Codex credit limit, over Codex's own credit cycle (the month before its `resetsAt`,
  which needn't start on the 1st). If the lit ring reaches **above** the arrow, you've
  spent less than your budget so far. If it ends **below** the arrow, you've spent too much
  and should slow down. Unused budget carries over, and the arrows only move down on work
  days. A ring without its value (tracking off, an older tray app, or a Codex plan with only
  5h/weekly windows and no credit limit) has no arrow.
- **Centre:** Clawd (Claude Code's pixel crab) and the Codex cloud with its `>_` prompt face.
  Each one is animated by its own state:

  | State | Clawd | Codex |
  |---|---|---|
  | idle (`done`) | stands still, blinks now and then | floats gently, cursor blinks |
  | working | scuttles side to side, legs walking, eyes looking where it goes | bobs and "types" after the prompt |
  | waiting for you | hops with arms up, red `!` bubble | hops, prompt squints, red `!` bubble |

- **Below the avatars:** dollars left for Claude and Codex, rounded to the nearest dollar.
  Codex falls back to percent left if the tray app doesn't send a USD balance. The bottom
  line shows `WIFI...` while connecting, then the board's IP for one minute.

The avatars are pixel-art takes of the two tools. Clawd follows `claude_full.png` and the
Claude Code welcome banner. The Codex CLI has no official mascot, so its avatar borrows the
cloud shape of the Codex app icon and adds a terminal-prompt face. To change how they look,
edit `render.h`.

## Flashing

Step-by-step guide with troubleshooting: [UPLOAD.md](UPLOAD.md). Short version:

1. Boards Manager: install **esp32** by Espressif.
2. Library Manager: install **GFX Library for Arduino** (Arduino_GFX, by moononournation).
3. ESP32-2424S012: set Board to **ESP32C3 Dev Module**, USB CDC On Boot to **Enabled**, and
   Flash Size to **4MB**. Spotpear Ball: **ESP32S3 Dev Module**, USB CDC On Boot
   **Enabled**, Flash Size **16MB**, PSRAM **OPI PSRAM**.
4. Flash the board.
5. Set up Wi-Fi from your phone: join the board's own network **Claude-XXXX** (shown at the
   bottom of the screen), pick your network on the page that opens and enter its password.
   The board saves it and opens the setup network again whenever the saved one can't be
   reached for 30 s. (Optional: a `secrets.h`, copied from `secrets.example.h`, seeds the
   first network.)
6. Read the IP off the screen and enter it in the tray app under **Set ESP32 address…**.

The pins come from community posts for this board: SCLK 6, MOSI 7, DC 2, CS 10, backlight 3,
no reset line. If the screen stays dark, check them against your board. Use `ROTATION` to
turn the image so the USB-C port faces where you want it, and `BRIGHTNESS` to set the
backlight level.

## What the tray app sends

```
GET /state?value=<working|waiting|done>&rgb=<hex>
          [&spent=<usd>&limit=<usd>]        Claude usage credits (/usage)
            [&allowed=<usd>]                budget through today (pace arrow)
          [&codex=<working|waiting|done>]   Codex state, from Codex hooks (below)
          [&cused=<0-100>]                  Codex usage, percent used
            [&cleft=<usd>]                  Codex dollars remaining
            [&callowed=<0-100>]             Codex budget through today (pace arrow)
```

`cused` uses the workspace spend limit when there is one. Otherwise it uses whichever of
the 5h and weekly windows is fuller. The tray app sends `cleft` only when Codex reports
a numeric budget in USD, never by converting credits or percentages. Update both the tray
app and firmware for dollar labels. The matrix firmware ignores the Codex fields.

## Codex state (optional): Codex hooks

The tray app installs Claude Code's hooks itself. Codex has to be told about the tray app by
hand. Without these hooks, the Codex lamp or avatar stays idle, but its gauge still works.

1. For local Codex on Windows, copy [codex-hooks.example.json](codex-hooks.example.json)
   to `%USERPROFILE%\.codex\hooks.json`. If the file exists, merge the event arrays
   instead of overwriting other hooks. Adjust the curl path if Windows is not on C:.
2. Review and trust the six commands in **Settings → Hooks** (desktop) or `/hooks`
   (CLI). Codex skips untrusted hooks. Start a new local chat after approval.
3. Submit a prompt. The right bulb should pulse warm white until the turn ends or is
   interrupted. Permission requests switch it to red; tool activity restores warm white.

Each hook sends a fixed one-byte POST to the tray app on loopback. `-d 1` makes curl
set the content length; `-X POST` alone can fail with HTTP 411 on Windows. No prompt
or tool input is sent. The tray app forwards the state to the display. See the
[Codex hooks docs](https://developers.openai.com/codex/hooks) for hook trust and scope.

## Previewing without hardware

`tools/preview.cpp` uses the firmware's drawing headers on a PC. Create the output
directory first. Omit `--rally` for the original avatar face.

```
g++ -O2 -std=c++17 -o preview tools/preview.cpp && ./preview out/ --rally
g++ -O2 -std=c++17 -o budget_test tools/budget_test.cpp && ./budget_test
g++ -O2 -std=c++17 -o lamp_test tools/lamp_test.cpp && ./lamp_test
```
