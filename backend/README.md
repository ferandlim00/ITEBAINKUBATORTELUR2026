# Smart Hatchery Monitoring — Backend Go Fiber

Backend **Go Fiber v3** + **MySQL** menyediakan REST API untuk aplikasi operator dan MQTT bridge untuk firmware ESP32 DOIT DevKit V1, selaras penuh dengan:
- `PRD_Inkubator_Telur_IoT_Revisi_v2.docx` (v2.0)
- `Kontrak_API_Smart_Hatchery_v2_Final.docx` (v2.1)
- Frontend SvelteKit (`frontend/src/lib/api.js`, termasuk `/api/telemetry/history`)
- Firmware ESP32 (`ESP/sketch_nov6a/sketch_nov6a.ino`)

---

## Fitur Utama

1. **Keamanan & Autentikasi Operator**
   - Password di-hash dengan **Argon2id** (`golang.org/x/crypto/argon2`).
   - Cookie sesi `HttpOnly`, `SameSite=Strict`, `Secure` (konfigurasi via `COOKIE_SECURE`).
   - Rate-limiting login maksimal **5 percobaan gagal per menit per IP** (balas HTTP `429`).
   - Kredensial kata sandi Wi-Fi dienkripsi dengan **AES-256-GCM** (nonce unik tiap enkripsi) dan bersifat *write-only* (tidak pernah dikembalikan ke UI maupun dicatat di audit log).
2. **Validasi Ketat & Pengaman Aktuator**
   - Menolak perintah jika alat `offline` atau data kedaluwarsa (`> 15 detik`).
   - Lampu manual dikunci `0–80%`, ventilasi `0–90°`, target suhu `36.5–38.5°C`, motor `interval_minutes` `30–480`.
   - `turn_now` ditolak jika inkubasi `idle`, memasuki fase `lockdown` (Hari 19–21), motor sedang berputar, atau motor mengalami gangguan.
3. **Sinkronisasi ESP32 & Grafik Historis**
   - Menerima telemetri ESP32 melalui MQTT dan meneruskannya ke handler `POST /api/device/telemetry` (`X-Device-Key`).
   - Menerbitkan balasan berisi antrean perintah dan pengaturan ke topik balasan device.
   - Mengembalikan antrean `pending_command` (`dispatched` $\rightarrow$ `executed`/`failed`) dan `settings` terbaru ke ESP32.
   - Menyediakan endpoint `GET /api/telemetry/history` dengan *downsampling/bucketing* otomatis sesuai parameter `max_points`.
   - Memantau status kedaluwarsa (`stale_seconds: 15`) di background dan memicu notifikasi **Telegram Bot** opsional untuk peringatan berlevel `high`.

### Konfigurasi MQTT

Di Docker Compose, Mosquitto hanya dibind ke `127.0.0.1:1883` secara default. Untuk penggunaan LAN privat, set `MQTT_PORT_BIND` pada `.env` ke IP privat server, misalnya `192.168.1.10:1883:1883`, lalu batasi firewall agar hanya jaringan ESP32 yang dapat mengakses port 1883. Jangan publikasikan port tanpa TLS ke internet.

- `DEVICE_ID` dan `DEVICE_API_KEY`: harus sama dengan identitas dan API key di firmware. API key juga menjadi password MQTT client ESP32.
- `MQTT_PASSWORD`: password acak khusus koneksi bridge backend ke broker; isi di root `.env` yang dipakai Docker Compose.
- `MQTT_USERNAME` backend tetap `backend`; ACL Mosquitto membatasi client perangkat ke topik berdasarkan nama user/device.
- ESP32 publish ke `hatchery/<DEVICE_ID>/telemetry` dan menerima perintah/pengaturan dari `hatchery/<DEVICE_ID>/response`.
- Atur `MQTT_BROKER_HOST` di `ESP/smart_hatchery_modular/app_state.cpp` ke alamat IP privat broker.
- Firmware memakai library Arduino **PubSubClient**. REST `/api/device/telemetry` tetap ada untuk kompatibilitas klien lama.

---

## Cara Menjalankan di Lokal

### 1. Jalankan MySQL
Pastikan layanan MySQL berjalan di komputer Anda (misal lewat **XAMPP**, **Laragon**, atau service MySQL lokal pada port `3306`).
*(Backend otomatis membuat database `smart_hatchery`, seluruh tabel, serta akun awal `operator1` saat pertama kali dijalankan. File SQL manual juga tersedia di `internal/database/schema.sql`).*

### 2. Siapkan File `.env`
Salin `.env.example` menjadi `.env`:
```powershell
cd C:\ITIOT\backend
copy .env.example .env
```
Sesuaikan `DB_USER`, `DB_PASSWORD`, dan `DB_NAME` dengan MySQL lokal Anda.

### 3. Jalankan Backend Go Fiber
```powershell
cd C:\ITIOT\backend
go run ./cmd/server
```
Server akan berjalan di **`http://localhost:3000`**.

### 4. Sambungkan Frontend SvelteKit
Di folder `C:\ITIOT\frontend`, salin `.env.example` menjadi `.env` dan ubah menjadi:
```env
VITE_USE_MOCK=false
```
Lalu jalankan `npm run dev` di `C:\ITIOT\frontend` dan buka `http://localhost:5173`.
Login menggunakan akun default:
- **Username:** `operator1`
- **Password:** `operator12345`

---

## Menambah Akun Operator / Reset Kata Sandi (CLI)

Gunakan CLI `cmd/create-user` (otomatis melakukan hash Argon2id dan mencatat `audit_logs`):

- **Jika menjalankan via Docker / VPS:**
  ```bash
  docker exec -it smart-hatchery-backend ./create-user -username operator2 -password PasswordBaru123
  ```
- **Jika menjalankan langsung lewat Go di lokal:**
  ```powershell
  cd C:\ITIOT\backend
  go run ./cmd/create-user -username operator2 -password PasswordBaru123
  ```
- Tambahkan flag `-update` jika ingin memperbarui kata sandi akun yang sudah terdaftar:
  ```bash
  docker exec -it smart-hatchery-backend ./create-user -username operator1 -password PasswordBaru123 -update
  ```
