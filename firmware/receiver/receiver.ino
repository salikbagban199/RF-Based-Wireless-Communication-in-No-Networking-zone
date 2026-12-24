#include <SPI.h>
#include <LoRa.h>
#include <WiFi.h>
#include <WebServer.h>
#include <time.h>

// ===== LoRa Pins =====
#define NSS 4
#define RST 5
#define DIO0 2
#define LED 26
#define BUZZER 32
#define BLINK_LED 25

// ===== WiFi AP =====
const char* ssid = "SOS-Control-Room";
const char* password = "12345678";
WebServer server(80);

// ===== State =====
String LoRaData;
unsigned long lastBlinkTime = 0;
bool blinkState = false;
bool buzzerTriggered = false;
bool firstSOS = true;
String sosLog = "";
String currentStatus = "OFF";
int sosCount = 0;

// Timing / event IDs
unsigned long systemStartedEventTime = 0;
unsigned long sysStartedEventId = 0;
unsigned long sosActiveUntil = 0;
unsigned long sosEventId = 0;

// Buzzer non-blocking
unsigned long buzzerOffAt = 0;

// Location
String currentLocation = "N/A";

// ===== JSON escape helper =====
String jsonEscape(const String& s) {
  String out;
  out.reserve(s.length() + 16);
  for (size_t i = 0; i < s.length(); i++) {
    char c = s[i];
    switch (c) {
      case '"':  out += "\\\""; break;
      case '\\': out += "\\\\"; break;
      case '\n': out += "\\n";  break;
      case '\r': out += "\\r";  break;
      case '\t': out += "\\t";  break;
      default:
        if ((uint8_t)c < 0x20) {
          char buf[7];
          snprintf(buf, sizeof(buf), "\\u%04x", (uint8_t)c);
          out += buf;
        } else {
          out += c;
        }
    }
  }
  return out;
}

// ===== HTML Dashboard (PROGMEM) =====
const char DASHBOARD_HTML[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html>
<head>
  <meta charset="UTF-8">
  <meta name="viewport" content="width=device-width, initial-scale=1">
  <title>Control Room — SOS Monitor</title>
  <style>
    :root {
      --bg: #070b12;
      --panel: #0f1722;
      --panel-2: #131f2e;
      --border: #1e2d40;
      --text: #e6edf5;
      --muted: #6d8099;
      --accent: #00d4ff;
      --green: #00e68a;
      --red: #ff3860;
      --amber: #ffb020;
    }
    * { box-sizing: border-box; margin: 0; padding: 0; }
    body {
      font-family: 'Segoe UI', system-ui, Arial, sans-serif;
      background: radial-gradient(circle at 20% 0%, #0d1a28 0%, var(--bg) 60%);
      color: var(--text);
      min-height: 100vh;
      padding: 24px;
    }
    .topbar {
      display: flex;
      justify-content: space-between;
      align-items: center;
      padding: 18px 24px;
      background: linear-gradient(135deg, #0f1722, #131f2e);
      border: 1px solid var(--border);
      border-radius: 16px;
      margin-bottom: 22px;
      box-shadow: 0 8px 30px rgba(0,0,0,0.4);
    }
    .brand { display: flex; align-items: center; gap: 14px; }
    .brand .logo {
      width: 44px; height: 44px; border-radius: 12px;
      background: linear-gradient(135deg, #00d4ff, #0077ff);
      display: flex; align-items: center; justify-content: center;
      font-size: 22px;
      box-shadow: 0 0 20px rgba(0,212,255,0.4);
    }
    .brand h1 {
      font-size: 22px; letter-spacing: 2px; font-weight: 700;
      color: #ffffff;
    }
    .brand small { display: block; color: var(--muted); font-size: 11px; letter-spacing: 1.5px; }
    .clock {
      font-size: 20px;
      font-family: 'Courier New', monospace;
      color: var(--green);
      background: #0a1220;
      padding: 10px 20px;
      border-radius: 10px;
      border: 1px solid var(--border);
      letter-spacing: 2px;
    }
    .grid {
      display: grid;
      grid-template-columns: repeat(3, 1fr);
      gap: 20px;
      margin-bottom: 22px;
    }
    .card {
      background: linear-gradient(160deg, var(--panel), var(--panel-2));
      border: 1px solid var(--border);
      border-radius: 16px;
      padding: 22px;
      box-shadow: 0 6px 22px rgba(0,0,0,0.35);
      transition: transform 0.2s, box-shadow 0.2s;
    }
    .card:hover { transform: translateY(-2px); box-shadow: 0 10px 30px rgba(0,0,0,0.5); }
    .card .label {
      font-size: 12px; text-transform: uppercase; letter-spacing: 2px;
      color: var(--muted); margin-bottom: 14px; display: flex; align-items: center; gap: 8px;
    }
    .card .label .dot {
      width: 8px; height: 8px; border-radius: 50%; background: var(--muted);
    }
    .status-value {
      font-size: 34px; font-weight: 800; letter-spacing: 1px;
      transition: color 0.3s;
    }
    .st-off { color: var(--muted); }
    .st-on  { color: var(--green); text-shadow: 0 0 18px rgba(0,230,138,0.4); }
    .sos-badge {
      display: inline-flex; align-items: center; gap: 10px;
      padding: 10px 22px; border-radius: 30px;
      font-weight: 800; font-size: 18px; letter-spacing: 2px;
      transition: all 0.3s;
    }
    .badge-none { background: #1a2736; color: var(--muted); }
    .badge-active {
      background: var(--red); color: #fff;
      box-shadow: 0 0 30px rgba(255,56,96,0.6);
      animation: pulse 0.9s infinite;
    }
    @keyframes pulse { 50% { opacity: 0.55; } }
    .count-value { font-size: 34px; font-weight: 800; color: var(--accent); }
    .count-sub { font-size: 12px; color: var(--muted); margin-top: 6px; letter-spacing: 1px; }
    .log-card { margin-bottom: 22px; }
    .log-box {
      background: #070d16;
      border: 1px solid var(--border);
      border-radius: 12px;
      padding: 16px;
      max-height: 340px;
      overflow-y: auto;
      font-family: 'Courier New', monospace;
      font-size: 14px;
      line-height: 1.8;
    }
    .log-entry { border-bottom: 1px dashed #16202c; padding: 7px 0; }
    .log-entry:last-child { border-bottom: none; }
    .log-time { color: var(--muted); margin-right: 12px; }
    .log-found { color: var(--green); }
    .log-sos { color: var(--red); font-weight: bold; }
    .log-info { color: var(--accent); }
    .footer { text-align: center; color: #2f3e50; font-size: 12px; margin-top: 12px; letter-spacing: 1px; }

    .location-card { margin-bottom: 22px; }
    .location-value {
      font-size: 26px;
      font-weight: 800;
      font-family: 'Courier New', monospace;
      letter-spacing: 1px;
      color: var(--muted);
      transition: color 0.3s, text-shadow 0.3s;
    }
    .location-value.active {
      color: var(--amber);
      text-shadow: 0 0 18px rgba(255,176,32,0.5);
    }
    .location-sub { font-size: 12px; color: var(--muted); margin-top: 6px; letter-spacing: 1px; }

    #toast {
      position: fixed; top: 26px; right: 26px;
      background: linear-gradient(135deg, #0f1722, #131f2e);
      border: 1px solid var(--accent);
      border-left: 6px solid var(--accent);
      color: var(--text);
      padding: 16px 22px;
      border-radius: 12px;
      font-size: 15px; font-weight: 600;
      box-shadow: 0 10px 40px rgba(0,212,255,0.35);
      opacity: 0; transform: translateY(-20px);
      transition: all 0.4s ease;
      z-index: 100;
      max-width: 340px;
    }
    #toast.show { opacity: 1; transform: translateY(0); }
    #toast.sos {
      border-color: var(--red); border-left-color: var(--red);
      box-shadow: 0 10px 40px rgba(255,56,96,0.5);
      animation: shake 0.4s;
    }
    @keyframes shake {
      0%,100% { transform: translateX(0); }
      25% { transform: translateX(-6px); }
      75% { transform: translateX(6px); }
    }
    @media (max-width: 800px) {
      .grid { grid-template-columns: 1fr; }
      .topbar { flex-direction: column; gap: 14px; align-items: flex-start; }
    }
  </style>
</head>
<body>

  <div class="topbar">
    <div class="brand">
      <div class="logo">⚡</div>
      <div>
        <h1>CONTROL ROOM</h1>
        <small>LoRa SOS MONITOR · 433 MHz</small>
      </div>
    </div>
    <div class="clock" id="clock">--:--:--</div>
  </div>

  <div class="grid">
    <div class="card">
      <div class="label"><span class="dot"></span> SYSTEM STATUS</div>
      <div class="status-value st-off" id="status">OFF</div>
    </div>

    <div class="card">
      <div class="label"><span class="dot"></span> SOS ALERT</div>
      <div id="sos-badge" class="sos-badge badge-none">NO ALERT</div>
    </div>

    <div class="card">
      <div class="label"><span class="dot"></span> ALARM COUNT</div>
      <div class="count-value" id="count">0</div>
      <div class="count-sub">TOTAL ALARMS RECEIVED</div>
    </div>
  </div>

  <div class="card location-card">
    <div class="label"><span class="dot"></span> LOCATION</div>
    <div class="location-value" id="location">N/A</div>
    <div class="location-sub">SOS TRANSMITTER POSITION</div>
  </div>

  <div class="card log-card">
    <div class="label"><span class="dot"></span> EVENT LOG</div>
    <div class="log-box" id="log">Waiting for events...</div>
  </div>

  <div class="footer">LoRa SOS Receiver &mdash; 433 MHz Monitoring System</div>

  <div id="toast"></div>

  <script>
    function updateClock() {
      const now = new Date();
      document.getElementById('clock').textContent =
        now.toLocaleTimeString('en-GB', { hour12: false });
    }
    setInterval(updateClock, 1000);
    updateClock();

    let toastTimer = null;
    function showToast(msg, isSOS, duration) {
      const t = document.getElementById('toast');
      t.textContent = msg;
      t.className = isSOS ? 'sos show' : 'show';
      clearTimeout(toastTimer);
      toastTimer = setTimeout(() => { t.className = ''; }, duration);
    }

    let lastSOSCount = 0;
    let lastSysStarted = 0;

    function fetchData() {
      fetch('/api/status', { cache: 'no-store' })
        .then(r => r.json())
        .then(d => {
          const statusEl = document.getElementById('status');
          statusEl.textContent = d.status;
          statusEl.className = 'status-value ' + (d.status === 'ON' ? 'st-on' : 'st-off');

          const badge = document.getElementById('sos-badge');
          if (d.sosActive) {
            badge.textContent = '⚠ SOS ACTIVE';
            badge.className = 'sos-badge badge-active';
          } else {
            badge.textContent = 'NO ALERT';
            badge.className = 'sos-badge badge-none';
          }

          document.getElementById('count').textContent = d.count;

          const locEl = document.getElementById('location');
          locEl.textContent = d.location || 'N/A';
          locEl.className = 'location-value' + (d.location && d.location !== 'N/A' ? ' active' : '');

          const logEl = document.getElementById('log');
          if (d.log && d.log.length > 0) {
            logEl.innerHTML = d.log;
          }

          if (d.sysStartedId > lastSysStarted) {
            lastSysStarted = d.sysStartedId;
            showToast('✅ SYSTEM STARTED', false, 2000);
          }

          if (d.sosId > lastSOSCount) {
            lastSOSCount = d.sosId;
            showToast('🚨 SOS ALERT RECEIVED', true, 10000);
          }
        })
        .catch(err => console.error('fetch error:', err));
    }
    setInterval(fetchData, 1000);
    fetchData();
  </script>
</body>
</html>
)rawliteral";

// ===== Helper: add log entry =====
void addLog(String cls, String msg) {
  time_t now = time(nullptr);
  struct tm* t = localtime(&now);
  char timeStr[16];
  if (now > 100000) {
    strftime(timeStr, sizeof(timeStr), "%H:%M:%S", t);
  } else {
    unsigned long s = millis() / 1000;
    snprintf(timeStr, sizeof(timeStr), "%02lu:%02lu:%02lu",
             s / 3600, (s / 60) % 60, s % 60);
  }

  String entry = "<div class='log-entry'><span class='log-time'>[" + String(timeStr) + "]</span>";
  entry += "<span class='" + cls + "'>" + msg + "</span></div>";

  sosLog = entry + sosLog;

  // Trim to last ~30 entries
  int keep = 30;
  int pos = -1, found = 0;
  int searchFrom = 0;
  while (true) {
    int p = sosLog.indexOf("<div class='log-entry'", searchFrom);
    if (p == -1) break;
    found++;
    if (found == keep + 1) { pos = p; break; }
    searchFrom = p + 1;
  }
  if (pos > 0) sosLog = sosLog.substring(0, pos);
}

// ===== Web handlers =====
void handleRoot() {
  server.sendHeader("Cache-Control", "no-store");
  server.send_P(200, "text/html", DASHBOARD_HTML);
}

void handleApiStatus() {
  bool sosActive = (sosActiveUntil > 0) && (millis() < sosActiveUntil);

  String json;
  json.reserve(256 + sosLog.length());
  json += "{";
  json += "\"status\":\"" + jsonEscape(currentStatus) + "\",";
  json += "\"sosActive\":" + String(sosActive ? "true" : "false") + ",";
  json += "\"count\":" + String(sosCount) + ",";
  json += "\"sysStartedId\":" + String(sysStartedEventId) + ",";
  json += "\"sosId\":" + String(sosEventId) + ",";
  json += "\"location\":\"" + jsonEscape(currentLocation) + "\",";
  json += "\"log\":\"" + jsonEscape(sosLog) + "\"";
  json += "}";

  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json", json);
}

// ===== Setup =====
void setup() {
  Serial.begin(115200);
  delay(1000);

  pinMode(LED, OUTPUT);       digitalWrite(LED, LOW);
  pinMode(BUZZER, OUTPUT);    digitalWrite(BUZZER, LOW);
  pinMode(BLINK_LED, OUTPUT); digitalWrite(BLINK_LED, LOW);

  // ----- WiFi Hotspot -----
  WiFi.mode(WIFI_AP);
  WiFi.softAP(ssid, password);
  IPAddress IP = WiFi.softAPIP();

  Serial.println();
  Serial.println("=================================");
  Serial.println("WiFi Hotspot Started");
  Serial.print("SSID: ");      Serial.println(ssid);
  Serial.print("Password: ");  Serial.println(password);
  Serial.print("Dashboard: http://");
  Serial.println(IP);
  Serial.println("=================================");

  // ----- Web Server -----
  server.on("/", handleRoot);
  server.on("/api/status", handleApiStatus);
  server.begin();

  // ----- LoRa -----
  Serial.println("LoRa Receiver");
  LoRa.setPins(NSS, RST, DIO0);
  while (!LoRa.begin(433E6)) {
    Serial.println(".");
    delay(500);
  }
  LoRa.setSyncWord(0xF1);
  delay(100);

  Serial.println("LoRa connected. Waiting for packets...");

  configTime(0, 0, "pool.ntp.org");
}

// ===== Loop =====
void loop() {
  server.handleClient();

  // Non-blocking blink
  if (buzzerTriggered) {
    if (millis() - lastBlinkTime >= 500) {
      lastBlinkTime = millis();
      blinkState = !blinkState;
      digitalWrite(BLINK_LED, blinkState ? HIGH : LOW);
    }
  }

  // Non-blocking buzzer/LED auto-off
  if (buzzerOffAt && millis() >= buzzerOffAt) {
    digitalWrite(BUZZER, LOW);
    digitalWrite(LED, LOW);
    buzzerOffAt = 0;
    Serial.println("BUZZER/LED -> OFF (auto)");
  }

  int packetSize = LoRa.parsePacket();

  if (packetSize) {
    LoRaData = "";
    while (LoRa.available()) {
      LoRaData += (char)LoRa.read();
    }

    int rssi = LoRa.packetRssi();
    float snr = LoRa.packetSnr();

    Serial.print("Received: ");
    Serial.print(LoRaData);
    Serial.print("  | RSSI: ");
    Serial.print(rssi);
    Serial.print(" dBm | SNR: ");
    Serial.println(snr);

    if (LoRaData == "on") {
      sosCount++;
      digitalWrite(LED, HIGH);
      Serial.println("LED -> ON");

      digitalWrite(BUZZER, HIGH);
      buzzerOffAt = millis() + 1500;

      currentLocation = "16°39'14\"N 74°15'44\"E";

      if (firstSOS) {
        firstSOS = false;
        currentStatus = "ON";
        systemStartedEventTime = millis();
        sysStartedEventId++;
        addLog("log-found", "System Started — First Signal Received (RSSI: " + String(rssi) + " dBm)");
        Serial.println("LOG: System Started");
      } else {
        currentStatus = "ON";
        sosActiveUntil = millis() + 10000;
        sosEventId++;
        addLog("log-sos", "SOS Alert Received (RSSI: " + String(rssi) + " dBm)");
        Serial.println("LOG: SOS Alert");
      }

      buzzerTriggered = true;

    } else if (LoRaData == "off") {
      digitalWrite(LED, LOW);
      addLog("log-info", "Standby Command Received");
      Serial.println("LED -> OFF");

    } else {
      Serial.println("(unknown payload)");
    }
  }

  delay(5);
}
