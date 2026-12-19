// Optional. Wi-Fi is normally set up from a phone through the board's setup
// portal and saved on the board. To build a network in instead, copy this file
// to secrets.h (same folder) and fill it in; it's used until a network has
// been saved from the portal. secrets.h is gitignored, so your credentials
// never get committed.
#pragma once

#define WIFI_SSID_VALUE "your-ssid"
#define WIFI_PASS_VALUE "your-password"
