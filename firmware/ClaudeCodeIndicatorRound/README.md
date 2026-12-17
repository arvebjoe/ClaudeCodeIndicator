# ClaudeCodeIndicatorRound

Firmware for 1.28" 240×240 round GC9A01 displays:

- **ESP32-2424S012**: an ESP32-C3 board. You can buy it with or without touch; touch isn't
  used.
- **Spotpear Ball** (v2/v3): the round ESP32-S3 XiaoZhi AI chat ball. Its mic, speaker,
  touch and LED aren't used. Flashing replaces the XiaoZhi firmware it ships with.

The sketch picks the right pins from the board you build for (ESP32-C3 or ESP32-S3), so
there's nothing to edit when switching between them.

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

- **Below the avatars:** dollars left for Claude and percent left for Codex. The bottom line
  shows `WIFI...` while connecting, then the board's IP for one minute.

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
            [&callowed=<0-100>]             Codex budget through today (pace arrow)
```

`cused` uses the workspace credit limit when there is one. Otherwise it uses whichever of
the 5h and weekly windows is fuller. The matrix firmware ignores the Codex fields.

## Codex state (optional): Codex hooks

The tray app installs Claude Code's hooks itself. Codex has to be told about the tray app by
hand. Without these hooks, the Codex avatar stays idle, but its usage ring still works.

The tray app listens on `/codex/working`, `/codex/waiting` and `/codex/done`. Add the
following to `~/.codex/hooks.json`, or the equivalent `[hooks]` tables in `config.toml`:

```json
{
  "hooks": {
    "UserPromptSubmit":  [{ "hooks": [{ "type": "command", "command": "curl -s -m 2 -X POST http://localhost:8787/codex/working" }] }],
    "PreToolUse":        [{ "hooks": [{ "type": "command", "command": "curl -s -m 2 -X POST http://localhost:8787/codex/working" }] }],
    "PostToolUse":       [{ "hooks": [{ "type": "command", "command": "curl -s -m 2 -X POST http://localhost:8787/codex/working" }] }],
    "PermissionRequest": [{ "hooks": [{ "type": "command", "command": "curl -s -m 2 -X POST http://localhost:8787/codex/waiting" }] }],
    "Stop":              [{ "hooks": [{ "type": "command", "command": "curl -s -m 2 -X POST http://localhost:8787/codex/done" }] }]
  }
}
```

Then open `/hooks` in Codex and trust the hooks, because Codex skips hooks it doesn't trust.
`curl` ships with Windows 10 and later.

These hooks are untested. Codex hooks became stable in v0.124, but some third-party guides
say they are disabled on Windows. Check the current
[Codex hooks docs](https://developers.openai.com/codex/hooks) if nothing happens.

## Previewing without hardware

`tools/preview.cpp` compiles the same `render.h` on a PC and writes PPM frames for each state:

```
g++ -O2 -std=c++17 -o preview tools/preview.cpp && ./preview out/
```
