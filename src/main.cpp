#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <cstdarg>
#include "driver/gpio.h"
#include "esp_sleep.h"
#include "esp_timer.h"

enum class Mode : uint8_t { REALTIME, LIGHT_SLEEP, DEEP_SLEEP };

namespace Config {
constexpr uint32_t CPU_FREQ_MHZ = 80;
constexpr uint32_t SERIAL_BAUD = 115200;
constexpr char WIFI_SSID[] = "NodeLevelAir";
constexpr char WIFI_PASS[] = "sakahebat93";

constexpr uint8_t BOOT_PIN = 0;
constexpr uint8_t TRIG_PIN = 4;
constexpr uint8_t ECHO_PIN = 5;

constexpr float JARAK_DASAR_CM = 15.0f;
constexpr float JARAK_PENUH_CM = 2.0f;
constexpr float MIN_VALID_CM = 2.0f;
constexpr float MAX_VALID_CM = 400.0f;
constexpr float SUARA_CM_PER_US = 0.0343f;

constexpr uint8_t JUMLAH_PING = 5;
constexpr uint64_t ECHO_IDLE_US = 5000ULL;
constexpr uint64_t ECHO_TIMEOUT_US = 30000ULL;
constexpr uint64_t LIGHT_SLEEP_US = 60000ULL;
constexpr uint64_t LIGHT_HOLD_US = 5000000ULL;
constexpr uint64_t DEEP_SLEEP_US = 120000000ULL;
constexpr uint32_t REALTIME_MS = 1000;
constexpr uint32_t WIFI_LIGHT_MS = 5000;
constexpr uint32_t WIFI_DEEP_MS = 8000;
constexpr uint32_t TRANSISI_MS = 3000;
constexpr uint32_t DEBOUNCE_MS = 40;
constexpr size_t LOG_MAX_LEN = 1800;
}

RTC_DATA_ATTR Mode g_mode = Mode::REALTIME;
RTC_DATA_ATTR uint32_t g_siklus = 0;

WebServer g_server(80);
bool g_wifiAktif = false;
bool g_routesSiap = false;
bool g_modePending = false;
Mode g_modeBerikut = Mode::REALTIME;
String g_log;

struct HasilUkur {
  float pingCm[Config::JUMLAH_PING];
  uint8_t valid;
  float jarakCm;
  float tinggiCm;
  float persen;
  uint64_t aktifUs;
  uint64_t sleepUs;
};

static const char HTML_INDEX[] PROGMEM = R"rawliteral(<!DOCTYPE html><html lang="id"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><title>ESP32-S3 Wireless Serial</title><style>body{margin:0;background:#0f172a;color:#e2e8f0;font-family:Consolas,monospace;display:flex;flex-direction:column;height:100vh}header{padding:10px 14px;background:#1e293b;display:flex;flex-wrap:wrap;gap:8px;justify-content:space-between;align-items:center;border-bottom:1px solid #334155}.ctrl{display:flex;flex-wrap:wrap;gap:6px;align-items:center}.b{padding:3px 9px;border-radius:10px;font-size:12px;background:#065f46;color:#a7f3d0}.off{background:#7f1d1d;color:#fecaca}button{background:#334155;color:#f8fafc;border:1px solid #475569;padding:5px 10px;border-radius:6px;cursor:pointer;font:12px inherit}.rt{border-color:#0284c7;color:#7dd3fc}.ls{border-color:#0d9488;color:#5eead4}.ds{border-color:#d97706;color:#fcd34d}pre{flex:1;margin:0;padding:12px 14px;overflow-y:auto;white-space:pre-wrap;font-size:13px;line-height:1.45}</style></head><body><header><b>ESP32-S3 Wireless Serial</b><div class="ctrl"><span id="st" class="b">ONLINE</span><button class="rt" onclick="m('realtime')">Realtime</button><button class="ls" onclick="m('light')">Light-Sleep</button><button class="ds" onclick="m('deep')">Deep-Sleep</button><button onclick="clr()">Clear</button></div></header><pre id="log">Menghubungkan...</pre><script>const l=document.getElementById('log'),s=document.getElementById('st');let prev='';async function poll(){try{const r=await fetch('/log',{cache:'no-store'});if(!r.ok)throw 0;const t=await r.text();s.textContent='ONLINE';s.className='b';if(t!==prev){prev=t;l.textContent=t||'(kosong)';l.scrollTop=l.scrollHeight}}catch{s.textContent='OFFLINE / SLEEP';s.className='b off'}}async function m(x){await fetch('/mode?set='+x,{method:'POST'});setTimeout(poll,250)}async function clr(){await fetch('/clear',{method:'POST'});prev='';l.textContent='(kosong)'}poll();setInterval(poll,1000);</script></body></html>)rawliteral";

void logPrintf(const char* fmt, ...) {
  char buf[256];
  va_list args;
  va_start(args, fmt);
  vsnprintf(buf, sizeof(buf), fmt, args);
  va_end(args);

  Serial.print(buf);
  g_log += buf;
  if (g_log.length() > Config::LOG_MAX_LEN) {
    g_log.remove(0, g_log.length() - Config::LOG_MAX_LEN);
  }
}

void nyalakanWifi() {
  if (g_wifiAktif) return;
  WiFi.mode(WIFI_AP);
  WiFi.softAP(Config::WIFI_SSID, Config::WIFI_PASS);

  if (!g_routesSiap) {
    g_server.on("/", HTTP_GET, []() { g_server.send_P(200, "text/html", HTML_INDEX); });
    g_server.on("/log", HTTP_GET, []() { g_server.send(200, "text/plain", g_log); });
    g_server.on("/clear", HTTP_POST, []() {
      g_log = "";
      g_server.send(200, "text/plain", "OK");
    });
    g_server.on("/mode", HTTP_POST, []() {
      const String s = g_server.arg("set");
      if (s == "realtime") g_modeBerikut = Mode::REALTIME;
      else if (s == "light") g_modeBerikut = Mode::LIGHT_SLEEP;
      else if (s == "deep") g_modeBerikut = Mode::DEEP_SLEEP;
      if (s == "realtime" || s == "light" || s == "deep") g_modePending = true;
      g_server.send(200, "text/plain", "OK");
    });
    g_routesSiap = true;
  }

  g_server.begin();
  g_wifiAktif = true;
}

void matikanWifi() {
  if (!g_wifiAktif) return;
  g_server.stop();
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_OFF);
  g_wifiAktif = false;
}

bool tombolBootDitekan() {
  if (digitalRead(Config::BOOT_PIN) != LOW) return false;
  delay(Config::DEBOUNCE_MS);
  if (digitalRead(Config::BOOT_PIN) != LOW) return false;
  while (digitalRead(Config::BOOT_PIN) == LOW) {
    if (g_wifiAktif) g_server.handleClient();
    delay(10);
  }
  delay(Config::DEBOUNCE_MS);
  return true;
}

bool tungguDanCekPindah(uint32_t durasiMs, bool cekBoot, Mode targetBoot) {
  const uint32_t mulai = millis();
  while (millis() - mulai < durasiMs) {
    if (g_wifiAktif) g_server.handleClient();
    if (g_modePending) {
      g_mode = g_modeBerikut;
      g_siklus = 0;
      g_modePending = false;
      return true;
    }
    if (cekBoot && tombolBootDitekan()) {
      g_mode = targetBoot;
      g_siklus = 0;
      return true;
    }
    delay(10);
  }
  return false;
}

bool tungguLevelPin(uint8_t pin, uint8_t level, uint64_t timeoutUs) {
  const int64_t t0 = esp_timer_get_time();
  while (digitalRead(pin) != level) {
    if (static_cast<uint64_t>(esp_timer_get_time() - t0) > timeoutUs) return false;
  }
  return true;
}

float bacaJarakCm() {
  if (!tungguLevelPin(Config::ECHO_PIN, LOW, Config::ECHO_IDLE_US)) return -1.0f;

  digitalWrite(Config::TRIG_PIN, LOW);
  delayMicroseconds(2);
  digitalWrite(Config::TRIG_PIN, HIGH);
  delayMicroseconds(10);
  digitalWrite(Config::TRIG_PIN, LOW);

  if (!tungguLevelPin(Config::ECHO_PIN, HIGH, Config::ECHO_TIMEOUT_US)) return -1.0f;
  const int64_t tStart = esp_timer_get_time();
  if (!tungguLevelPin(Config::ECHO_PIN, LOW, Config::ECHO_TIMEOUT_US)) return -1.0f;
  const int64_t durasiUs = esp_timer_get_time() - tStart;

  const float jarak = (static_cast<float>(durasiUs) * Config::SUARA_CM_PER_US) / 2.0f;
  return (jarak >= Config::MIN_VALID_CM && jarak <= Config::MAX_VALID_CM) ? jarak : -1.0f;
}

float hitungMedian(float* a, uint8_t n) {
  for (uint8_t i = 1; i < n; i++) {
    const float key = a[i];
    int8_t j = static_cast<int8_t>(i) - 1;
    while (j >= 0 && a[j] > key) {
      a[j + 1] = a[j];
      j--;
    }
    a[j + 1] = key;
  }
  return (n % 2 == 0) ? (a[n / 2 - 1] + a[n / 2]) / 2.0f : a[n / 2];
}

void masukLightSleep(uint64_t us) {
  esp_sleep_enable_timer_wakeup(us);
  esp_light_sleep_start();
}

void masukDeepSleep(uint64_t us) {
  logPrintf("Masuk deep-sleep %llu detik...\n\n", static_cast<unsigned long long>(us / 1000000ULL));
  tungguDanCekPindah(200, false, Mode::REALTIME);
  Serial.flush();
  matikanWifi();

  digitalWrite(Config::TRIG_PIN, LOW);
  gpio_hold_en(static_cast<gpio_num_t>(Config::TRIG_PIN));
  gpio_deep_sleep_hold_en();

  esp_sleep_enable_timer_wakeup(us);
  esp_deep_sleep_start();
}

HasilUkur ukurLevelAir(bool pakaiLightSleep) {
  HasilUkur h = {};
  float valid[Config::JUMLAH_PING] = {};
  const int64_t tSiklus = esp_timer_get_time();

  for (uint8_t i = 0; i < Config::JUMLAH_PING; i++) {
    h.pingCm[i] = bacaJarakCm();
    if (h.pingCm[i] > 0.0f) valid[h.valid++] = h.pingCm[i];

    if (i < Config::JUMLAH_PING - 1) {
      const int64_t t0 = esp_timer_get_time();
      if (pakaiLightSleep) masukLightSleep(Config::LIGHT_SLEEP_US);
      else tungguDanCekPindah(static_cast<uint32_t>(Config::LIGHT_SLEEP_US / 1000ULL), false, Mode::REALTIME);
      const int64_t dt = esp_timer_get_time() - t0;
      if (dt > 0) h.sleepUs += static_cast<uint64_t>(dt);
    }
  }

  if (h.valid > 0) {
    h.jarakCm = hitungMedian(valid, h.valid);
    const float tinggiMaks = Config::JARAK_DASAR_CM - Config::JARAK_PENUH_CM;
    h.tinggiCm = constrain(Config::JARAK_DASAR_CM - h.jarakCm, 0.0f, tinggiMaks);
    h.persen = (h.tinggiCm / tinggiMaks) * 100.0f;
  }

  const int64_t totalUs = esp_timer_get_time() - tSiklus;
  if (totalUs > 0 && static_cast<uint64_t>(totalUs) > h.sleepUs) {
    h.aktifUs = static_cast<uint64_t>(totalUs) - h.sleepUs;
  }
  return h;
}

void cetakHasil(const HasilUkur& h, esp_sleep_wakeup_cause_t cause, bool pakaiLightSleep) {
  const char* modeStr = (g_mode == Mode::REALTIME) ? "REALTIME" : (g_mode == Mode::LIGHT_SLEEP ? "LIGHT-SLEEP" : "DEEP-SLEEP");
  const char* wakeStr = (cause == ESP_SLEEP_WAKEUP_TIMER) ? "Deep-Sleep Timer" : "Power-On / Reset";

  logPrintf("\n=== Siklus #%lu | %s | Wakeup: %s | CPU: %lu MHz ===\n",
            static_cast<unsigned long>(g_siklus), modeStr, wakeStr, static_cast<unsigned long>(getCpuFrequencyMhz()));

  for (uint8_t i = 0; i < Config::JUMLAH_PING; i++) {
    if (h.pingCm[i] > 0.0f) logPrintf("  Ping %u: %.2f cm\n", i + 1, h.pingCm[i]);
    else logPrintf("  Ping %u: Timeout / di luar rentang\n", i + 1);
  }

  if (h.valid > 0) {
    logPrintf("Median jarak ke permukaan : %.2f cm (%u/%u valid)\n", h.jarakCm, h.valid, Config::JUMLAH_PING);
    logPrintf("Estimasi tinggi air       : %.2f cm (%.1f%%)\n", h.tinggiCm, h.persen);
  } else {
    logPrintf("Semua ping gagal terbaca. Cek wiring sensor (TRIG=4, ECHO=5, VCC, GND).\n");
  }

  logPrintf("Durasi fase               : Aktif %.2f ms | %s %.2f ms | Deep-Sleep %llu s\n",
            static_cast<double>(h.aktifUs) / 1000.0,
            pakaiLightSleep ? "Light-Sleep" : "Jeda AP",
            static_cast<double>(h.sleepUs) / 1000.0,
            static_cast<unsigned long long>(Config::DEEP_SLEEP_US / 1000000ULL));
}

void setup() {
  setCpuFrequencyMhz(Config::CPU_FREQ_MHZ);
  pinMode(Config::TRIG_PIN, OUTPUT);
  digitalWrite(Config::TRIG_PIN, LOW);
  gpio_hold_dis(static_cast<gpio_num_t>(Config::TRIG_PIN));
  pinMode(Config::ECHO_PIN, INPUT);
  pinMode(Config::BOOT_PIN, INPUT_PULLUP);

  g_log.reserve(Config::LOG_MAX_LEN + 256);
  Serial.begin(Config::SERIAL_BAUD);

  const esp_sleep_wakeup_cause_t cause = esp_sleep_get_wakeup_cause();
  if (cause != ESP_SLEEP_WAKEUP_TIMER) {
    g_mode = Mode::REALTIME;
    g_siklus = 0;
  }

  if (g_mode == Mode::DEEP_SLEEP) {
    g_siklus++;
    const HasilUkur h = ukurLevelAir(true);
    nyalakanWifi();
    cetakHasil(h, cause, true);
    logPrintf("[INFO] Jendela 8 detik aktif sebelum Deep-Sleep 120 dtk (RST -> Realtime).\n");
    if (!tungguDanCekPindah(Config::WIFI_DEEP_MS, false, Mode::REALTIME)) {
      masukDeepSleep(Config::DEEP_SLEEP_US);
    }
  }

  nyalakanWifi();
  logPrintf("\n[INFO] Wireless Serial: http://%s | SSID: %s | Pass: %s\n",
            WiFi.softAPIP().toString().c_str(), Config::WIFI_SSID, Config::WIFI_PASS);
  logPrintf("[INFO] Mode REALTIME aktif. BOOT -> Light-Sleep -> Deep-Sleep | RST -> Realtime.\n");
}

void loop() {
  switch (g_mode) {
    case Mode::REALTIME: {
      g_siklus++;
      const HasilUkur h = ukurLevelAir(false);
      cetakHasil(h, ESP_SLEEP_WAKEUP_UNDEFINED, false);
      tungguDanCekPindah(Config::REALTIME_MS, true, Mode::LIGHT_SLEEP);
      break;
    }

    case Mode::LIGHT_SLEEP: {
      if (g_siklus == 0) {
        logPrintf("\n[INFO] Masuk Mode LIGHT-SLEEP (5 ping + Light-Sleep 60ms, tidur 5 dtk).\n");
        if (tungguDanCekPindah(Config::TRANSISI_MS, true, Mode::DEEP_SLEEP)) break;
      }
      Serial.flush();
      matikanWifi();

      g_siklus++;
      const HasilUkur h = ukurLevelAir(true);
      masukLightSleep(Config::LIGHT_HOLD_US);

      nyalakanWifi();
      cetakHasil(h, ESP_SLEEP_WAKEUP_TIMER, true);
      logPrintf("[INFO] Light-Sleep 5 dtk selesai. BOOT -> Deep-Sleep | RST -> Realtime.\n");
      tungguDanCekPindah(Config::WIFI_LIGHT_MS, true, Mode::DEEP_SLEEP);
      break;
    }

    case Mode::DEEP_SLEEP: {
      logPrintf("\n[INFO] Masuk Mode DEEP-SLEEP (tidur 2 menit / 120 dtk). Tekan RST -> Realtime.\n");
      if (!tungguDanCekPindah(Config::TRANSISI_MS, false, Mode::REALTIME)) {
        masukDeepSleep(Config::DEEP_SLEEP_US);
      }
      break;
    }
  }
}
