#include "oled_ui.h"
#include "app_state.h"
#include "actuators.h"
#include "button_menu.h"
#include "time_nvs.h"
#include <WiFi.h>
#include <time.h>

const unsigned char ICON_THERMO[] PROGMEM = {
  0x18, 0x24, 0x24, 0x2C, 0x24, 0x2C, 0x24, 0x42, 0x5A, 0x5A, 0x42, 0x3C
};

const unsigned char ICON_TELUR[] PROGMEM = {
  0x03, 0xC0, 0x07, 0xE0, 0x0F, 0xF0, 0x1C, 0xF8, 0x19, 0xF8,
  0x3B, 0xFC, 0x37, 0xFC, 0x3F, 0xFC, 0x7F, 0xFE, 0x7F, 0xFE,
  0x7F, 0xFE, 0x7F, 0xFE, 0x7F, 0xFE, 0x7F, 0xFE, 0x3F, 0xFC,
  0x3F, 0xFC, 0x1F, 0xF8, 0x0F, 0xF0, 0x07, 0xE0, 0x00, 0x00
};

// Bitmap Ikon Wi-Fi Lengkungan (12x10 px)
const unsigned char ICON_WIFI_3[] PROGMEM = {
  0x3F, 0xC0, 0x60, 0x60, 0x80, 0x10, 0x1F, 0x80, 0x30, 0xC0,
  0x0F, 0x00, 0x19, 0x80, 0x00, 0x00, 0x06, 0x00, 0x06, 0x00
};
const unsigned char ICON_WIFI_2[] PROGMEM = {
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x1F, 0x80, 0x30, 0xC0,
  0x0F, 0x00, 0x19, 0x80, 0x00, 0x00, 0x06, 0x00, 0x06, 0x00
};
const unsigned char ICON_WIFI_1[] PROGMEM = {
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x0F, 0x00, 0x19, 0x80, 0x00, 0x00, 0x06, 0x00, 0x06, 0x00
};
const unsigned char ICON_WIFI_0[] PROGMEM = {
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x10, 0x80,
  0x09, 0x00, 0x06, 0x00, 0x09, 0x00, 0x10, 0x80, 0x00, 0x00
};

int hitungLevelWiFi(int rssi) {
  if (WiFi.status() != WL_CONNECTED || rssi == 0 || rssi <= -95) return 0;
  if (rssi >= -60) return 3;
  if (rssi >= -76) return 2;
  return 1;
}

void formatClockWib(time_t epochUtc, char* outBuf, size_t outSize) {
  time_t wibEpoch = epochUtc + (7 * 3600L); // WIB (UTC+7)
  struct tm timeinfo;
  gmtime_r(&wibEpoch, &timeinfo);
  snprintf(outBuf, outSize, "%02d:%02d", timeinfo.tm_hour, timeinfo.tm_min);
}

void formatStartDateTimeWib(time_t epochUtc, char* outBuf, size_t outSize) {
  if (epochUtc <= 0) {
    snprintf(outBuf, outSize, "Mulai: Belum Dimulai");
    return;
  }
  time_t wibEpoch = epochUtc + (7 * 3600L); // WIB (UTC+7)
  struct tm timeinfo;
  gmtime_r(&wibEpoch, &timeinfo);
  snprintf(outBuf, outSize, "Mulai:%02d/%02d/%02d %02d:%02d",
           timeinfo.tm_mday,
           timeinfo.tm_mon + 1,
           (timeinfo.tm_year + 1900) % 100,
           timeinfo.tm_hour,
           timeinfo.tm_min);
}

void tampilOLED1(Adafruit_SSD1306& disp) {
  disp.clearDisplay();
  disp.setTextColor(SSD1306_WHITE);

  // --- BARIS ATAS: IKON TERMO + JUDUL "Inkubator" + BADGE MUTE + JAM WIB ---
  disp.drawBitmap(2, 2, ICON_THERMO, 8, 12, SSD1306_WHITE);
  disp.setTextSize(1);
  disp.setCursor(14, 4);
  if (state.buzzerMuted) {
    disp.print("Inkubator[M]");
  } else {
    disp.print("Inkubator");
  }

  char clockBuf[8];
  formatClockWib(getCurrentEpoch(), clockBuf, sizeof(clockBuf));
  disp.setCursor(95, 4);
  disp.print(clockBuf);

  // --- GARIS PEMISAH HORIZONTAL ---
  disp.drawFastHLine(0, 15, 128, SSD1306_WHITE);

  // KIRI: SUHU (Area x = 4..51)
  disp.setTextSize(2);
  disp.setCursor(4, 24);
  if (state.sensorError) {
    disp.print("ERR");
  } else {
    disp.print(state.temperature, 1);
  }
  disp.drawFastHLine(4, 44, 48, SSD1306_WHITE);
  disp.setTextSize(1);
  disp.setCursor(16, 49);
  disp.print("Suhu");

  // TENGAH: IKON TELUR (x = 56..71)
  disp.drawBitmap(56, 29, ICON_TELUR, 16, 20, SSD1306_WHITE);

  // KANAN: KELEMBAPAN (Area x = 76..123)
  disp.setTextSize(2);
  disp.setCursor(85, 24);
  if (state.sensorError) {
    disp.print("ERR");
  } else {
    disp.print((int)round(state.humidity));
    disp.setTextSize(1);
    disp.print("%");
  }
  disp.drawFastHLine(76, 44, 48, SSD1306_WHITE);
  disp.setTextSize(1);
  disp.setCursor(82, 49);
  disp.print("Lembab");

  disp.display();
}

void tampilOLED2(Adafruit_SSD1306& disp) {
  disp.clearDisplay();
  disp.setTextColor(SSD1306_WHITE);
  disp.setTextSize(1);

  // --- BARIS ATAS: IKON WIFI LENGKUNGAN + RSSI & LABEL FASE ---
  int rssi  = (WiFi.status() == WL_CONNECTED) ? (int)WiFi.RSSI() : 0;
  int level = hitungLevelWiFi(rssi);

  const unsigned char* ikonWifi = ICON_WIFI_0;
  if (level == 3)      ikonWifi = ICON_WIFI_3;
  else if (level == 2) ikonWifi = ICON_WIFI_2;
  else if (level == 1) ikonWifi = ICON_WIFI_1;

  disp.drawBitmap(2, 2, ikonWifi, 12, 10, SSD1306_WHITE);

  disp.setCursor(17, 3);
  if (level == 0) {
    disp.print("OFFLINE");
  } else {
    disp.print(rssi);
    disp.print("dBm");
  }

  disp.setCursor(76, 3);
  if (state.incubationStatus == "idle") {
    disp.print(" SIAGA  ");
  } else if (state.incubationStatus == "finished") {
    disp.print("SELESAI ");
  } else if (state.stage == "lockdown" || state.currentDay >= INCUBATION_LOCKDOWN_START) {
    disp.print("LOCKDOWN");
  } else {
    disp.print(" SETTER ");
  }

  // --- GARIS PEMISAH HORIZONTAL ---
  disp.drawFastHLine(0, 15, 128, SSD1306_WHITE);

  // Teks Utama Hari Inkubasi (Rata Tengah)
  disp.setTextSize(2);
  char dayBuf[16];
  int displayDay = (state.incubationStatus == "finished") ? INCUBATION_TOTAL_DAYS : state.currentDay;
  snprintf(dayBuf, sizeof(dayBuf), "DAY %02d/21", displayDay);
  disp.setCursor(10, 23);
  disp.print(dayBuf);

  // Garis Pemisah Halus antara DAY dan Waktu Start
  disp.drawFastHLine(10, 43, 108, SSD1306_WHITE);

  // Informasi Waktu Start (Tanggal/Bulan/Tahun Jam:Menit WIB)
  disp.setTextSize(1);
  char startBuf[24];
  if (state.incubationStatus == "running" || state.incubationStatus == "finished") {
    formatStartDateTimeWib(state.startedAtEpoch, startBuf, sizeof(startBuf));
  } else {
    snprintf(startBuf, sizeof(startBuf), "Mulai: Belum Dimulai");
  }
  disp.setCursor(4, 49);
  disp.print(startBuf);

  disp.display();
}

String truncateText(const String& s, size_t maxLen) {
  if (s.length() <= maxLen) return s;
  if (maxLen <= 2) return s.substring(0, maxLen);
  return s.substring(0, maxLen - 2) + "..";
}

void tampilOLEDWifiPortal(Adafruit_SSD1306& disp) {
  disp.clearDisplay();
  disp.setTextColor(SSD1306_WHITE);
  disp.setTextSize(1);

  const unsigned char* ikon = ((wifiAnimFrame % 2) == 0) ? ICON_WIFI_3 : ICON_WIFI_1;
  disp.drawBitmap(2, 2, ikon, 12, 10, SSD1306_WHITE);
  disp.setCursor(18, 4);
  disp.print("SETUP WIFI");
  disp.drawFastHLine(0, 15, 128, SSD1306_WHITE);

  disp.setCursor(4, 20);
  disp.print("Hotspot:");
  disp.setCursor(4, 30);
  disp.print(truncateText(AP_HOTSPOT_SSID, 20));
  disp.setCursor(4, 42);
  disp.print("Pass: ");
  disp.print(AP_HOTSPOT_PASS);
  disp.setCursor(4, 53);
  disp.print("Web : 192.168.4.1");

  disp.display();
}

void tampilOLEDWifiConnecting(Adafruit_SSD1306& disp) {
  disp.clearDisplay();
  disp.setTextColor(SSD1306_WHITE);
  disp.setTextSize(1);

  uint8_t step = wifiAnimFrame % 3;
  const unsigned char* ikon = (step == 0) ? ICON_WIFI_1 : (step == 1 ? ICON_WIFI_2 : ICON_WIFI_3);
  disp.drawBitmap(2, 2, ikon, 12, 10, SSD1306_WHITE);
  disp.setCursor(18, 4);
  disp.print("MENGHUBUNGKAN");
  disp.drawFastHLine(0, 15, 128, SSD1306_WHITE);

  // Gelombang sinyal besar animasi di tengah atas
  int cx = 64;
  int cy = 32;
  disp.fillCircle(cx, cy, 2, SSD1306_WHITE);
  if (step >= 0) disp.drawCircle(cx, cy, 5, SSD1306_WHITE);
  if (step >= 1) disp.drawCircle(cx, cy, 9, SSD1306_WHITE);
  if (step >= 2) disp.drawCircle(cx, cy, 13, SSD1306_WHITE);
  disp.fillRect(0, cy + 3, 128, 12, SSD1306_BLACK); // Potong separuh bawah agar berbentuk busur Wi-Fi

  String targetSsid = pendingWifiSsid.length() > 0 ? pendingWifiSsid : state.wifiSsid;
  disp.setCursor(4, 37);
  disp.print("WiFi: ");
  disp.print(truncateText(targetSsid, 14));

  disp.setCursor(4, 47);
  disp.print("Menyambung");
  for (uint8_t i = 0; i <= step; i++) disp.print(".");

  // Progress bar bergerak di bagian bawah
  disp.drawRect(4, 57, 120, 5, SSD1306_WHITE);
  int barPos = 6 + ((wifiAnimFrame * 14) % 92);
  disp.fillRect(barPos, 58, 24, 3, SSD1306_WHITE);

  disp.display();
}

void tampilOLEDWifiConnected(Adafruit_SSD1306& disp) {
  disp.clearDisplay();
  disp.setTextColor(SSD1306_WHITE);
  disp.setTextSize(1);

  unsigned long elapsed = millis() - wifiAnimStartMs;

  if (elapsed < 700UL) {
    // Fase 1: Lingkaran konfirmasi membesar & sinyal Wi-Fi naik
    int r = (int)map((long)elapsed, 0L, 700L, 3L, 12L);
    disp.drawCircle(64, 24, r, SSD1306_WHITE);
    const unsigned char* ikon = (elapsed < 230UL) ? ICON_WIFI_1 : (elapsed < 460UL ? ICON_WIFI_2 : ICON_WIFI_3);
    disp.drawBitmap(58, 42, ikon, 12, 10, SSD1306_WHITE);
    disp.display();
    return;
  }

  if (elapsed < 1300UL) {
    // Fase 2: Tanda centang tergambar bertahap di dalam lingkaran
    disp.drawCircle(64, 22, 12, SSD1306_WHITE);
    disp.drawLine(58, 22, 62, 26, SSD1306_WHITE);
    disp.drawLine(58, 23, 62, 27, SSD1306_WHITE);
    if (elapsed >= 950UL) {
      disp.drawLine(62, 26, 70, 17, SSD1306_WHITE);
      disp.drawLine(62, 27, 70, 18, SSD1306_WHITE);
    }
    disp.setCursor(32, 42);
    disp.print("TERHUBUNG!");
    disp.display();
    return;
  }

  // Fase 3: Informasi lengkap Wi-Fi yang terhubung + IP lokal + bar durasi
  disp.drawBitmap(2, 2, ICON_WIFI_3, 12, 10, SSD1306_WHITE);
  disp.setCursor(18, 4);
  disp.print("WIFI TERHUBUNG!");
  disp.drawFastHLine(0, 15, 128, SSD1306_WHITE);

  disp.drawCircle(16, 30, 9, SSD1306_WHITE);
  disp.drawLine(11, 30, 14, 33, SSD1306_WHITE);
  disp.drawLine(14, 33, 21, 26, SSD1306_WHITE);
  disp.drawLine(14, 34, 21, 27, SSD1306_WHITE);

  disp.setCursor(30, 21);
  disp.print("Terhubung ke:");
  disp.setCursor(30, 31);
  disp.print(truncateText(connectedSsidDisplay, 16));

  disp.setCursor(4, 46);
  disp.print("IP: ");
  disp.print(connectedIpDisplay);

  long rem = (long)WIFI_ANIM_CONNECTED_MS - (long)elapsed;
  if (rem < 0) rem = 0;
  int barW = (int)map(rem, 0L, (long)(WIFI_ANIM_CONNECTED_MS - 1300UL), 0L, 120L);
  barW = constrain(barW, 0, 120);
  disp.drawFastHLine(4, 59, barW, SSD1306_WHITE);

  disp.display();
}

void tampilOLEDWifiFailed(Adafruit_SSD1306& disp) {
  disp.clearDisplay();
  disp.setTextColor(SSD1306_WHITE);
  disp.setTextSize(1);

  disp.drawBitmap(2, 2, ICON_WIFI_0, 12, 10, SSD1306_WHITE);
  disp.setCursor(18, 4);
  disp.print("GAGAL KONEK!");
  disp.drawFastHLine(0, 15, 128, SSD1306_WHITE);

  disp.drawCircle(16, 32, 9, SSD1306_WHITE);
  disp.drawLine(12, 28, 20, 36, SSD1306_WHITE);
  disp.drawLine(20, 28, 12, 36, SSD1306_WHITE);

  String targetSsid = pendingWifiSsid.length() > 0 ? pendingWifiSsid : state.wifiSsid;
  disp.setCursor(30, 24);
  disp.print(truncateText(targetSsid, 16));
  disp.setCursor(30, 35);
  disp.print("Gagal tersambung");
  disp.setCursor(4, 50);
  disp.print("Cek sandi / 2.4GHz");

  disp.display();
}

// Menggambar bar progres saat tombol sedang ditahan menuju konfirmasi OK (0.85 detik)
void drawButtonHoldProgress(Adafruit_SSD1306& disp) {
  if (stableBtnState == LOW && !btnLongPressHandled) {
    unsigned long heldMs = millis() - btnPressStartMs;
    if (heldMs > 60UL) {
      int w = (int)map((long)min(heldMs, BTN_HOLD_CONFIRM_MS), 0L, (long)BTN_HOLD_CONFIRM_MS, 0L, 124L);
      disp.drawRect(0, 56, 128, 8, SSD1306_WHITE);
      disp.fillRect(2, 58, w, 4, SSD1306_WHITE);
      return;
    }
  }
  disp.setTextSize(1);
  disp.setCursor(2, 56);
  disp.print("Tekan:Ganti Tahan:OK");
}

String getOledMenuLabel(uint8_t idx) {
  char buf[24];
  switch (idx) {
    case 0:
      if (state.incubationStatus != "running" && pendingStartDay > 1) {
        snprintf(buf, sizeof(buf), "1.Mulai (H-%02d/21)", pendingStartDay);
        return String(buf);
      }
      return "1.Mulai Inkubasi";
    case 1:
      return "2.Stop Inkubasi";
    case 2:
      return state.buzzerMuted ? "3.Alarm: OFF" : "3.Alarm: ON";
    case 3:
      return "4.Status Koneksi";
    case 4:
      return "5.Uji Aktuator >";
    case 5:
      if (state.incubationStatus == "running") {
        snprintf(buf, sizeof(buf), "6.Atur Hari:H-%02d", state.currentDay);
      } else {
        snprintf(buf, sizeof(buf), "6.Hari Awal:H-%02d", pendingStartDay);
      }
      return String(buf);
    case 6:
      if (state.oledBrightness == 0) return "7.Cerah: Redup";
      if (state.oledBrightness == 1) return "7.Cerah: Sedang";
      return "7.Cerah: Penuh";
    case 7:
      return state.oledSwapScreens ? "8.Layar: Ditukar" : "8.Layar: Normal";
    default:
      return "<< Tutup Menu";
  }
}

String getOledTestMenuLabel(uint8_t idx) {
  switch (idx) {
    case 0: return lampTestActive ? "Lampu: Menguji.." : "1.Uji Lampu Dimmer";
    case 1: return servoTestActive ? "SG90: Bergerak.." : "2.Uji Servo SG90";
    case 2: return state.motorRunning ? "3.Stop Stepper" : "3.Uji Stepper 5s";
    case 3: return "4.Uji Buzzer Alarm";
    case 4: return "5.Uji Semua Alat";
    case 5: return "6.Cek Sensor & I2C";
    case 6:
      if (state.buzzerStyle == 2) return "7.Lagu: LP-Numb";
      if (state.buzzerStyle == 1) return "7.Lagu: SmokeWtr";
      return "7.Lagu: RockBeat";
    default: return "<< Kembali Menu";
  }
}

void tampilOLEDConnStatus(Adafruit_SSD1306& disp) {
  disp.clearDisplay();
  disp.setTextColor(SSD1306_WHITE);
  disp.setTextSize(1);

  disp.setCursor(2, 2);
  disp.print("STATUS KONEKSI ALAT");
  disp.drawFastHLine(0, 12, 128, SSD1306_WHITE);

  bool wifiOk = (WiFi.status() == WL_CONNECTED);
  int  rssi   = wifiOk ? (int)WiFi.RSSI() : 0;
  String ssid = wifiOk ? WiFi.SSID() : state.wifiSsid;
  String ip   = wifiOk ? WiFi.localIP().toString()
                       : (portalActive ? AP_LOCAL_IP.toString() : String("-"));

  disp.setCursor(2, 15);
  if (portalActive && !wifiOk) {
    disp.print("WiFi: HOTSPOT SETUP");
  } else if (wifiOk) {
    disp.printf("WiFi:ONLINE %ddBm", rssi);
  } else {
    disp.print("WiFi: TERPUTUS");
  }

  disp.setCursor(2, 25);
  disp.print("SSID: ");
  disp.print(truncateText(ssid.isEmpty() ? String("-") : ssid, 14));

  disp.setCursor(2, 35);
  disp.print("IP: ");
  disp.print(truncateText(ip, 16));

  disp.setCursor(2, 45);
  const char* srvLabel = !wifiOk ? "OFFLINE"
                       : (!state.backendChecked ? "MENUNGGU.."
                       : (state.backendConnected ? "TERHUBUNG" : "GAGAL"));
  disp.printf("Server: %s", srvLabel);

  disp.drawFastHLine(0, 53, 128, SSD1306_WHITE);
  if (stableBtnState == LOW && !btnLongPressHandled) {
    drawButtonHoldProgress(disp);
  } else {
    disp.setCursor(2, 56);
    disp.print("Tekan:Back Tahan:AP");
  }
  disp.display();
}

void tampilOLEDTestMenu(Adafruit_SSD1306& disp) {
  disp.clearDisplay();
  disp.setTextColor(SSD1306_WHITE);
  disp.setTextSize(1);

  disp.setCursor(2, 2);
  disp.printf("UJI AKTUATOR %d/%d", testMenuCursor + 1, OLED_TEST_MENU_COUNT);
  disp.drawFastHLine(0, 12, 128, SSD1306_WHITE);

  int startIdx = (int)testMenuCursor - 1;
  if (startIdx < 0) startIdx = 0;
  if (startIdx > (int)OLED_TEST_MENU_COUNT - 3) startIdx = (int)OLED_TEST_MENU_COUNT - 3;

  for (int row = 0; row < 3; row++) {
    int itemIdx = startIdx + row;
    int y = 15 + (row * 13);
    bool selected = (itemIdx == (int)testMenuCursor);
    if (selected) {
      disp.fillRect(0, y - 1, 128, 11, SSD1306_WHITE);
      disp.setTextColor(SSD1306_BLACK);
      disp.setCursor(2, y);
      disp.print("> ");
    } else {
      disp.setTextColor(SSD1306_WHITE);
      disp.setCursor(2, y);
      disp.print("  ");
    }
    disp.print(truncateText(getOledTestMenuLabel((uint8_t)itemIdx), 18));
  }

  disp.setTextColor(SSD1306_WHITE);
  disp.drawFastHLine(0, 53, 128, SSD1306_WHITE);
  drawButtonHoldProgress(disp);
  disp.display();
}

void tampilOLEDHwDiag(Adafruit_SSD1306& disp) {
  disp.clearDisplay();
  disp.setTextColor(SSD1306_WHITE);
  disp.setTextSize(1);

  disp.setCursor(2, 2);
  disp.print("DIAGNOSA HARDWARE");
  disp.drawFastHLine(0, 12, 128, SSD1306_WHITE);

  disp.setCursor(2, 15);
  disp.printf("SHT30:%s  RTC:%s",
              state.sht30Available ? "OK " : "ERR",
              state.rtcAvailable ? "OK" : "ERR");
  disp.setCursor(2, 25);
  disp.printf("OLED1:%s  OL2:%s",
              state.oledAvailable ? "OK " : "ERR",
              state.oled2Available ? "OK" : "ERR");
  disp.setCursor(2, 35);
  disp.printf("SG90:%s   LMP:%d%%",
              (servoHwReady && sg90Servo.attached()) ? "OK" : "ERR",
              state.lampIntensity);
  disp.setCursor(2, 45);
  disp.printf("STP:%s  BZR:%s",
              state.motorRunning ? "RUN" : "RDY",
              state.buzzerMuted ? "MUTE" : "ON");

  disp.drawFastHLine(0, 53, 128, SSD1306_WHITE);
  disp.setCursor(2, 56);
  disp.print("Klik:Back Tahan:Scan");
  disp.display();
}

void tampilOLEDMenu(Adafruit_SSD1306& disp) {
  disp.clearDisplay();
  disp.setTextColor(SSD1306_WHITE);
  disp.setTextSize(1);

  disp.setCursor(2, 2);
  disp.printf("KENDALI ALAT %d/%d", oledMenuCursor + 1, OLED_MENU_COUNT);
  disp.drawFastHLine(0, 12, 128, SSD1306_WHITE);

  // Tampilkan 3 item sekaligus agar baris lega dan mudah dibaca
  int startIdx = (int)oledMenuCursor - 1;
  if (startIdx < 0) startIdx = 0;
  if (startIdx > (int)OLED_MENU_COUNT - 3) startIdx = (int)OLED_MENU_COUNT - 3;

  for (int row = 0; row < 3; row++) {
    int itemIdx = startIdx + row;
    int y = 15 + (row * 13);
    bool selected = (itemIdx == (int)oledMenuCursor);
    if (selected) {
      disp.fillRect(0, y - 1, 128, 11, SSD1306_WHITE);
      disp.setTextColor(SSD1306_BLACK);
      disp.setCursor(2, y);
      disp.print("> ");
    } else {
      disp.setTextColor(SSD1306_WHITE);
      disp.setCursor(2, y);
      disp.print("  ");
    }
    disp.print(truncateText(getOledMenuLabel((uint8_t)itemIdx), 18));
  }

  disp.setTextColor(SSD1306_WHITE);
  disp.drawFastHLine(0, 53, 128, SSD1306_WHITE);
  drawButtonHoldProgress(disp);
  disp.display();
}

void tampilOLEDPickDay(Adafruit_SSD1306& disp) {
  disp.clearDisplay();
  disp.setTextColor(SSD1306_WHITE);
  disp.setTextSize(1);

  disp.setCursor(2, 2);
  disp.print(state.incubationStatus == "running" ? "UBAH HARI INKUBASI" : "PILIH HARI MULAI");
  disp.drawFastHLine(0, 12, 128, SSD1306_WHITE);

  if (dayPickerValue == 0) {
    disp.setTextSize(1);
    disp.setCursor(16, 26);
    disp.print("[ BATAL / KEMBALI ]");
  } else {
    disp.setTextSize(2);
    char dBuf[16];
    snprintf(dBuf, sizeof(dBuf), "DAY %02d/21", dayPickerValue);
    disp.setCursor(10, 19);
    disp.print(dBuf);

    disp.setTextSize(1);
    disp.setCursor(18, 40);
    disp.print(dayPickerValue >= INCUBATION_LOCKDOWN_START ? "Fase: LOCKDOWN" : "Fase: SETTER");
  }

  disp.drawFastHLine(0, 53, 128, SSD1306_WHITE);
  if (stableBtnState == LOW && !btnLongPressHandled) {
    drawButtonHoldProgress(disp);
  } else {
    disp.setTextSize(1);
    disp.setCursor(2, 56);
    disp.print("Klik:+1Hr  Tahan:OK");
  }
  disp.display();
}

void tampilOLEDConfirm(Adafruit_SSD1306& disp, bool isStartAction) {
  disp.clearDisplay();
  disp.setTextColor(SSD1306_WHITE);
  disp.setTextSize(1);

  disp.setCursor(2, 2);
  disp.print(isStartAction ? "VERIFIKASI MULAI 2/2" : "VERIFIKASI STOP! 2/2");
  disp.drawFastHLine(0, 12, 128, SSD1306_WHITE);

  disp.setCursor(2, 16);
  if (isStartAction) {
    disp.printf("Mulai dari H-%02d/21?", pendingStartDay);
  } else {
    disp.printf("Hentikan H-%02d/21 skrg?", state.currentDay);
  }

  // Pilihan 0: BATAL | Pilihan 1: YA, KONFIRMASI
  const char* opt0 = "[ BATAL / KEMBALI ]";
  const char* opt1 = isStartAction ? "[ YA, MULAI SKRG! ]" : "[ YA, HENTIKAN! ]";

  for (int i = 0; i < 2; i++) {
    int y = 28 + (i * 12);
    bool sel = ((int)confirmChoiceIdx == i);
    if (sel) {
      disp.fillRect(2, y - 1, 124, 11, SSD1306_WHITE);
      disp.setTextColor(SSD1306_BLACK);
    } else {
      disp.setTextColor(SSD1306_WHITE);
    }
    disp.setCursor(6, y);
    disp.print(sel ? "> " : "  ");
    disp.print(i == 0 ? opt0 : opt1);
  }

  disp.setTextColor(SSD1306_WHITE);
  drawButtonHoldProgress(disp);
  disp.display();
}

void tampilOLEDToast(Adafruit_SSD1306& disp) {
  disp.clearDisplay();
  disp.setTextColor(SSD1306_WHITE);
  disp.drawRoundRect(2, 4, 124, 56, 4, SSD1306_WHITE);
  disp.setTextSize(1);
  disp.setCursor(12, 14);
  disp.print(truncateText(toastTitle, 18));
  disp.drawFastHLine(8, 26, 112, SSD1306_WHITE);
  disp.setCursor(10, 35);
  disp.print(truncateText(toastSubtitle, 19));
  if (servoTestActive || lampTestActive || state.motorRunning) {
    disp.setCursor(10, 47);
    if (servoTestActive) {
      disp.printf("SG90:%d Step:%s", lastServoHwAngle, state.motorRunning ? "RUN" : "OFF");
    } else if (lampTestActive) {
      disp.printf("Dimmer Lampu: %d%%", lampTestPct);
    } else {
      disp.print("Stepper: BERPUTAR");
    }
  }
  disp.display();
}

void updateOledDisplay() {
  if (!state.oledAvailable && !state.oled2Available) return;

  if (wifiUiPhase != WIFI_UI_NORMAL) {
    wifiAnimFrame++;
  }

  auto renderActiveWifiScreen = [&](Adafruit_SSD1306& disp) {
    if (wifiUiPhase == WIFI_UI_PORTAL) {
      tampilOLEDWifiPortal(disp);
    } else if (wifiUiPhase == WIFI_UI_CONNECTING) {
      tampilOLEDWifiConnecting(disp);
    } else if (wifiUiPhase == WIFI_UI_CONNECTED_ANIM) {
      tampilOLEDWifiConnected(disp);
    } else if (wifiUiPhase == WIFI_UI_FAILED_ANIM) {
      tampilOLEDWifiFailed(disp);
    } else {
      tampilOLED2(disp);
    }
  };

  auto renderInteractiveOrStatus = [&](Adafruit_SSD1306& disp) {
    if (localUiMode == LOCAL_UI_MENU) {
      tampilOLEDMenu(disp);
    } else if (localUiMode == LOCAL_UI_CONN_STATUS) {
      tampilOLEDConnStatus(disp);
    } else if (localUiMode == LOCAL_UI_TEST_MENU) {
      tampilOLEDTestMenu(disp);
    } else if (localUiMode == LOCAL_UI_HW_DIAG) {
      tampilOLEDHwDiag(disp);
    } else if (localUiMode == LOCAL_UI_PICK_DAY) {
      tampilOLEDPickDay(disp);
    } else if (localUiMode == LOCAL_UI_CONFIRM_START) {
      tampilOLEDConfirm(disp, true);
    } else if (localUiMode == LOCAL_UI_CONFIRM_STOP) {
      tampilOLEDConfirm(disp, false);
    } else if (localUiMode == LOCAL_UI_TOAST) {
      tampilOLEDToast(disp);
    } else if (wifiUiPhase != WIFI_UI_NORMAL) {
      renderActiveWifiScreen(disp);
    } else {
      tampilOLED2(disp);
    }
  };

  // Jika kedua OLED terpasang (mendukung opsi Tukar Layar 1 <-> 2):
  if (state.oledAvailable && state.oled2Available) {
    Adafruit_SSD1306& sensorDisp = state.oledSwapScreens ? oled2 : oled;
    Adafruit_SSD1306& statusDisp = state.oledSwapScreens ? oled : oled2;
    tampilOLED1(sensorDisp);
    renderInteractiveOrStatus(statusDisp);
    return;
  }

  // Jika hanya 1 OLED terpasang: prioritaskan Menu / Verifikasi 2 Langkah saat sedang dibuka
  Adafruit_SSD1306& activeDisp = state.oledAvailable ? oled : oled2;
  if (localUiMode != LOCAL_UI_HOME) {
    renderInteractiveOrStatus(activeDisp);
    return;
  }
  if (wifiUiPhase == WIFI_UI_CONNECTING ||
      wifiUiPhase == WIFI_UI_CONNECTED_ANIM ||
      wifiUiPhase == WIFI_UI_FAILED_ANIM) {
    renderActiveWifiScreen(activeDisp);
    return;
  }

  if (((millis() / 5000UL) % 2UL) == 0UL) {
    tampilOLED1(activeDisp);
  } else if (wifiUiPhase == WIFI_UI_PORTAL) {
    tampilOLEDWifiPortal(activeDisp);
  } else {
    tampilOLED2(activeDisp);
  }
}

