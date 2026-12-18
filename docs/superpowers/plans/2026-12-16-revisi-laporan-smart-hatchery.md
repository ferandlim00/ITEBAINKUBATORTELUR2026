# Rencana Revisi Laporan Akhir Smart Hatchery

> **Untuk agen pelaksana:** gunakan superpowers:executing-plans (atau subagent-driven-development) untuk mengerjakan rencana ini per tugas. Langkah memakai checkbox (`- [ ]`).

**Tujuan:** Laporan `Laporan/Laporan_Proyek_Smart_Hatchery_Monitoring_Mendeley.docx` sesuai dengan sistem yang benar-benar dibangun, rapi formatnya, lengkap gambar/fotonya, dan didukung 13 jurnal yang terverifikasi.

**Pendekatan:** Docx diedit langsung pada XML (unpack → edit `word/document.xml` → zip), sesuai skill `anthropic-skills:docx`, agar 41 sitasi Mendeley, gaya, dan header/footer tetap utuh. Diagram yang salah digambar ulang sebagai HTML/SVG dan dirender ke PNG lewat Edge headless. Foto dimasukkan oleh skrip yang mencocokkan nama file di folder `Foto/` dengan kotak placeholder di docx.

**Alat:** Python 3.13 (`python-docx` 1.2.0, `pymupdf`), Word (untuk Mendeley dan ekspor PDF), Edge headless, `pdftotext`. Pandoc dan LibreOffice tidak terpasang.

**Sumber kebenaran:** kode di repo ini (`ESP/smart_hatchery_modular/`, `backend/`, `frontend/`, `android-*/`, `docker-compose.yml`). Jika laporan berbeda dengan kode, kode yang benar.

## Aturan Global

- File backup `Laporan_Proyek_Smart_Hatchery_Monitoring_Mendeley_BACKUP.docx` tidak boleh diubah.
- Format kampus (sudah dipakai, pertahankan): A4; margin atas dan kiri 4 cm, bawah dan kanan 3 cm; Times New Roman 12 pt; spasi 1,5; rata kanan-kiri; halaman awal Romawi kecil, Bab I sampai Lampiran angka Arab; sitasi APA 7 lewat Mendeley.
- Istilah asing dicetak miring kecuali nama produk/kode (contoh: *prototyping*, *slew-rate limiter*; `turn_now` tetap format kode).
- Angka di teks harus sama dengan konstanta di kode (lihat Tabel Ketidaksesuaian).
- Semua ubahan teks dikerjakan pada salinan kerja, lalu dibandingkan dengan backup sebelum dianggap selesai.

## Keputusan yang Dibutuhkan dari Tim (sebelum Tugas 3)

1. **Servo ventilasi:** firmware dan laporan memakai **SG90**. Namun satu-satunya sketsa uji di repo adalah `ESP/uji_servo_mg996r/` (MG996R 360°, GPIO 23), sedangkan `uji_servo_sg90` dan `uji_stepper_28byj48` yang disebut laporan tidak ada. Servo mana yang terpasang di alat?
2. **Jurnal ke-13:** folder hanya berisi 12 jurnal unik (lihat Tugas 2). Usulan topik jurnal ke-13: MQTT untuk monitoring IoT, karena sistem memakai MQTT tetapi tidak ada rujukannya. Tim memilih dan mengunduh PDF-nya sendiri, lalu menambahkannya ke Mendeley.
3. **Data uji lab dan RAB:** angka pengukuran multimeter, uji kestabilan, uji black box, dan harga komponen hanya bisa diisi tim. Laporan tidak boleh memuat angka karangan.

---

## A. Ketidaksesuaian Laporan dengan Sistem

| No | Bagian laporan | Isi laporan sekarang | Kondisi sistem sebenarnya | Perbaikan |
|---|---|---|---|---|
| 1 | 1.1, 2.3.1, 3.3, 3.5.1, Gambar 3.2, 3.3, Tabel 3.4 no. 10, 5.1 | Core 0 mengirim **HTTP/TLS POST** `/api/device/telemetry` tiap 5 detik | Firmware modular memakai **MQTT (PubSubClient)**: publish `hatchery/<DEVICE_ID>/telemetry`, subscribe `hatchery/<DEVICE_ID>/response`. Backend `services/mqtt_bridge.go` meneruskannya ke handler REST lewat loopback | Ganti semua deskripsi transport. Tambah sub-bab singkat "Alur MQTT dan Mosquitto" di 3.3 |
| 2 | 4.2, Tabel 2.4, Gambar 3.2 | Docker Compose = MySQL, backend, frontend | Compose punya 4 layanan: **Mosquitto** `eclipse-mosquitto:2` (ACL per perangkat, `allow_anonymous false`), MySQL, backend, frontend | Tambah Mosquitto dan `github.com/eclipse/paho.mqtt.golang v1.5.0` serta PubSubClient |
| 3 | 1.1, 1.2, 3.5.2.2, Tabel 3.5, Gambar 3.7, 5.1 | MySQL **9 tabel** | **10 tabel**; yang hilang `incubation_cycles` (rekap per siklus) | Tambah baris tabel, gambar ulang ERD |
| 4 | Gambar 3.2, Lampiran B, Tabel B.1 | **19 endpoint** | **23 endpoint**. Belum tercatat: `GET /api/incubation-cycles`, `GET /api/incubation-cycles/report`, `GET /api/incubation-cycles/:id/report`, `GET /api/settings/backup` | Tambah 4 baris, ubah semua "19" jadi "23" |
| 5 | 3.5.1, Tabel 3.4 no. 12, Tabel 4.1 baris 4–5, Tabel 3.1 (Fernandoz) | Ada sketsa `uji_servo_sg90` dan `uji_stepper_28byj48` dengan ukuran flash | Hanya ada `ESP/uji_servo_mg996r/`. Firmware modular = 1 `.ino` + `config.h` + 9 pasang `.h/.cpp` = **11 unit** | Sesuaikan dengan keputusan tim no. 1; hapus angka flash yang tidak bisa dibuktikan |
| 6 | Tabel 4.1 baris 1 | `go test` 6 paket lulus | Benar (dijalankan ulang 16-12-2026: create-user, crypto, handlers, middleware, models, services lulus) | Pertahankan; jalankan ulang saat final dan screenshot untuk Lampiran D.3 |
| 7 | Tabel 4.1 baris 2–3 | Vite build 192 modul; firmware 1.065.989 byte (81%) | Belum diverifikasi ulang (folder `frontend/build` tidak ada) | Jalankan `npm run build` dan `fast_build.ps1`, salin angka asli |
| 8 | 2.4.2 | "e ≥ +0,7 0 °C" (ada tab nyasar) | `e >= 0.70f` | Perbaiki jadi "e ≥ +0,70 °C" |
| 9 | Tabel 3.6 Android WebView | Tidak disebut | `android-app/AndroidManifest.xml` memakai `usesCleartextTraffic="true"` | Catat sebagai keterbatasan di 5.2, atau hapus atribut itu di kode |
| 10 | 1.1 vs 2.1 | Latar belakang: manual 40% (2 dari 5); Kajian: 100% (6 dari 6) | Keduanya benar menurut jurnal Syahputra | Tidak perlu diubah |

Yang sudah sesuai kode dan tidak perlu diubah: pin GPIO; EMA α 0,25/0,20; Ki 0,40, bias ±35%, slew 1,5/4,0% dengan ambang 0,45 °C; ventilasi 0/15/40/90° dengan jeda 15 detik dan histeresis RH 4%; 9 aturan fuzzy (Tabel 2.3 cocok dengan `fuzzy_control.cpp:199-201`); batas motor 30–480 menit, 5–60 detik, 10–70%; interval sensor 2 detik, OLED 1 detik, telemetri 5 detik; Argon2id 64 MiB/t=3/p=2; token 32 byte, sesi 24 jam, HttpOnly, SameSite=Strict; rate limit 5 kali per menit; HTTP 409 saat data basi dan saat `turn_now` di fase lockdown; HTTP 400 untuk lampu > 80%; FCM HTTP v1; rumus skor stabilitas; Captive Portal `SmartHatchery-Setup`; Android Native 5 tab.

## B. Bagian yang Belum Dikerjakan

| Bagian | Isi yang kurang | Sumber |
|---|---|---|
| Gambar 2.1, 2.2 | Foto komponen | Foto tim |
| Gambar 4.1, 4.2, 4.5 | Foto boks, OLED, pengukuran multimeter | Foto tim |
| Gambar 4.3 | Screenshot 7 halaman web | Bisa diambil dengan browser dari server yang berjalan |
| Gambar 4.4 | Screenshot Android dan notifikasi FCM | HP tim |
| Gambar 4.6 | Grafik `/grafik` setelah uji | Server dan alat menyala |
| Tabel 4.2–4.5 dan rekap 4.6 | Semua isian `[ ... ]` | Pengukuran lab |
| Lampiran A.1 | Kode lengkap (opsional) | Repo |
| Lampiran C.1, Tabel C.1 | Skematik cetak dan harga pos 4–6 serta total | Nota tim. Skematik terbaru ada di `../ITEBAINKUBATORTELUR2026-main-dos/skematik_filter_i2c/` |
| Lampiran D.1–D.3 | Foto tim, foto uji aktuator, screenshot terminal | Foto tim dan terminal |
| Bab V | Kesimpulan belum memuat hasil uji nyata | Setelah tabel uji terisi |

## C. Jurnal: Temuan

- Folder `Laporan/Jurnal/` berisi 13 PDF, tetapi `10812-37407-1-PB.pdf` dan `PENINGKATAN_PRODUKTIVITAS_TERNAK_AYAM_MELALUI_TEKN.pdf` adalah **file yang identik** (MD5 `e51b3ad9…`). Jadi baru ada **12 jurnal unik**, sama dengan 12 entri Daftar Pustaka.
- Kesesuaian dengan sistem: kedua belas jurnal relevan (inkubator, fuzzy, IoT, kontrol lampu). Jurnal yang paling dekat dengan sistem: Simangunsong (ESP32 + SHT30 + fuzzy + web), Syahputra (ESP32 + RTC + stepper), dan Karsid (PWM dibanding ON/OFF). Belum ada rujukan untuk MQTT, FreeRTOS, dan keamanan web.
- Klaim di Tabel 2.1 atau Bab 2.1 yang tidak sesuai dengan isi jurnal:

| Jurnal | Klaim laporan | Isi jurnal | Koreksi |
|---|---|---|---|
| Dian D. et al. (2020) | ATmega; uji multimeter; stop putar Hari 19–21 | Arduino Uno ATmega328, DHT11, LCD, motor AC asinkron yang membalik telur tiap 3 jam. Tidak ditemukan uji multimeter maupun Hari 19–21 | Ganti kolom Metode/Hasil. Cari rujukan lain untuk fase lockdown, misalnya Herawan yang memantau embrio sampai Hari 19. URL Scribd diganti URL resmi jurnal INDEPT |
| Herawan et al. (2025) | Suhu 37,77–37,82 °C; candling | Suhu 37,5 ± 0,5 °C; DHT22, STC1000, ACS712, INA219; cek fertil hari ke-4 | Sesuaikan angka suhu |
| Islamiyah & Arifin (2023) | Sensor suhu/RH; 9 aturan | Sensor DS18B20 (suhu saja); keluaran PWM kipas dan lampu; hasil berupa simulasi; jumlah aturan "9" tidak ditemukan | Perbaiki komponen; hapus "9 aturan" kecuali tim menemukan angkanya |
| Liswardani et al. (2023) | Daya tetas hingga 95% | Angka 95% dikutip dari rujukan [3], bukan hasil penelitian mereka | Tulis sebagai kutipan sekunder atau hapus |
| Putri et al. (2023) | Stepper 28BYJ-48; uji Black Box dan White Box | ATmega328/Arduino Uno, DHT11, motor stepper tanpa tipe; metode 7 tahap; uji Black Box/White Box tidak ditemukan | Perbaiki. Rujukan Black/White Box di 3.2 pindahkan ke jurnal yang memuatnya, atau jurnal ke-13 |
| Simangunsong et al. (2025) | Memvalidasi SHT30 pada iklim Kota Batam | SHT30 terbukti; penulis dari Polibatam; daya tetas 71,4% | Ganti klaim "iklim Batam" dengan "daya tetas 71,4%" |
| Wati et al. (2023) | DHT22 | DHT11 (akurasi 99,02% benar) | DHT22 jadi DHT11 |
| Yuda & Sutabri (2025) | 37,8 °C ± 1 °C | 37,5–38,5 °C, RH 55–60% | Perbaiki angka |
| Syahputra et al. (2025) | Stepper 28BYJ-48 + ULN2003 | Hanya "motor stepper" (tipe tidak disebut), rotasi tiap 3 jam mulai hari ke-3 | Hapus tipe stepper |
| Muttaqin, Karsid, Yunus | — | Sesuai | — |

---

## Struktur File Akhir

```
Laporan/
  Laporan_Smart_Hatchery_FINAL.docx            ← salinan kerja (rename dari ..._Mendeley.docx)
  Laporan_Smart_Hatchery_BACKUP_2026-12-07.docx ← backup (rename dari ..._BACKUP.docx, isi tidak diubah)
  Laporan_Smart_Hatchery_FINAL.pdf             ← hasil ekspor Word
  Gambar/                                      ← diagram buatan (ganti nama dari laporan_assets/)
    00_logo_iteba.png
    2-3_kurva_fuzzy_phasecut.png
    3-1_flowchart_prototipe.png
    3-2_arsitektur_sistem.png        (digambar ulang: MQTT + Mosquitto, 10 tabel, 23 endpoint)
    3-3_alur_dualcore_freertos.png   (digambar ulang: MQTT publish/subscribe)
    3-4_flowchart_kendali.png
    3-5_tata_letak_boks.png
    3-6_skematik_daya_pinout.png
    3-7_erd_mysql_10_tabel.png       (digambar ulang)
    _sumber/                         ← HTML sumber diagram yang digambar ulang
  Foto/                                        ← diisi tim; nama file = kunci placeholder
    2-1_esp32_sht30_rtc.jpg
    2-2_aktuator_dual_oled.jpg
    4-1_boks_dan_box_elektronik.jpg
    4-2_dual_oled_tombol.jpg
    4-3_web_01_login.png … 4-3_web_07_riwayat.png
    4-4_android_webview.png, 4-4_android_native.png, 4-4_notifikasi_fcm.png
    4-5_multimeter_220vac.jpg, 4-5_multimeter_12vdc.jpg, 4-5_multimeter_5vdc.jpg, 4-5_multimeter_3v3.jpg
    4-6_grafik_kestabilan.png
    D-1_foto_tim.jpg
    D-2_uji_aktuator.jpg
    D-3_terminal_verifikasi.png
    BACA_SAYA.txt                    ← daftar nama file di atas + isi tiap foto
  Jurnal/                                      ← 13 PDF, urut sesuai Daftar Pustaka
    01_Dian_dkk_2020_Inkubator_Mikrokontroler_INDEPT.pdf
    02_Herawan_dkk_2025_Monitoring_IoT_Inkubator_SPEKTRUM.pdf
    03_Islamiyah_Arifin_2023_Inkubator_Fuzzy_Logic_POSITIF.pdf
    04_Karsid_dkk_2018_Kontrol_OnOff_vs_PWM_MATRIX.pdf
    05_Liswardani_dkk_2023_Fuzzy_Suhu_Kelembapan_FLASH.pdf
    06_Muttaqin_dkk_2022_Inkubator_IoT_Peternak_JMM.pdf
    07_Putri_dkk_2023_Rak_Otomatis_Mikrokontroler_WICIDA.pdf
    08_Simangunsong_dkk_2025_Fuzzy_SHT30_IoT_INTEGRASI.pdf
    09_Syahputra_dkk_2025_Pemantauan_Inkubator_Website_SNTE.pdf
    10_Wati_dkk_2023_Lampu_Pijar_Raspberry_Pi_JKS.pdf
    11_Yuda_Sutabri_2025_Inkubator_IoT_Prototipe_JSSR.pdf
    12_Yunus_dkk_2024_Monitoring_Suhu_IoT_LINIER.pdf
    13_<Penulis>_<Tahun>_<Judul_Singkat>_<Jurnal>.pdf   ← jurnal baru (keputusan no. 2); nomor urut disesuaikan abjad
  Referensi/
    referensi_mendeley.bib, referensi_mendeley.ris
  Catatan/
    PATOKAN_LAPORAN_SMART_HATCHERY.md, CHECKLIST_KELENGKAPAN_LAPORAN.md, 2026-12-03-perapian-laporan-word-mendeley.md
  _alat/                                       ← skrip tugas 3–6
```

Pola nama jurnal: `NN_Penulis(dkk)_Tahun_JudulSingkat_NamaJurnal.pdf`, dengan NN mengikuti urutan abjad di Daftar Pustaka.

---

### Tugas 1: Rapikan folder dan nama file

**File:** semua isi `Laporan/` sesuai Struktur File Akhir.

- [ ] Pindahkan duplikat `PENINGKATAN_PRODUKTIVITAS_TERNAK_AYAM_MELALUI_TEKN.pdf` ke Recycle Bin, bukan dihapus permanen.
- [ ] Ganti nama 12 PDF sesuai tabel di atas. Pemetaan nama lama ke baru: `unnur,+6.arya+fix`→01, `P16`→02, `68194c3d…`→03, `733-13-2439…`→04, `c213fb82…`→05, `10812-37407-1-PB`→06, `1943010-S1-Jurnal`→07, `10.+Ika+70-79`→08, `70`→09, `ayanix,+4_…Wati…`→10, `Ulung+Wira+Yuda+4321`→11, `2538-6708-2-PB`→12.
- [ ] Ganti nama `laporan_assets/` menjadi `Gambar/` beserta isinya. Hapus `logo-iteba-768x268.png` di root karena isinya sama dengan `00_logo_iteba.png` (cek MD5 dulu).
- [ ] Buat `Foto/BACA_SAYA.txt`, lalu pindahkan `.bib/.ris` ke `Referensi/` dan catatan `.md` ke `Catatan/`.
- [ ] Ganti nama docx kerja dan backup.
- [ ] **Cek:** `ls -R Laporan` sama dengan pohon di atas; MD5 backup tetap `4d9fc506bda23ef6b1c06b3286754fc5`.

### Tugas 2: Jurnal ke-13 dan koreksi tinjauan pustaka

**File:** `Jurnal/13_…pdf`, Mendeley library, docx bagian 1.1, 2.1, Tabel 2.1, Daftar Pustaka.

- [ ] Tim menetapkan jurnal ke-13 (keputusan no. 2), mengunduhnya, dan menambahkannya ke Mendeley.
- [ ] Baca jurnal itu dengan `pdftotext`, lalu tambahkan satu baris Tabel 2.1 dengan kolom Komponen, Metode, dan Hasil yang semuanya ada di teks jurnal.
- [ ] Terapkan 9 koreksi pada tabel bagian C ke Tabel 2.1 dan paragraf 2.1.
- [ ] Ubah "12 jurnal" menjadi "13 jurnal" (1.1, 2.1, judul Tabel 2.1, Daftar Tabel).
- [ ] **Cek:** setiap sel Tabel 2.1 bisa ditunjuk ke kalimat di PDF-nya (`grep` pada hasil `pdftotext`). Jumlah entri Daftar Pustaka 13; tiap entri punya DOI atau URL resmi, tidak ada Scribd.

### Tugas 3: Gambar ulang diagram yang salah

**File:** `Gambar/_sumber/3-2.html`, `3-3.html`, `3-7.html` → `Gambar/3-2…png`, `3-3…png`, `3-7…png`.

- [ ] Tiru gaya diagram lama (kotak bersudut bulat, garis tepi gelap, label abu-abu, latar putih, lebar sekitar 1800 px).
- [ ] 3-2: ESP32 ⇄ **Mosquitto (MQTT 1883, privat)** ⇄ Backend; ganti "POST 5s" jadi "publish telemetry / subscribe response 5s"; MySQL "10 Tabel"; backend "23 Endpoint REST".
- [ ] 3-3: kotak "POST /api/device/telemetry" jadi "MQTT publish hatchery/{id}/telemetry"; balasan dari "hatchery/{id}/response".
- [ ] 3-7: tambah entitas `incubation_cycles` (relasi N ke `device_state` lewat `device_id`; kolom diambil dari `backend/internal/database/db.go:155`).
- [ ] Render: `msedge --headless --screenshot=<out.png> --window-size=1800,<h> file:///…html`.
- [ ] Buka 3-6 dan pastikan servo sesuai keputusan no. 1 serta Mosquitto tidak perlu digambar. Ulang langkah ini jika perlu.
- [ ] **Cek:** buka tiap PNG dan baca ulang; tidak ada lagi "HTTP POST", "9 Tabel", atau "19 Endpoint".

### Tugas 4: Koreksi isi teks docx

**File:** `_alat/edit_teks.py` (daftar ganti `[(teks_lama, teks_baru)]`), docx kerja.

- [ ] Unpack docx dan jalankan `merge_runs.py` dari skill docx.
- [ ] Terapkan perbaikan baris 1–5, 7–9 dari tabel A. Pastikan setiap `teks_lama` muncul tepat sekali; jika tidak, skrip berhenti tanpa menulis.
- [ ] Tabel 3.5: tambah baris `incubation_cycles`. Tabel B.1: tambah 4 endpoint (no. 20–23). Tabel 2.4: tambah Mosquitto, paho.mqtt, PubSubClient. Tabel 3.4: sesuaikan dengan 11 unit dan keputusan no. 1.
- [ ] Ganti file media `image4.png`, `image5.png`, `image9.png` (diagram 3.2, 3.3, 3.7; cocokkan dengan MD5 file lama) dengan PNG baru. Tetap pakai nama file media yang sama supaya relasi docx tidak berubah.
- [ ] Zip lalu jalankan `validate.py --original` dari skill docx.
- [ ] **Cek:** `dump.py` (scratchpad) pada docx baru tidak lagi memuat "9 tabel", "19 Endpoint", "HTTP/TLS", "uji_servo_sg90", "+0,7\t0"; jumlah `ADDIN CSL_CITATION` tetap 41 atau lebih.

### Tugas 5: Perbaikan format

**File:** docx kerja (`styles.xml`, `document.xml`).

- [ ] Heading 1–4 memakai font tema (`majorHAnsi`), bukan Times New Roman. Set `rFonts` ke Times New Roman di `styles.xml`.
- [ ] Caption gambar/tabel masih teks biasa (0 field `SEQ`), jadi Daftar Gambar/Tabel tidak bisa diperbarui otomatis. Ubah setiap caption menjadi `Gambar {STYLEREF 1 \s}.{SEQ Gambar \s 1}` (setara untuk Tabel), lalu ganti Daftar Gambar/Tabel statis dengan field `TOC \h \z \c "Gambar"` / `"Tabel"`.
- [ ] "LEMBARAN PENGESAHAN" diganti "LEMBAR PENGESAHAN".
- [ ] Daftar Pustaka masih teks statis (tidak ada field `ADDIN Mendeley Bibliography`). **Dikerjakan tim di Word:** Mendeley Cite → Insert Bibliography di tempat daftar lama, lalu hapus daftar lama.
- [ ] **Cek di Word:** Ctrl+A lalu F9 memperbarui Daftar Isi/Gambar/Tabel tanpa "Error! Bookmark"; nomor halaman Romawi lalu Arab mulai Bab I.

### Tugas 6: Sisipkan foto dan screenshot

**File:** `_alat/sisip_foto.py`.

- [ ] Untuk tiap placeholder (tabel 1×1 berisi `[PLACEHOLDER GAMBAR x.y` atau `LAMPIRAN D.n`), cari file `Foto/<x-y>_*`. Jika ada satu file, ganti tabel dengan paragraf tengah berisi gambar (lebar maksimal 14 cm, rasio tetap). Jika ada beberapa file (4-3, 4-4, 4-5), susun sebagai grid 2 kolom dengan label (a), (b), …. Jika tidak ada, biarkan placeholder dan catat di laporan konsol.
- [ ] Skrip boleh dijalankan berulang: placeholder yang sudah diganti tidak disentuh lagi.
- [ ] Screenshot web (4-3) bisa diambil dengan browser bawaan dari backend lokal (`go run ./cmd/server` + `npm run dev` dengan `VITE_USE_MOCK=false`), atau dari server produksi jika tim mengizinkan login.
- [ ] **Cek:** keluaran skrip berupa "N disisipkan, M masih kosong", dan M = 0 sebelum final.

### Tugas 7: Data uji dan RAB (tim)

- [ ] Tim mengisi Tabel 4.2–4.5, rekap 4.6, dan Tabel C.1 dari pengukuran dan nota asli.
- [ ] Jalankan ulang `go test ./...`, `npm run build`, dan `./fast_build.ps1`; salin angka ke Tabel 4.1; screenshot terminal ke `Foto/D-3_terminal_verifikasi.png`.
- [ ] Perbarui 5.1 Kesimpulan dengan hasil uji nyata (warm-up, skor stabilitas, jumlah skenario lulus).
- [ ] **Cek:** `grep -c "\[ \.\.\. \]\|\[ __\|Sesuaikan RAB"` pada dump = 0.

### Tugas 8: Bahasa

- [ ] Jalankan skill `humanizer` per bab: buang kalimat promosi, ulangan, dan daftar tiga yang dipaksakan. Fakta, angka, dan sitasi tidak boleh berubah.
- [ ] Seragamkan ejaan EYD V/KBBI: "kelembapan" (bukan kelembaban), "Hari ke-19", spasi sebelum satuan "37,5 °C", desimal koma; istilah asing dimiringkan.
- [ ] Kalimat terlalu panjang (di atas 35 kata, misalnya 4.2.1) dipecah.
- [ ] **Cek:** bandingkan teks lama dan baru per paragraf (`dump.py` kedua versi + `diff`); tidak ada angka atau sitasi yang hilang.

### Tugas 9: Verifikasi akhir

- [ ] Di Word: perbarui semua field, Mendeley Refresh, lalu Save As PDF (`Laporan_Smart_Hatchery_FINAL.pdf`).
- [ ] Render PDF ke gambar dengan `pymupdf`, lalu periksa tiap halaman: gambar tidak terpotong, caption tidak terpisah dari gambar, tabel tidak melebihi margin.
- [ ] Silang cek: setiap sitasi di teks ada di Daftar Pustaka dan sebaliknya; 13 entri sama dengan 13 PDF di `Jurnal/`.

## Fokus Review

1. Edit XML yang memotong field Mendeley (`ADDIN CSL_CITATION`) akan merusak sitasi tanpa terlihat. Hitung jumlah field sebelum dan sesudah setiap tugas.
2. Mengganti gambar di `word/media` dengan rasio berbeda membuat gambar gepeng, karena ukuran di `document.xml` tidak ikut berubah. Perbarui `cx/cy` pada `wp:extent` sesuai rasio PNG baru.
3. Foto HP sering besar (lebih dari 5 MB) dan berorientasi EXIF. Skrip harus memutar sesuai EXIF dan mengecilkan ke sekitar 1600 px sebelum disisipkan.
4. Nama foto yang salah ketik akan membuat placeholder tetap kosong tanpa ketahuan. Skrip melaporkan file di `Foto/` yang tidak cocok dengan placeholder mana pun.
5. Angka yang tersebar di banyak bagian (9/10 tabel, 19/23 endpoint, 12/13 jurnal) bisa tertinggal satu. Jalankan `grep` terhadap angka lama di dump akhir.
