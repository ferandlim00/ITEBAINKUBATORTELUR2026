// Satu-satunya "pemantau" data alat untuk seluruh aplikasi: dipanggil sekali dari layout,
// semua halaman membaca hasilnya dari sini (tidak ada polling dobel).
import { getTelemetry, getThresholds, getAlerts, getNotificationSettings } from './api.js';
import { ageSeconds } from './format.js';

const KUNCI_NOTIF = 'notif_aktif';
const KUNCI_NOTIF_JENIS = 'notif_jenis';
const DEFAULT_NOTIF_JENIS = {
  over_temperature: true,
  low_temperature: true,
  sensor_error: true,
  humidity_warning: true,
  communication: true,
  motor_fault: true,
  hardware_fault: true,
  command_failed: true,
  general: true
};

function bacaPref() {
  try { return localStorage.getItem(KUNCI_NOTIF) !== '0'; } catch { return true; }
}

function bacaJenisPref() {
  try {
    const raw = localStorage.getItem(KUNCI_NOTIF_JENIS);
    if (!raw) return { ...DEFAULT_NOTIF_JENIS };
    return { ...DEFAULT_NOTIF_JENIS, ...JSON.parse(raw) };
  } catch {
    return { ...DEFAULT_NOTIF_JENIS };
  }
}

export const live = $state({
  data: null,
  error: '',
  now: Date.now(), // jam yang sudah dikoreksi dengan jam server (kalau server_time tersedia)
  offset: 0,
  thresholds: {
    temp_min: 36.5,
    temp_max: 38.5,
    hum_min: 45,
    hum_max: 70,
    lockdown_hum_min: 60,
    lockdown_hum_max: 78,
    stale_seconds: 15
  },
  alerts: [],
  toasts: [], // antrean kartu Toast melayang in-app (maks 4 kartu, tampil walau izin OS ditolak)
  izin: 'unsupported', // izin notifikasi browser: default | granted | denied | unsupported
  notifAktif: bacaPref(), // pilihan operator: notifikasi pop-up OS browser
  notifJenis: bacaJenisPref() // saklar 9 jenis peringatan, disinkronkan dari server
});

let timers = [];
let berjalan = false;
let alertTerlihat = null; // id peringatan aktif yang sudah pernah dilihat
let incSebelumnya = null;
let stageSebelumnya = null;
let lastCmdGagalTerlihat = null; // id perintah gagal terakhir yang sudah diberitahukan
let toastSeq = 0;
const toastDedupMap = new Map(); // dedupKey -> timestamp ms

// Menghitung batas aman kelembapan aktif sesuai fase siklus (Setter 45-70% vs Lockdown 60-78%)
export function ambangLembap(data, thresholds) {
  if (!thresholds) return { min: null, max: null };
  if (data?.incubation?.stage === 'lockdown') {
    return {
      min: thresholds.lockdown_hum_min ?? 60,
      max: thresholds.lockdown_hum_max ?? 78
    };
  }
  return {
    min: thresholds.hum_min ?? null,
    max: thresholds.hum_max ?? null
  };
}

function bacaIzin() {
  live.izin = typeof Notification === 'undefined' ? 'unsupported' : Notification.permission;
}

export function tutupToast(id) {
  live.toasts = live.toasts.filter((t) => t.id !== id);
}

export function tambahToast({ judul, isi, tone = 'info', href = '/peringatan', dedupKey = '', durasiMs = 9000 }) {
  const now = Date.now();
  if (dedupKey) {
    const lastAt = toastDedupMap.get(dedupKey);
    if (lastAt && now - lastAt < 30000) return;
    toastDedupMap.set(dedupKey, now);
  }
  const id = ++toastSeq;
  const baru = { id, judul, isi, tone, href };
  live.toasts = [baru, ...live.toasts].slice(0, 4);
  if (durasiMs > 0) {
    setTimeout(() => tutupToast(id), durasiMs);
  }
}

function beritahu(judul, isi, tag, jenis = 'general', tone = 'info', href = '/peringatan') {
  if (jenis && live.notifJenis?.[jenis] === false) return;

  // 1. Tampilkan Toast in-app di layar web meskipun izin Browser Notification belum aktif
  tambahToast({ judul, isi, tone, href, dedupKey: tag || `${jenis}:${judul}:${isi}` });

  // 2. Tampilkan juga notifikasi OS browser jika diizinkan dan saklar browser aktif
  if (!live.notifAktif) return;
  if (typeof Notification === 'undefined' || Notification.permission !== 'granted') return;
  try { new Notification(judul, { body: isi, tag }); } catch { /* abaikan */ }
}

export function setNotifJenis(cfg) {
  if (!cfg) return;
  const merged = { ...DEFAULT_NOTIF_JENIS };
  for (const k of Object.keys(DEFAULT_NOTIF_JENIS)) {
    if (typeof cfg[k] === 'boolean') merged[k] = cfg[k];
  }
  live.notifJenis = merged;
  try { localStorage.setItem(KUNCI_NOTIF_JENIS, JSON.stringify(merged)); } catch { /* abaikan */ }
}

async function muatTelemetri() {
  try {
    const d = await getTelemetry();
    live.offset = d.server_time ? new Date(d.server_time).getTime() - Date.now() : 0;
    live.now = Date.now() + live.offset;
    live.data = d;
    live.error = '';

    // Deteksi kegagalan perintah kontrol (last_command.status === 'failed')
    const lc = d.last_command;
    if (lastCmdGagalTerlihat === null) {
      lastCmdGagalTerlihat = lc?.status === 'failed' && lc?.id ? lc.id : 0;
    } else if (lc?.status === 'failed' && lc?.id && lc.id !== lastCmdGagalTerlihat) {
      lastCmdGagalTerlihat = lc.id;
      beritahu(
        'Perintah Kontrol Gagal',
        `Perintah #${lc.id} (${lc.target ?? 'alat'} → ${lc.action ?? '-'}) gagal dijalankan atau tidak dikonfirmasi dalam 60 detik.`,
        `cmd-fail-${lc.id}`,
        'command_failed',
        'bad',
        '/peringatan'
      );
    }

    const st = d.incubation?.status ?? null;
    const stg = d.incubation?.stage ?? null;
    const hariAktif = d.incubation?.current_day ?? 1;
    if (incSebelumnya && incSebelumnya !== 'running' && st === 'running') {
      beritahu(
        'Siklus Inkubasi Dimulai',
        `Siklus penetasan 21 hari aktif mulai Hari ke-${hariAktif}. Pembalikan & suhu dijaga otomatis.`,
        'mulai',
        'general',
        'ok',
        '/'
      );
    } else if (st === 'running' && stageSebelumnya && stageSebelumnya !== 'lockdown' && stg === 'lockdown') {
      beritahu(
        'Memasuki Fase Lockdown (Hari 19–21)',
        'Pembalikan telur dihentikan, ventilasi oksigen naik ke 40°, dan jaga kelembapan di 60%–78%.',
        'lockdown',
        'general',
        'warn',
        '/'
      );
    } else if (incSebelumnya === 'running' && st === 'finished') {
      beritahu(
        'Siklus Inkubasi Selesai',
        'Siklus 21 hari telah selesai! Telur memasuki masa menetas.',
        'selesai',
        'general',
        'ok',
        '/'
      );
    }
    incSebelumnya = st;
    stageSebelumnya = stg;
  } catch (e) {
    live.error = e.message;
  }
}

function judulAlert(x) {
  switch (x.type) {
    case 'hardware_fault': return 'Komponen Hardware Terputus';
    case 'command_failed': return 'Perintah Kontrol Gagal';
    case 'over_temperature': return 'Darurat Suhu Terlalu Tinggi';
    case 'low_temperature': return 'Peringatan Suhu Rendah';
    case 'humidity_warning': return 'Kelembapan Di Luar Batas';
    case 'sensor_error': return 'Sensor SHT30/SHT31 Gagal Baca';
    case 'motor_fault': return 'Gangguan Motor Pembalik';
    case 'communication': return 'Koneksi ESP32 Terputus';
    default: return x.severity === 'high' ? 'Peringatan Darurat Inkubator' : 'Peringatan Inkubator';
  }
}

async function muatAlerts() {
  try {
    const a = await getAlerts();
    live.alerts = a;
    const aktif = a.filter((x) => x.status === 'active');
    if (alertTerlihat === null) {
      alertTerlihat = new Set(aktif.map((x) => x.id)); // yang sudah ada saat dibuka tidak diberitahukan ulang
      return;
    }
    for (const x of aktif) {
      if (!alertTerlihat.has(x.id)) {
        alertTerlihat.add(x.id);
        const tone = x.severity === 'high' ? 'bad' : (x.severity === 'medium' ? 'warn' : 'info');
        const dedup = x.type === 'command_failed' && lastCmdGagalTerlihat ? `cmd-fail-${lastCmdGagalTerlihat}` : `alert-${x.id}`;
        beritahu(judulAlert(x), x.message, dedup, x.type, tone, '/peringatan');
      }
    }
  } catch { /* gagal sesaat: dicoba lagi 10 detik berikutnya */ }
}

export function startLive() {
  if (berjalan) return;
  berjalan = true;
  bacaIzin();
  getThresholds().then((t) => (live.thresholds = t)).catch(() => {});
  getNotificationSettings().then((n) => setNotifJenis(n)).catch(() => {});
  muatTelemetri();
  muatAlerts();
  timers = [
    setInterval(muatTelemetri, 5000),
    setInterval(muatAlerts, 10000),
    setInterval(() => { live.now = Date.now() + live.offset; }, 1000)
  ];
}

export function stopLive() {
  timers.forEach(clearInterval);
  timers = [];
  berjalan = false;
  live.data = null;
  live.alerts = [];
  live.toasts = [];
  alertTerlihat = null;
  incSebelumnya = null;
  stageSebelumnya = null;
  lastCmdGagalTerlihat = null;
}

export async function refresh() {
  await Promise.all([
    muatTelemetri(),
    muatAlerts(),
    getNotificationSettings().then((n) => setNotifJenis(n)).catch(() => {})
  ]);
}

export function umurDetik() {
  return live.data ? ageSeconds(live.data.updated_at, live.now) : 0;
}

// Data dianggap kedaluwarsa kalau alat offline atau lebih lama dari stale_seconds
export function isStale() {
  return !!live.data && (live.data.connection === 'offline' || umurDetik() > live.thresholds.stale_seconds);
}

export async function aktifkanNotifikasi() {
  if (typeof Notification === 'undefined') return;
  try { await Notification.requestPermission(); } catch { /* abaikan */ }
  bacaIzin();
}

const SIMULASI_PESAN = {
  general: { judul: 'Uji Notifikasi Berhasil', isi: 'Toast web & notifikasi pop-up browser Smart Hatchery siap digunakan.', tone: 'ok', href: '/pengaturan' },
  over_temperature: { judul: 'Simulasi: Suhu Tinggi (> 38,5°C)', isi: 'Suhu ruang inkubator mencapai 39,1°C! Ventilasi darurat 90° dibuka.', tone: 'bad', href: '/peringatan' },
  low_temperature: { judul: 'Simulasi: Suhu Rendah (< 36,5°C)', isi: 'Suhu ruang inkubator turun ke 35,9°C. Periksa bohlam pemanas 60W.', tone: 'warn', href: '/peringatan' },
  humidity_warning: { judul: 'Simulasi: Kelembapan Di Luar Batas', isi: 'Kelembapan 41% di bawah batas aman Fase Setter (45%–70%).', tone: 'warn', href: '/peringatan' },
  sensor_error: { judul: 'Simulasi: Sensor SHT30/SHT31 Gagal', isi: 'Sensor suhu & kelembapan (0x44) gagal dibaca 3 kali berturut-turut.', tone: 'warn', href: '/peringatan' },
  hardware_fault: { judul: 'Simulasi: Komponen Hardware Terputus', isi: 'Komponen tidak merespons: RTC DS3231 (0x68), Servo MG90S PWM (GPIO 23).', tone: 'bad', href: '/peringatan' },
  motor_fault: { judul: 'Simulasi: Motor Pembalik Gangguan', isi: 'Motor pembalik aktif namun sensor posisi tidak mendeteksi gerakan.', tone: 'bad', href: '/peringatan' },
  command_failed: { judul: 'Simulasi: Perintah Kontrol Gagal', isi: 'Perintah kontrol tidak dikonfirmasi ESP32 lewat batas waktu 60 detik.', tone: 'bad', href: '/peringatan' },
  communication: { judul: 'Simulasi: ESP32 Offline (> 45 Detik)', isi: 'Perangkat ESP32 tidak mengirim telemetri ke server lebih dari 45 detik.', tone: 'bad', href: '/peringatan' }
};

export function kirimNotifikasiUji(simType = 'general') {
  const s = SIMULASI_PESAN[simType] ?? SIMULASI_PESAN.general;
  const tag = `uji-${simType}-${Date.now()}`;
  tambahToast({ judul: s.judul, isi: s.isi, tone: s.tone, href: s.href, dedupKey: tag });
  if (live.notifAktif && typeof Notification !== 'undefined' && Notification.permission === 'granted') {
    try { new Notification(s.judul, { body: s.isi, tag }); } catch { /* abaikan */ }
  }
}

// Saklar notifikasi (FUN 06): menyalakan juga meminta izin browser kalau belum pernah diminta
export async function setNotifAktif(nilai) {
  live.notifAktif = nilai;
  try { localStorage.setItem(KUNCI_NOTIF, nilai ? '1' : '0'); } catch { /* abaikan */ }
  if (nilai && typeof Notification !== 'undefined' && Notification.permission === 'default') {
    try { await Notification.requestPermission(); } catch { /* abaikan */ }
    bacaIzin();
  }
}
