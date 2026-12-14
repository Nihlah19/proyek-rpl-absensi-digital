#include <Arduino.h>
#include <DNSServer.h>
#include <EEPROM.h>
#include <ESP8266HTTPClient.h>
#include <ESP8266WebServer.h>
#include <ESP8266WiFi.h>
#include <LiquidCrystal_I2C.h>
#include <MFRC522.h>
#include <SPI.h>
#include <WiFiClient.h>
#include <WiFiClientSecure.h>
#include <Wire.h>
extern "C" {
#include "user_interface.h"
}

// ================= PIN HARDWARE (TIDAK DIUBAH) =================
#define RST_PIN D3
#define SS_PIN D4
#define BUZZER_PIN D0
#define I2C_SDA_PIN D2
#define I2C_SCL_PIN D1

// ================= KONFIGURASI DEFAULT =================
const char *DEFAULT_SSID = "Absensi";
const char *DEFAULT_PASS = "123456789";
const char *DEFAULT_HOST = "https://www.absensmknu.web.id";
const char *API_KEY = "password";
const char *DEVICE_CODE = "ESP32_RFID_001";

const char *AP_SSID = "ESP-ABSENSI-RFID";
const char *AP_PASS = "12345678";

// ================= HARDWARE OBJECTS =================
LiquidCrystal_I2C lcd27(0x27, 16, 2);
LiquidCrystal_I2C lcd3F(0x3F, 16, 2);
LiquidCrystal_I2C *activeLcd = &lcd27;
#define lcd (*activeLcd)

MFRC522 mfrc522(SS_PIN, RST_PIN);
DNSServer dnsServer;
ESP8266WebServer server(80);

// ================= EEPROM CONFIG =================
struct DeviceConfig {
  char magic[5];      // "ABS2"
  char wifi_ssid[33]; // Maks 32 char + '\0'
  char wifi_pass[65]; // Maks 64 char + '\0'
  char api_host[65];  // URL/IP host backend
};

DeviceConfig config;

// ================= STATE APLIKASI =================
bool isApMode = false;
bool webServerStarted = false;
bool cloudOnline = false;
String currentAppMode = "absen"; // "absen" atau "regis"
String lastFailReason = "";
String wifiDropdownHtml = "";

unsigned long lastHeartbeatMs = 0;
unsigned long lastReconnectMs = 0;

const unsigned long HEARTBEAT_INTERVAL_MS = 8000;
const unsigned long RECONNECT_INTERVAL_MS = 20000;

// ================= FORWARD DECLARATIONS =================
void initDisplay();
void initBuzzer();
void initRFID();
void loadConfig();
void saveConfig();
void clearSdkWifiFlash();

bool connectWiFi(unsigned long timeoutMs = 25000);
void startApPortal();
void startLocalWebServer();
void scanNearbyWifi();

void sendHeartbeat();
void processAttendance(String uidString);
void processRegistration(String uidString);
void handleSerialCommands();

void showStandby();
void displayMessage(String line1, String line2);
void displayError(String line1, String line2);
String fitLcd16(String str);
String formatNamaLcd(String rawName);
void playSukses();

// ================= UTILITAS STRING & URL =================
String fitLcd16(String str) {
  str.trim();
  if (str.length() > 16)
    return str.substring(0, 16);
  return str;
}

String formatIpLine(const String &ipStr) {
  if (ipStr.length() <= 12)
    return "IP: " + ipStr;
  if (ipStr.length() <= 13)
    return "IP:" + ipStr;
  return fitLcd16(ipStr);
}

String htmlEscape(String s) {
  s.replace("&", "&amp;");
  s.replace("'", "&#39;");
  s.replace("\"", "&quot;");
  s.replace("<", "&lt;");
  s.replace(">", "&gt;");
  return s;
}

String extractJsonValue(String json, String key) {
  int startIdx = json.indexOf(key);
  if (startIdx < 0)
    return "";
  int valStart = startIdx + key.length();
  int endQuote = json.indexOf("\"", valStart);
  if (endQuote <= valStart)
    return "";
  String val = json.substring(valStart, endQuote);
  val.replace("\\/", "/");
  return val;
}

bool isIpOrLocalHost(String url) {
  url.trim();
  url.toLowerCase();
  if (url.startsWith("https://"))
    url = url.substring(8);
  else if (url.startsWith("http://"))
    url = url.substring(7);
  int slashIdx = url.indexOf('/');
  if (slashIdx >= 0)
    url = url.substring(0, slashIdx);
  int colonIdx = url.indexOf(':');
  if (colonIdx >= 0)
    url = url.substring(0, colonIdx);

  if (url == "localhost" || url.endsWith(".local"))
    return true;
  if (url.length() == 0)
    return false;
  for (unsigned int i = 0; i < url.length(); i++) {
    char c = url.charAt(i);
    if ((c < '0' || c > '9') && c != '.')
      return false;
  }
  return true;
}

String sanitizeHost(String h) {
  h.trim();
  h.replace("\\/", "/");
  while (h.endsWith("/"))
    h = h.substring(0, h.length() - 1);
  if (h.length() == 0)
    return String(DEFAULT_HOST);

  if (!h.startsWith("http://") && !h.startsWith("https://")) {
    h = (isIpOrLocalHost(h) ? "http://" : "https://") + h;
  } else if (h.startsWith("http://") && !isIpOrLocalHost(h)) {
    h = "https://" + h.substring(7);
  }
  if (h.equalsIgnoreCase("https://absensmknu.web.id")) {
    h = "https://www.absensmknu.web.id";
  }
  return h;
}

String buildApiUrl(const char *apiPath) {
  String host = sanitizeHost(String(config.api_host));
  if (isIpOrLocalHost(host) && host.indexOf("/AbsensiRFID") < 0) {
    return host + "/AbsensiRFID/web/public" + String(apiPath);
  }
  return host + String(apiPath);
}

// ================= LCD & BUZZER =================
void displayMessage(String line1, String line2) {
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print(fitLcd16(line1));
  lcd.setCursor(0, 1);
  lcd.print(fitLcd16(line2));
}

void displayError(String line1, String line2) { displayMessage(line1, line2); }

void showStandby() {
  if (isApMode) {
    displayMessage("AP: ESP-ABSENSI", "PW: 12345678");
    return;
  }
  if (currentAppMode == "regis") {
    displayMessage("MODE REGISTRASI", "Scan Kartu Baru");
    return;
  }
  String ipStr = WiFi.localIP().toString();
  displayMessage("Sistem Absensi", formatIpLine(ipStr));
}

String formatNamaLcd(String rawName) {
  rawName.trim();
  if (rawName.length() == 0)
    return "Siswa";
  if (rawName.length() <= 16)
    return rawName;

  int firstSpace = rawName.indexOf(' ');
  if (firstSpace > 0) {
    String firstWord = rawName.substring(0, firstSpace);
    String rest = rawName.substring(firstSpace + 1);
    rest.trim();

    String cand = firstWord.substring(0, 1) + ". " + rest;
    if (cand.length() <= 16)
      return cand;

    int secondSpace = rest.indexOf(' ');
    if (secondSpace > 0) {
      String mid = rest.substring(0, secondSpace);
      String last = rest.substring(secondSpace + 1);
      last.trim();
      String cand2 = firstWord.substring(0, 1) + ". " + mid + " " +
                     last.substring(0, 1) + ".";
      if (cand2.length() <= 16)
        return cand2;
      String cand3 = firstWord.substring(0, 1) + ". " + mid;
      if (cand3.length() <= 16)
        return cand3;
    }
    return cand.substring(0, 16);
  }
  return rawName.substring(0, 16);
}

void initDisplay() {
  Wire.begin(I2C_SDA_PIN, I2C_SCL_PIN);
  Wire.setClock(100000);
  delay(100);

  byte addr = 0;
  Wire.beginTransmission(0x27);
  if (Wire.endTransmission() == 0) {
    addr = 0x27;
    activeLcd = &lcd27;
  } else {
    Wire.beginTransmission(0x3F);
    if (Wire.endTransmission() == 0) {
      addr = 0x3F;
      activeLcd = &lcd3F;
    }
  }

  if (addr != 0) {
    Serial.printf("[LCD] I2C terdeteksi di 0x%02X\n", addr);
  } else {
    Serial.println("[LCD] Tidak terdeteksi di 0x27/0x3F, fallback ke 0x27");
    activeLcd = &lcd27;
  }

  activeLcd->init();
  activeLcd->backlight();
  displayMessage("Absensi RFID", "Memulai...");
  delay(500);
}

void initBuzzer() {
  pinMode(BUZZER_PIN, OUTPUT);
  digitalWrite(BUZZER_PIN, LOW);
}

void playSukses() {
  digitalWrite(BUZZER_PIN, HIGH);
  delay(200);
  digitalWrite(BUZZER_PIN, LOW);
}

// ================= RFID =================
void initRFID() {
  SPI.begin();
  mfrc522.PCD_Init();
}

String readCardUID() {
  if (!mfrc522.PICC_IsNewCardPresent() || !mfrc522.PICC_ReadCardSerial()) {
    return "";
  }
  displayMessage("Kartu Terdeteksi", "Membaca UID...");
  delay(250);

  String uidString = "";
  for (byte i = 0; i < mfrc522.uid.size; i++) {
    if (mfrc522.uid.uidByte[i] < 0x10)
      uidString += "0";
    uidString += String(mfrc522.uid.uidByte[i], HEX);
  }
  uidString.toUpperCase();

  mfrc522.PICC_HaltA();
  mfrc522.PCD_StopCrypto1();
  return uidString;
}

// ================= EEPROM =================
void saveConfig() {
  EEPROM.begin(512);
  EEPROM.put(0, config);
  EEPROM.commit();
}

void loadConfig() {
  EEPROM.begin(512);
  EEPROM.get(0, config);

  if (String(config.magic) != "ABS2") {
    Serial.println("[EEPROM] Menulis konfigurasi default...");
    strncpy(config.magic, "ABS2", sizeof(config.magic));
    strncpy(config.wifi_ssid, DEFAULT_SSID, sizeof(config.wifi_ssid));
    strncpy(config.wifi_pass, DEFAULT_PASS, sizeof(config.wifi_pass));
    strncpy(config.api_host, DEFAULT_HOST, sizeof(config.api_host));
    config.magic[sizeof(config.magic) - 1] = '\0';
    config.wifi_ssid[sizeof(config.wifi_ssid) - 1] = '\0';
    config.wifi_pass[sizeof(config.wifi_pass) - 1] = '\0';
    config.api_host[sizeof(config.api_host) - 1] = '\0';
    saveConfig();
  } else {
    config.wifi_ssid[sizeof(config.wifi_ssid) - 1] = '\0';
    config.wifi_pass[sizeof(config.wifi_pass) - 1] = '\0';
    config.api_host[sizeof(config.api_host) - 1] = '\0';
    String cleanHost = sanitizeHost(String(config.api_host));
    if (cleanHost != String(config.api_host)) {
      strncpy(config.api_host, cleanHost.c_str(), sizeof(config.api_host));
      config.api_host[sizeof(config.api_host) - 1] = '\0';
      saveConfig();
    }
  }

  Serial.println("[CONFIG] SSID : " + String(config.wifi_ssid));
  Serial.println("[CONFIG] HOST : " + String(config.api_host));
}

void clearSdkWifiFlash() {
  WiFi.persistent(true);
  WiFi.disconnect(false);
  WiFi.mode(WIFI_STA);
  WiFi.setAutoConnect(false);
  delay(100);
  WiFi.persistent(false);
}

// ================= HTTP CLIENT (HTTP & HTTPS BEARSSL) =================
int executePostWithClient(WiFiClient &client, const String &url,
                          const String &payload, int timeoutMs,
                          String &responseOut, String &redirectOut) {
  redirectOut = "";
  const char *headerKeys[] = {"Location"};
  HTTPClient http;
  http.setTimeout(timeoutMs);
  http.setReuse(false);
  http.collectHeaders(headerKeys, 1);

  if (!http.begin(client, url)) {
    return -1;
  }
  http.addHeader("Content-Type", "application/json");
  http.addHeader("X-Api-Key", API_KEY);

  int code = http.POST(payload);
  if (code == 301 || code == 302 || code == 307 || code == 308) {
    redirectOut = http.header("Location");
  } else if (code > 0) {
    responseOut = http.getString();
  } else {
    Serial.println("[HTTP ERR] " + String(code) + " (" +
                   http.errorToString(code) + ") -> " + url);
  }
  http.end();
  return code;
}

int sendHttpPostJson(String targetUrl, const String &payload, int timeoutMs,
                     String &responseOut) {
  responseOut = "";
  for (int hop = 0; hop < 3; hop++) {
    int code = -1;
    String redirectLoc = "";

    if (targetUrl.startsWith("https://")) {
      WiFiClientSecure client;
      client.setClientRSACert(
          nullptr, nullptr); // Workaround bug Core ESP8266 2.7.2/2.7.3
      client.setInsecure();
      client.setTimeout(timeoutMs);
      code = executePostWithClient(client, targetUrl, payload, timeoutMs,
                                   responseOut, redirectLoc);
    } else {
      WiFiClient client;
      client.setTimeout(timeoutMs);
      code = executePostWithClient(client, targetUrl, payload, timeoutMs,
                                   responseOut, redirectLoc);
    }

    if ((code == 301 || code == 302 || code == 307 || code == 308) &&
        redirectLoc.length() > 0) {
      redirectLoc.trim();
      if (redirectLoc.startsWith("/")) {
        int schemeEnd = targetUrl.indexOf("://");
        int pathStart =
            (schemeEnd >= 0) ? targetUrl.indexOf('/', schemeEnd + 3) : -1;
        String baseOrigin =
            (pathStart > 0) ? targetUrl.substring(0, pathStart) : targetUrl;
        redirectLoc = baseOrigin + redirectLoc;
      }
      targetUrl = redirectLoc;
      continue;
    }
    return code;
  }
  return -1;
}

// ================= WEB PORTAL (SEDERHANA & STABIL) =================
void enableChannels1To13() {
  wifi_country_t country = {{'I', 'D', '\0'}, 1, 13, WIFI_COUNTRY_POLICY_MANUAL};
  wifi_set_country(&country);
}

void scanNearbyWifi() {
  WiFiMode_t prevMode = WiFi.getMode();
  if (prevMode == WIFI_AP) {
    WiFi.mode(WIFI_AP_STA);
    delay(100);
  } else if (prevMode == WIFI_OFF) {
    WiFi.mode(WIFI_STA);
    delay(100);
  }
  enableChannels1To13();

  Serial.println("[SCAN] Memindai WiFi 2.4GHz (Ch 1-13) sekitar...");
  int n = WiFi.scanNetworks();
  wifiDropdownHtml = "";
  if (n > 0) {
    for (int i = 0; i < n; ++i) {
      String ssidName = WiFi.SSID(i);
      if (ssidName.length() == 0)
        continue;

      bool dup = false;
      for (int j = 0; j < i; ++j) {
        if (WiFi.SSID(j) == ssidName) {
          dup = true;
          break;
        }
      }
      if (dup)
        continue;

      int rssi = WiFi.RSSI(i);
      int ch = WiFi.channel(i);
      Serial.println("  - " + ssidName + " (Ch " + String(ch) + ", " + String(rssi) + " dBm)");
      String esc = htmlEscape(ssidName);
      String sel = (ssidName == String(config.wifi_ssid)) ? " selected" : "";
      wifiDropdownHtml += "<option value='" + esc + "'" + sel + ">" + esc +
                          " (Ch " + String(ch) + ", " + String(rssi) + " dBm)</option>";
    }
  } else {
    Serial.println("[SCAN] Tidak ada WiFi 2.4GHz terdeteksi.");
  }
  WiFi.scanDelete();
}

void sendCorsHeaders() {
  server.sendHeader("Access-Control-Allow-Origin", "*");
  server.sendHeader("Access-Control-Allow-Methods", "GET, POST, OPTIONS");
  server.sendHeader("Access-Control-Allow-Headers", "Content-Type");
}

void handleRoot() {
  if (server.hasArg("scan")) {
    scanNearbyWifi();
    if (isApMode) {
      WiFi.mode(WIFI_AP);
      delay(80);
    }
  }

  String curSsid = htmlEscape(String(config.wifi_ssid));
  String curHost = htmlEscape(String(config.api_host));
  String passStatus = (strlen(config.wifi_pass) > 0)
                          ? String(F("Tersimpan"))
                          : String(F("Kosong (Open WiFi)"));
  String ipText = isApMode ? String(F("192.168.4.1 (Mode AP)"))
                           : (WiFi.localIP().toString() + F(" (Client)"));
  String failHtml = "";
  if (lastFailReason.length() > 0) {
    failHtml += F("<div class=\"err\"><strong>Info Koneksi Terakhir:</strong> ");
    failHtml += htmlEscape(lastFailReason);
    failHtml += F("</div>");
  }

  String html;
  html.reserve(2900);
  html += F("<!DOCTYPE html><html lang=\"id\"><head><meta charset=\"UTF-8\">"
            "<meta name=\"viewport\" "
            "content=\"width=device-width,initial-scale=1\">"
            "<title>Pengaturan Absensi RFID</title><style>"
            "*{box-sizing:border-box}body{font-family:sans-serif;background:#"
            "f1f5f9;color:#0f172a;margin:0;padding:18px}"
            ".card{max-width:420px;margin:0 "
            "auto;background:#fff;border-radius:14px;padding:20px;box-shadow:0 "
            "8px 20px rgba(0,0,0,.07)}"
            "h2{margin:0 0 4px;font-size:19px;color:#0f7a4a;text-align:center}"
            ".sub{text-align:center;font-size:12px;color:#64748b;margin-bottom:"
            "14px}"
            ".info{background:#f8fafc;border:1px solid "
            "#e2e8f0;border-radius:8px;padding:10px;font-size:12px;margin-"
            "bottom:12px;line-height:1.5}"
            ".err{background:#fef2f2;border:1px solid "
            "#fecaca;color:#991b1b;border-radius:8px;padding:10px;font-size:"
            "12px;margin-bottom:12px}"
            "label{display:block;font-size:12px;font-weight:700;color:#475569;"
            "margin:10px 0 4px}"
            "input,select{width:100%;padding:10px;border:1.5px solid "
            "#cbd5e1;border-radius:8px;font-size:14px}"
            ".hint{font-size:11px;color:#64748b;margin-top:4px}"
            ".btn{width:100%;padding:12px;background:#0f7a4a;color:#fff;font-"
            "size:14px;font-weight:700;border:none;border-radius:8px;cursor:"
            "pointer;margin-top:14px}"
            ".btn2{width:100%;padding:10px;background:#e2e8f0;color:#1e293b;"
            "font-size:13px;font-weight:700;border:none;border-radius:8px;"
            "cursor:pointer;margin-top:8px}"
            "</style></head><body><div class=\"card\">"
            "<h2>PENGATURAN ALAT RFID</h2><div class=\"sub\">Absensi &amp; "
            "Registrasi Kartu</div>"
            "<div class=\"info\"><strong>Status:</strong> ");
  html += ipText;
  html += F("<br><strong>WiFi Tersimpan:</strong> ");
  html += curSsid;
  html += F(" (Sandi: ");
  html += passStatus;
  html += F(")<br><strong>Server:</strong> ");
  html += curHost;
  html += F("</div>");
  html += failHtml;
  html += F("<form action=\"/save\" method=\"POST\">"
            "<div "
            "style=\"display:flex;justify-content:space-between;align-items:"
            "center\">"
            "<label style=\"margin-bottom:0\">Pilih WiFi 2.4GHz Sekitar</label>"
            "<a href=\"/?scan=1\" "
            "style=\"font-size:11px;font-weight:700;color:#0f7a4a;text-"
            "decoration:none\">Scan Ulang</a></div>"
            "<select id=\"ws\" "
            "onchange=\"if(this.value)document.getElementById('ssid').value="
            "this.value\">"
            "<option value=\"\">-- Pilih Jaringan WiFi --</option>");
  html += wifiDropdownHtml;
  html += F("</select>"
            "<label>Nama WiFi (SSID)</label>"
            "<input type=\"text\" id=\"ssid\" name=\"ssid\" value=\"");
  html += curSsid;
  html += F("\" required>"
            "<label>Password WiFi</label>"
            "<input type=\"password\" name=\"pass\" placeholder=\"Isi sandi "
            "WiFi (kosong = tanpa sandi)\">"
            "<label "
            "style=\"display:flex;align-items:center;gap:6px;font-weight:400;"
            "margin-top:6px\">"
            "<input type=\"checkbox\" name=\"open_wifi\" value=\"1\" "
            "style=\"width:auto\"> Open WiFi (tanpa password)</label>"
            "<div class=\"hint\">ESP8266 hanya bisa konek ke WiFi/Hotspot "
            "frekuensi 2.4 GHz.</div>"
            "<label>Host Server</label>"
            "<input type=\"text\" name=\"host\" value=\"");
  html += curHost;
  html += F("\" required>"
            "<button type=\"submit\" class=\"btn\">Simpan &amp; "
            "Hubungkan</button></form>"
            "<form action=\"/retry\" method=\"POST\">"
            "<button type=\"submit\" class=\"btn2\">Coba Konek Ulang Tanpa "
            "Ubah</button></form>"
            "</div></body></html>");

  server.send(200, "text/html", html);
}

void saveAndRestartConfig(const String &newSsid, const String &newPass,
                          const String &newHost, bool clearPass) {
  strncpy(config.magic, "ABS2", sizeof(config.magic));
  config.magic[sizeof(config.magic) - 1] = '\0';

  strncpy(config.wifi_ssid, newSsid.c_str(), sizeof(config.wifi_ssid));
  config.wifi_ssid[sizeof(config.wifi_ssid) - 1] = '\0';

  if (clearPass) {
    config.wifi_pass[0] = '\0';
  } else if (newPass.length() > 0) {
    strncpy(config.wifi_pass, newPass.c_str(), sizeof(config.wifi_pass));
    config.wifi_pass[sizeof(config.wifi_pass) - 1] = '\0';
  }

  strncpy(config.api_host, newHost.c_str(), sizeof(config.api_host));
  config.api_host[sizeof(config.api_host) - 1] = '\0';

  saveConfig();

  displayMessage("Simpan Berhasil!", "Menghubungkan...");
  Serial.println("[CONFIG SAVED] SSID=" + newSsid + " | Host=" + newHost);

  delay(800);
  if (isApMode) {
    dnsServer.stop();
    WiFi.softAPdisconnect(true);
  }
  clearSdkWifiFlash();
  delay(200);
  ESP.restart();
}

void handleSave() {
  String newSsid = "";
  String newPass = "";
  String newHost = "";

  String plainTrim = server.hasArg("plain") ? server.arg("plain") : "";
  plainTrim.trim();
  bool isJsonBody = plainTrim.startsWith("{");

  if (isJsonBody) {
    newSsid = extractJsonValue(plainTrim, "\"ssid\":\"");
    if (newSsid.length() == 0)
      newSsid = extractJsonValue(plainTrim, "\"wifi_ssid\":\"");
    newPass = extractJsonValue(plainTrim, "\"pass\":\"");
    if (newPass.length() == 0)
      newPass = extractJsonValue(plainTrim, "\"wifi_pass\":\"");
    newHost = extractJsonValue(plainTrim, "\"host\":\"");
    if (newHost.length() == 0)
      newHost = extractJsonValue(plainTrim, "\"api_host\":\"");
  }

  if (server.hasArg("ssid"))
    newSsid = server.arg("ssid");
  if (server.hasArg("pass"))
    newPass = server.arg("pass");
  if (server.hasArg("host"))
    newHost = server.arg("host");

  newSsid.trim();
  newHost.trim();

  String prevSsid = String(config.wifi_ssid);
  if (newSsid.length() == 0)
    newSsid = prevSsid;
  newHost =
      (newHost.length() == 0) ? String(config.api_host) : sanitizeHost(newHost);

  if (newSsid.length() == 0) {
    server.send(400, "text/plain", "Nama WiFi (SSID) tidak valid.");
    return;
  }

  bool ssidChanged = !newSsid.equals(prevSsid);
  bool openWifi = server.hasArg("open_wifi") && server.arg("open_wifi") == "1";
  bool clearPass = openWifi || (ssidChanged && newPass.length() == 0);
  bool wantJson =
      isJsonBody || (server.hasHeader("Accept") &&
                     server.header("Accept").indexOf("application/json") >= 0);

  if (wantJson) {
    server.send(200, "application/json",
                "{\"success\":true,\"message\":\"Config disimpan, "
                "restarting...\",\"ssid\":\"" +
                    newSsid + "\"}");
  } else {
    String page;
    page.reserve(600);
    page += F("<!DOCTYPE html><html><head><meta charset=\"UTF-8\">"
              "<meta name=\"viewport\" "
              "content=\"width=device-width,initial-scale=1\">"
              "<title>Disimpan</"
              "title><style>body{font-family:sans-serif;background:#f1f5f9;text-"
              "align:center;padding:40px 20px}"
              ".box{max-width:360px;margin:auto;background:#fff;padding:24px;"
              "border-radius:12px}</style></head><body><div class=\"box\">"
              "<h3 style=\"color:#0f7a4a;margin-top:0\">Tersimpan!</h3><p>Alat "
              "sedang restart dan mencoba terhubung ke:<br><b>");
    page += htmlEscape(newSsid);
    page += F("</b></p><p style=\"font-size:12px;color:#64748b\">Lihat IP atau "
              "status koneksi pada layar LCD alat.</p></div></body></html>");
    server.send(200, "text/html", page);
  }

  saveAndRestartConfig(newSsid, newPass, newHost, clearPass);
}

void handleRetry() {
  server.send(
      200, "text/html",
      F("<!DOCTYPE html><html><body "
        "style=\"font-family:sans-serif;text-align:center;padding:40px\">"
        "<h3>Menghubungkan Ulang...</h3><p>Cek layar LCD alat "
        "Anda.</p></body></html>"));
  delay(600);
  if (isApMode) {
    dnsServer.stop();
    WiFi.softAPdisconnect(true);
  }
  ESP.restart();
}

void handlePing() {
  sendCorsHeaders();
  if (server.method() == HTTP_OPTIONS) {
    server.send(204);
    return;
  }

  String currentIp =
      isApMode ? WiFi.softAPIP().toString() : WiFi.localIP().toString();
  String json = "{";
  json += "\"status\":\"connected\",";
  json += "\"success\":true,";
  json += "\"mode\":\"" + String(isApMode ? "ap" : "client") + "\",";
  json += "\"app_mode\":\"" + currentAppMode + "\",";
  json += "\"device_code\":\"" + String(DEVICE_CODE) + "\",";
  json += "\"ip\":\"" + currentIp + "\",";
  json += "\"wifi_ssid\":\"" + String(config.wifi_ssid) + "\",";
  json += "\"rssi\":" + String(WiFi.RSSI()) + ",";
  json += "\"uptime_sec\":" + String(millis() / 1000) + ",";
  json += "\"server_host\":\"" + String(config.api_host) + "\"";
  json += "}";
  server.send(200, "application/json", json);

  if (!isApMode) {
    displayMessage("Connected!", "Web Terhubung");
    playSukses();
    delay(1500);
    showStandby();
  }
}

void handleGetMode() {
  sendCorsHeaders();
  if (server.method() == HTTP_OPTIONS) {
    server.send(204);
    return;
  }
  server.send(200, "application/json",
              "{\"success\":true,\"app_mode\":\"" + currentAppMode +
                  "\",\"ip\":\"" + WiFi.localIP().toString() + "\"}");
}

void setAppMode(String newMode) {
  if (newMode == "regis") {
    currentAppMode = "regis";
    Serial.println("[MODE] Registrasi Kartu Aktif");
    displayMessage("MODE REGISTRASI", "Scan Kartu Baru");
    playSukses();
  } else {
    currentAppMode = "absen";
    Serial.println("[MODE] Scan Absensi Aktif");
    showStandby();
  }
}

void handleSetMode() {
  sendCorsHeaders();
  if (server.method() == HTTP_OPTIONS) {
    server.send(204);
    return;
  }
  String targetMode = server.hasArg("mode") ? server.arg("mode") : "absen";
  setAppMode(targetMode);
  server.send(200, "application/json",
              "{\"success\":true,\"app_mode\":\"" + currentAppMode + "\"}");
}

void handleSwitchMode() {
  sendCorsHeaders();
  if (server.method() == HTTP_OPTIONS) {
    server.send(204);
    return;
  }
  String target = server.hasArg("mode") ? server.arg("mode") : "client";
  if (target == "ap") {
    server.send(
        200, "application/json",
        "{\"success\":true,\"mode\":\"ap\",\"message\":\"Membuka Mode AP\"}");
    delay(200);
    startApPortal();
  } else {
    server.send(200, "application/json",
                "{\"success\":true,\"mode\":\"client\",\"message\":"
                "\"Restarting ke Mode Client\"}");
    delay(200);
    ESP.restart();
  }
}

void registerWebRoutes(bool captiveMode) {
  server.on("/", handleRoot);
  server.on("/save", HTTP_POST, handleSave);
  server.on("/retry", HTTP_POST, handleRetry);
  server.on("/ping", handlePing);
  server.on("/status", handlePing);
  server.on("/set_mode", handleSetMode);
  server.on("/get_mode", handleGetMode);
  server.on("/switch_mode", handleSwitchMode);
  server.on("/favicon.ico", []() { server.send(204); });

  if (captiveMode) {
    server.onNotFound([]() {
      String hostHdr = server.hostHeader();
      if (hostHdr == "192.168.4.1" || hostHdr == WiFi.softAPIP().toString()) {
        handleRoot();
      } else {
        server.sendHeader("Location", "http://192.168.4.1/", true);
        server.send(302, "text/plain", "");
      }
    });
  }

  if (!webServerStarted) {
    server.begin();
    webServerStarted = true;
  }
}

void startLocalWebServer() {
  registerWebRoutes(false);
  Serial.println("[WEB] Server lokal aktif di http://" +
                 WiFi.localIP().toString());
}

void startApPortal() {
  isApMode = true;

  // Scan daftar WiFi sekitar 1x SEBELUM menyalakan SoftAP agar HP tidak
  // terputus
  WiFi.setAutoReconnect(false);
  WiFi.disconnect(false);
  WiFi.mode(WIFI_STA);
  delay(100);
  scanNearbyWifi();

  WiFi.mode(WIFI_AP);
  delay(100);
  IPAddress apIP(192, 168, 4, 1);
  IPAddress netMsk(255, 255, 255, 0);
  WiFi.softAPConfig(apIP, apIP, netMsk);
  WiFi.softAP(AP_SSID, AP_PASS, 1, 0, 4);

  dnsServer.start(53, "*", apIP);
  registerWebRoutes(true);

  displayMessage("AP: ESP-ABSENSI", "PW: 12345678");
  Serial.println("\n[AP MODE AKTIF] Hubungkan HP/Laptop ke WiFi:");
  Serial.println("  SSID : " + String(AP_SSID));
  Serial.println("  Pass : " + String(AP_PASS));
  Serial.println("  Buka : http://192.168.4.1");
}

// ================= KONEKSI WIFI (SIMPEL & ANTI PUTUS DHCP) =================
bool connectWiFi(unsigned long timeoutMs) {
  isApMode = false;
  lastFailReason = "";

  displayMessage("Koneksi WiFi..", String(config.wifi_ssid));
  Serial.println("\n[WiFi] Menghubungkan ke SSID: " + String(config.wifi_ssid));

  WiFi.persistent(false);
  WiFi.setAutoConnect(false);
  WiFi.mode(WIFI_STA);
  enableChannels1To13();
  WiFi.setSleepMode(WIFI_NONE_SLEEP);
  WiFi.config(IPAddress(0, 0, 0, 0), IPAddress(0, 0, 0, 0),
              IPAddress(0, 0, 0, 0));
  WiFi.hostname("ESP-ABSENSI-RFID");
  WiFi.disconnect(false);
  delay(150);

  if (strlen(config.wifi_pass) > 0) {
    WiFi.begin(config.wifi_ssid, config.wifi_pass);
  } else {
    WiFi.begin(config.wifi_ssid);
  }
  WiFi.setAutoReconnect(true);

  unsigned long startMs = millis();
  unsigned long lastSecDisplayed = 999;

  while (millis() - startMs < timeoutMs) {
    if (WiFi.status() == WL_CONNECTED && WiFi.localIP()[0] != 0) {
      String ipStr = WiFi.localIP().toString();
      Serial.println("\n[WiFi] TERHUBUNG! IP: " + ipStr +
                     " | RSSI: " + String(WiFi.RSSI()) + " dBm");
      displayMessage("WiFi Terhubung!", formatIpLine(ipStr));
      delay(3000);
      return true;
    }

    unsigned long elapsedSec = (millis() - startMs) / 1000;
    if (elapsedSec != lastSecDisplayed) {
      lastSecDisplayed = elapsedSec;
      Serial.print(".");
      String prog = "Koneksi " + String(elapsedSec) + "s...";
      while (prog.length() < 16)
        prog += ' ';
      lcd.setCursor(0, 0);
      lcd.print(prog.substring(0, 16));
    }

    // Jika >12 detik SSID tetap tidak ada atau password salah, cepat keluar
    // agar tidak menunggu terlalu lama
    wl_status_t st = WiFi.status();
    if (elapsedSec >= 12 &&
        (st == WL_NO_SSID_AVAIL || st == WL_CONNECT_FAILED)) {
      break;
    }

    handleSerialCommands();
    delay(250);
  }

  wl_status_t st = WiFi.status();
  if (st == WL_NO_SSID_AVAIL) {
    lastFailReason = "SSID '" + String(config.wifi_ssid) +
                     "' tidak ditemukan (pastikan 2.4 GHz & aktif).";
    displayError("WiFi Tdk Ada", "Buka 192.168.4.1");
  } else if (st == WL_CONNECT_FAILED) {
    lastFailReason = "Password WiFi '" + String(config.wifi_ssid) +
                     "' salah atau ditolak router.";
    displayError("Sandi WiFi Slh", "Buka 192.168.4.1");
  } else {
    lastFailReason = "Timeout DHCP / gagal mendapat IP dari '" +
                     String(config.wifi_ssid) + "'.";
    displayError("Gagal Dapat IP", "Buka 192.168.4.1");
  }

  Serial.println("\n[WiFi GAGAL] " + lastFailReason);
  delay(2000);
  return false;
}

// ================= HEARTBEAT & API ABSENSI/REGIS =================
void sendHeartbeat() {
  if (isApMode || WiFi.status() != WL_CONNECTED)
    return;

  String endpoint = buildApiUrl("/api/iot/heartbeat");
  String payload = "{\"device_code\":\"" + String(DEVICE_CODE) +
                   "\",\"ip_address\":\"" + WiFi.localIP().toString() +
                   "\",\"wifi_ssid\":\"" + String(config.wifi_ssid) +
                   "\",\"wifi_mode\":\"client\"}";
  String resp = "";
  int code = sendHttpPostJson(endpoint, payload, 10000, resp);
  lastHeartbeatMs = millis();

  if (code == 200) {
    cloudOnline = true;
    Serial.println("[HEARTBEAT OK] 200 -> " + WiFi.localIP().toString());

    if (resp.indexOf("\"app_mode\":\"regis\"") > 0 &&
        currentAppMode != "regis") {
      setAppMode("regis");
    } else if (resp.indexOf("\"app_mode\":\"absen\"") > 0 &&
               currentAppMode != "absen") {
      setAppMode("absen");
    }

    if (resp.indexOf("\"ping_ack\":true") > 0) {
      displayMessage("Connected!", "Web Terhubung");
      playSukses();
      delay(1400);
      showStandby();
    }

    // OTA remote config dari web
    if (resp.indexOf("\"config_update\"") > 0) {
      String newSsid = extractJsonValue(resp, "\"wifi_ssid\":\"");
      String newPass = extractJsonValue(resp, "\"wifi_pass\":\"");
      String newHost = extractJsonValue(resp, "\"api_host\":\"");
      newSsid.trim();
      newHost.trim();

      String targetSsid =
          (newSsid.length() > 0) ? newSsid : String(config.wifi_ssid);
      String targetHost = (newHost.length() > 0) ? sanitizeHost(newHost)
                                                 : String(config.api_host);
      bool ssidChanged = !targetSsid.equals(String(config.wifi_ssid));
      bool changed = ssidChanged || (newPass.length() > 0) ||
                     (targetHost != String(config.api_host));

      if (changed) {
        strncpy(config.magic, "ABS2", sizeof(config.magic));
        config.magic[sizeof(config.magic) - 1] = '\0';
        strncpy(config.wifi_ssid, targetSsid.c_str(), sizeof(config.wifi_ssid));
        config.wifi_ssid[sizeof(config.wifi_ssid) - 1] = '\0';
        if (newPass.length() > 0) {
          strncpy(config.wifi_pass, newPass.c_str(), sizeof(config.wifi_pass));
          config.wifi_pass[sizeof(config.wifi_pass) - 1] = '\0';
        } else if (ssidChanged) {
          config.wifi_pass[0] = '\0';
        }
        strncpy(config.api_host, targetHost.c_str(), sizeof(config.api_host));
        config.api_host[sizeof(config.api_host) - 1] = '\0';
        saveConfig();
        clearSdkWifiFlash();
        displayMessage("Config OTA ACC", "Restarting...");
        delay(1000);
        ESP.restart();
      }
    } else if (resp.indexOf("\"switch_net_mode\":\"ap\"") > 0) {
      startApPortal();
    }
  } else {
    cloudOnline = false;
    Serial.println("[HEARTBEAT GAGAL] HTTP " + String(code));
  }
}

void handleAttendanceResponse(int httpCode, const String &response) {
  if (httpCode == 200) {
    if (response.indexOf("\"code\":\"mode_regis\"") > 0) {
      String uidVal = extractJsonValue(response, "\"uid\":\"");
      displayMessage("Kartu Terdeteksi", "UID:" + uidVal);
      playSukses();
      delay(1500);
      return;
    }

    if (response.indexOf("\"success\":true") > 0) {
      String nama = extractJsonValue(response, "\"nama\":\"");
      String code = extractJsonValue(response, "\"code\":\"");
      String attStatus = extractJsonValue(response, "\"att_status\":\"");
      String timeVal = extractJsonValue(response, "\"time\":\"");
      if (timeVal.length() > 5)
        timeVal = timeVal.substring(0, 5);
      String shortName =
          (nama.length() > 0) ? formatNamaLcd(nama) : "Berhasil!";

      if (code == "early_leave") {
        displayMessage("Sudah Masuk", "Ajukan Plg Cepat");
      } else if (code == "check_out") {
        displayMessage("Sukses Pulang", shortName);
      } else {
        String line2 =
            (attStatus.length() > 0)
                ? (attStatus + (timeVal.length() > 0 ? (" " + timeVal) : ""))
                : "Tercatat Masuk";
        displayMessage(shortName, line2);
      }
      playSukses();
    } else {
      displayError("Gagal Absen", "Respon Invalid");
    }
  } else if (httpCode == 409) {
    displayError("Sudah Absen", "Hari Ini");
  } else if (httpCode == 404) {
    String uidVal = extractJsonValue(response, "\"uid\":\"");
    displayError("Kartu Blm Ada",
                 uidVal.length() > 0 ? ("UID:" + uidVal) : "Belum Terdaftar");
  } else if (httpCode == 422) {
    if (response.indexOf("IZIN") >= 0 || response.indexOf("izin") >= 0) {
      displayError("Tercatat Izin", "Tdk Perlu Tap");
    } else if (response.indexOf("SAKIT") >= 0 ||
               response.indexOf("sakit") >= 0) {
      displayError("Tercatat Sakit", "Tdk Perlu Tap");
    } else {
      displayError("Sedang Izin/Skt", "Tdk Perlu Tap");
    }
  } else if (httpCode == 403) {
    displayError("Akses Ditolak", "Alat Nonaktif");
  } else if (httpCode == 401) {
    displayError("API Key Salah", "Cek Konfigurasi");
  } else if (httpCode == 400) {
    if (response.indexOf("Jadwal") >= 0 || response.indexOf("jadwal") >= 0 ||
        response.indexOf("no_schedule") >= 0) {
      displayError("Jadwal Tdk Ada", "Hari Libur");
    } else if (response.indexOf("Belum") >= 0 ||
               response.indexOf("too_early") >= 0) {
      displayError("Belum Jam Masuk", "Tunggu Jadwal");
    } else {
      String msg = extractJsonValue(response, "\"message\":\"");
      displayError("Ditolak Server",
                   msg.length() > 0 ? msg : "Tidak Ada Jadwal");
    }
  } else {
    displayError("Server Error", "Kode: " + String(httpCode));
  }
}

void processRegistration(String uidString) {
  displayMessage("Registrasi UID", uidString);
  if (WiFi.status() != WL_CONNECTED) {
    displayError("WiFi Terputus", "Menunggu WiFi...");
    delay(1500);
    return;
  }

  String payload = "{\"device_code\":\"" + String(DEVICE_CODE) +
                   "\",\"rfid_uid\":\"" + uidString + "\"}";
  String resp = "";
  int code =
      sendHttpPostJson(buildApiUrl("/api/iot/check"), payload, 8000, resp);
  if (code > 0) {
    Serial.println("[REGIS] HTTP " + String(code) + " -> " + resp);
    displayMessage("UID Terdeteksi!", "UID:" + uidString);
    playSukses();
    delay(2000);
  } else {
    displayError("Gagal Hubung", "Cek Server/Host");
    delay(1500);
  }
}

void processAttendance(String uidString) {
  displayMessage("Memproses...", "");
  if (WiFi.status() != WL_CONNECTED) {
    displayError("WiFi Terputus", "Menunggu WiFi...");
    delay(1500);
    return;
  }

  String payload = "{\"device_code\":\"" + String(DEVICE_CODE) +
                   "\",\"rfid_uid\":\"" + uidString + "\"}";
  String resp = "";
  int code = sendHttpPostJson(buildApiUrl("/api/iot/attendance/student"),
                              payload, 15000, resp);
  if (code > 0) {
    handleAttendanceResponse(code, resp);
  } else {
    displayError("Gagal Hubung", "Cek Server/Host");
  }
  delay(2500);
}

// ================= SERIAL COMMANDS =================
void handleSerialCommands() {
  if (!Serial.available())
    return;
  String cmd = Serial.readStringUntil('\n');
  cmd.trim();
  if (cmd.length() == 0)
    return;

  if (cmd == "PING") {
    Serial.println("PONG:ESP_READY");
  } else if (cmd == "GET_INFO") {
    Serial.println("INFO:{\"ssid\":\"" + String(config.wifi_ssid) +
                   "\",\"ip\":\"" + WiFi.localIP().toString() +
                   "\",\"ap\":" + String(isApMode ? "true" : "false") +
                   ",\"host\":\"" + String(config.api_host) + "\"}");
  } else if (cmd == "SCAN") {
    scanNearbyWifi();
  } else if (cmd == "AP" || cmd == "MODE_AP") {
    startApPortal();
  } else if (cmd == "CLIENT" || cmd == "REBOOT") {
    ESP.restart();
  } else if (cmd.startsWith("CONFIG:") || cmd.startsWith("{")) {
    String json = cmd.startsWith("CONFIG:") ? cmd.substring(7) : cmd;
    String newSsid = extractJsonValue(json, "\"wifi_ssid\":\"");
    if (newSsid.length() == 0)
      newSsid = extractJsonValue(json, "\"ssid\":\"");
    String newPass = extractJsonValue(json, "\"wifi_pass\":\"");
    if (newPass.length() == 0)
      newPass = extractJsonValue(json, "\"pass\":\"");
    String newHost = extractJsonValue(json, "\"api_host\":\"");
    if (newHost.length() == 0)
      newHost = extractJsonValue(json, "\"host\":\"");

    newSsid.trim();
    newHost.trim();
    String prevSsid = String(config.wifi_ssid);
    if (newSsid.length() == 0)
      newSsid = prevSsid;
    newHost = (newHost.length() == 0) ? String(config.api_host)
                                      : sanitizeHost(newHost);

    if (newSsid.length() > 0) {
      bool clearPass = !newSsid.equals(prevSsid) && (newPass.length() == 0);
      Serial.println("OK:CONFIG_APPLIED");
      saveAndRestartConfig(newSsid, newPass, newHost, clearPass);
    } else {
      Serial.println("ERR:INVALID_SSID");
    }
  }
}

// ================= SETUP & LOOP =================
void setup() {
  Serial.begin(115200);
  WiFi.persistent(false);
  WiFi.setAutoConnect(false);

  initDisplay();
  initBuzzer();
  initRFID();
  loadConfig();

  if (connectWiFi(25000)) {
    startLocalWebServer();
    sendHeartbeat();
    if (!isApMode)
      showStandby();
  } else {
    startApPortal();
  }
}

void loop() {
  handleSerialCommands();

  if (isApMode) {
    dnsServer.processNextRequest();
    server.handleClient();
    return;
  }

  server.handleClient();

  if (WiFi.status() != WL_CONNECTED) {
    if (millis() - lastReconnectMs >= RECONNECT_INTERVAL_MS) {
      lastReconnectMs = millis();
      Serial.println("[WiFi] Terputus, mencoba hubungkan kembali ke " +
                     String(config.wifi_ssid) + "...");
      WiFi.reconnect();
    }
  } else if (millis() - lastHeartbeatMs >= HEARTBEAT_INTERVAL_MS ||
             lastHeartbeatMs == 0) {
    sendHeartbeat();
  }

  String uid = readCardUID();
  if (uid.length() > 0) {
    if (currentAppMode == "regis") {
      processRegistration(uid);
    } else {
      processAttendance(uid);
    }
    showStandby();
  }
}
