<script>
  import Ikon from '$lib/components/Ikon.svelte';
  import {
    getSettings, getLimits, getNotificationSettings,
    saveTargetTemperature, saveTargetHumidity, saveMotorSettings, saveWifi,
    saveNotificationSettings, testFcmNotification, downloadDatabaseBackup
  } from '$lib/api.js';
  import { live, isStale, aktifkanNotifikasi, kirimNotifikasiUji, setNotifAktif, setNotifJenis } from '$lib/live.svelte.js';
  import TargetForm from '$lib/components/TargetForm.svelte';

  const daftarJenisNotif = [
    { key: 'over_temperature', judul: 'Suhu terlalu tinggi (> 38,5°C)', ket: 'Peringatan darurat saat suhu melewati batas aman atas (jeda anti-spam 5 menit, pulih <= 38,2°C).' },
    { key: 'low_temperature', judul: 'Suhu terlalu dingin (< 36,5°C)', ket: 'Peringatan saat suhu inkubator turun di bawah batas aman bawah (pulih >= 36,8°C).' },
    { key: 'humidity_warning', judul: 'Kelembapan di luar rentang aman', ket: 'Setter (Hari 1–18): 45%–70% | Lockdown (Hari 19–21): 60%–78%.' },
    { key: 'sensor_error', judul: 'Sensor SHT30 / SHT31 tidak terbaca', ket: 'Peringatan bila pembacaan sensor suhu & kelembapan (0x44) gagal 3 kali berturut-turut.' },
    { key: 'hardware_fault', judul: 'Komponen hardware gagal terhubung', ket: 'Deteksi putus/gagal respons pada RTC DS3231 (0x68), kedua layar OLED (0x3C), atau Servo MG90S PWM (GPIO 23).' },
    { key: 'motor_fault', judul: 'Gangguan motor pembalik', ket: 'Peringatan bila terjadi gangguan pada sistem pembalik telur / sensor posisi.' },
    { key: 'command_failed', judul: 'Perintah kontrol gagal dijalankan / timeout', ket: 'Peringatan saat perintah ditolak ESP32 atau tidak dikonfirmasi lewat batas waktu 60 detik.' },
    { key: 'communication', judul: 'Alat offline / putus koneksi (> 45 detik)', ket: 'Peringatan saat ESP32 tidak melapor > 45 detik atau gagal ganti Wi-Fi.' },
    { key: 'general', judul: 'Notifikasi umum, siklus, & kondisi pulih', ket: 'Info siklus dimulai, Lockdown (Hari 19), selesai (Hari 21), & kabar saat kondisi kembali normal.' }
  ];

  const pilihanSimulasi = [
    { value: 'general', label: 'Info Umum (Uji Standar)' },
    { value: 'over_temperature', label: 'Darurat: Suhu Terlalu Tinggi (> 38,5°C)' },
    { value: 'low_temperature', label: 'Peringatan: Suhu Terlalu Dingin (< 36,5°C)' },
    { value: 'humidity_warning', label: 'Peringatan: Kelembapan Di Luar Batas' },
    { value: 'sensor_error', label: 'Gangguan Sensor SHT30 / SHT31 (0x44)' },
    { value: 'hardware_fault', label: 'Komponen Hardware Terputus (RTC / OLED / MG90S)' },
    { value: 'motor_fault', label: 'Gangguan Motor Pembalik Telur' },
    { value: 'command_failed', label: 'Perintah Kontrol Gagal / Timeout > 60 Detik' },
    { value: 'communication', label: 'Koneksi ESP32 Terputus / Offline' }
  ];

  let settings = $state(null);
  let limits = $state(null);
  let notifCfg = $state(null);
  let notifSibuk = $state(false);
  let notifStatus = $state(null);
  let skenarioFcm = $state('general');
  let skenarioWeb = $state('general');
  let fcmUjiSibuk = $state(false);
  let fcmUjiHasil = $state(null);
  let backupSibuk = $state('');
  let backupHasil = $state(null);
  let error = $state('');

  // Wi-Fi
  let ssid = $state('');
  let sandi = $state('');
  let lihatSandi = $state(false);
  let konfirmasiWifi = $state(false);
  let wifiSibuk = $state(false);
  let wifiHasil = $state(null);

  $effect(() => {
    Promise.all([getSettings(), getLimits(), getNotificationSettings()]).then(([s, l, n]) => {
      settings = s; limits = l; ssid = s.wifi.ssid; notifCfg = n; setNotifJenis(n);
    }).catch((e) => (error = e.message));
  });

  let data = $derived(live.data);
  let kedaluwarsa = $derived(isStale());
  let terkunci = $derived(!data || kedaluwarsa);

  async function simpanSuhu(v) { await saveTargetTemperature(v); settings.target_temperature = v; }
  async function simpanLembap(v) { await saveTargetHumidity(v); settings.target_humidity = v; }
  async function simpanMotor(v) { await saveMotorSettings({ interval_minutes: v }); settings.motor.interval_minutes = v; }

  function periksaWifi() {
    wifiHasil = null;
    const nama = ssid.trim();
    if (nama.length < 1 || nama.length > 32) { wifiHasil = { ok: false, teks: 'Nama Wi-Fi (SSID) harus 1–32 karakter.' }; return; }
    if (sandi.length < 8 || sandi.length > 63) { wifiHasil = { ok: false, teks: 'Kata sandi Wi-Fi harus 8–63 karakter.' }; return; }
    konfirmasiWifi = true;
  }

  async function kirimWifi() {
    konfirmasiWifi = false;
    wifiSibuk = true; wifiHasil = null;
    const nama = ssid.trim();
    try {
      await saveWifi({ ssid: nama, password: sandi });
      settings.wifi.ssid = nama;
      wifiHasil = { ok: true, teks: 'Terkirim ke perangkat. Perangkat mencoba tersambung ke jaringan baru maksimal 30 detik. Jika gagal, otomatis kembali ke Wi-Fi lama dan muncul peringatan komunikasi.' };
    } catch (e) {
      wifiHasil = { ok: false, teks: `Gagal mengirim: ${e.message}` };
    } finally {
      wifiSibuk = false;
      sandi = '';
      lihatSandi = false;
    }
  }

  async function ubahSaklarNotif(key) {
    if (!notifCfg || notifSibuk) return;
    const nilaiLama = notifCfg[key];
    const nilaiBaru = !nilaiLama;
    notifCfg[key] = nilaiBaru;
    notifSibuk = true;
    notifStatus = null;
    try {
      const updated = await saveNotificationSettings({ [key]: nilaiBaru });
      notifCfg = updated;
      setNotifJenis(updated);
      notifStatus = { ok: true, teks: 'Pengaturan notifikasi tersimpan.' };
    } catch (e) {
      notifCfg[key] = nilaiLama;
      notifStatus = { ok: false, teks: `Gagal menyimpan: ${e.message}` };
    } finally {
      notifSibuk = false;
    }
  }

  async function kirimUjiFcm() {
    fcmUjiSibuk = true;
    fcmUjiHasil = null;
    try {
      const r = await testFcmNotification(skenarioFcm);
      fcmUjiHasil = { ok: true, teks: r.message ?? 'Notifikasi uji Firebase Cloud Messaging berhasil dikirim.' };
    } catch (e) {
      fcmUjiHasil = { ok: false, teks: e.message };
    } finally {
      fcmUjiSibuk = false;
    }
  }

  async function unduhBackup(format) {
    backupSibuk = format;
    backupHasil = null;
    try {
      const r = await downloadDatabaseBackup(format);
      backupHasil = { ok: true, teks: `File cadangan berhasil diunduh: ${r.filename}` };
    } catch (e) {
      backupHasil = { ok: false, teks: `Gagal membuat cadangan: ${e.message}` };
    } finally {
      backupSibuk = '';
    }
  }
</script>

<h1 class="text-xl font-bold sm:text-2xl">Pengaturan</h1>

{#if error}
  <p class="mt-4 rounded-xl border border-bad/60 bg-bad/10 p-3 text-bad"><Ikon nama="bahaya" /> Gagal memuat data: {error}. Muat ulang halaman.</p>
{:else if !data || !settings || !limits || !notifCfg}
  <p class="mt-4 text-mute">Memuat pengaturan…</p>
{:else}
  {#if terkunci}
    <p class="mt-4 rounded-xl border border-warn/60 bg-warn/10 p-3 text-warn">
      <Ikon nama="jam" /> Pengaturan alat dinonaktifkan karena data kedaluwarsa atau perangkat terputus. Pengaturan notifikasi dan backup database di bawah tetap dapat digunakan.
    </p>
  {/if}

  <div class="mt-4 grid gap-4 md:grid-cols-2">
    <TargetForm judul="Target suhu" label="Target suhu" unit="°C" step={0.1}
      saatIni={settings.target_temperature} batas={limits.target_temperature} {terkunci} onsimpan={simpanSuhu} />
    {#if settings.target_humidity != null && limits.target_humidity}
      <TargetForm judul="Target kelembapan" label="Target kelembapan" unit="%" step={1}
        saatIni={settings.target_humidity} batas={limits.target_humidity} {terkunci} onsimpan={simpanLembap} />
    {/if}
    <TargetForm judul="Interval pembalikan telur" label="Interval pembalikan" unit="menit" step={1} bulat
      saatIni={settings.motor.interval_minutes} batas={limits.motor.interval_minutes} {terkunci}
      bantuan="Jarak waktu antar pembalikan motor Stepper 28BYJ-48" onsimpan={simpanMotor} />
  </div>

  <!-- WI-FI -->
  <section class="kartu mt-4 p-4 md:max-w-xl">
    <h2 class="text-lg font-semibold">Wi-Fi perangkat</h2>
    <p class="mt-1 text-sm text-mute">
      Jaringan saat ini: {data.wifi?.connected ? data.wifi.ssid : 'terputus'}. Kata sandi tidak pernah ditampilkan kembali setelah dikirim.
    </p>
    <fieldset class="mt-3 space-y-3" disabled={terkunci || wifiSibuk}>
      <div>
        <label for="ssid" class="block text-sm font-medium">Nama Wi-Fi (SSID)</label>
        <input id="ssid" bind:value={ssid} autocomplete="off" class="input mt-1" />
      </div>
      <div>
        <label for="sandi" class="block text-sm font-medium">Kata sandi Wi-Fi</label>
        <div class="mt-1 flex gap-2">
          <input id="sandi" type={lihatSandi ? 'text' : 'password'} bind:value={sandi} autocomplete="new-password" placeholder="Isi untuk mengganti" class="input" />
          <button type="button" onclick={() => (lihatSandi = !lihatSandi)} class="tombol tombol-sekunder tombol-kecil whitespace-nowrap">
            {lihatSandi ? 'Sembunyikan' : 'Tampilkan'}
          </button>
        </div>
      </div>

      {#if konfirmasiWifi}
        <div class="rounded-xl border border-bad/60 bg-bad/10 p-3 text-sm text-bad">
          <p class="font-medium"><Ikon nama="bahaya" /> Kirim pengaturan Wi-Fi ke perangkat?</p>
          <p class="mt-1">Perangkat akan mencoba tersambung ke <strong>{ssid.trim()}</strong> maksimal 30 detik, dan data bisa terputus sebentar. Jika gagal, perangkat otomatis kembali ke Wi-Fi lama dan muncul peringatan komunikasi.</p>
          <div class="mt-3 flex gap-2">
            <button type="button" onclick={kirimWifi} class="tombol tombol-bahaya">Ya, kirim</button>
            <button type="button" onclick={() => (konfirmasiWifi = false)} class="tombol tombol-sekunder">Batal</button>
          </div>
        </div>
      {:else}
        <button type="button" onclick={periksaWifi} disabled={terkunci || wifiSibuk} class="tombol w-full sm:w-auto">
          {wifiSibuk ? 'Mengirim…' : 'Kirim ke perangkat'}
        </button>
      {/if}
    </fieldset>
    {#if wifiHasil}<p role="status" class="mt-2 text-sm {wifiHasil.ok ? 'text-good' : 'text-bad'}"><Ikon nama={wifiHasil.ok ? 'ok' : 'bahaya'} /> {wifiHasil.teks}</p>{/if}
  </section>

  <!-- NOTIFIKASI SISTEM & FIREBASE CLOUD MESSAGING (9 Kategori + Simulasi Skenario) -->
  <section class="kartu mt-4 p-4 md:max-w-2xl">
    <div class="flex flex-wrap items-center justify-between gap-2">
      <h2 class="text-lg font-semibold">Notifikasi Firebase (FCM) & 9 jenis peringatan</h2>
      {#if notifCfg.fcm_configured}
        <span class="rounded-full border border-good/50 bg-good/10 px-3 py-0.5 text-xs font-medium text-good">
          <Ikon nama="ok" /> Firebase (FCM) terhubung
        </span>
      {:else}
        <span class="rounded-full border border-warn/50 bg-warn/10 px-3 py-0.5 text-xs font-medium text-warn">
          <Ikon nama="jam" /> Kredensial Firebase belum dikonfigurasi
        </span>
      {/if}
    </div>
    <p class="mt-1 text-sm text-mute">
      Atur nyala/mati tiap jenis notifikasi untuk push notification Android (Firebase Cloud Messaging), Toast real-time di web, maupun pop-up browser. Tetap aktif meski ESP32 sedang offline.
    </p>

    <div class="mt-4 flex flex-wrap items-center justify-between gap-3 rounded-xl border border-line bg-white/[0.02] p-3">
      <div>
        <p class="font-semibold">Kirim ke Firebase Cloud Messaging</p>
        <p class="text-sm text-mute">Saklar utama pengiriman push notification ke aplikasi Android melalui server.</p>
      </div>
      <div class="flex items-center gap-3">
        <button type="button" role="switch" aria-checked={notifCfg.fcm_enabled}
          aria-label="Saklar utama notifikasi Firebase Cloud Messaging" class="saklar"
          disabled={notifSibuk} onclick={() => ubahSaklarNotif('fcm_enabled')}></button>
        <span class="min-w-[4.5rem] text-sm font-semibold">{notifCfg.fcm_enabled ? 'Aktif' : 'Nonaktif'}</span>
      </div>
    </div>

    <div class="mt-3 divide-y divide-line rounded-xl border border-line bg-white/[0.015]">
      {#each daftarJenisNotif as item}
        <div class="flex items-start justify-between gap-3 p-3.5 sm:items-center sm:gap-4">
          <div class="min-w-0">
            <p class="font-medium leading-snug">{item.judul}</p>
            <p class="mt-0.5 text-sm text-mute">{item.ket}</p>
          </div>
          <div class="flex shrink-0 flex-col items-end gap-1 sm:flex-row sm:items-center sm:gap-3">
            <button type="button" role="switch" aria-checked={notifCfg[item.key]}
              aria-label={item.judul} class="saklar"
              disabled={notifSibuk} onclick={() => ubahSaklarNotif(item.key)}></button>
            <span class="text-xs font-semibold sm:min-w-[4.2rem] sm:text-sm">{notifCfg[item.key] ? 'Aktif' : 'Nonaktif'}</span>
          </div>
        </div>
      {/each}
    </div>

    {#if notifStatus}
      <p role="status" class="mt-3 text-sm {notifStatus.ok ? 'text-good' : 'text-bad'}">
        <Ikon nama={notifStatus.ok ? 'ok' : 'bahaya'} /> {notifStatus.teks}
      </p>
    {/if}

    <div class="mt-4 rounded-xl border border-line bg-white/[0.02] p-3">
      <label for="skenario-fcm" class="block text-sm font-medium">Simulasi uji push Firebase (FCM) ke Android</label>
      <div class="mt-2 flex flex-col gap-2 sm:flex-row sm:items-center">
        <select id="skenario-fcm" bind:value={skenarioFcm} class="input sm:flex-1">
          {#each pilihanSimulasi as opt}
            <option value={opt.value}>{opt.label}</option>
          {/each}
        </select>
        <button type="button" onclick={kirimUjiFcm}
          disabled={!notifCfg.fcm_configured || fcmUjiSibuk}
          class="tombol tombol-sekunder whitespace-nowrap">
          {fcmUjiSibuk ? 'Mengirim uji…' : 'Kirim pesan uji Firebase (FCM)'}
        </button>
      </div>
      {#if fcmUjiHasil}
        <p role="status" class="mt-2 text-sm {fcmUjiHasil.ok ? 'text-good' : 'text-bad'}">
          <Ikon nama={fcmUjiHasil.ok ? 'ok' : 'bahaya'} /> {fcmUjiHasil.teks}
        </p>
      {/if}
      {#if !notifCfg.fcm_configured}
        <p class="mt-2 text-xs text-mute">
          Untuk mengaktifkan push notification Firebase, letakkan file service account JSON di <code>FIREBASE_CREDENTIALS_FILE</code> (default: <code>./firebase-service-account.json</code>) lalu restart backend.
        </p>
      {/if}
    </div>
  </section>

  <!-- NOTIFIKASI TOAST & POP-UP BROWSER -->
  <section class="kartu mt-4 p-4 md:max-w-2xl">
    <h2 class="text-lg font-semibold">Toast web & notifikasi pop-up browser</h2>
    <p class="mt-1 text-sm text-mute">
      Kartu Toast melayang di pojok layar web selalu muncul otomatis saat ada peringatan baru meskipun izin pop-up OS browser ditolak. Saklar di bawah mengatur notifikasi pop-up sistem browser.
    </p>

    <div class="mt-4 flex items-center gap-4">
      <button type="button" role="switch" aria-checked={live.notifAktif} aria-label="Notifikasi pop-up browser" class="saklar"
        onclick={() => setNotifAktif(!live.notifAktif)}></button>
      <span class="text-lg font-semibold">{live.notifAktif ? 'Aktif' : 'Nonaktif'}</span>
    </div>

    {#if !live.notifAktif}
      <p class="mt-3 text-sm text-ink2">Pop-up OS browser dimatikan. Kartu Toast melayang di dalam web tetap tampil saat ada peringatan.</p>
    {:else if live.izin === 'granted'}
      <p class="mt-3 text-sm text-good"><Ikon nama="ok" /> Izin pop-up sistem browser telah aktif.</p>
    {:else if live.izin === 'denied'}
      <p class="mt-3 text-sm text-bad"><Ikon nama="bahaya" /> Pop-up OS diblokir browser (klik ikon gembok di alamat web untuk mengizinkan). Toast di dalam web tetap berfungsi normal.</p>
    {:else if live.izin === 'unsupported'}
      <p class="mt-3 text-sm text-mute">Perangkat ini tidak mendukung Notification API OS, namun Toast di dalam web tetap aktif.</p>
    {:else}
      <p class="mt-3 text-sm text-ink2">Browser belum memberi izin notifikasi sistem.</p>
      <button type="button" onclick={aktifkanNotifikasi} class="tombol mt-2">Izinkan di browser</button>
    {/if}

    <div class="mt-4 rounded-xl border border-line bg-white/[0.02] p-3">
      <label for="skenario-web" class="block text-sm font-medium">Uji tampilan Toast web & pop-up browser</label>
      <div class="mt-2 flex flex-col gap-2 sm:flex-row sm:items-center">
        <select id="skenario-web" bind:value={skenarioWeb} class="input sm:flex-1">
          {#each pilihanSimulasi as opt}
            <option value={opt.value}>{opt.label}</option>
          {/each}
        </select>
        <button type="button" onclick={() => kirimNotifikasiUji(skenarioWeb)} class="tombol tombol-sekunder whitespace-nowrap">
          Uji Toast / Pop-up Browser
        </button>
      </div>
    </div>
  </section>

  <!-- CADANGAN DATABASE (BACKUP SQL / JSON) -->
  <section class="kartu mt-4 p-4 md:max-w-2xl">
    <h2 class="text-lg font-semibold">Cadangan database (Backup)</h2>
    <p class="mt-1 text-sm text-mute">
      Unduh salinan lengkap seluruh tabel database MySQL (pengaturan alat, riwayat suhu & kelembapan, peringatan, antrean perintah, dan log audit) untuk arsip pengaman kapan saja.
    </p>
    <div class="mt-4 flex flex-wrap gap-2.5">
      <button type="button" onclick={() => unduhBackup('sql')} disabled={!!backupSibuk} class="tombol">
        <Ikon nama="turun" /> {backupSibuk === 'sql' ? 'Menyiapkan SQL…' : 'Unduh Backup SQL (.sql)'}
      </button>
      <button type="button" onclick={() => unduhBackup('json')} disabled={!!backupSibuk} class="tombol tombol-sekunder">
        <Ikon nama="turun" /> {backupSibuk === 'json' ? 'Menyiapkan JSON…' : 'Unduh Snapshot JSON (.json)'}
      </button>
    </div>
    {#if backupHasil}
      <p role="status" class="mt-2.5 text-sm {backupHasil.ok ? 'text-good' : 'text-bad'}">
        <Ikon nama={backupHasil.ok ? 'ok' : 'bahaya'} /> {backupHasil.teks}
      </p>
    {/if}
  </section>
{/if}
