#include <Arduino.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <ESP8266WiFi.h>
#include <ESP8266HTTPClient.h>
#include <WiFiClient.h>
#include <WiFiClientSecure.h>
#include <SPI.h>
#include <MFRC522.h>
#include <EEPROM.h>
#include <ESP8266WebServer.h>
#include <DNSServer.h>
#include <SoftwareSerial.h>
#include <DFRobotDFPlayerMini.h>

/* ==============================================================================
 * SISTEM INFORMASI PRESENSI IOT RFID & REGISTRASI TERPADU (ALL-IN-ONE)
 * DILENGKAPI MODUL SUARA MP3 DFPLAYER MINI
 * SMK NU WARGABINANGUN
 * 
 * ======================= LOGIKA RESPON SUARA MP3 ==============================
 * File diletakkan di dalam MicroSD card pada folder: mp3absensi
 * 
 * 1. 0001.mp3 -> Si A absen masuk pertama kali (Hadir Berhasil dicatat)
 * 2. 0002.mp3 -> Si A scan lagi kedua kali (Sudah absen, tidak perlu scan ulang)
 * 3. 0003.mp3 -> Kartu anak lain yang belum didaftarkan (Kartu tidak terdaftar)
 * 
 * ======================= DUAL MODE DALAM 1 ALAT ===============================
 * A. MODE SCAN ABSENSI (Default):
 *    - Menjalankan presensi harian siswa (Masuk / Pulang).
 *    - Memutar suara 0001.mp3, 0002.mp3, atau 0003.mp3 secara otomatis.
 * 
 * B. MODE REGISTRASI KARTU:
 *    - Diaktifkan otomatis dari Dashboard Web Admin, atau ketik 'REGIS' di Serial Monitor,
 *      atau akses URL: http://<IP_ESP>/set_mode?mode=regis
 *    - Kartu baru ditempelkan -> UID dibaca dan dikirim ke server -> Layar menampilkan UID
 *    - Data kartu langsung muncul seketika di formulir Tambah Siswa pada web admin!
 * ============================================================================== */

// ==============================================================================
// 1. KONFIGURASI PIN HARDWARE (ESP8266 NODEMCU / WEMOS D1 MINI)
// Silakan sesuaikan nomor pin di bawah ini jika ada jalur kabel yang Anda rombak:
// ==============================================================================

// --- Pin Modul RFID-RC522 (Komunikasi SPI) ---
#define RST_PIN     D3   // GPIO0  -> Pin RST pada modul RC522
#define SS_PIN      D4   // GPIO2  -> Pin SDA (SS) pada modul RC522
// Pin SPI bawaan ESP8266 (Jalur Hardware SPI):
// SCK  = D5 (GPIO14)    -> Pin SCK pada modul RC522
// MISO = D6 (GPIO12)    -> Pin MISO pada modul RC522
// MOSI = D7 (GPIO13)    -> Pin MOSI pada modul RC522

// --- Pin Layar LCD 16x2 (Komunikasi I2C) ---
#define I2C_SDA_PIN D2   // GPIO4  -> Pin SDA pada modul I2C LCD
#define I2C_SCL_PIN D1   // GPIO5  -> Pin SCL pada modul I2C LCD

// --- Pin Modul Suara DFPlayer Mini (SoftwareSerial Direct-TX) ---
// Dipindah ke D0 (GPIO16) agar BEBAS boot-block! Pin D8 (GPIO15) adalah boot-strapping pin yang wajib LOW saat boot.
#define DFPLAYER_TX_PIN D0  // GPIO16 -> Ke Pin RX DFPlayer Mini (Pasang Resistor 1K Ohm)
#define DFPLAYER_RX_PIN -1  // Tidak dipakai (-1 = hemat RAM ~2.6KB; TX DFPlayer dibiarkan kosong)

// --- Pin Indikator Tambahan (Opsional) ---
#define BUZZER_PIN      -1  // Set ke pin (misal D0) jika memakai buzzer, atau -1 jika dinonaktifkan
#define BUTTON_MODE_PIN -1  // Set ke pin (misal D3) jika memasang tombol fisik switch mode, atau -1 jika tidak ada

// ================= INSTANSIASI DFPLAYER MINI =================
SoftwareSerial dfPlayerSerial(DFPLAYER_RX_PIN, DFPLAYER_TX_PIN); // RX, TX
DFRobotDFPlayerMini myDFPlayer;
bool dfPlayerReady = false;
int audioVolume = 28; // Skala volume suara 0 s.d. 30

// Mode pemutaran audio pada MicroSD:
// 1 = playFolder(1, track) -> Memutar file 01/001.mp3 .. 01/003.mp3 (wajib folder bernama '01')
// 2 = playMp3Folder(track) -> Memutar file MP3/0001.mp3 .. MP3/0003.mp3 (wajib folder bernama 'MP3')
// 3 = play(track)          -> Memutar urut FAT global (kompatibel folder 'mp3absensi', 'MP3', '01', maupun root!)
#define AUDIO_PLAY_MODE 3
int audioPlayMode = AUDIO_PLAY_MODE;
bool dfPlayerAckMode = false;

// ================= DISPLAY (AUTO-DETECT 0x27 / 0x3F) =================
LiquidCrystal_I2C lcd27(0x27, 16, 2);
LiquidCrystal_I2C lcd3F(0x3F, 16, 2);
LiquidCrystal_I2C* activeLcd = &lcd27;
#define lcd (*activeLcd)

MFRC522 mfrc522(SS_PIN, RST_PIN);

// ================= KONFIGURASI DEFAULT JARINGAN & SERVER =================
const char* DEFAULT_SSID = "Absensi";
const char* DEFAULT_PASS = "123456789";
const char* DEFAULT_HOST = "https://www.absensmknu.web.id";
const char* API_KEY      = "password";
const char* DEVICE_CODE  = "ESP32_RFID_001";

// ================= STRUKTUR DATA EEPROM =================
struct DeviceConfig {
  char magic[5];       // Penanda validitas "ABS2"
  char wifi_ssid[33];  // Nama WiFi
  char wifi_pass[65];  // Password WiFi
  char api_host[65];   // IP / Host Server Web
};

DeviceConfig config;

// ================= WEB SERVER & ACCESS POINT CONFIG =================
const byte DNS_PORT = 53;
DNSServer dnsServer;
ESP8266WebServer server(80);
bool isConfigMode = false;
bool isApKeepWifi = false;
bool webPingConnected = false;
unsigned long apStartTime = 0;
const unsigned long AP_TIMEOUT_MS = 300000; // 5 menit auto-switch jika tidak ada koneksi
const char* AP_SSID = "ESP-ABSENSI-RFID";
const char* AP_PASS = "12345678";

// ================= DUAL MODE: ABSENSI vs REGISTRASI =================
String currentAppMode = "absen"; // "absen" (Default) atau "regis"
unsigned long regisModeStartTime = 0;
const unsigned long REGIS_TIMEOUT_MS = 300000; // 5 menit auto-revert ke Mode Absen jika idle

// ================= NETWORK INTERVAL =================
unsigned long lastHeartbeat = 0;
const unsigned long heartbeatInterval = 8000; // 8 detik agar BearSSL & TiDB Cloud stabil tanpa tumpang tindih

// ================= FORWARD DECLARATIONS =================
void startConfigPortal(bool keepWifi = false);
void stopConfigPortalKeepWifi();
void startLocalWebServer();
void showStandby();
String fitLcd16(String str);
String formatNamaLcd(String rawName);
void displayMessage(String line1, String line2);
void displayError(String line1, String line2);
void handlePing();
void handleSwitchMode();
void handleSetMode();
void handleGetMode();
void setAppMode(String newMode);
void processAttendance(String uidString);
void processRegistration(String uidString);
void handleSerialCommands();
void connectWiFi();
void handleHeartbeat();

// Deklarasi Fungsi Audio
void initAudioPlayer();
void playAudioHadir();                 // 0001.mp3
void playAudioSudahAbsen();            // 0002.mp3
void playAudioKartuTidakTerdaftar();   // 0003.mp3
void playAudioError();
void playBuzzerBeep(int times);

// ================= UTILITAS STRING & URL =================
bool isIpOrLocalHost(String url) {
  url.trim();
  url.toLowerCase();
  if (url.startsWith("https://")) url = url.substring(8);
  else if (url.startsWith("http://")) url = url.substring(7);
  int slashIdx = url.indexOf('/');
  if (slashIdx >= 0) url = url.substring(0, slashIdx);
  int colonIdx = url.indexOf(':');
  if (colonIdx >= 0) url = url.substring(0, colonIdx);

  if (url == "localhost" || url.endsWith(".local")) return true;
  if (url.length() == 0) return false;
  for (unsigned int i = 0; i < url.length(); i++) {
    char c = url.charAt(i);
    if ((c < '0' || c > '9') && c != '.') return false;
  }
  return true;
}

String sanitizeHost(String h) {
  h.trim();
  h.replace("\\/", "/");
  while (h.endsWith("/")) {
    h = h.substring(0, h.length() - 1);
  }
  if (h.length() == 0) return String(DEFAULT_HOST);
  if (!h.startsWith("http://") && !h.startsWith("https://")) {
    if (isIpOrLocalHost(h)) {
      h = "http://" + h;
    } else {
      // Domain hosting publik (seperti www.absensmknu.web.id) otomatis memakai HTTPS
      h = "https://" + h;
    }
  } else if (h.startsWith("http://") && !isIpOrLocalHost(h)) {
    // Domain publik tersimpan di EEPROM sebagai http:// otomatis di-upgrade ke https://
    h = "https://" + h.substring(7);
  }
  if (h.equalsIgnoreCase("https://absensmknu.web.id")) {
    h = "https://www.absensmknu.web.id";
  }
  return h;
}

String buildApiUrl(const char* apiPath) {
  String host = sanitizeHost(String(config.api_host));
  if (isIpOrLocalHost(host) && host.indexOf("/AbsensiRFID") < 0) {
    return host + "/AbsensiRFID/web/public" + String(apiPath);
  }
  return host + String(apiPath);
}

// Endpoint scan absensi reguler
String getApiEndpoint() {
  return buildApiUrl("/api/iot/attendance/student");
}

// Endpoint cek kartu / registrasi kartu baru
String getCheckEndpoint() {
  return buildApiUrl("/api/iot/check");
}

// Endpoint heartbeat untuk update status alat online & sinkronisasi mode
String getHeartbeatEndpoint() {
  return buildApiUrl("/api/iot/heartbeat");
}

// Helper eksekusi HTTP/HTTPS POST JSON dengan dukungan WiFiClientSecure & auto-follow redirect
int executePostWithClient(WiFiClient& client, const String& targetUrl, const String& payload, int timeoutMs, String& responseOut, String& redirectLocOut) {
  redirectLocOut = "";
  const char* headerKeys[] = {"Location"};
  HTTPClient http;
  http.setTimeout(timeoutMs);
  http.setReuse(false);
  http.collectHeaders(headerKeys, 1);

  if (!http.begin(client, targetUrl)) {
    Serial.println("[NET] Gagal inisialisasi URL: " + targetUrl);
    return -1;
  }
  http.addHeader("Content-Type", "application/json");
  http.addHeader("X-Api-Key", API_KEY);

  int code = http.POST(payload);
  if (code == 301 || code == 302 || code == 307 || code == 308) {
    redirectLocOut = http.header("Location");
  } else if (code > 0) {
    responseOut = http.getString();
  } else {
    Serial.println("[NET ERR] HTTP " + String(code) + " (" + http.errorToString(code) + ") -> " + targetUrl);
  }
  http.end();
  return code;
}

int sendHttpPostJson(String targetUrl, const String& payload, int timeoutMs, String& responseOut) {
  responseOut = "";
  for (int hop = 0; hop < 3; hop++) {
    int code = -1;
    String redirectLoc = "";

    if (targetUrl.startsWith("https://")) {
      WiFiClientSecure client;
      client.setClientRSACert(nullptr, nullptr); // Workaround bug Core ESP8266 2.7.2/2.7.3 agar _chain/_sk tidak berisi sampah stack
      client.setInsecure(); // Tanpa validasi CA bundle agar selalu kompatibel SSL cloud hosting
      client.setTimeout(timeoutMs);
      code = executePostWithClient(client, targetUrl, payload, timeoutMs, responseOut, redirectLoc);
      if (code < 0) {
        char sslErr[96] = {0};
        int sslCode = client.getLastSSLError(sslErr, sizeof(sslErr));
        Serial.printf("[SSL DIAG] err=%d (%s) | FreeHeap=%u B | RSSI=%d dBm\n",
                      sslCode, sslErr[0] ? sslErr : "-", ESP.getFreeHeap(), WiFi.RSSI());
      }
    } else {
      WiFiClient client;
      client.setTimeout(timeoutMs);
      code = executePostWithClient(client, targetUrl, payload, timeoutMs, responseOut, redirectLoc);
    }

    if ((code == 301 || code == 302 || code == 307 || code == 308) && redirectLoc.length() > 0) {
      redirectLoc.trim();
      if (redirectLoc.startsWith("/")) {
        int schemeEnd = targetUrl.indexOf("://");
        int pathStart = (schemeEnd >= 0) ? targetUrl.indexOf('/', schemeEnd + 3) : -1;
        String baseOrigin = (pathStart > 0) ? targetUrl.substring(0, pathStart) : targetUrl;
        redirectLoc = baseOrigin + redirectLoc;
      }
      Serial.println("[NET REDIRECT " + String(code) + "] -> " + redirectLoc);
      targetUrl = redirectLoc;
      continue;
    }

    return code;
  }
  return -1;
}

// ================= MANAJEMEN MEMORI EEPROM =================
void saveConfig() {
  EEPROM.begin(512);
  EEPROM.put(0, config);
  EEPROM.commit();
}

void loadConfig() {
  EEPROM.begin(512);
  EEPROM.get(0, config);
  
  if (String(config.magic) != "ABS2") {
    Serial.println(F("[EEPROM] Inisialisasi konfigurasi default baru..."));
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
    String cleanLoadedHost = sanitizeHost(String(config.api_host));
    if (cleanLoadedHost != String(config.api_host)) {
      strncpy(config.api_host, cleanLoadedHost.c_str(), sizeof(config.api_host));
      config.api_host[sizeof(config.api_host) - 1] = '\0';
      saveConfig();
    }
    Serial.println(F("[EEPROM] Konfigurasi berhasil dimuat:"));
    Serial.println("  WiFi SSID : " + String(config.wifi_ssid));
    Serial.println("  Host API  : " + String(config.api_host));
    Serial.println("  Heartbeat : " + getHeartbeatEndpoint());
  }
}

// ================= FUNGSI INISIALISASI AUDIO (DFPLAYER MINI) =================
void initBuzzer() {
  if (BUZZER_PIN >= 0) {
    pinMode(BUZZER_PIN, OUTPUT);
    digitalWrite(BUZZER_PIN, LOW);
  }
}

void playBuzzerBeep(int times) {
  if (BUZZER_PIN >= 0) {
    for (int i = 0; i < times; i++) {
      digitalWrite(BUZZER_PIN, HIGH);
      delay(100);
      digitalWrite(BUZZER_PIN, LOW);
      if (i < times - 1) delay(80);
    }
  }
}

void initAudioPlayer() {
  initBuzzer();
  
  Serial.printf("[AUDIO] Menghubungkan DFPlayer Mini (TX: pin %d, RX: %d, Mode: %d)...\n",
                DFPLAYER_TX_PIN, DFPLAYER_RX_PIN, audioPlayMode);
  dfPlayerSerial.begin(9600);
  delay(1200); // Tunggu modul DFPlayer & MicroSD siap setelah power-on

  if (DFPLAYER_RX_PIN >= 0 && myDFPlayer.begin(dfPlayerSerial, true, false)) {
    dfPlayerReady = true;
    dfPlayerAckMode = true;
    Serial.println(F("[AUDIO OK] DFPlayer Mini siap digunakan (Mode 2-Arah ACK)!"));
  } else {
    // ESP8266 Direct TX 1-Arah: bebas bug interrupt RX / boot-block & kompatibel chip kloningan tanpa ACK
    Serial.println(F("[AUDIO OK] Mengaktifkan Mode Direct TX (perintah dikirim lewat D0 ke pin RX DFPlayer)."));
    myDFPlayer.begin(dfPlayerSerial, false, false);
    dfPlayerReady = true;
    dfPlayerAckMode = false;
  }

  delay(200);
  myDFPlayer.setTimeOut(500);
  // Hindari outputDevice(SD) berulang agar chip DFPlayer kloningan (MH2024K/GD3200B) tidak me-reset SD dan mengabaikan volume
  myDFPlayer.volume(audioVolume); // Volume 0 s.d. 30
  delay(150);
  myDFPlayer.enableDAC();
  delay(100);
  Serial.println(F("[AUDIO INFO] Wiring: VCC->VU(5V), GND->GND, RX DFPlayer->1K->D0 | Ketik TEST_AUDIO_1 di Serial untuk tes suara."));
}

// Pemutar berkas MP3 dari kartu MicroSD
void playMp3Voice(int trackNumber) {
  if (dfPlayerReady) {
    Serial.printf("[AUDIO PLAY] Memutar track #%d (audioPlayMode=%d, ACK=%s)\n",
                  trackNumber, audioPlayMode, dfPlayerAckMode ? "ON" : "DIRECT-TX");
    myDFPlayer.volume(audioVolume);
    delay(60);

    if (audioPlayMode == 2) {
      // Folder MP3 (MP3/0001.mp3 .. MP3/0003.mp3)
      myDFPlayer.playMp3Folder(trackNumber);
    } else if (audioPlayMode == 1) {
      // Folder angka 01 (01/001.mp3 .. 01/003.mp3)
      myDFPlayer.playFolder(1, trackNumber);
    } else {
      // Mode 3 (Default): Pemutaran global sesuai urutan FAT (kompatibel folder 'mp3absensi', 'MP3', '01', maupun root)
      myDFPlayer.play(trackNumber);
    }
  } else {
    Serial.printf("[AUDIO FALLBACK] DFPlayer tidak aktif, membunyikan buzzer respon #%d\n", trackNumber);
    playBuzzerBeep(trackNumber);
  }
}

// 1. KONDISI 1: Si A absen masuk pertama kali -> Berhasil (0001.mp3)
void playAudioHadir() {
  playMp3Voice(1);
}

// 2. KONDISI 2: Si A scan lagi kedua kali -> Sudah absen, tidak perlu scan ulang (0002.mp3)
void playAudioSudahAbsen() {
  playMp3Voice(2);
}

// 3. KONDISI 3: Kartu lain belum didaftarkan di sistem (0003.mp3)
void playAudioKartuTidakTerdaftar() {
  playMp3Voice(3);
}

// Suara error / koneksi bermasalah
void playAudioError() {
  playBuzzerBeep(2);
}

// ================= WEB CONFIG & CAPTIVE PORTAL HANDLERS =================
const char PORTAL_HEAD_HTML[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html lang="id">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width, initial-scale=1.0">
<title>Pengaturan Absensi & Registrasi RFID</title>
<style>
  * { box-sizing: border-box; }
  body { font-family: -apple-system, BlinkMacSystemFont, "Segoe UI", Roboto, sans-serif; background: #f8fafc; color: #1e293b; margin: 0; padding: 20px; }
  .card { max-width: 440px; margin: 0 auto; background: #ffffff; border-radius: 16px; padding: 24px; box-shadow: 0 10px 25px -5px rgba(0,0,0,0.07); border: 1px solid #e2e8f0; }
  .header { text-align: center; margin-bottom: 20px; }
  .header h2 { margin: 0; font-size: 20px; color: #0f7a4a; font-weight: 800; }
  .header p { margin: 4px 0 0; font-size: 13px; color: #64748b; }
  .badge { display: inline-block; padding: 4px 10px; border-radius: 9999px; font-size: 11px; font-weight: 700; background: #e0f2fe; color: #0284c7; margin-top: 8px; }
  .form-group { margin-bottom: 14px; text-align: left; }
  label { display: block; font-size: 12px; font-weight: 700; color: #475569; margin-bottom: 6px; text-transform: uppercase; letter-spacing: 0.5px; }
  input, select { width: 100%; padding: 11px 12px; border: 1.5px solid #cbd5e1; border-radius: 10px; font-size: 14px; background: #fff; color: #0f172a; }
  input:focus, select:focus { outline: none; border-color: #0f7a4a; }
  .hint { font-size: 11px; color: #94a3b8; margin-top: 4px; }
  .btn { width: 100%; padding: 13px; background: #0f7a4a; color: #fff; font-size: 15px; font-weight: 700; border: none; border-radius: 10px; cursor: pointer; margin-top: 10px; }
  .btn:hover { background: #0b5c38; }
  .info-box { background: #f1f5f9; border-radius: 10px; padding: 10px; font-size: 12px; margin-bottom: 16px; color: #334155; line-height: 1.6; }
</style>
</head>
<body>
<div class="card">
  <div class="header">
    <h2>ALAT ABSENSI & REGISTRASI</h2>
    <p>Presensi RFID & Modul Audio MP3</p>
    <span class="badge">STATUS: )rawliteral";

void handleRoot() {
  int n = WiFi.scanNetworks();
  String wifiOptions = "";
  for (int i = 0; i < n; ++i) {
    String ssidName = WiFi.SSID(i);
    int rssi = WiFi.RSSI(i);
    String selected = (ssidName == String(config.wifi_ssid)) ? " selected" : "";
    wifiOptions += "<option value='" + ssidName + "'" + selected + ">" + ssidName + " (" + String(rssi) + " dBm)</option>";
  }

  String currentHost = String(config.api_host);
  String currentSsid = String(config.wifi_ssid);
  String ipStatus = isConfigMode ? "192.168.4.1 (Access Point)" : WiFi.localIP().toString() + " (Terhubung)";

  String html;
  html.reserve(2400);
  html += FPSTR(PORTAL_HEAD_HTML);
  html += ipStatus + F("</span></div><div class=\"info-box\"><strong>Device Code:</strong> ") + String(DEVICE_CODE)
       + F("<br><strong>Host Server:</strong> ") + currentHost
       + F("<br><strong>Mode Saat Ini:</strong> ")
       + (currentAppMode == "regis" ? F("<b style='color:#0284c7'>REGISTRASI KARTU BARU</b>") : F("<b style='color:#0f7a4a'>SCAN ABSENSI HARIAN</b>"))
       + F("<br><strong>Audio MP3:</strong> ")
       + (dfPlayerReady ? F("DFPlayer Aktif (Pin TX D0)") : F("Buzzer Fallback"))
       + F("</div><form action=\"/save\" method=\"POST\"><div class=\"form-group\"><label>Pilih Jaringan WiFi</label>"
           "<select id=\"wifi_select\" onchange=\"if(this.value) document.getElementById('ssid').value=this.value;\">"
           "<option value=\"\">-- Pilih Jaringan Sekitar --</option>")
       + wifiOptions
       + F("</select></div><div class=\"form-group\"><label>Nama WiFi (SSID)</label>"
           "<input type=\"text\" id=\"ssid\" name=\"ssid\" value=\"") + currentSsid
       + F("\" required></div><div class=\"form-group\"><label>Password WiFi</label>"
           "<input type=\"password\" name=\"pass\" placeholder=\"Biarkan kosong jika tanpa password\"></div>"
           "<div class=\"form-group\"><label>IP Server Web / Host Domain</label>"
           "<input type=\"text\" name=\"host\" value=\"") + currentHost
       + F("\" required><div class=\"hint\">Contoh Hosting: https://www.absensmknu.web.id | Lokal LAN: 192.168.1.50</div></div>"
           "<button type=\"submit\" class=\"btn\">Simpan & Restart Alat</button></form></div></body></html>");

  server.send(200, "text/html", html);
}

void handleSave() {
  String newSsid = "";
  String newPass = "";
  String newHost = "";

  if (server.hasArg("plain")) {
    String body = server.arg("plain");
    int sIdx = body.indexOf("\"wifi_ssid\":\"");
    if (sIdx < 0) sIdx = body.indexOf("\"ssid\":\"");
    if (sIdx >= 0) {
      int eIdx = body.indexOf("\"", sIdx + 13);
      if (eIdx > sIdx) newSsid = body.substring(sIdx + 13, eIdx);
    }
    int pIdx = body.indexOf("\"wifi_pass\":\"");
    if (pIdx < 0) pIdx = body.indexOf("\"pass\":\"");
    if (pIdx >= 0) {
      int eIdx = body.indexOf("\"", pIdx + 13);
      if (eIdx > pIdx) newPass = body.substring(pIdx + 13, eIdx);
    }
    int hIdx = body.indexOf("\"api_host\":\"");
    if (hIdx < 0) hIdx = body.indexOf("\"host\":\"");
    if (hIdx >= 0) {
      int eIdx = body.indexOf("\"", hIdx + 12);
      if (eIdx > hIdx) newHost = body.substring(hIdx + 12, eIdx);
    }
  }

  if (server.hasArg("ssid")) newSsid = server.arg("ssid");
  if (server.hasArg("pass")) newPass = server.arg("pass");
  if (server.hasArg("host")) newHost = server.arg("host");

  newSsid.trim();
  newPass.trim();
  newHost.trim();

  if (newSsid.length() == 0) newSsid = String(config.wifi_ssid);
  if (newHost.length() == 0) newHost = String(config.api_host);
  else newHost = sanitizeHost(newHost);

  if (newSsid.length() > 0) {
    strncpy(config.magic, "ABS2", sizeof(config.magic));
    config.magic[sizeof(config.magic) - 1] = '\0';
    strncpy(config.wifi_ssid, newSsid.c_str(), sizeof(config.wifi_ssid));
    config.wifi_ssid[sizeof(config.wifi_ssid) - 1] = '\0';

    if (newPass.length() > 0) {
      strncpy(config.wifi_pass, newPass.c_str(), sizeof(config.wifi_pass));
      config.wifi_pass[sizeof(config.wifi_pass) - 1] = '\0';
    }

    strncpy(config.api_host, newHost.c_str(), sizeof(config.api_host));
    config.api_host[sizeof(config.api_host) - 1] = '\0';

    saveConfig();

    server.send(200, "text/html", "<h3>Konfigurasi Tersimpan! Merestart alat...</h3>");
    lcd.clear();
    lcd.setCursor(0, 0);
    lcd.print("Simpan Berhasil!");
    lcd.setCursor(0, 1);
    lcd.print("Restarting...");
    playAudioHadir();
    delay(1500);
    ESP.restart();
  } else {
    server.send(400, "application/json", "{\"success\":false,\"message\":\"SSID tidak valid\"}");
  }
}

void handlePing() {
  server.sendHeader("Access-Control-Allow-Origin", "*");
  server.sendHeader("Access-Control-Allow-Methods", "GET, POST, OPTIONS");
  server.sendHeader("Access-Control-Allow-Headers", "Content-Type");

  if (server.method() == HTTP_OPTIONS) { server.send(204); return; }

  webPingConnected = true;

  String currentIp = (isConfigMode && WiFi.status() != WL_CONNECTED) ? WiFi.softAPIP().toString() : WiFi.localIP().toString();
  String netModeStr = isConfigMode ? (WiFi.status() == WL_CONNECTED ? "ap_sta" : "ap") : "client";
  String json = "{";
  json += "\"status\":\"connected\",";
  json += "\"success\":true,";
  json += "\"mode\":\"" + netModeStr + "\",";
  json += "\"app_mode\":\"" + currentAppMode + "\",";
  json += "\"audio_mp3\":\"" + String(dfPlayerReady ? "ready" : "offline") + "\",";
  json += "\"device_code\":\"" + String(DEVICE_CODE) + "\",";
  json += "\"ip\":\"" + currentIp + "\",";
  json += "\"wifi_ssid\":\"" + String(config.wifi_ssid) + "\",";
  json += "\"rssi\":" + String(WiFi.RSSI()) + ",";
  json += "\"uptime_sec\":" + String(millis() / 1000) + ",";
  json += "\"server_host\":\"" + String(config.api_host) + "\"";
  json += "}";

  server.send(200, "application/json", json);

  if (!isConfigMode) {
    Serial.println(F("\n[PING] Ping diterima dari Dashboard Web!"));
    lcd.clear();
    lcd.setCursor(0, 0);
    lcd.print("Connected!");
    lcd.setCursor(0, 1);
    lcd.print("Web Terhubung");

    playBuzzerBeep(1);
    delay(2000);
    showStandby();
  }
}

void handleGetMode() {
  server.sendHeader("Access-Control-Allow-Origin", "*");
  server.sendHeader("Access-Control-Allow-Methods", "GET, POST, OPTIONS");
  server.sendHeader("Access-Control-Allow-Headers", "Content-Type");
  if (server.method() == HTTP_OPTIONS) { server.send(204); return; }

  String json = "{\"success\":true,\"app_mode\":\"" + currentAppMode + "\",\"ip\":\"" + WiFi.localIP().toString() + "\"}";
  server.send(200, "application/json", json);
}

void handleSetMode() {
  server.sendHeader("Access-Control-Allow-Origin", "*");
  server.sendHeader("Access-Control-Allow-Methods", "GET, POST, OPTIONS");
  server.sendHeader("Access-Control-Allow-Headers", "Content-Type");
  if (server.method() == HTTP_OPTIONS) { server.send(204); return; }

  String targetMode = "absen";
  if (server.hasArg("mode")) targetMode = server.arg("mode");
  setAppMode(targetMode);

  String json = "{\"success\":true,\"app_mode\":\"" + currentAppMode + "\",\"message\":\"Mode diubah ke " + currentAppMode + "\"}";
  server.send(200, "application/json", json);
}

// Pengalihan mode operasional: "absen" (Presensi) vs "regis" (Registrasi Kartu Baru)
void setAppMode(String newMode) {
  if (newMode == "regis") {
    currentAppMode = "regis";
    regisModeStartTime = millis();
    Serial.println(F("\n=============================================="));
    Serial.println(F("[MODE AKTIF: REGISTRASI KARTU BARU]"));
    Serial.println(F("Tempelkan kartu baru untuk mengirimkan UID ke web admin..."));
    Serial.println(F("=============================================="));
    lcd.clear();
    lcd.setCursor(0, 0);
    lcd.print("MODE REGISTRASI");
    lcd.setCursor(0, 1);
    lcd.print("Tempel Krtu Baru");
    playBuzzerBeep(1);
  } else {
    currentAppMode = "absen";
    Serial.println(F("\n=============================================="));
    Serial.println(F("[MODE AKTIF: SCAN ABSENSI SISWA]"));
    Serial.println(F("Siap membaca presensi harian..."));
    Serial.println(F("=============================================="));
    showStandby();
  }
}

void handleSwitchMode() {
  server.sendHeader("Access-Control-Allow-Origin", "*");
  server.sendHeader("Access-Control-Allow-Methods", "GET, POST, OPTIONS");
  server.sendHeader("Access-Control-Allow-Headers", "Content-Type");
  if (server.method() == HTTP_OPTIONS) { server.send(204); return; }

  String targetMode = "client";
  if (server.hasArg("mode")) targetMode = server.arg("mode");

  if (targetMode == "ap") {
    server.send(200, "application/json", "{\"success\":true,\"mode\":\"ap_sta\",\"message\":\"AP Mode aktif tanpa memutus WiFi\"}");
    delay(200);
    startConfigPortal(true);
  } else {
    server.send(200, "application/json", "{\"success\":true,\"mode\":\"client\",\"message\":\"Kembali ke Mode Client\"}");
    delay(200);
    if (isConfigMode) {
      stopConfigPortalKeepWifi();
    }
  }
}

// ================= MODALITAS PORTAL AKSES (DUAL AP+STA) =================
void startConfigPortal(bool keepWifi) {
  isConfigMode = true;
  apStartTime = millis();

  bool staConnected = (keepWifi && WiFi.status() == WL_CONNECTED);
  isApKeepWifi = staConnected;

  if (staConnected) {
    // Tetap terhubung ke WiFi router sambil membuka hotspot AP (tidak logout dari WiFi!)
    WiFi.mode(WIFI_AP_STA);
    delay(100);
  } else {
    WiFi.disconnect();
    delay(100);
    WiFi.mode(WIFI_AP);
    delay(100);
  }

  IPAddress apIP(192, 168, 4, 1);
  IPAddress netMsk(255, 255, 255, 0);
  WiFi.softAPConfig(apIP, apIP, netMsk);
  int apChannel = staConnected ? WiFi.channel() : 1;
  WiFi.softAP(AP_SSID, AP_PASS, apChannel, 0, 4);

  dnsServer.start(DNS_PORT, "*", apIP);

  server.on("/", handleRoot);
  server.on("/ping", handlePing);
  server.on("/status", handlePing);
  server.on("/switch_mode", handleSwitchMode);
  server.on("/set_mode", handleSetMode);
  server.on("/get_mode", handleGetMode);
  server.on("/save", HTTP_POST, handleSave);
  server.onNotFound([]() {
    if (server.hostHeader() != WiFi.localIP().toString()) {
      server.sendHeader("Location", "http://192.168.4.1/", true);
      server.send(302, "text/plain", "");
    } else {
      handleRoot();
    }
  });

  server.begin();

  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("AP: ESP-ABSENSI");
  lcd.setCursor(0, 1);
  lcd.print("PW: 12345678");

  Serial.println(staConnected
    ? F("\n[MODE AP+STA AKTIF] Hotspot terbuka TANPA memutus WiFi!")
    : F("\n[ACCESS POINT CONFIG AKTIF]"));
  Serial.println("SSID Hotspot : " + String(AP_SSID) + " | Pass: " + String(AP_PASS));
  Serial.print("IP Portal AP : ");
  Serial.println(WiFi.softAPIP());
  if (staConnected) {
    Serial.println("WiFi Client  : TETAP TERHUBUNG (" + WiFi.localIP().toString() + ")");
  }
}

void stopConfigPortalKeepWifi() {
  dnsServer.stop();
  WiFi.softAPdisconnect(true);
  isConfigMode = false;
  isApKeepWifi = false;

  if (WiFi.status() == WL_CONNECTED) {
    WiFi.mode(WIFI_STA);
    delay(100);
    Serial.println(F("\n[HOTSPOT AP DITUTUP] Kembali ke Mode Client murni (WiFi tetap terhubung)."));
    showStandby();
  } else {
    connectWiFi();
  }
}

void startLocalWebServer() {
  server.on("/", handleRoot);
  server.on("/ping", handlePing);
  server.on("/status", handlePing);
  server.on("/switch_mode", handleSwitchMode);
  server.on("/set_mode", handleSetMode);
  server.on("/get_mode", handleGetMode);
  server.on("/save", HTTP_POST, handleSave);
  server.begin();
  Serial.println("Web Config Server aktif di: http://" + WiFi.localIP().toString());
}

// ================= FUNGSI DISPLAY LCD =================
void initDisplay() {
  Wire.begin(I2C_SDA_PIN, I2C_SCL_PIN);
  Wire.setClock(100000);
  delay(100);

  byte detectedAddr = 0;
  Wire.beginTransmission(0x27);
  if (Wire.endTransmission() == 0) {
    detectedAddr = 0x27;
    activeLcd = &lcd27;
  } else {
    Wire.beginTransmission(0x3F);
    if (Wire.endTransmission() == 0) {
      detectedAddr = 0x3F;
      activeLcd = &lcd3F;
    }
  }

  if (detectedAddr != 0) {
    Serial.printf("[LCD I2C] Layar terdeteksi di alamat 0x%02X\n", detectedAddr);
  } else {
    Serial.println(F("[LCD I2C] Alamat 0x27/0x3F tidak merespon. Menggunakan default 0x27."));
    activeLcd = &lcd27;
  }

  activeLcd->init();
  activeLcd->backlight();
  activeLcd->clear();
  activeLcd->setCursor(0, 0);
  activeLcd->print("Absensi RFID MP3");
  activeLcd->setCursor(0, 1);
  activeLcd->print("Memulai Suara...");
  delay(500);
}

void showStandby() {
  lcd.clear();
  if (currentAppMode == "regis") {
    lcd.setCursor(0, 0);
    lcd.print("MODE REGISTRASI");
    lcd.setCursor(0, 1);
    lcd.print("Tempel Krtu Baru");
  } else if (webPingConnected) {
    lcd.setCursor(0, 0);
    lcd.print("Sistem Absensi");
    lcd.setCursor(0, 1);
    lcd.print("Tempelkan Kartu");
  } else {
    String ipStr = WiFi.localIP().toString();
    String line2 = (ipStr.length() <= 12) ? ("IP: " + ipStr) : (ipStr.length() <= 13 ? ("IP:" + ipStr) : ipStr);
    line2 = fitLcd16(line2);
    lcd.setCursor(0, 0);
    lcd.print("IP ESP (Client):");
    lcd.setCursor(0, 1);
    lcd.print(line2);
  }
}

String fitLcd16(String str) {
  str.trim();
  if (str.length() > 16) return str.substring(0, 16);
  return str;
}

String formatNamaLcd(String rawName) {
  rawName.trim();
  if (rawName.length() == 0) return "Siswa";
  if (rawName.length() <= 16) return rawName;

  int firstSpace = rawName.indexOf(' ');
  if (firstSpace > 0) {
    String firstWord = rawName.substring(0, firstSpace);
    String rest = rawName.substring(firstSpace + 1);
    rest.trim();
    String candidate = firstWord.substring(0, 1) + ". " + rest;
    if (candidate.length() <= 16) return candidate;

    int secondSpace = rest.indexOf(' ');
    if (secondSpace > 0) {
      String middleWord = rest.substring(0, secondSpace);
      String lastWord = rest.substring(secondSpace + 1);
      lastWord.trim();
      String cand2 = firstWord.substring(0, 1) + ". " + middleWord + " " + lastWord.substring(0, 1) + ".";
      if (cand2.length() <= 16) return cand2;
    }
    return candidate.substring(0, 16);
  }
  return rawName.substring(0, 16);
}

void displayError(String line1, String line2) {
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print(fitLcd16(line1));
  lcd.setCursor(0, 1);
  lcd.print(fitLcd16(line2));
}

void displayMessage(String line1, String line2) {
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print(fitLcd16(line1));
  lcd.setCursor(0, 1);
  lcd.print(fitLcd16(line2));
}

// ================= FUNGSI RFID =================
void initRFID() {
  SPI.begin();
  mfrc522.PCD_Init();
}

String readCardUID() {
  if (!mfrc522.PICC_IsNewCardPresent() || !mfrc522.PICC_ReadCardSerial()) {
    return "";
  }

  displayMessage("Kartu Terdeteksi", "Membaca UID...");
  delay(150);

  String uidString = "";
  for (byte i = 0; i < mfrc522.uid.size; i++) {
    uidString += String(mfrc522.uid.uidByte[i] < 0x10 ? "0" : "");
    uidString += String(mfrc522.uid.uidByte[i], HEX);
  }
  uidString.toUpperCase();

  mfrc522.PICC_HaltA();
  mfrc522.PCD_StopCrypto1();

  return uidString;
}

// ================= FUNGSI JARINGAN =================
void connectWiFi() {
  displayMessage("Koneksi WiFi...", String(config.wifi_ssid).substring(0, 16));

  WiFi.mode(WIFI_STA);
  WiFi.setSleepMode(WIFI_NONE_SLEEP);
  delay(100);

  if (WiFi.status() != WL_CONNECTED || WiFi.SSID() != String(config.wifi_ssid)) {
    WiFi.begin(config.wifi_ssid, config.wifi_pass);
  }
  WiFi.setAutoReconnect(true);

  int attempts = 0;
  while (WiFi.status() != WL_CONNECTED && attempts < 40) {
    delay(500);
    attempts++;
    Serial.print(".");
    handleSerialCommands();
  }

  if (WiFi.status() == WL_CONNECTED) {
    webPingConnected = false;
    WiFi.setSleepMode(WIFI_NONE_SLEEP);
    String ipStr = WiFi.localIP().toString();
    String line2 = (ipStr.length() <= 12) ? ("IP: " + ipStr) : (ipStr.length() <= 13 ? ("IP:" + ipStr) : ipStr);

    Serial.println("\n[WiFi] Connected! IP: " + ipStr);
    startLocalWebServer();

    lcd.clear();
    lcd.setCursor(0, 0);
    lcd.print("WiFi Terhubung!");
    lcd.setCursor(0, 1);
    lcd.print(line2);
    delay(2000);

    // Kirim heartbeat awal setelah menampilkan IP 2 detik agar status mode langsung sinkron
    handleHeartbeat();
    if (!isConfigMode) {
      showStandby();
    }
  } else {
    displayError("Gagal WiFi", "Mode AP (5 Menit)");
    Serial.println(F("\nGagal terhubung. Beralih ke Mode AP..."));
    delay(1500);
    startConfigPortal(false);
  }
}

void checkWiFiConnection() {
  if (WiFi.status() != WL_CONNECTED) {
    static unsigned long lastReconnectAttempt = 0;
    unsigned long now = millis();
    if (now - lastReconnectAttempt >= 5000) {
      lastReconnectAttempt = now;
      Serial.println("[WiFi] Reconnecting ke " + String(config.wifi_ssid) + "...");
      WiFi.reconnect();
    }
  }
}

String extractJsonValue(String json, String key) {
  int startIndex = json.indexOf(key);
  if (startIndex >= 0) {
    int valueStart = startIndex + key.length();
    int endQuote = json.indexOf("\"", valueStart);
    if (endQuote > valueStart) {
      String val = json.substring(valueStart, endQuote);
      val.replace("\\/", "/");
      return val;
    }
  }
  return "";
}

void handleHeartbeat() {
  if (WiFi.status() == WL_CONNECTED) {
    unsigned long currentMillis = millis();
    if (currentMillis - lastHeartbeat >= heartbeatInterval || lastHeartbeat == 0) {
      String endpoint = getHeartbeatEndpoint();
      String wifiModeStr = isConfigMode ? (WiFi.status() == WL_CONNECTED ? "ap_sta" : "ap") : "client";
      String payload = "{\"device_code\":\"" + String(DEVICE_CODE) + "\",\"ip_address\":\"" + WiFi.localIP().toString() + "\",\"wifi_ssid\":\"" + String(config.wifi_ssid) + "\",\"wifi_mode\":\"" + wifiModeStr + "\"}";
      String resp = "";

      int httpResponseCode = sendHttpPostJson(endpoint, payload, 12000, resp);
      lastHeartbeat = millis();

      if (httpResponseCode == 200) {
        Serial.println("[HEARTBEAT OK] 200 -> " + endpoint);
        bool firstCloudConnect = !webPingConnected;
        webPingConnected = true;

        bool modeUpdated = false;
        // Sinkronisasi otomatis mode dari server web dashboard
        if (resp.indexOf("\"app_mode\":\"regis\"") > 0) {
          if (currentAppMode != "regis") {
            setAppMode("regis");
            modeUpdated = true;
          }
        } else if (resp.indexOf("\"app_mode\":\"absen\"") > 0) {
          if (currentAppMode != "absen") {
            setAppMode("absen");
            modeUpdated = true;
          }
        }

        // Konfirmasi ping dari dashboard Cloud -> tampilkan "Connected! Web Terhubung" di LCD
        if (resp.indexOf("\"ping_ack\":true") > 0) {
          Serial.println(F("[PING CLOUD ACK] Ping dari Dashboard Web diterima!"));
          if (!isConfigMode) {
            lcd.clear();
            lcd.setCursor(0, 0);
            lcd.print("Connected!");
            lcd.setCursor(0, 1);
            lcd.print("Web Terhubung");
            playBuzzerBeep(1);
            delay(1500);
            showStandby();
          }
        } else if (firstCloudConnect && !modeUpdated && !isConfigMode) {
          showStandby();
        }

        // Perintah remote buka/tutup Hotspot AP dari dashboard web tanpa memutus WiFi (AP+STA)
        if (resp.indexOf("\"switch_net_mode\":\"ap\"") > 0) {
          if (!isConfigMode) startConfigPortal(true);
        } else if (resp.indexOf("\"switch_net_mode\":\"client\"") > 0) {
          if (isConfigMode) stopConfigPortalKeepWifi();
        }

        // Cek jika server mengirim pembaruan konfigurasi jarak jauh (Remote OTA Config)
        if (resp.indexOf("\"config_update\"") > 0) {
          String newSsid = extractJsonValue(resp, "\"wifi_ssid\":\"");
          String newPass = extractJsonValue(resp, "\"wifi_pass\":\"");
          String newHost = extractJsonValue(resp, "\"api_host\":\"");

          bool changed = false;
          if (newSsid.length() > 0 && newSsid != String(config.wifi_ssid)) {
            strncpy(config.wifi_ssid, newSsid.c_str(), sizeof(config.wifi_ssid));
            config.wifi_ssid[sizeof(config.wifi_ssid) - 1] = '\0';
            changed = true;
          }
          if (newPass.length() > 0) {
            strncpy(config.wifi_pass, newPass.c_str(), sizeof(config.wifi_pass));
            config.wifi_pass[sizeof(config.wifi_pass) - 1] = '\0';
            changed = true;
          }
          if (newHost.length() > 0) {
            newHost = sanitizeHost(newHost);
            if (newHost != String(config.api_host)) {
              strncpy(config.api_host, newHost.c_str(), sizeof(config.api_host));
              config.api_host[sizeof(config.api_host) - 1] = '\0';
              changed = true;
            }
          }

          if (changed) {
            strncpy(config.magic, "ABS2", sizeof(config.magic));
            config.magic[sizeof(config.magic) - 1] = '\0';
            saveConfig();
            displayMessage("Config Sync ACC!", "Restarting...");
            Serial.println(F("\n[REMOTE OTA CONFIG] Pembaruan jaringan/host diterima dari dashboard!"));
            delay(1500);
            ESP.restart();
          }
        }
      } else {
        Serial.printf("[HEARTBEAT GAGAL] HTTP %d -> %s | Resp: %s\n",
                      httpResponseCode, endpoint.c_str(),
                      resp.length() > 0 ? resp.substring(0, 120).c_str() : "(kosong)");
      }
    }
  }
}

// ================= HANDLER RESPON ABSENSI & PEMUTAR SUARA MP3 =================
void handleApiResponse(int httpResponseCode, String response) {
  webPingConnected = true;

  if (httpResponseCode == 200) {
    // Mode Registrasi kartu di web admin
    if (response.indexOf("\"code\":\"mode_regis\"") > 0) {
      String uidVal = extractJsonValue(response, "\"uid\":\"");
      displayMessage("Kartu Terdeteksi", ("UID:" + uidVal));
      playAudioHadir();
      delay(2000);
      return;
    }

    if (response.indexOf("\"success\":true") > 0) {
      String nama = extractJsonValue(response, "\"nama\":\"");
      String code = extractJsonValue(response, "\"code\":\"");
      String attStatus = extractJsonValue(response, "\"att_status\":\"");
      String timeVal = extractJsonValue(response, "\"time\":\"");
      if (timeVal.length() > 5) timeVal = timeVal.substring(0, 5);
      String shortName = (nama != "") ? formatNamaLcd(nama) : "Siswa";

      // ================= KONDISI 2: SI A SCAN LAGI KEDUA KALI (SUDAH ABSEN) =================
      // Terpicu jika si A scan lagi saat belum jam pulang (early_leave) atau ada riwayat masuk sebelumnya
      if (code == "early_leave" || response.indexOf("Sudah Masuk") >= 0 || response.indexOf("sudah absen") >= 0) {
        displayMessage(shortName, "Sudah Absen!");
        Serial.printf("[RESPON 2] %s scan lagi kedua kali (Sudah Absen) -> Memutar 0002.mp3\n", shortName.c_str());
        playAudioSudahAbsen(); // Menjalankan 0002.mp3
      } 
      else if (code == "check_out") {
        displayMessage("Sukses Pulang", shortName);
        Serial.printf("[RESPON 1] %s absen pulang berhasil -> Memutar 0001.mp3\n", shortName.c_str());
        playAudioHadir(); // Menjalankan 0001.mp3
      } 
      // ================= KONDISI 1: SI A ABSEN MASUK PERTAMA KALI (BERHASIL) =================
      else {
        String line2 = (attStatus != "") ? (attStatus + (timeVal != "" ? (" " + timeVal) : "")) : "Tercatat Masuk";
        displayMessage(shortName, line2);
        Serial.printf("[RESPON 1] %s absen masuk BERHASIL (%s) -> Memutar 0001.mp3\n", shortName.c_str(), line2.c_str());
        playAudioHadir(); // Menjalankan 0001.mp3
      }
    } else {
      displayError("Gagal Absen", "Respon Invalid");
      playAudioError();
    }
  } 
  // ================= KONDISI 2: SUDAH ABSEN HARI INI (HTTP 409 CONFLICT) =================
  else if (httpResponseCode == 409) {
    displayError("Sudah Absen", "Tdk Perlu Scan");
    Serial.println(F("[RESPON 2] HTTP 409: Sudah Absen Hari Ini -> Memutar 0002.mp3"));
    playAudioSudahAbsen(); // Menjalankan 0002.mp3
  } 
  // ================= KONDISI 3: KARTU LAIN BELUM DIDAFTARKAN (HTTP 404 NOT FOUND) =================
  else if (httpResponseCode == 404) {
    String uidVal = extractJsonValue(response, "\"uid\":\"");
    displayError("Tdk Terdaftar", uidVal != "" ? ("UID:" + uidVal) : "Kartu Baru");
    Serial.printf("[RESPON 3] HTTP 404: Kartu RFID (%s) belum didaftarkan! -> Memutar 0003.mp3\n", uidVal.c_str());
    playAudioKartuTidakTerdaftar(); // Menjalankan 0003.mp3
  } 
  else if (httpResponseCode == 422) {
    if (response.indexOf("IZIN") >= 0 || response.indexOf("izin") >= 0) {
      displayError("Tercatat Izin", "Tdk Perlu Tap");
    } else if (response.indexOf("SAKIT") >= 0 || response.indexOf("sakit") >= 0) {
      displayError("Tercatat Sakit", "Tdk Perlu Tap");
    } else {
      displayError("Sedang Izin/Skt", "Tdk Perlu Tap");
    }
    playAudioError();
  } else if (httpResponseCode == 403) {
    displayError("Akses Ditolak", "Alat Nonaktif");
    playAudioError();
  } else if (httpResponseCode == 401) {
    displayError("API Key Salah", "Cek Konfigurasi");
    playAudioError();
  } else if (httpResponseCode == 400) {
    if (response.indexOf("Jadwal") >= 0 || response.indexOf("jadwal") >= 0) {
      displayError("Jadwal Tdk Ada", "Hari Libur");
    } else if (response.indexOf("Belum") >= 0 || response.indexOf("too_early") >= 0) {
      displayError("Belum Jam Masuk", "Tunggu Jadwal");
    } else {
      displayError("Jadwal Tdk Ada", "Tidak Ada Jadwal");
    }
    playAudioError();
  } else {
    displayError("Server Error", "Kode: " + String(httpResponseCode));
    playAudioError();
  }
}

// ================= PROSES REGISTRASI KARTU BARU (MODE REGISTRASI) =================
void processRegistration(String uidString) {
  displayMessage("Membaca Kartu...", ("UID:" + uidString).substring(0, 16));

  if (WiFi.status() != WL_CONNECTED) {
    displayError("WiFi Terputus", "Koneksi Ulang..");
    playAudioError();
    return;
  }

  String payload = "{\"device_code\":\"" + String(DEVICE_CODE) + "\",\"rfid_uid\":\"" + uidString + "\"}";
  String response = "";
  int httpResponseCode = sendHttpPostJson(getCheckEndpoint(), payload, 8000, response);

  if (httpResponseCode > 0) {
    Serial.println("[REGIS SCAN] Respon: " + String(httpResponseCode) + " -> " + response);
    
    // Tampilkan nomor UID di layar LCD
    displayMessage("UID Terdeteksi!", ("UID: " + uidString).substring(0, 16));
    playAudioHadir(); // Suara konfirmasi berhasil membaca
    delay(2000);
  } else {
    displayError("Gagal Hubung", "Cek Server/Host");
    playAudioError();
  }

  delay(1000);
}

// ================= PROSES SCAN ABSENSI SISWA (MODE ABSENSI) =================
void processAttendance(String uidString) {
  displayMessage("Memproses...", "");

  if (WiFi.status() != WL_CONNECTED) {
    displayError("WiFi Terputus", "Koneksi Ulang..");
    playAudioError();
    return;
  }

  String payload = "{\"device_code\":\"" + String(DEVICE_CODE) + "\",\"rfid_uid\":\"" + uidString + "\"}";
  String response = "";
  int httpResponseCode = sendHttpPostJson(getApiEndpoint(), payload, 15000, response);

  if (httpResponseCode > 0) {
    handleApiResponse(httpResponseCode, response);
  } else {
    Serial.printf("[ATTENDANCE] Error HTTP: %d\n", httpResponseCode);
    displayError("Gagal Hubung", "Cek Server/Host");
    playAudioError();
  }

  delay(2500); // Jeda agar suara MP3 selesai diputar sebelum kembali ke standby
}

// ================= SERIAL COMMAND INTERFACE =================
void handleSerialCommands() {
  if (Serial.available() > 0) {
    String cmd = Serial.readStringUntil('\n');
    cmd.trim();
    if (cmd.length() == 0) return;

    if (cmd == "PING") {
      Serial.println(F("PONG:ESP_READY"));
      return;
    }
    // Perintah ubah mode via Serial Monitor
    if (cmd == "REGIS" || cmd == "MODE_REGIS") {
      setAppMode("regis");
      return;
    }
    if (cmd == "ABSEN" || cmd == "MODE_ABSEN") {
      setAppMode("absen");
      return;
    }
    if (cmd == "AP" || cmd == "MODE_AP") {
      startConfigPortal(true);
      return;
    }
    if (cmd == "CLIENT" || cmd == "MODE_CLIENT") {
      if (isConfigMode) stopConfigPortalKeepWifi();
      else Serial.println(F("[INFO] ESP sudah dalam Mode Client."));
      return;
    }
    // Perintah uji coba pemutar suara
    if (cmd == "TEST_AUDIO_1") {
      Serial.println(F("Testing 0001.mp3 (Hadir Berhasil)..."));
      playAudioHadir();
      return;
    }
    if (cmd == "TEST_AUDIO_2") {
      Serial.println(F("Testing 0002.mp3 (Sudah Absen)..."));
      playAudioSudahAbsen();
      return;
    }
    if (cmd == "TEST_AUDIO_3") {
      Serial.println(F("Testing 0003.mp3 (Kartu Belum Terdaftar)..."));
      playAudioKartuTidakTerdaftar();
      return;
    }
    if (cmd == "TEST_PLAY_RAW_1") {
      Serial.println(F("Testing myDFPlayer.play(1) langsung berdasarkan urutan file di MicroSD..."));
      myDFPlayer.volume(audioVolume);
      delay(40);
      myDFPlayer.play(1);
      return;
    }
    if (cmd.startsWith("AUDIO_MODE ")) {
      int m = cmd.substring(11).toInt();
      if (m >= 1 && m <= 3) {
        audioPlayMode = m;
        Serial.printf("OK:AUDIO_PLAY_MODE=%d (1=folder 01, 2=folder MP3, 3=urut global/mp3absensi)\n", audioPlayMode);
      }
      return;
    }
    if (cmd == "GET_INFO") {
      Serial.println("INFO:{\"ssid\":\"" + String(config.wifi_ssid) + "\",\"host\":\"" + String(config.api_host) + "\",\"heartbeat\":\"" + getHeartbeatEndpoint() + "\",\"mode\":\"" + currentAppMode + "\",\"audio_mp3\":\"" + String(dfPlayerReady ? "ready" : "offline") + "\"}");
      return;
    }
    if (cmd.startsWith("HOST ")) {
      String newHost = sanitizeHost(cmd.substring(5));
      strncpy(config.api_host, newHost.c_str(), sizeof(config.api_host));
      config.api_host[sizeof(config.api_host) - 1] = '\0';
      saveConfig();
      Serial.println("OK:HOST_DISIMPAN -> " + String(config.api_host));
      Serial.println("Heartbeat baru: " + getHeartbeatEndpoint());
      lastHeartbeat = 0; // Kirim heartbeat langsung dengan host baru
      return;
    }
    if (cmd.startsWith("CONFIG:") || cmd.startsWith("{")) {
      String json = cmd.startsWith("CONFIG:") ? cmd.substring(7) : cmd;
      String newSsid = extractJsonValue(json, "\"wifi_ssid\":\"");
      if (newSsid.length() == 0) newSsid = extractJsonValue(json, "\"ssid\":\"");
      String newPass = extractJsonValue(json, "\"wifi_pass\":\"");
      if (newPass.length() == 0) newPass = extractJsonValue(json, "\"pass\":\"");
      String newHost = extractJsonValue(json, "\"api_host\":\"");
      if (newHost.length() == 0) newHost = extractJsonValue(json, "\"host\":\"");

      newSsid.trim();
      newPass.trim();
      newHost.trim();
      if (newSsid.length() == 0) newSsid = String(config.wifi_ssid);
      if (newHost.length() == 0) newHost = String(config.api_host);
      else newHost = sanitizeHost(newHost);

      if (newSsid.length() > 0) {
        strncpy(config.magic, "ABS2", sizeof(config.magic));
        config.magic[sizeof(config.magic) - 1] = '\0';
        strncpy(config.wifi_ssid, newSsid.c_str(), sizeof(config.wifi_ssid));
        config.wifi_ssid[sizeof(config.wifi_ssid) - 1] = '\0';
        if (newPass.length() > 0) {
          strncpy(config.wifi_pass, newPass.c_str(), sizeof(config.wifi_pass));
          config.wifi_pass[sizeof(config.wifi_pass) - 1] = '\0';
        }
        strncpy(config.api_host, newHost.c_str(), sizeof(config.api_host));
        config.api_host[sizeof(config.api_host) - 1] = '\0';
        saveConfig();
        Serial.println(F("OK:CONFIG_APPLIED"));
        delay(1200);
        ESP.restart();
      }
      return;
    }
  }
}

// Cek tombol fisik pergantian mode (jika dipasang)
void checkButtonMode() {
  if (BUTTON_MODE_PIN >= 0) {
    static unsigned long lastBtnPress = 0;
    if (digitalRead(BUTTON_MODE_PIN) == LOW && (millis() - lastBtnPress > 500)) {
      lastBtnPress = millis();
      if (currentAppMode == "absen") {
        setAppMode("regis");
      } else {
        setAppMode("absen");
      }
    }
  }
}

// ================= SETUP & LOOP =================
void setup() {
  Serial.begin(115200);
  Serial.println(F("\n=============================================="));
  Serial.println(F("ALAT ABSENSI & REGISTRASI RFID + AUDIO MP3"));
  Serial.println(F("SMK NU Wargabinangun (All-in-One Dual Mode)"));
  Serial.println(F("=============================================="));

  if (BUTTON_MODE_PIN >= 0) {
    pinMode(BUTTON_MODE_PIN, INPUT_PULLUP);
  }

  initDisplay();
  initAudioPlayer();
  initRFID();

  loadConfig();

  displayMessage("Absensi RFID", "Memulai...");
  delay(1000);

  connectWiFi();
}

void loop() {
  handleSerialCommands();
  checkButtonMode();

  if (isConfigMode) {
    dnsServer.processNextRequest();
    server.handleClient();

    if (millis() - apStartTime >= AP_TIMEOUT_MS) {
      Serial.println(F("\n[AP TIMEOUT 5 MENIT] Menutup Hotspot AP..."));
      stopConfigPortalKeepWifi();
    }

    // Jika WiFi masih terhubung (Mode AP+STA), tetap lanjutkan heartbeat & scan RFID di loop!
    if (!(isApKeepWifi && WiFi.status() == WL_CONNECTED)) {
      return;
    }
  } else {
    server.handleClient();
  }

  // Mode Registrasi auto-revert ke Mode Absensi setelah 5 menit tidak ada aktivitas
  if (currentAppMode == "regis" && (millis() - regisModeStartTime >= REGIS_TIMEOUT_MS)) {
    Serial.println(F("\n[REGIS TIMEOUT 5 MENIT] Waktu habis, kembali otomatis ke Mode Absensi..."));
    setAppMode("absen");
  }

  checkWiFiConnection();
  handleHeartbeat();

  String uid = readCardUID();
  if (uid != "") {
    webPingConnected = true;
    
    // ================= DUAL MODE: EKSEKUSI SESUAI MODE AKTIF =================
    if (currentAppMode == "regis") {
      // MODE REGISTRASI: Membaca kartu baru dan mengirim UID ke server
      processRegistration(uid);
    } else {
      // MODE SCAN ABSENSI: Memproses presensi dan memutar suara 0001, 0002, atau 0003
      processAttendance(uid);
    }
    showStandby();
  }
}
