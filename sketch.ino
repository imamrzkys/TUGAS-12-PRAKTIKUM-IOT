// BAB 12 - Smart Home 16 Subsistem + Sinric Pro (suara Google Assistant / Gemini)
#include <WiFi.h>
#include <PubSubClient.h>
#include <ESP32Servo.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <DHT.h>
#include <time.h>
#include <SinricPro.h>
#include <SinricProSwitch.h>
#include <SinricProLight.h>
#include <SinricProBlinds.h>
#include <SinricProLock.h>

// ===================== JARINGAN & MQTT =====================
const char* ssid = "Wokwi-GUEST";
const char* password = "";
const char* mqtt_server = "broker.hivemq.com";
const int mqtt_port = 1883;
const String DEVICE_ID = "smarthome_imamrizky_301230013";   // samakan dengan index.html
const String DOOR_PIN = "1234";

// ===================== SINRIC PRO =====================
// Isi dari portal.sinric.pro. JANGAN unggah nilai aslinya ke GitHub.
#define SINRIC_APP_KEY     "d22b93d4-885f-4dce-aa2e-6136db3ddb88"
#define SINRIC_APP_SECRET  "42eeab3e-c1f8-4d08-aae6-e3f80ade7a46-747a25bf-04cd-4d68-b001-9ad8d384b711"

// Isi Device ID sesuai jumlah kuota akun. Yang tidak diisi biarkan "MASUKKAN_..."
#define SINRIC_LIGHT_ID        "6b3372c52f2515c1296d3712"        // tipe Light
#define SINRIC_CURTAIN_ID      "6b3373542f2515c1296d38b5"      // tipe Blinds
#define SINRIC_LOCK_ID         "6b3373e82f2515c1296d3a30"         // tipe Smart Lock
#define SINRIC_AC_ID           "6b33810072aaa20aa8516f7c"           // semua di bawah: Switch
#define SINRIC_FAN_ID          "MASUKKAN_FAN_ID"
#define SINRIC_MOTION_AUTO_ID  "MASUKKAN_MOTION_AUTO_ID"
#define SINRIC_ENERGY_RST_ID   "MASUKKAN_ENERGY_RST_ID"
#define SINRIC_SECURITY_ID     "MASUKKAN_SECURITY_ID"
#define SINRIC_TANK_PUMP_ID    "MASUKKAN_TANK_PUMP_ID"
#define SINRIC_SOIL_PUMP_ID    "MASUKKAN_SOIL_PUMP_ID"
#define SINRIC_TRASH_ID        "MASUKKAN_TRASH_ID"
#define SINRIC_AUTO_MODE_ID    "MASUKKAN_AUTO_MODE_ID"
#define SINRIC_AWAY_MODE_ID    "MASUKKAN_AWAY_MODE_ID"
#define SINRIC_SCHED_ID        "MASUKKAN_SCHED_ID"

enum DevIndex { D_LIGHT, D_CURTAIN, D_LOCK, D_AC, D_FAN, D_MOTION, D_ENERGY, D_SECURITY,
                D_TANK, D_SOIL, D_TRASH, D_AUTO, D_AWAY, D_SCHED, D_COUNT };

const char* sinricId[D_COUNT] = {
  SINRIC_LIGHT_ID, SINRIC_CURTAIN_ID, SINRIC_LOCK_ID, SINRIC_AC_ID, SINRIC_FAN_ID,
  SINRIC_MOTION_AUTO_ID, SINRIC_ENERGY_RST_ID, SINRIC_SECURITY_ID, SINRIC_TANK_PUMP_ID,
  SINRIC_SOIL_PUMP_ID, SINRIC_TRASH_ID, SINRIC_AUTO_MODE_ID, SINRIC_AWAY_MODE_ID, SINRIC_SCHED_ID
};

int sinricSent[D_COUNT];              // status terakhir yang diketahui cloud (-1 = belum)
unsigned long sinricTryMs[D_COUNT];   // pembatas pengiriman event

// ===================== PIN =====================
const int PIN_LIGHT = 2;
const int PIN_PIR = 32;
const int PIN_MOTION_LED = 12;
const int PIN_ENERGY_ADC = 34;
const int PIN_SERVO_DOOR = 25;
const int PIN_BUZZER = 23;
const int PIN_DOOR_SW = 14;
const int PIN_WINDOW_SW = 15;
const int PIN_GAS_ADC = 39;
const int PIN_DHT = 4;
const int PIN_AC_LED = 16;
const int PIN_LDR_ADC = 36;
const int PIN_SERVO_CURTAIN = 26;
const int PIN_FAN_LED = 17;
const int PIN_TANK_TRIG = 5;
const int PIN_TANK_ECHO = 18;
const int PIN_TANK_PUMP = 19;
const int PIN_SOIL_ADC = 35;
const int PIN_SOIL_PUMP = 33;
const int PIN_TRASH_BTN = 13;
const int PIN_SERVO_TRASH = 27;

WiFiClient espClient;
PubSubClient client(espClient);
LiquidCrystal_I2C lcd(0x27, 16, 2);
DHT dht(PIN_DHT, DHT22);
Servo srvDoor, srvCurtain, srvTrash;

// ===================== STATE =====================
bool lightOn = false;
bool motionAuto = false, pirDetected = false, motionLightOn = false;
unsigned long lastMotionMs = 0;
float currentA = 0.0, powerW = 0.0, energyKwh = 0.0;
unsigned long lastEnergyMs = 0;
bool doorLocked = true;
bool securityArmed = false, intruderAlarm = false;
bool doorOpen = false, windowOpen = false;
int gasPct = 0;
bool gasAlarmAuto = false, gasAlarm = false;
float tempC = 26.0, humPct = 60.0;
bool acAuto = false, acOn = false;
int lightPct = 50;
bool curtainAuto = false, curtainOpen = false;
bool fanAuto = false, fanOn = false;
int tankPct = 50;
bool tankAuto = false, tankPumpOn = false;
int soilPct = 50;
bool soilAuto = false, soilPumpOn = false;
bool trashOpen = false;
unsigned long trashOpenMs = 0;
bool lastTrashBtn = HIGH;
bool schedEnabled = false;
String schedLightOn = "18:00", schedLightOff = "05:30";
String schedCurtainOpen = "06:00", schedCurtainClose = "18:00";
String schedWaterOn = "07:00", schedWaterOff = "07:02";
String currentTimeStr = "--:--";
int lastSchedMinuteKey = -1;
unsigned long lastSensorMs = 0, lastDhtMs = 0, lastLcdMs = 0, lastTeleMs = 0, lastMqttTryMs = 0;
int lcdPage = 0;
bool forceTele = false;

// ===================== FUNGSI BANTU =====================
String extractJsonStr(const String& json, const String& key, const String& fallback) {
  String pattern = "\"" + key + "\":\"";
  int start = json.indexOf(pattern);
  if (start < 0) return fallback;
  start += pattern.length();
  int end = json.indexOf('"', start);
  if (end < 0) return fallback;
  return json.substring(start, end);
}

int readUltrasonicTankPct() {
  digitalWrite(PIN_TANK_TRIG, LOW);
  delayMicroseconds(2);
  digitalWrite(PIN_TANK_TRIG, HIGH);
  delayMicroseconds(10);
  digitalWrite(PIN_TANK_TRIG, LOW);
  unsigned long dur = pulseIn(PIN_TANK_ECHO, HIGH, 30000UL);
  if (dur == 0) return tankPct;
  float distCm = dur * 0.0343 / 2.0;
  int pct = map((int)distCm, 100, 10, 0, 100);
  return constrain(pct, 0, 100);
}

void applyOutputs() {
  digitalWrite(PIN_LIGHT, lightOn);
  digitalWrite(PIN_MOTION_LED, motionLightOn);
  digitalWrite(PIN_AC_LED, acOn);
  digitalWrite(PIN_FAN_LED, fanOn);
  digitalWrite(PIN_TANK_PUMP, tankPumpOn);
  digitalWrite(PIN_SOIL_PUMP, soilPumpOn);
  srvDoor.write(doorLocked ? 0 : 90);
  srvCurtain.write(curtainOpen ? 90 : 0);
  srvTrash.write(trashOpen ? 90 : 0);
  if (gasAlarm || intruderAlarm) tone(PIN_BUZZER, gasAlarm ? 1600 : 1000);
  else noTone(PIN_BUZZER);
}

void setAllOff() {
  lightOn = motionAuto = motionLightOn = false;
  securityArmed = intruderAlarm = gasAlarmAuto = gasAlarm = false;
  acAuto = acOn = curtainAuto = curtainOpen = fanAuto = fanOn = false;
  tankAuto = tankPumpOn = soilAuto = soilPumpOn = false;
  trashOpen = schedEnabled = false;
  doorLocked = true;
  applyOutputs();
  forceTele = true;
}

void setAllAuto(bool on) {
  motionAuto = gasAlarmAuto = acAuto = curtainAuto = fanAuto = tankAuto = soilAuto = on;
  if (!on) {
    motionLightOn = gasAlarm = acOn = curtainOpen = fanOn = tankPumpOn = soilPumpOn = false;
  }
}

void publishEvent(const String& msg) {
  Serial.println("[EVENT] " + msg);
  if (!client.connected()) return;
  String evTopic = "praktikum/" + DEVICE_ID + "/event";
  client.publish(evTopic.c_str(), msg.c_str());
}

// ===================== SINRIC PRO =====================
bool isConfigured(const char* value) {
  return strlen(value) > 0 && strncmp(value, "MASUKKAN", 8) != 0;
}

bool sinricState(int i) {
  switch (i) {
    case D_LIGHT:    return lightOn;
    case D_CURTAIN:  return curtainOpen;
    case D_LOCK:     return doorLocked;
    case D_AC:       return acOn;
    case D_FAN:      return fanOn;
    case D_MOTION:   return motionAuto;
    case D_SECURITY: return securityArmed;
    case D_TANK:     return tankPumpOn;
    case D_SOIL:     return soilPumpOn;
    case D_TRASH:    return trashOpen;
    case D_AUTO:     return motionAuto && gasAlarmAuto && acAuto && curtainAuto && fanAuto && tankAuto && soilAuto;
    case D_SCHED:    return schedEnabled;
    default:         return false;   // reset energi & mode pergi: tombol sesaat
  }
}

// Perintah suara (nyala/mati) dari Google Home
bool sinricCommand(int i, bool on) {
  Serial.printf("[SINRIC] perangkat #%d -> %s\n", i, on ? "ON" : "OFF");
  switch (i) {
    case D_LIGHT:    lightOn = on; break;
    case D_CURTAIN:  curtainAuto = false; curtainOpen = on; break;
    case D_AC:       acAuto = false; acOn = on; break;
    case D_FAN:      fanAuto = false; fanOn = on; break;
    case D_MOTION:   motionAuto = on; if (!on) motionLightOn = false; break;
    case D_ENERGY:   if (on) energyKwh = 0.0; break;
    case D_SECURITY: securityArmed = on; if (!on) intruderAlarm = false; break;
    case D_TANK:     tankAuto = false; tankPumpOn = on; break;
    case D_SOIL:     soilAuto = false; soilPumpOn = on; break;
    case D_TRASH:    trashOpen = on; if (on) trashOpenMs = millis(); break;
    case D_AUTO:     setAllAuto(on); break;
    case D_AWAY:
      if (on) {
        lightOn = acAuto = acOn = curtainAuto = curtainOpen = false;
        doorLocked = securityArmed = true;
      }
      break;
    case D_SCHED:    schedEnabled = on; break;
  }
  sinricSent[i] = on;
  applyOutputs();
  forceTele = true;
  publishEvent("Google Home: perintah diterima.");
  return true;
}

// Tirai: Google bisa mengirim persentase bukaan (0-100)
bool onCurtainRange(const String& id, int& value) {
  sinricCommand(D_CURTAIN, value > 0);
  return true;
}

bool onCurtainAdjust(const String& id, int& delta) {
  sinricCommand(D_CURTAIN, delta > 0);
  delta = curtainOpen ? 100 : 0;
  return true;
}

// Kunci pintu: hanya boleh MENGUNCI lewat suara
bool onLock(const String& id, bool& lockState) {
  if (!lockState) {
    publishEvent("DITOLAK: buka kunci lewat suara tidak diizinkan. Gunakan PIN di dashboard.");
    sinricSent[D_LOCK] = -1;   // kirim ulang status asli ke Google Home
    return false;
  }
  doorLocked = true;
  sinricSent[D_LOCK] = 1;
  applyOutputs();
  forceTele = true;
  publishEvent("Google Home: pintu DIKUNCI.");
  return true;
}

void setupSinric() {
  for (int i = 0; i < D_COUNT; i++) { sinricSent[i] = -1; sinricTryMs[i] = 0; }
  if (!isConfigured(SINRIC_APP_KEY) || !isConfigured(SINRIC_APP_SECRET)) {
    Serial.println("[SINRIC] App Key/Secret belum diisi, Sinric dilewati.");
    return;
  }
  for (int i = 0; i < D_COUNT; i++) {
    if (!isConfigured(sinricId[i])) continue;
    if (i == D_LIGHT) {
      SinricProLight& d = SinricPro[sinricId[i]];
      d.onPowerState([](const String&, bool& s) { return sinricCommand(D_LIGHT, s); });
    } else if (i == D_CURTAIN) {
      SinricProBlinds& d = SinricPro[sinricId[i]];
      d.onPowerState([](const String&, bool& s) { return sinricCommand(D_CURTAIN, s); });
      d.onRangeValue(onCurtainRange);
      d.onAdjustRangeValue(onCurtainAdjust);
    } else if (i == D_LOCK) {
      SinricProLock& d = SinricPro[sinricId[i]];
      d.onLockState(onLock);
    } else {
      SinricProSwitch& d = SinricPro[sinricId[i]];
      d.onPowerState([i](const String&, bool& s) { return sinricCommand(i, s); });
    }
  }
  SinricPro.onConnected([]() {
    Serial.println("[SINRIC] Terhubung.");
    for (int i = 0; i < D_COUNT; i++) sinricSent[i] = -1;
  });
  SinricPro.onDisconnected([]() { Serial.println("[SINRIC] Terputus."); });
  SinricPro.begin(SINRIC_APP_KEY, SINRIC_APP_SECRET);
}

// Sinkronisasi balik (web / sensor / jadwal -> Google Home), hanya saat status berubah
void syncSinricStates() {
  if (!SinricPro.isConnected()) return;
  unsigned long now = millis();
  for (int i = 0; i < D_COUNT; i++) {
    if (!isConfigured(sinricId[i])) continue;
    bool state = sinricState(i);
    if (sinricSent[i] == (int)state || now - sinricTryMs[i] < 1500UL) continue;
    sinricTryMs[i] = now;
    bool ok;
    if (i == D_LIGHT) {
      SinricProLight& d = SinricPro[sinricId[i]];
      ok = d.sendPowerStateEvent(state);
    } else if (i == D_CURTAIN) {
      SinricProBlinds& d = SinricPro[sinricId[i]];
      ok = d.sendRangeValueEvent(state ? 100 : 0);
    } else if (i == D_LOCK) {
      SinricProLock& d = SinricPro[sinricId[i]];
      ok = d.sendLockStateEvent(state);
    } else {
      SinricProSwitch& d = SinricPro[sinricId[i]];
      ok = d.sendPowerStateEvent(state);
    }
    if (ok) sinricSent[i] = state;
  }
}

// ===================== SUARA DARI WEB (tetap ada) =====================
void handleVoiceCommand(String cmd) {
  cmd.toLowerCase();
  cmd.trim();
  Serial.println("[VOICE] Perintah diterima: " + cmd);
  auto has = [&cmd](const char* k) { return cmd.indexOf(k) >= 0; };
  if (has("matikan semua") || has("semua mati")) {
    setAllOff();
    publishEvent("Suara: Seluruh subsistem & otomatisasi DIMATIKAN.");
  } else if (has("matikan lampu") || has("lampu mati") || has("light off")) {
    lightOn = false; publishEvent("Suara: Lampu utama DIMATIKAN.");
  } else if (has("nyalakan lampu") || has("hidupkan lampu") || has("light on")) {
    lightOn = true; publishEvent("Suara: Lampu utama DINYALAKAN.");
  } else if (has("matikan ac") || has("ac off")) {
    acAuto = false; acOn = false; publishEvent("Suara: AC DIMATIKAN (Manual).");
  } else if (has("nyalakan ac") || has("hidupkan ac") || has("ac on")) {
    acAuto = false; acOn = true; publishEvent("Suara: AC DINYALAKAN (Manual).");
  } else if (has("buka tirai") || has("open curtain")) {
    curtainAuto = false; curtainOpen = true; publishEvent("Suara: Tirai DIBUKA.");
  } else if (has("tutup tirai") || has("close curtain")) {
    curtainAuto = false; curtainOpen = false; publishEvent("Suara: Tirai DITUTUP.");
  } else if (has("nyalakan kipas") || has("nyalakan ventilasi")) {
    fanAuto = false; fanOn = true; publishEvent("Suara: Ventilasi/kipas DINYALAKAN.");
  } else if (has("matikan kipas") || has("matikan ventilasi")) {
    fanAuto = false; fanOn = false; publishEvent("Suara: Ventilasi/kipas DIMATIKAN.");
  } else if (has("kunci pintu") || has("lock door")) {
    doorLocked = true; publishEvent("Suara: Pintu DIKUNCI.");
  } else if (has("buka tempat sampah") || has("open trash")) {
    trashOpen = true; trashOpenMs = millis(); publishEvent("Suara: Tutup tempat sampah DIBUKA.");
  } else if (has("siram tanaman") && !has("hentikan")) {
    soilAuto = false; soilPumpOn = true; publishEvent("Suara: Pompa penyiram tanaman DINYALAKAN.");
  } else if (has("hentikan siram") || has("matikan pompa tanaman")) {
    soilAuto = false; soilPumpOn = false; publishEvent("Suara: Pompa penyiram tanaman DIMATIKAN.");
  } else if (has("matikan keamanan") || has("nonaktifkan keamanan")) {   // dicek lebih dulu
    securityArmed = false; intruderAlarm = false; publishEvent("Suara: Mode keamanan DINONAKTIFKAN.");
  } else if (has("aktifkan keamanan") || has("mode siaga")) {
    securityArmed = true; publishEvent("Suara: Mode keamanan DIAKTIFKAN.");
  } else if (has("mode otomatis")) {
    setAllAuto(true); publishEvent("Suara: Seluruh mode otomatis DIAKTIFKAN.");
  } else if (has("buka pintu")) {
    publishEvent("Keamanan: Gunakan PIN di dashboard untuk membuka kunci pintu.");
  } else {
    publishEvent("Suara tidak dikenali: " + cmd);
  }
  applyOutputs();
  forceTele = true;
}

// ===================== SENSOR & OTOMASI =====================
void readSensorsAndAutomate(unsigned long now) {
  pirDetected = (digitalRead(PIN_PIR) == HIGH);
  if (motionAuto) {
    if (pirDetected) { lastMotionMs = now; motionLightOn = true; }
    else if (motionLightOn && (now - lastMotionMs >= 5000UL)) motionLightOn = false;
  }

  currentA = (analogRead(PIN_ENERGY_ADC) / 4095.0) * 10.0;
  powerW = currentA * 220.0;
  if (lastEnergyMs > 0) energyKwh += (powerW / 1000.0) * ((now - lastEnergyMs) / 1000.0 / 3600.0);
  lastEnergyMs = now;

  doorOpen = (digitalRead(PIN_DOOR_SW) == HIGH);
  windowOpen = (digitalRead(PIN_WINDOW_SW) == HIGH);
  if (securityArmed && (doorOpen || windowOpen || pirDetected)) {
    if (!intruderAlarm) {
      intruderAlarm = true;
      publishEvent("ALARM! Terdeteksi intrusi pada pintu/jendela/ruangan.");
    }
  } else if (!securityArmed) {
    intruderAlarm = false;
  }

  gasPct = constrain(map(analogRead(PIN_GAS_ADC), 400, 3600, 0, 100), 0, 100);
  if (gasAlarmAuto) {
    if (gasPct > 70 && !gasAlarm) {
      gasAlarm = true; publishEvent("BAHAYA! Gas/asap melewati ambang 70%.");
    } else if (gasPct < 35 && gasAlarm) {
      gasAlarm = false; publishEvent("AMAN: Konsentrasi gas/asap turun di bawah 35%.");
    }
  } else {
    gasAlarm = false;
  }

  if (now - lastDhtMs >= 2000UL) {
    lastDhtMs = now;
    float t = dht.readTemperature();
    float h = dht.readHumidity();
    if (!isnan(t)) tempC = t;
    if (!isnan(h)) humPct = h;
  }
  if (acAuto) {
    if (tempC > 28.0) acOn = true;
    else if (tempC < 25.5) acOn = false;
  }

  lightPct = constrain(map(analogRead(PIN_LDR_ADC), 4095, 0, 0, 100), 0, 100);
  if (curtainAuto) {
    if (lightPct > 65) curtainOpen = true;
    else if (lightPct < 35) curtainOpen = false;
  }

  if (fanAuto) {
    if (gasAlarm || gasPct > 50 || humPct > 75.0 || tempC > 30.0) fanOn = true;
    else if (gasPct < 35 && humPct < 65.0 && tempC < 28.0) fanOn = false;
  }

  tankPct = readUltrasonicTankPct();
  if (tankAuto) {
    if (tankPct < 25) tankPumpOn = true;
    else if (tankPct >= 90) tankPumpOn = false;
  }

  soilPct = constrain(map(analogRead(PIN_SOIL_ADC), 0, 4095, 0, 100), 0, 100);
  if (soilAuto) {
    if (soilPct < 35) soilPumpOn = true;
    else if (soilPct >= 70) soilPumpOn = false;
  }

  bool btnNow = digitalRead(PIN_TRASH_BTN);
  if (btnNow == LOW && lastTrashBtn == HIGH) { trashOpen = true; trashOpenMs = now; forceTele = true; }
  lastTrashBtn = btnNow;
  if (trashOpen && (millis() - trashOpenMs >= 4000UL)) { trashOpen = false; forceTele = true; }

  applyOutputs();
}

// ===================== JADWAL NTP =====================
void checkSchedules() {
  struct tm timeinfo;
  if (!getLocalTime(&timeinfo, 10)) return;
  char buf[6];
  snprintf(buf, sizeof(buf), "%02d:%02d", timeinfo.tm_hour, timeinfo.tm_min);
  currentTimeStr = String(buf);
  if (!schedEnabled) return;
  int minuteKey = timeinfo.tm_yday * 1440 + timeinfo.tm_hour * 60 + timeinfo.tm_min;
  if (minuteKey == lastSchedMinuteKey) return;
  lastSchedMinuteKey = minuteKey;

  if (currentTimeStr == schedLightOn) {
    lightOn = true; publishEvent("Jadwal: Lampu utama ON (" + currentTimeStr + ").");
  } else if (currentTimeStr == schedLightOff) {
    lightOn = false; publishEvent("Jadwal: Lampu utama OFF (" + currentTimeStr + ").");
  }
  if (currentTimeStr == schedCurtainOpen) {
    curtainAuto = false; curtainOpen = true; publishEvent("Jadwal: Tirai BUKA (" + currentTimeStr + ").");
  } else if (currentTimeStr == schedCurtainClose) {
    curtainAuto = false; curtainOpen = false; publishEvent("Jadwal: Tirai TUTUP (" + currentTimeStr + ").");
  }
  if (currentTimeStr == schedWaterOn) {
    soilAuto = false; soilPumpOn = true; publishEvent("Jadwal: Penyiraman tanaman ON (" + currentTimeStr + ").");
  } else if (currentTimeStr == schedWaterOff) {
    soilPumpOn = false; publishEvent("Jadwal: Penyiraman tanaman OFF (" + currentTimeStr + ").");
  }
  applyOutputs();
  forceTele = true;
}

// ===================== LCD =====================
void updateLCD() {
  lcd.clear();
  if (gasAlarm) {
    lcd.setCursor(0, 0); lcd.print("!! GAS DANGER !!");
    lcd.setCursor(0, 1); lcd.print("Level: " + String(gasPct) + "%");
    return;
  }
  if (intruderAlarm) {
    lcd.setCursor(0, 0); lcd.print("!! INTRUSION !!");
    lcd.setCursor(0, 1); lcd.print("D:" + String(doorOpen) + " W:" + String(windowOpen) + " P:" + String(pirDetected));
    return;
  }
  if (lcdPage == 0) {
    lcd.setCursor(0, 0); lcd.print("JAM " + currentTimeStr + " L:" + (lightOn ? "ON" : "OF"));
    lcd.setCursor(0, 1); lcd.print("P:" + String((int)powerW) + "W Gas:" + String(gasPct) + "%");
  } else if (lcdPage == 1) {
    lcd.setCursor(0, 0); lcd.print("T:" + String(tempC, 1) + "C H:" + String((int)humPct) + "%");
    lcd.setCursor(0, 1); lcd.print("AC:" + String(acOn ? "ON" : "OF") + " FAN:" + String(fanOn ? "ON" : "OF"));
  } else if (lcdPage == 2) {
    lcd.setCursor(0, 0); lcd.print("Tandon:" + String(tankPct) + "% P:" + (tankPumpOn ? "ON" : "OF"));
    lcd.setCursor(0, 1); lcd.print("Tanah :" + String(soilPct) + "% P:" + (soilPumpOn ? "ON" : "OF"));
  } else {
    lcd.setCursor(0, 0); lcd.print("Pintu:" + String(doorLocked ? "LOCK" : "OPEN") + " S:" + (securityArmed ? "ARM" : "OFF"));
    lcd.setCursor(0, 1); lcd.print("Tirai:" + String(curtainOpen ? "BUKA" : "TUP ") + " D:" + String(doorOpen));
  }
  lcdPage = (lcdPage + 1) % 4;
}

// ===================== MQTT =====================
void publishTelemetry() {
  if (!client.connected()) return;
  char payload[512];
  snprintf(payload, sizeof(payload),
    "{\"l\":%d,\"ml\":%d,\"ma\":%d,\"mp\":%d,\"pw\":%d,\"kwh\":%.3f,\"dl\":%d,\"sec\":%d,\"ia\":%d,"
    "\"do\":%d,\"wo\":%d,\"gp\":%d,\"ga\":%d,\"gaa\":%d,\"tc\":%.1f,\"hu\":%.1f,\"ac\":%d,\"aca\":%d,"
    "\"lp\":%d,\"co\":%d,\"ca\":%d,\"fn\":%d,\"fna\":%d,\"tk\":%d,\"tp\":%d,\"tka\":%d,"
    "\"sl\":%d,\"sp\":%d,\"sa\":%d,\"to\":%d,\"t\":\"%s\",\"ns\":%d}",
    lightOn, motionLightOn, motionAuto, pirDetected, (int)powerW, energyKwh, doorLocked, securityArmed, intruderAlarm,
    doorOpen, windowOpen, gasPct, gasAlarm, gasAlarmAuto, tempC, humPct, acOn, acAuto,
    lightPct, curtainOpen, curtainAuto, fanOn, fanAuto, tankPct, tankPumpOn, tankAuto,
    soilPct, soilPumpOn, soilAuto, trashOpen, currentTimeStr.c_str(), schedEnabled);
  String teleTopic = "praktikum/" + DEVICE_ID + "/telemetry";
  client.publish(teleTopic.c_str(), payload);
}

void callback(char* topic, byte* payload, unsigned int length) {
  String topik = String(topic);
  String pesan = "";
  for (unsigned int i = 0; i < length; i++) pesan += (char)payload[i];
  pesan.trim();

  if (topik.endsWith("/voice")) { handleVoiceCommand(pesan); return; }
  if (topik.endsWith("/all_off")) {
    setAllOff();
    publishEvent("Semua subsistem & mode otomatis DIMATIKAN.");
    return;
  }
  if (topik.endsWith("/light")) lightOn = (pesan == "1");
  else if (topik.endsWith("/motion_auto")) {
    motionAuto = (pesan == "1");
    if (!motionAuto) motionLightOn = false;
  } else if (topik.endsWith("/gas_auto")) {
    gasAlarmAuto = (pesan == "1");
    if (!gasAlarmAuto) gasAlarm = false;
  } else if (topik.endsWith("/energy_reset")) {
    energyKwh = 0.0;
    publishEvent("Meter energi (kWh) direset ke 0.000.");
  } else if (topik.endsWith("/door_lock")) {
    if (pesan == "LOCK") { doorLocked = true; publishEvent("Pintu dikunci."); }
    else if (pesan == ("PIN:" + DOOR_PIN)) { doorLocked = false; publishEvent("PIN benar: Kunci pintu dibuka."); }
    else publishEvent("PIN salah! Kunci pintu tetap aktif.");
  } else if (topik.endsWith("/security")) {
    securityArmed = (pesan == "1");
    if (!securityArmed) intruderAlarm = false;
  }
  else if (topik.endsWith("/ac")) { acAuto = false; acOn = (pesan == "1"); }
  else if (topik.endsWith("/ac_auto")) { acAuto = (pesan == "1"); if (!acAuto) acOn = false; }
  else if (topik.endsWith("/curtain")) { curtainAuto = false; curtainOpen = (pesan == "1"); }
  else if (topik.endsWith("/curtain_auto")) { curtainAuto = (pesan == "1"); if (!curtainAuto) curtainOpen = false; }
  else if (topik.endsWith("/fan")) { fanAuto = false; fanOn = (pesan == "1"); }
  else if (topik.endsWith("/fan_auto")) { fanAuto = (pesan == "1"); if (!fanAuto) fanOn = false; }
  else if (topik.endsWith("/tank_pump")) { tankAuto = false; tankPumpOn = (pesan == "1"); }
  else if (topik.endsWith("/tank_auto")) { tankAuto = (pesan == "1"); if (!tankAuto) tankPumpOn = false; }
  else if (topik.endsWith("/soil_pump")) { soilAuto = false; soilPumpOn = (pesan == "1"); }
  else if (topik.endsWith("/soil_auto")) { soilAuto = (pesan == "1"); if (!soilAuto) soilPumpOn = false; }
  else if (topik.endsWith("/trash")) {
    if (pesan == "OPEN") { trashOpen = true; trashOpenMs = millis(); }
    else trashOpen = false;
  }
  else if (topik.endsWith("/sched_en")) schedEnabled = (pesan == "1");
  else if (topik.endsWith("/schedule")) {
    schedLightOn = extractJsonStr(pesan, "lightOn", schedLightOn);
    schedLightOff = extractJsonStr(pesan, "lightOff", schedLightOff);
    schedCurtainOpen = extractJsonStr(pesan, "curtainOpen", schedCurtainOpen);
    schedCurtainClose = extractJsonStr(pesan, "curtainClose", schedCurtainClose);
    schedWaterOn = extractJsonStr(pesan, "waterOn", schedWaterOn);
    schedWaterOff = extractJsonStr(pesan, "waterOff", schedWaterOff);
    lastSchedMinuteKey = -1;
    publishEvent("Jadwal otomatisasi berhasil diperbarui.");
  }
  applyOutputs();
  forceTele = true;
}

void setup_wifi() {
  Serial.print("Menghubungkan ke Wi-Fi ");
  Serial.println(ssid);
  WiFi.begin(ssid, password);
  while (WiFi.status() != WL_CONNECTED) { delay(300); Serial.print("."); }
  Serial.println("\nWi-Fi Terhubung! IP: " + WiFi.localIP().toString());
  configTime(7 * 3600, 0, "pool.ntp.org", "time.nist.gov");
}

// Coba sambung MQTT tiap 5 detik tanpa menahan loop (agar Sinric tetap jalan)
void tryReconnectMQTT() {
  if (client.connected() || millis() - lastMqttTryMs < 5000UL) return;
  lastMqttTryMs = millis();
  Serial.print("Menghubungkan ke MQTT...");
  String clientId = "ESP32SmartHome-" + String(random(0xffff), HEX);
  if (client.connect(clientId.c_str())) {
    Serial.println(" Terhubung!");
    String sub = "praktikum/" + DEVICE_ID + "/cmd/#";
    client.subscribe(sub.c_str());
    Serial.println("Subscribe: " + sub);
    forceTele = true;
  } else {
    Serial.print(" Gagal rc="); Serial.println(client.state());
  }
}

void setup() {
  Serial.begin(115200);
  Wire.begin(21, 22);
  lcd.init();
  lcd.backlight();
  lcd.setCursor(0, 0); lcd.print("Smart Home IoT");
  lcd.setCursor(0, 1); lcd.print("Connecting WiFi");

  const int outputs[] = { PIN_LIGHT, PIN_MOTION_LED, PIN_AC_LED, PIN_FAN_LED,
                          PIN_TANK_PUMP, PIN_SOIL_PUMP, PIN_BUZZER, PIN_TANK_TRIG };
  for (int pin : outputs) pinMode(pin, OUTPUT);
  pinMode(PIN_TANK_ECHO, INPUT);
  pinMode(PIN_PIR, INPUT);
  pinMode(PIN_DOOR_SW, INPUT_PULLUP);
  pinMode(PIN_WINDOW_SW, INPUT_PULLUP);
  pinMode(PIN_TRASH_BTN, INPUT_PULLUP);

  ESP32PWM::allocateTimer(0);
  ESP32PWM::allocateTimer(1);
  ESP32PWM::allocateTimer(2);
  ESP32PWM::allocateTimer(3);
  srvDoor.setPeriodHertz(50);
  srvCurtain.setPeriodHertz(50);
  srvTrash.setPeriodHertz(50);
  srvDoor.attach(PIN_SERVO_DOOR, 500, 2400);
  srvCurtain.attach(PIN_SERVO_CURTAIN, 500, 2400);
  srvTrash.attach(PIN_SERVO_TRASH, 500, 2400);
  dht.begin();

  setAllOff();
  setup_wifi();
  client.setServer(mqtt_server, mqtt_port);
  client.setBufferSize(768);
  client.setKeepAlive(60);
  client.setCallback(callback);
  lastMqttTryMs = millis() - 5000UL;
  setupSinric();

  lcd.clear();
  lcd.setCursor(0, 0); lcd.print("Sistem Siap!");
  lcd.setCursor(0, 1); lcd.print("Default: OFF All");
  delay(800);
}

void loop() {
  tryReconnectMQTT();
  client.loop();
  if (isConfigured(SINRIC_APP_KEY) && isConfigured(SINRIC_APP_SECRET)) {
    SinricPro.handle();
    syncSinricStates();
  }
  unsigned long now = millis();
  if (now - lastSensorMs >= 300UL) {
    lastSensorMs = now;
    readSensorsAndAutomate(now);
    checkSchedules();
  }
  if (now - lastLcdMs >= 2500UL) {
    lastLcdMs = now;
    updateLCD();
  }
  if ((forceTele && (now - lastTeleMs >= 200UL)) || (now - lastTeleMs >= 1500UL)) {
    lastTeleMs = now;
    forceTele = false;
    publishTelemetry();
  }
}