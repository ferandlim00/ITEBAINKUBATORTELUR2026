# Panduan Persiapan Arduino IDE, Arsitektur Modular, & Logika Fuzzy (ESP32 DOIT 30-Pin)

Dokumen ini berisi panduan konfigurasi hardware, library, kontrak perintah siklus (`start_day` / `set_day`), serta desain kendali **Fuzzy Mamdani + 4-Mode Ventilasi** untuk firmware modular [smart_hatchery_modular.ino](file:///c:/ITIOT/ESP/smart_hatchery_modular/smart_hatchery_modular.ino) pada **ESP32 DOIT DevKit V1 (30-Pin)**.

---

## 1. Persiapan Board di Arduino IDE

1. Buka **Arduino IDE** $\rightarrow$ masuk ke menu **File > Preferences**.
2. Pada kolom **Additional Boards Manager URLs**, masukkan URL berikut:
   ```text
   https://espressif.github.io/arduino-esp32/package_esp32_index.json
   ```
3. Buka menu **Tools > Board > Boards Manager**, cari **`esp32`** (oleh *Espressif Systems*), lalu klik **Install** (mendukung versi **2.0.x** maupun **3.x**).
4. Pilih Board & Pengaturan Port:
   * **Board:** `DOIT ESP32 DEVKIT V1`
   * **Upload Speed:** `921600` (atau `115200` / `460800`)
   * **Flash Frequency:** `80MHz`
   * **Mode Operasi (`config.h`):** `#define OFFLINE_LOCAL_TEST_MODE 0` (Wi-Fi & sinkronisasi Backend Go Fiber aktif secara bawaan).

---

## 2. Daftar Lengkap Library yang Wajib Diinstal

### A. Library Eksternal (via **Tools > Manage Libraries...**)

| No | Nama di Library Manager | File Header (`#include`) | Pembuat | Kegunaan pada Alat |
|---|---|---|---|---|
| 1 | **ArduinoJson** *(versi 7.x)* | `<ArduinoJson.h>` | *Benoit Blanchon* | Serialisasi telemetri JSON 5 detik & parsing perintah Backend Go Fiber |
| 2 | **Adafruit SHT31 Library** | `<Adafruit_SHT31.h>` | *Adafruit* | Membaca sensor suhu & kelembapan **SHT30-D / SHT31-D (`0x44`)** |
| 3 | **Adafruit GFX Library** | `<Adafruit_GFX.h>` | *Adafruit* | Engine grafis inti untuk teks, garis, dan ikon bitmap (`PROGMEM`) |
| 4 | **Adafruit SSD1306** | `<Adafruit_SSD1306.h>` | *Adafruit* | Driver utama untuk **Dual OLED 0.96" 128x64 (`0x3C`)** |
| 5 | **Adafruit BusIO** | *(Dependensi I2C/SPI)* | *Adafruit* | Dependensi wajib bagi `Adafruit_SHT31`, `Adafruit_SSD1306`, `Adafruit_GFX`, dan `RTClib` |
| 6 | **RTClib** | `<RTClib.h>` | *Adafruit* | Membaca & menyinkronkan waktu ke **RTC DS3231SN (`0x68`)** |
| 7 | **ESP32Servo** | `<ESP32Servo.h>` | *Kevin Harrington, John K. Bennett* | Menggerakkan **Servo SG90 Posisional (`GPIO 23`, `50Hz`, `500–2400 µs`)** |

### B. Library Bawaan Core ESP32
- `<Arduino.h>`, `<Wire.h>` (`Wire` untuk I2C-1 & `TwoWire I2C_Dua = TwoWire(1)` untuk I2C-2)
- `<WiFi.h>`, `<WiFiClientSecure.h>`, `<HTTPClient.h>`, `<WebServer.h>`, `<DNSServer.h>`
- `<Preferences.h>` (memori NVS anti-reset), `<time.h>` (sinkronisasi jam NTP dengan kompensasi `timeSyncedReal`)
- `<esp_arduino_version.h>`, `<soc/gpio_struct.h>` (akses register GPIO cepat untuk ISR AC Dimmer)

---

## 3. Mapping Pin Perangkat Keras Aktif

| Pin ESP32 | Perangkat Keras | Konfigurasi di Kode | Cara Kerja di Firmware |
|---|---|---|---|
| **GPIO 16 (RX2)** | SDA2 Bus I2C-2 | `I2C_Dua.begin(16, 17)` | Jalur data khusus **OLED-2 (`0x3C`)** (Wi-Fi dBm, `SETTER`/`LOCKDOWN`, `DAY XX/21`, Waktu Mulai, & Menu Interaktif). |
| **GPIO 17 (TX2)** | SCL2 Bus I2C-2 | `I2C_Dua.begin(16, 17)` | Jalur clock khusus **OLED-2 (`0x3C`)** (dicek via `I2C_Dua.endTransmission()`). |
| **GPIO 19** | Buzzer SFM-27 (+) | `OUTPUT` / LEDC Ch 4 | Alarm lagu rock non-blocking (*Linkin Park - Numb*, *Queen - We Will Rock You*, *Deep Purple - Smoke on the Water*) + fitur **Mute**. |
| **GPIO 21 / 22** | SDA1 / SCL1 Bus I2C-1 | `Wire.begin(21, 22)` | Terhubung ke **SHT30 (`0x44`)**, **OLED-1 (`0x3C`)**, dan **RTC DS3231 (`0x68`)**. |
| **GPIO 23** | Signal Servo **SG90** | `sg90Servo.attach(23, 500, 2400)` | PWM posisional `50Hz` (`0°–90°`): 4 mode otomatis (`0°, 15°, 40°, 90°`) atau mode manual (`0°–90°`). |
| **GPIO 25** | PWM / DIM RobotDyn AC Dimmer | `OUTPUT` (Gate Triac) | Pulsa pemicu $200\ \mu\text{s}$ via timer hardware $100\ \mu\text{s}$ (*phase-cut* bohlam 60W). |
| **GPIO 26 / GPIO 4** | Push Button Utama & Alt | `INPUT_PULLUP` (`LOW`) | Klik singkat: buka/geser menu atau tambah hari (`+1`). Tahan `≥ 0.85s`: pilih/konfirmasi verifikasi 2 langkah. |
| **GPIO 32, 33, 27, 13** | **Stepper 28BYJ-48 + ULN2003** (`IN1..IN4`) | Half-step 8 fase non-blocking | Memutar rak pembalik telur bergantian CW/CCW sesuai jadwal/kecepatan; seluruh koil wajib `LOW` (`0 mA`) saat *idle* agar dingin. |
| **GPIO 34** | Z-C RobotDyn AC Dimmer | `INPUT` (`RISING` ISR) | Deteksi *Zero-Crossing* AC 50Hz setiap $10\ \text{ms}$ ($10.000\ \mu\text{s}$). |

---

## 4. Fitur Penyesuaian Hari Inkubasi (`start_day` & `set_day`) & Anti-Lompat NTP

1. **Kontrak Perintah JSON (`target: "incubation"` pada `network_api.cpp`):**
   * `{"target": "incubation", "action": "start", "start_day": 5}` — Memulai siklus 21 hari langsung dari hari ke-`1..21` (`start_day` opsional, default `1`). Menghitung `startedAtEpoch = now - (day - 1) * 86400` dan `finishAtEpoch = startedAtEpoch + 21 * 86400`.
   * `{"target": "incubation", "action": "set_day", "start_day": 19}` — Mengubah hari berjalan (`1..21`) saat status `running`. Bila `>= 19`, sistem otomatis masuk `lockdown`, menghentikan Stepper 28BYJ-48, dan mengevaluasi ulang bukaan ventilasi (`40°`).
   * `{"target": "incubation", "action": "stop"}` — Menghentikan siklus kembali ke `idle`.
2. **Kontrol Lokal (Tanpa Internet):**
   * **Menu OLED:** Pilih menu **`Hari Awal: H-XX`** (saat *idle*) atau **`Atur Hari: H-XX`** (saat *running*) $\rightarrow$ klik singkat untuk menggeser `DAY 01/21 .. DAY 21/21` $\rightarrow$ tahan tombol `0.85s` untuk menerapkan.
   * **Serial Monitor (`115200` baud):** Ketik `start 5` untuk mulai dari Hari ke-5, atau `day 19` saat siklus berjalan.
3. **Kompensasi Sinkronisasi Waktu Nyata (`timeSyncedReal` di `time_nvs.cpp`):**
   * Bila siklus dimulai saat alat belum mendapat jam NTP/RTC (masih memakai *fallback epoch*), begitu jam nyata (`> 1700000000`) pertama kali aktif, firmware otomatis menggeser `startedAtEpoch`, `finishAtEpoch`, `lastTurnedEpoch`, dan `nextTurningEpoch` sebesar `(newRealNow - oldFallbackNow)` lalu menyimpannya ke NVS sehingga `currentDay` tidak melompat ke Hari 21.

---

## 5. Kendali Fuzzy Mamdani Lampu Pemanas & 4-Mode Bertahap Ventilasi SG90

1. **Lampu Pemanas 60W (`evaluateFuzzyControl` di `fuzzy_control.cpp`):**
   * Menggunakan **Fuzzy Mamdani 2-Input ($e$, $\Delta e$) $\times$ 9 Aturan** dengan defuzzifikasi *Centroid* (`0–100%`), dilengkapi filter EMA SHT30, koreksi bias adaptif (`LAMP_ADAPTIVE_KI`), dan pembatas laju perubahan (*slew-rate limiter*) agar nyala bohlam halus dan bebas osilasi. Pada mode Manual, intensitas dibatasi maksimal **`80%`**.
2. **Ventilasi Servo SG90 (`evaluateVentilationModes` di `fuzzy_control.cpp`):**
   * Mode Otomatis mengatur SG90 dalam **4 mode bertahap** dengan jeda anti-goyang (*dwell time* `15 detik`):
     * **Mode 0 — Tutup (`0°`):** Saat suhu terlalu dingin di fase Setter.
     * **Mode 1 — Oksigen Minimal (`15°`):** Operasi normal fase Setter.
     * **Mode 2 — Sirkulasi / Lockdown (`40°`):** Membuang panas/kelembapan berlebih atau kebutuhan oksigen tinggi di **Fase Lockdown (Hari 19–21)**.
     * **Mode 3 — Darurat Panas (`90°`):** Bukaan penuh seketika saat $T \ge 38.5^\circ\text{C}$ atau $e \ge +0.70^\circ\text{C}$.
3. **Deteksi Alert & Kesehatan Perangkat (`network_api.cpp` & `app_state.cpp`):**
   * Setiap 5 detik mengirim `active_alerts` (`over_temperature`, `low_temperature`, `sensor_error`, `humidity_warning` sesuai fase Setter `45–70%` vs Lockdown `60–78%`, `communication`, `motor_fault`, serta `hardware_fault` untuk RTC `0x68`, kedua OLED `0x3C`, dan Servo SG90 `GPIO 23`).
