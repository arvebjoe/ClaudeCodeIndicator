# Uploading the firmware to the round display

How to flash `ClaudeCodeIndicatorRound` onto the **ESP32-2424S012**, the ESP32-C3 board with a
1.28" round screen, and connect it to the tray app. This takes about 15 minutes the first
time.

## What you need

- The board and a **USB-C data cable**. Charge-only cables are common and make the board
  invisible to the PC.
- A Windows PC with the [Arduino IDE 2.x](https://www.arduino.cc/en/software).
- Your Wi-Fi name and password. The ESP32-C3 only supports **2.4 GHz** Wi-Fi.

The demo zip linked from the AliExpress listing (`3.2inch_ESP32-2432S032.zip`) is for a
different board. You don't need it.

## 1. One-time Arduino IDE setup

1. **Add ESP32 board support.**
   1. Open **File → Preferences**.
   2. Paste this URL into *Additional boards manager URLs*:
      ```
      https://espressif.github.io/arduino-esp32/package_esp32_index.json
      ```
   3. Open **Tools → Board → Boards Manager**, search **esp32**, and install
      **esp32 by Espressif Systems**.
2. **Install the display library.** Open **Tools → Manage Libraries…**, search
   **GFX Library for Arduino**, and install the one by **moononournation**.

## 2. Get the sketch ready

1. Open `firmware/ClaudeCodeIndicatorRound/ClaudeCodeIndicatorRound.ino` in the Arduino IDE.
   `render.h` and `wifi_setup.h` should open as extra tabs. All of them must stay in this
   folder, and the folder name must match the `.ino` name.
2. Wi-Fi needs no setup here: you pick the network from your phone after flashing (see
   [First start](#5-first-start)). If you'd rather build it in, copy `secrets.example.h` to
   `secrets.h` and fill it in. It's used until a network is saved from the setup page.
   `secrets.h` is gitignored, so your password is never committed.

## 3. Board settings

Plug in the board, then set the **Tools** menu as follows:

| Setting | ESP32-2424S012 | Spotpear Ball |
|---|---|---|
| Board | **ESP32C3 Dev Module** | **ESP32S3 Dev Module** |
| Port | the new COM port that appeared when you plugged the board in | same |
| USB CDC On Boot | **Enabled** (see the note below) | **Enabled** |
| Flash Size | **4MB (32Mb)** | **16MB (128Mb)** |
| PSRAM | — | **OPI PSRAM** |
| Partition Scheme | Default 4MB with spiffs | Default 4MB with spiffs (fine; the sketch is small) |
| Upload Speed | 921600 (drop to 115200 if uploads fail) | same |

The sketch picks its pins from the chip: building for an ESP32-S3 selects the Spotpear Ball
wiring, an ESP32-C3 the ESP32-2424S012 wiring.

**No COM port?**
- Try another cable. Most "no port" problems are a charge-only cable.
- Open Device Manager. If you see an unknown device or "USB-SERIAL CH340", install the
  **CH340 driver** from WCH. Some versions of this board have a CH340 USB chip; others use
  the C3's built-in USB, which needs no driver.

## 4. Upload

1. Click **Upload** (the → button). The sketch compiles, which takes a minute the first time,
   and then flashes the board.
2. If the upload stops at `Connecting......` or says *No serial data received*, put the
   board into download mode by hand:
   1. Hold the **BOOT** button.
   2. While holding it, tap **RST**, or unplug and replug the USB cable.
   3. Release BOOT and click **Upload** again.
   4. After a manual-boot upload, press **RST** (or replug) to start the new firmware.

## 5. First start

1. The screen goes black, then the two rings and the two avatars appear. The bottom line
   reads `WIFI...` while it connects.
2. **Set up Wi-Fi (first time, or when the saved network is gone).** With no saved network,
   or when the saved one can't be reached for 30 s, the board opens its own Wi-Fi network.
   The bottom line alternates between `SETUP: CLAUDE-XXXX` and `192.168.4.1`.
   1. On your phone or laptop, join the open network **Claude-XXXX**.
   2. A sign-in page opens by itself. If it doesn't, open `http://192.168.4.1/` in a browser.
   3. Tap your network in the list (2.4 GHz only; the ESP32 can't use 5 GHz), type the
      password and tap **Connect**. The bottom line shows `JOINING...`.
   4. If it works, the page shows the board's new IP, the network is saved on the board, and
      the setup network closes after 15 s. If the password was wrong, the page says so and
      you can try again. Nothing is saved until a network works.

   The board remembers the network across restarts and reflashing. To move it to another
   network later, open `http://<ip>/wifi`. If the saved network goes away (a router reboot),
   the setup network opens after 30 s, and the board tries the saved network again every 2
   minutes while nobody is connected to the setup network.
3. When Wi-Fi connects, the board's **IP address** shows at the bottom for one minute. The
   IP is also printed in **Tools → Serial Monitor**, at **115200** baud.
4. In the tray app, right-click the icon, choose **Set ESP32 address…**, and enter that IP.
   You can also enter `claude-indicator.local` if your PC resolves mDNS names.
5. Check that it works:
   - Send Claude Code a prompt. Clawd should start walking.
   - When Claude finishes, Clawd goes back to idle. The orange ring fills in after the tray
     app's next usage read, which happens 10 s after the tray app starts and then every
     10 min.

To make the IP easy to find later, reserve it in your router's DHCP settings so it stays the
same.

## 6. Adjusting to taste

The settings are at the top of `ClaudeCodeIndicatorRound.ino`, in the `CONFIG` section.
Upload again after changing them.

| Constant | What it does |
|---|---|
| `ROTATION` | 0–3 quarter turns. Use it to put the USB-C port where you want it. |
| `BRIGHTNESS` | Backlight level, 0–255. 120 is the default; 255 is glaring. |
| `SHOW_IP_MS` | How long the IP stays on screen after connecting. |
| `PIN_*` | Display wiring. Only change these if the screen stays dark (see below). |

## Troubleshooting

| Symptom | Likely cause and fix |
|---|---|
| Upload works but the screen stays black | The backlight or pins differ on your board. Check `PIN_BL` (3) first, then SCLK 6, MOSI 7, DC 2 and CS 10 against the board's schematic. |
| Colours look inverted (black background shows white) | Change the last argument of `new Arduino_GC9A01(...)` from `true` to `false`. |
| Image is rotated | Change `ROTATION`. |
| Serial Monitor shows nothing | Flip **USB CDC On Boot**. Boards with a CH340 chip need it **Disabled**; boards using the C3's own USB need it **Enabled**. Then upload again. |
| Stuck on `WIFI...` | It switches to the setup network after 30 s. Use it to pick the network again, and check that the network is 2.4 GHz. |
| The setup page doesn't open by itself | Open `http://192.168.4.1/` while joined to **Claude-XXXX**. Some phones ask to "stay connected" to a network without internet: say yes. |
| Display works, but the avatars never change | Check the IP in the tray app. Opening `http://<ip>/` in a browser should show a status page. |
| Rings stay dim | No usage reading yet, or usage tracking is off in the tray menu. The Codex ring needs Codex installed and signed in with ChatGPT. |
| The Codex avatar is always idle | Codex hooks aren't set up. See [README.md](README.md#codex-state-optional-codex-hooks). |

## Updating later

Pull the latest code, open the `.ino`, and click **Upload**. The saved Wi-Fi network stays on
the board, and none of the other steps need repeating.
