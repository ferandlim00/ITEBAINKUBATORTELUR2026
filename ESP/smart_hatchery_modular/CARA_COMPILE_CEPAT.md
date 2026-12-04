# Panduan Compile & Upload Cepat (Smart Hatchery Modular)

Folder ini adalah arsitektur firmware modular utama untuk **Smart Hatchery ESP32 DOIT DevKit V1 (30-Pin)**. Kode dipecah ke beberapa modul `.h` / `.cpp` agar *incremental build* di Arduino IDE maupun `arduino-cli` berjalan jauh lebih cepat tanpa mengubah kontrak JSON Backend Go Fiber.

## Daftar Modul

| File | Isi |
|---|---|
| `smart_hatchery_modular.ino` | Entrypoint `setup()` dan `loop()` |
| `config.h` | Pin GPIO, konstanta hardware, URL backend, & batas keamanan |
| `app_state.h` / `.cpp` | Objek hardware, struct `IncubatorState`, deteksi `refreshHardwareStatus`, & `buildDeviceCondition` |
| `dimmer_isr.h` / `.cpp` | Driver RobotDyn AC Dimmer (Zero-Cross `GPIO 34` + Timer 100 us `GPIO 25`) |
| `time_nvs.h` / `.cpp` | Sinkronisasi waktu NTP + RTC DS3231 (`timeSyncedReal` anti-lompat hari) & penyimpanan NVS |
| `actuators.h` / `.cpp` | Servo **SG90** posisional (`GPIO 23`, `50Hz`, `500–2400 µs`), Stepper **28BYJ-48 + ULN2003** (`GPIO 32/33/27/13`, half-step 8 fase, koil `LOW` saat idle), & Buzzer rock (`GPIO 19`) |
| `fuzzy_control.h` / `.cpp` | Fuzzy Mamdani lampu, 4-mode ventilasi (`0°, 15°, 40°, 90°`), siklus 21 hari, & sensor SHT30 |
| `oled_ui.h` / `.cpp` | Bitmap `PROGMEM`, tampilan Dual OLED SSD1306 (`Wire` & `I2C_Dua`), & layar pilih hari (`1..21`) |
| `button_menu.h` / `.cpp` | Push button (`GPIO 26` / `GPIO 4`), verifikasi 2 langkah, pemilih `start_day`/`set_day`, & menu OLED |
| `network_api.h` / `.cpp` | Hotspot Captive Portal, parsing perintah JSON (`start_day`, `set_day`, aktuator), `active_alerts`, & task MQTT Core 0 |
| `serial_console.h` / `.cpp` | Kontrol & pengujian seluruh aktuator serta hari inkubasi langsung via Serial Monitor (`115200`) |

---

## Mode Online Wi-Fi (Default) vs Mode Offline Lokal

Di [config.h](config.h) baris paling atas terdapat flag:

```cpp
#define OFFLINE_LOCAL_TEST_MODE  0
```

- **`0` (Default — Mode Online):** Mengaktifkan Wi-Fi Station, Hotspot Captive Portal (`192.168.4.1`), sinkronisasi jam NTP, dan pertukaran telemetri/perintah MQTT tiap 5 detik.
- **`1` (Mode Pengujian Lokal Tanpa Wi-Fi):** Mematikan radio Wi-Fi (`WIFI_OFF`) untuk pengujian meja dengan kabel USB laptop tanpa gangguan lonjakan arus Wi-Fi.

### Koneksi MQTT (Jaringan Privat)

Instal library **PubSubClient** melalui Arduino Library Manager. Atur `MQTT_BROKER_HOST` di `app_state.cpp` ke IP privat server Mosquitto; port default `1883`. ESP32 dan broker harus bisa saling menjangkau pada jaringan privat yang sama. Jangan membuka port MQTT tanpa TLS ke internet. `DEVICE_ID` dan `DEVICE_API_KEY` firmware harus sama dengan `.env` Docker.

### Perintah Kontrol Terminal (Serial Monitor `115200` baud)
- `help` — tampilkan semua perintah
- `status` — cetak status sensor, waktu NTP/RTC, SG90, Stepper 28BYJ-48, lampu, & buzzer
- `servo 0` / `servo 45` / `servo 90` — gerak Servo SG90 manual (`0..90°`)
- `servo auto` / `servo test` — mode otomatis 4-tahap atau tes ayun SG90
- `turn` / `turn stop` — jalankan / hentikan Stepper 28BYJ-48 (koil otomatis `LOW` saat berhenti)
- `lamp 0..80` / `lamp auto` — atur dimmer lampu manual/auto
- `buzzer test` / `buzzer mute` / `buzzer unmute` — tes lagu rock / bisukan buzzer
- `start` / `start <1-21>` — mulai siklus inkubasi 21 hari dari Hari ke-1 atau hari tertentu (mis. `start 5`)
- `day <1-21>` — sesuaikan hari inkubasi yang sedang berjalan (mis. `day 19` untuk masuk fase Lockdown)
- `stop` — hentikan siklus inkubasi (kembali ke `idle`)
- `alltest` — uji berbarengan Buzzer + SG90 + Stepper + cetak status hardware

---

## Cara 1: Optimasi di Arduino IDE (Paling Mudah)

1. Buka file `smart_hatchery_modular.ino` di **Arduino IDE** (semua file `.h`/`.cpp` akan otomatis terbuka sebagai tab).
2. Di menu **Tools**:
   - **Board**: `DOIT ESP32 DEVKIT V1`
   - **Upload Speed**: `921600` *(atau `460800` jika kabel/chip serial kurang stabil)*.
   - **Flash Frequency**: `80MHz`
3. **Tips Kecepatan di Windows:**
   Tambahkan folder berikut ke **Windows Security → Virus & threat protection → Manage settings → Exclusions**:
   - Folder `ESP` di project ini
   - `%LOCALAPPDATA%\Arduino15`
   - `%LOCALAPPDATA%\arduino_cache_hatchery`

---

## Cara 2: Compile & Upload Super Cepat via Terminal (`fast_build.ps1`)

Skrip `fast_build.ps1` otomatis mendeteksi `arduino-cli` (baik dari `PATH`, instalasi standar, maupun bawaan Arduino IDE 2.x) dan menyimpan cache di `%LOCALAPPDATA%\arduino_cache_hatchery`:

```powershell
# Compile saja (verifikasi bersih tanpa upload)
.\fast_build.ps1

# Compile + Upload langsung ke COM3 pada 921600 baud
.\fast_build.ps1 -Port COM3
```
