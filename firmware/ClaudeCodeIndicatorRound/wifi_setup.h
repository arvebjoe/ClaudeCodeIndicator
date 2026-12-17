// wifi_setup.h — Wi-Fi with a fallback setup portal for ClaudeCodeIndicatorRound.
// ---------------------------------------------------------------------------
// Joins the saved network. If that fails for CONNECT_TIMEOUT_MS, or there's no
// saved network, the board opens its own open access point "Claude-XXXX"
// (XXXX from its MAC address). Joining it from a phone or laptop opens the
// OS's captive-portal browser: a DNS server answers every name with the
// board's address, and every unknown URL redirects to the setup page.
//
// The page scans for networks. Pick one, type the password, and the board
// tries it while the access point stays up, so the page can show the result.
// Only a network that works is saved, in NVS via Preferences (the ESP32's
// flash-backed replacement for EEPROM), so a typo never replaces working
// credentials.
//
// With a saved network, the portal retries it every PORTAL_RETRY_MS while
// nobody is connected to the access point, so a router that was rebooting
// doesn't leave the board stuck in setup mode. While online, the same page is
// at http://<ip>/wifi for moving to another network.
//
// Everything runs from loop(): call net::tick() every pass, after
// server.handleClient().
// ---------------------------------------------------------------------------
#pragma once
#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <Preferences.h>
#include <ESPmDNS.h>
#include <vector>
#include <algorithm>

namespace net {

constexpr uint32_t CONNECT_TIMEOUT_MS = 30000;   // no Wi-Fi this long → setup portal
constexpr uint32_t REBEGIN_MS         = 15000;   // restart a stuck connection attempt
constexpr uint32_t JOIN_TIMEOUT_MS    = 20000;   // how long a network from the page gets
constexpr uint32_t JOIN_LINGER_MS     = 15000;   // portal stays up after success, to show the IP
constexpr uint32_t PORTAL_RETRY_MS    = 120000;  // retry the saved network from the portal

enum class Mode : uint8_t { Connecting, Online, Portal };
enum class Join : uint8_t { Idle, Trying, Ok, Failed };

static const IPAddress AP_IP(192, 168, 4, 1);

static WebServer*  g_server = nullptr;
static DNSServer   g_dns;
static const char* g_hostname = "";
static char        g_apName[16] = "";
static Mode        g_mode = Mode::Connecting;
static Join        g_join = Join::Idle;
static bool        g_joinStarted = false;
static String      g_ssid, g_pass;           // saved network (NVS, else secrets.h)
static String      g_joinSsid, g_joinPass;   // network being tried from the page
static uint32_t    g_since = 0;              // when the current mode started
static uint32_t    g_lastBegin = 0;
static uint32_t    g_joinAt = 0;
static uint32_t    g_onlineAt = 0;

inline bool connected()         { return WiFi.status() == WL_CONNECTED; }
inline bool inPortal()          { return g_mode == Mode::Portal; }
inline bool online()            { return g_mode == Mode::Online; }
inline bool joining()           { return g_join == Join::Trying; }
inline bool joinedFromPortal()  { return g_mode == Mode::Portal && g_join == Join::Ok; }
inline uint32_t onlineSince()   { return g_onlineAt; }
inline const char* apName()     { return g_apName; }

// ----------------------------------------------------------- credentials --

inline void loadSaved(const char* defSsid, const char* defPass) {
  Preferences p;
  p.begin("wifi", false);
  g_ssid = p.getString("ssid", "");
  g_pass = p.getString("pass", "");
  p.end();
  // Nothing saved yet: fall back to secrets.h, unless it's the template.
  if (g_ssid.isEmpty() && defSsid && *defSsid && strcmp(defSsid, "your-ssid") != 0) {
    g_ssid = defSsid;
    g_pass = defPass ? defPass : "";
  }
}

inline void save(const String& ssid, const String& pass) {
  Preferences p;
  p.begin("wifi", false);
  p.putString("ssid", ssid);
  p.putString("pass", pass);
  p.end();
  g_ssid = ssid;
  g_pass = pass;
}

// ------------------------------------------------------------ transitions --

inline void beginSta(const String& ssid, const String& pass) {
  WiFi.disconnect();
  WiFi.begin(ssid.c_str(), pass.c_str());
  g_lastBegin = millis();
}

inline void goOnline() {
  g_mode = Mode::Online;
  g_onlineAt = millis();
  Serial.printf("WiFi connected to \"%s\". IP address: %s\n", WiFi.SSID().c_str(),
                WiFi.localIP().toString().c_str());
  Serial.println("Enter this IP in the tray app's \"Set ESP32 address…\".");
  MDNS.end();
  if (MDNS.begin(g_hostname)) {
    MDNS.addService("http", "tcp", 80);
    Serial.printf("mDNS: http://%s.local/\n", g_hostname);
  }
}

inline void goConnecting() {
  g_mode = Mode::Connecting;
  g_since = millis();
  if (g_ssid.length()) beginSta(g_ssid, g_pass);
}

inline void startPortal() {
  WiFi.disconnect();                 // stop the station hopping channels under the AP
  WiFi.mode(WIFI_AP_STA);
  WiFi.softAPConfig(AP_IP, AP_IP, IPAddress(255, 255, 255, 0));
  WiFi.softAP(g_apName);
  g_dns.setErrorReplyCode(DNSReplyCode::NoError);
  g_dns.start(53, "*", AP_IP);
  WiFi.scanNetworks(true);           // so the page has a list right away
  g_mode = Mode::Portal;
  g_join = Join::Idle;
  g_since = millis();
  Serial.printf("No WiFi. Setup: join \"%s\", then open http://%s/\n", g_apName,
                AP_IP.toString().c_str());
}

inline void stopPortal() {
  g_dns.stop();
  WiFi.softAPdisconnect(true);       // back to station only; the connection stays
}

// ------------------------------------------------------------------ pages --

static const char PAGE[] = R"html(<!doctype html>
<html><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Claude Code Indicator: Wi-Fi</title>
<style>
body{font-family:system-ui,sans-serif;background:#141414;color:#eee;margin:0;padding:20px;max-width:440px}
h1{font-size:1.3em;color:#D37355;margin:0 0 4px}
p{color:#aaa;margin:6px 0 14px}
.net{display:flex;justify-content:space-between;width:100%;padding:12px;margin:0 0 6px;border:1px solid #333;
  border-radius:8px;background:#1e1e1e;color:#eee;font-size:1em;text-align:left;cursor:pointer}
.net.sel{border-color:#D37355}
.sig{color:#7CC4FF;white-space:nowrap;margin-left:10px}
label{display:block;margin:14px 0 4px;color:#aaa}
input[type=text],input[type=password]{box-sizing:border-box;width:100%;padding:10px;font-size:1em;
  border:1px solid #444;border-radius:8px;background:#1e1e1e;color:#eee}
.row{display:flex;gap:8px;align-items:center;margin-top:8px;color:#aaa}
button.go,button.alt{padding:11px 18px;font-size:1em;border:0;border-radius:8px;margin-top:14px;cursor:pointer}
button.go{background:#D37355;color:#000}
button.alt{background:#333;color:#eee}
#msg{margin-top:16px;color:#eee}
</style></head><body>
<h1>Wi-Fi setup</h1>
<p id="saved">Choose the network the display should use.</p>
<div id="list">Scanning…</div>
<button class="alt" id="rescan" type="button">Scan again</button>
<form id="f">
<label for="ssid">Network</label><input type="text" id="ssid" maxlength="32" required autocapitalize="off" autocorrect="off">
<label for="pass">Password</label><input type="password" id="pass" maxlength="63">
<div class="row"><input type="checkbox" id="show"><span>Show password</span></div>
<button class="go" type="submit">Connect</button>
</form>
<p id="msg"></p>
<script>
const $=id=>document.getElementById(id);
function msg(t){$('msg').textContent=t;}
function bars(r){return r>-55?'●●●●':r>-67?'●●●○':r>-78?'●●○○':'●○○○';}
function scan(){$('list').textContent='Scanning…';poll();}
function poll(){fetch('/scan').then(r=>r.json()).then(j=>{
  if(j.scanning){setTimeout(poll,1000);return;}
  const l=$('list');l.innerHTML='';
  if(!j.networks.length){l.textContent='No networks found.';return;}
  j.networks.forEach(w=>{
    const b=document.createElement('button');b.type='button';b.className='net';
    const n=document.createElement('span');n.textContent=w.ssid;
    const s=document.createElement('span');s.className='sig';s.textContent=(w.secure?'🔒 ':'')+bars(w.rssi);
    b.append(n,s);
    b.onclick=()=>{document.querySelectorAll('.net').forEach(x=>x.classList.remove('sel'));b.classList.add('sel');
      $('ssid').value=w.ssid;$('pass').value='';$('pass').disabled=!w.secure;if(w.secure)$('pass').focus();};
    l.appendChild(b);});
}).catch(()=>setTimeout(poll,2000));}
$('rescan').onclick=scan;
$('show').onchange=e=>{$('pass').type=e.target.checked?'text':'password';};
$('ssid').oninput=()=>{$('pass').disabled=false;};
let misses=0;
function status(){fetch('/joinstatus').then(r=>r.json()).then(j=>{misses=0;
  if(j.state=='trying'){setTimeout(status,1000);return;}
  if(j.state=='ok')msg('Connected to '+j.ssid+'. The display\'s address is '+j.ip+
    '. Enter it in the tray app under "Set ESP32 address…". '+(j.portal?'This setup network closes in a few seconds.':''));
  else msg('Couldn\'t connect to '+j.ssid+'. Check the password and try again.');
}).catch(()=>{if(++misses<8)setTimeout(status,1500);
  else msg('Lost contact with the display. Its screen shows the new IP address if it connected, or the setup network again if it didn\'t.');});}
$('f').onsubmit=e=>{e.preventDefault();
  const ssid=$('ssid').value;msg('Connecting to '+ssid+'…');
  fetch('/join',{method:'POST',body:new URLSearchParams({ssid:ssid,pass:$('pass').disabled?'':$('pass').value})})
    .then(r=>r.json()).then(j=>{if(!j.ok){msg(j.error);return;}setTimeout(status,1500);})
    .catch(()=>msg('Lost contact with the display. Check its screen.'));};
fetch('/joinstatus').then(r=>r.json()).then(j=>{if(j.saved)$('saved').textContent='Saved network: '+j.saved+
  (j.portal?' (not reachable right now).':'.');}).catch(()=>{});
scan();
</script></body></html>)html";

// JSON string literal for s, quotes included.
inline String jsonStr(const String& s) {
  String o = "\"";
  for (size_t i = 0; i < s.length(); i++) {
    char c = s[i];
    if (c == '"' || c == '\\') { o += '\\'; o += c; }
    else if ((uint8_t)c < 0x20) { char b[8]; snprintf(b, sizeof b, "\\u%04x", c); o += b; }
    else o += c;
  }
  return o + "\"";
}

inline void sendJson(int code, const String& body) {
  g_server->sendHeader("Cache-Control", "no-store");
  g_server->send(code, "application/json", body);
}

inline void sendPage() {
  g_server->sendHeader("Cache-Control", "no-store");
  g_server->send_P(200, "text/html", PAGE);
}

// GET /scan: {"scanning":true} until a scan is done, then the networks,
// strongest first, one entry per name. The next call starts a new scan.
inline void handleScan() {
  int n = WiFi.scanComplete();
  if (n == WIFI_SCAN_RUNNING) { sendJson(200, "{\"scanning\":true}"); return; }
  if (n < 0) { WiFi.scanNetworks(true); sendJson(200, "{\"scanning\":true}"); return; }

  std::vector<int> idx;
  for (int i = 0; i < n; i++) idx.push_back(i);
  std::sort(idx.begin(), idx.end(), [](int a, int b) { return WiFi.RSSI(a) > WiFi.RSSI(b); });
  String out = "{\"networks\":[";
  std::vector<String> seen;
  for (int i : idx) {
    String ssid = WiFi.SSID(i);
    if (ssid.isEmpty() || std::find(seen.begin(), seen.end(), ssid) != seen.end()) continue;
    if (seen.size() >= 25) break;
    if (!seen.empty()) out += ',';
    seen.push_back(ssid);
    out += "{\"ssid\":" + jsonStr(ssid) + ",\"rssi\":" + String(WiFi.RSSI(i)) +
           ",\"secure\":" + (WiFi.encryptionType(i) == WIFI_AUTH_OPEN ? "false" : "true") + "}";
  }
  out += "]}";
  WiFi.scanDelete();
  sendJson(200, out);
}

// POST /join (ssid, pass): tries the network; tick() starts the attempt once
// this reply is out. Saved only if it works.
inline void handleJoin() {
  String ssid = g_server->arg("ssid"), pass = g_server->arg("pass");
  if (ssid.isEmpty() || ssid.length() > 32) {
    sendJson(400, "{\"ok\":false,\"error\":\"Choose a network first.\"}");
    return;
  }
  if (pass.length() && (pass.length() < 8 || pass.length() > 63)) {
    sendJson(400, "{\"ok\":false,\"error\":\"Wi-Fi passwords are 8 to 63 characters.\"}");
    return;
  }
  g_joinSsid = ssid;
  g_joinPass = pass;
  g_join = Join::Trying;
  g_joinStarted = false;
  sendJson(200, "{\"ok\":true}");
}

// GET /joinstatus: how the last join went, and the saved network's name.
inline void handleJoinStatus() {
  const char* st = g_join == Join::Trying ? "trying" : g_join == Join::Ok ? "ok"
                 : g_join == Join::Failed ? "failed" : "idle";
  String out = String("{\"state\":\"") + st + "\",\"ssid\":" + jsonStr(g_joinSsid) +
               ",\"saved\":" + jsonStr(g_ssid) + ",\"portal\":" + (inPortal() ? "true" : "false");
  if (g_join == Join::Ok) out += ",\"ip\":" + jsonStr(WiFi.localIP().toString());
  sendJson(200, out + "}");
}

// For the sketch's onNotFound: in the portal, every unknown URL (the OS's
// connectivity checks included) redirects to the setup page, which makes
// phones and laptops open it by themselves. Returns false when not in the portal.
inline bool captiveRedirect() {
  if (!inPortal()) return false;
  g_server->sendHeader("Location", String("http://") + AP_IP.toString() + "/", true);
  g_server->send(302, "text/plain", "");
  return true;
}

// --------------------------------------------------------------- lifecycle --

// Call from setup(), before server.begin(). defSsid/defPass (from secrets.h)
// are used only until a network has been saved from the setup page.
inline void begin(WebServer& server, const char* hostname, const char* defSsid, const char* defPass) {
  g_server = &server;
  g_hostname = hostname;
  uint64_t mac = ESP.getEfuseMac();
  snprintf(g_apName, sizeof g_apName, "Claude-%02X%02X",
           (unsigned)((mac >> 32) & 0xFF), (unsigned)((mac >> 40) & 0xFF));

  server.on("/wifi", HTTP_GET, sendPage);
  server.on("/scan", HTTP_GET, handleScan);
  server.on("/join", HTTP_POST, handleJoin);
  server.on("/joinstatus", HTTP_GET, handleJoinStatus);

  loadSaved(defSsid, defPass);
  WiFi.persistent(false);            // we keep the credentials ourselves
  WiFi.setHostname(hostname);
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  if (g_ssid.isEmpty()) {
    Serial.println("No saved WiFi network.");
    startPortal();
  } else {
    Serial.printf("Connecting to WiFi \"%s\"\n", g_ssid.c_str());
    goConnecting();
  }
}

inline void tick() {
  uint32_t now = millis();
  if (g_mode == Mode::Portal) g_dns.processNextRequest();

  if (g_join == Join::Trying) {
    if (!g_joinStarted) {
      g_joinStarted = true;
      g_joinAt = now;
      Serial.printf("Trying WiFi \"%s\"\n", g_joinSsid.c_str());
      beginSta(g_joinSsid, g_joinPass);
    } else if (connected() && WiFi.SSID() == g_joinSsid) {
      save(g_joinSsid, g_joinPass);
      g_join = Join::Ok;
      g_joinAt = now;
      if (g_mode == Mode::Portal) g_onlineAt = now;   // shown on screen; portal closes in tick
      else goOnline();
    } else if (now - g_joinAt > JOIN_TIMEOUT_MS) {
      g_join = Join::Failed;
      Serial.printf("Couldn't join \"%s\".\n", g_joinSsid.c_str());
      if (g_mode == Mode::Portal) WiFi.disconnect();
      else goConnecting();                          // back to the saved network
    }
    return;
  }

  switch (g_mode) {
    case Mode::Connecting:
      if (connected()) goOnline();
      else if (g_ssid.isEmpty() || now - g_since > CONNECT_TIMEOUT_MS) startPortal();
      else if (now - g_lastBegin > REBEGIN_MS) beginSta(g_ssid, g_pass);
      break;
    case Mode::Online:
      if (!connected()) {
        Serial.println("WiFi lost, reconnecting…");
        g_mode = Mode::Connecting;                  // auto-reconnect gets a head start
        g_since = g_lastBegin = now;
      }
      break;
    case Mode::Portal:
      if (g_join == Join::Ok) {
        if (now - g_joinAt > JOIN_LINGER_MS) { stopPortal(); goOnline(); }
      } else if (g_ssid.length() && WiFi.softAPgetStationNum() == 0 &&
                 now - g_since > PORTAL_RETRY_MS) {
        Serial.printf("Retrying saved WiFi \"%s\"\n", g_ssid.c_str());
        stopPortal();
        goConnecting();
      }
      break;
  }
}

}  // namespace net
