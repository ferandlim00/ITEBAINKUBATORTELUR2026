// SATU-SATUNYA tempat yang boleh fetch data. Komponen/halaman memanggil fungsi di sini.
// Saat backend siap: set VITE_USE_MOCK=false di .env, lalu sesuaikan path/bentuk JSON kalau perlu.
import {
  telemetryNormal, telemetryStale, telemetryAlert, telemetryDone, alerts, auditLogs, users
} from './mock/telemetry.js';

const USE_MOCK = import.meta.env.VITE_USE_MOCK !== 'false';
const BASE = '/api';

const tunggu = (ms = 300) => new Promise((r) => setTimeout(r, ms));

// Dipanggil kalau backend membalas 401 (sesi habis) di tengah pemakaian
let onUnauthorized = null;
export function setUnauthorizedHandler(fn) { onUnauthorized = fn; }

async function request(path, options = {}) {
  const res = await fetch(BASE + path, {
    headers: { 'Content-Type': 'application/json' },
    credentials: 'include',
    ...options
  });
  if (!res.ok) {
    if (res.status === 401 && !path.startsWith('/auth/login')) onUnauthorized?.();
    const body = await res.json().catch(() => ({}));
    throw new Error(body.message ?? `Permintaan gagal (${res.status})`);
  }
  return res.json();
}

// Ganti skenario saat mengembangkan tampilan: 'normal' | 'stale' | 'alert' | 'finished'
export const mockScenario = { value: 'normal' };

// Perintah dari halaman Kontrol/Dashboard disimpan di sini, supaya data dummy ikut berubah (hanya mode mock)
const mockOverride = { lamp: null, ventilation: null, incubation: null, turn: false, buzzer: null };
let mockLast = null; // last_command: dispatched -> executed/failed
let skenarioTerakhir = 'normal';

// ---------- Autentikasi ----------
// DATA DUMMY. Kata sandi di bawah hanya untuk mode mock dan hilang saat backend dipakai.
const mockPassword = { operator1: 'operator12345' };

function simpanSesiMock(user) {
  try { user ? sessionStorage.setItem('mock_user', JSON.stringify(user)) : sessionStorage.removeItem('mock_user'); } catch { /* abaikan */ }
}

export async function login(username, password) {
  if (USE_MOCK) {
    await tunggu();
    const user = users.find((u) => u.username === username);
    if (!user || mockPassword[username] !== password) throw new Error('Nama pengguna atau kata sandi salah');
    simpanSesiMock(user);
    return { user };
  }
  return request('/auth/login', { method: 'POST', body: JSON.stringify({ username, password }) });
}

export async function logout() {
  if (USE_MOCK) { simpanSesiMock(null); return {}; }
  return request('/auth/logout', { method: 'POST' });
}

// Mengembalikan user yang sedang login, atau null
export async function getMe() {
  if (USE_MOCK) {
    try { return JSON.parse(sessionStorage.getItem('mock_user')) ?? null; } catch { return null; }
  }
  try { return (await request('/auth/me')).user; } catch { return null; }
}

// ---------- Data alat ----------
export async function getTelemetry() {
  if (USE_MOCK) {
    await tunggu();
    if (mockScenario.value !== skenarioTerakhir) {
      skenarioTerakhir = mockScenario.value;
      mockOverride.lamp = mockOverride.ventilation = mockOverride.incubation = null; mockOverride.turn = false;
    }
    const dasar = { normal: telemetryNormal, stale: telemetryStale, alert: telemetryAlert, finished: telemetryDone }[mockScenario.value];
    // Stempel waktu dibuat ulang tiap kali, supaya data "normal" tidak menua sendiri
    const umurDetik = mockScenario.value === 'stale' ? 60 * 12 : 3;
    const hasil = { ...dasar, updated_at: new Date(Date.now() - umurDetik * 1000).toISOString() };
    if (mockOverride.lamp) hasil.lamp = { ...hasil.lamp, ...mockOverride.lamp, fuzzy_active: mockOverride.lamp.mode === 'auto' };
    if (mockOverride.ventilation) hasil.ventilation = { ...hasil.ventilation, ...mockOverride.ventilation, fuzzy_active: false };
    if (mockOverride.incubation) hasil.incubation = { ...hasil.incubation, ...mockOverride.incubation };
    if (mockOverride.buzzer) hasil.buzzer = { ...hasil.buzzer, ...mockOverride.buzzer };
    if (mockOverride.turn) {
      hasil.turning = { ...hasil.turning, status: 'turning' };
      hasil.motor = { ...hasil.motor, running: true };
    }
    hasil.last_command = mockLast;
    // server_time belum ada di kontrak v2.1 (usulan ke Dodos). Frontend memakainya kalau ada, supaya umur data tidak bergantung jam laptop
    hasil.server_time = new Date().toISOString();
    hasil.target_temperature = mockSettings.target_temperature;
    hasil.target_humidity = mockSettings.target_humidity;
    hasil.wifi = { ...hasil.wifi, ssid: mockSettings.wifi.ssid };
    return hasil;
  }
  return request('/telemetry/latest');
}

export async function getAlerts() {
  if (USE_MOCK) {
    await tunggu();
    // Saat kondisi normal tidak ada peringatan aktif
    return mockScenario.value === 'alert' ? alerts : alerts.filter((a) => a.status === 'resolved');
  }
  return request('/alerts');
}

// Filter dan paginasi dilakukan di server: ?from=&to=&event=&page=&limit=
export async function getAuditLogs({ from, to, event, page = 1, limit = 50 } = {}) {
  if (USE_MOCK) {
    await tunggu(200);
    let d = [...auditLogs].sort((a, b) => new Date(b.timestamp) - new Date(a.timestamp));
    if (from) d = d.filter((l) => new Date(l.timestamp) >= new Date(from));
    if (to) d = d.filter((l) => new Date(l.timestamp) <= new Date(to));
    if (event) d = d.filter((l) => l.event === event);
    return d.slice((page - 1) * limit, page * limit);
  }
  const q = new URLSearchParams();
  if (from) q.set('from', from);
  if (to) q.set('to', to);
  if (event) q.set('event', event);
  q.set('page', page);
  q.set('limit', limit);
  return request('/audit-logs?' + q.toString());
}

// Ambang peringatan dibaca saja (ditetapkan pemilik data perangkat, bukan lewat UI)
export async function getThresholds() {
  if (USE_MOCK) {
    await tunggu(150);
    return {
      temp_min: 36.5,
      temp_max: 38.5,
      hum_min: 45,
      hum_max: 70,
      lockdown_hum_min: 60,
      lockdown_hum_max: 78,
      stale_seconds: 15
    };
  }
  return request('/settings/thresholds');
}

// Kirim perintah ke perangkat. Bentuk perintah (usulan, belum disepakati dengan Dodos):
//   { target: 'incubation', action: 'start' | 'stop' }
//   { target: 'lamp', mode: 'auto' | 'manual', intensity?: 0-100 }
//   { target: 'ventilation', mode: 'auto' | 'manual', angle?: 0-90 }
//   { target: 'turning', action: 'turn_now' }   (balik semua telur sekarang)
export async function sendCommand(command) {
  if (USE_MOCK) {
    await tunggu(500);
    if (command.target === 'lamp') {
      mockOverride.lamp = { mode: command.mode, ...(command.intensity != null && { intensity: command.intensity }) };
    }
    if (command.target === 'ventilation') {
      mockOverride.ventilation = { mode: command.mode, ...(command.angle != null && { angle: command.angle }) };
    }
    if (command.target === 'turning') {
      mockOverride.turn = true; // motor "berputar" 8 detik, lalu kembali menunggu jadwal
      setTimeout(() => { mockOverride.turn = false; }, 8000);
    }
    if (command.target === 'buzzer') {
      if (command.action === 'mute') mockOverride.buzzer = { ...(mockOverride.buzzer ?? { style: 'numb' }), muted: true };
      else if (command.action === 'unmute') mockOverride.buzzer = { ...(mockOverride.buzzer ?? { style: 'numb' }), muted: false };
      else if (command.action === 'style_numb') mockOverride.buzzer = { muted: false, style: 'numb' };
      else if (command.action === 'style_beat') mockOverride.buzzer = { muted: false, style: 'rock_beat' };
      else if (command.action === 'style_tone') mockOverride.buzzer = { muted: false, style: 'rock_tone' };
    }
    if (command.target === 'incubation') {
      const sekarang = Date.now();
      const hariAwal = Math.min(Math.max(Number(command.start_day) || 1, 1), 21);
      const mulaiMs = sekarang - (hariAwal - 1) * 86400000;
      if (command.action === 'start' || command.action === 'set_day') {
        mockOverride.incubation = {
          status: 'running',
          stage: hariAwal >= 19 ? 'lockdown' : 'turning',
          current_day: hariAwal,
          total_days: 21,
          started_at: new Date(mulaiMs).toISOString(),
          finish_at: new Date(mulaiMs + 21 * 86400000).toISOString()
        };
      } else {
        mockOverride.incubation = { status: 'idle', stage: null, current_day: null, total_days: null, started_at: null, finish_at: null };
      }
    }
    const id = Date.now();
    mockLast = { id, target: command.target, action: command.action ?? command.mode, status: 'dispatched', updated_at: new Date().toISOString() };
    // Alat "menjalankan" perintah setelah 2,5 detik. Di skenario Peringatan, alat gagal (untuk menguji tampilan gagal)
    setTimeout(() => {
      if (mockLast?.id === id) mockLast = { ...mockLast, status: mockScenario.value === 'alert' ? 'failed' : 'executed', updated_at: new Date().toISOString() };
    }, 2500);
    return { id, status: 'sent', delivery_state: 'dispatched' };
  }
  return request('/commands', { method: 'POST', body: JSON.stringify(command) });
}

// ---------- Pengaturan ----------
// Nilai di bawah hanya untuk mode mock. Batas SEMENTARA: nilai asli menunggu keputusan tim hardware.
const mockSettings = {
  target_temperature: 37.5,
  target_humidity: 55,
  motor: { interval_minutes: 120 },
  wifi: { ssid: 'IncubatorNet' } // kata sandi Wi-Fi tidak pernah dikembalikan
};
const mockLimits = {
  target_temperature: { min: 36.5, max: 38.5 },
  target_humidity: { min: 40, max: 75 },
  lamp_manual_intensity: { min: 0, max: 80 },
  ventilation_angle: { min: 0, max: 90 },
  motor: { interval_minutes: { min: 30, max: 480 } }
};

export async function getSettings() {
  if (USE_MOCK) { await tunggu(200); return JSON.parse(JSON.stringify(mockSettings)); }
  return request('/settings/device');
}

// Batas yang diizinkan untuk tiap pengaturan, ditetapkan di backend
export async function getLimits() {
  if (USE_MOCK) { await tunggu(200); return mockLimits; }
  return request('/settings/limits');
}

export async function saveTargetTemperature(value) {
  if (USE_MOCK) { await tunggu(500); mockSettings.target_temperature = value; return { status: 'sent' }; }
  return request('/settings/target-temperature', { method: 'PUT', body: JSON.stringify({ value }) });
}

// { interval_minutes }
export async function saveTargetHumidity(value) {
  if (USE_MOCK) { await tunggu(500); mockSettings.target_humidity = value; return { status: 'sent' }; }
  return request('/settings/target-humidity', { method: 'PUT', body: JSON.stringify({ value }) });
}

export async function saveMotorSettings(data) {
  if (USE_MOCK) { await tunggu(500); Object.assign(mockSettings.motor, data); return { status: 'sent' }; }
  return request('/settings/motor', { method: 'PUT', body: JSON.stringify(data) });
}

// { ssid, password }. Kata sandi hanya dikirim, tidak pernah disimpan atau ditampilkan di frontend
export async function saveWifi({ ssid, password }) {
  if (USE_MOCK) { await tunggu(800); mockSettings.wifi.ssid = ssid; return { status: 'sent' }; }
  return request('/settings/wifi', { method: 'PUT', body: JSON.stringify({ ssid, password }) });
}

const mockNotificationSettings = {
  fcm_enabled: true,
  fcm_configured: false,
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

export async function getNotificationSettings() {
  if (USE_MOCK) { await tunggu(150); return { ...mockNotificationSettings }; }
  return request('/settings/notifications');
}

export async function saveNotificationSettings(patch) {
  if (USE_MOCK) { await tunggu(200); Object.assign(mockNotificationSettings, patch); return { ...mockNotificationSettings }; }
  return request('/settings/notifications', { method: 'PUT', body: JSON.stringify(patch) });
}

export async function testFcmNotification(type = 'general') {
  if (USE_MOCK) {
    await tunggu(300);
    if (!mockNotificationSettings.fcm_configured) throw new Error('Mode mock: file kredensial Firebase (FCM) belum dikonfigurasi di server.');
    return { status: 'ok', message: `Simulasi (${type}): push notification uji berhasil dikirim ke Firebase Cloud Messaging.` };
  }
  return request('/settings/notifications/test-fcm', {
    method: 'POST',
    body: JSON.stringify({ type })
  });
}

function triggerBlobDownload(blob, filename) {
  const url = URL.createObjectURL(blob);
  const a = document.createElement('a');
  a.href = url;
  a.download = filename;
  document.body.appendChild(a);
  a.click();
  a.remove();
  URL.revokeObjectURL(url);
}

async function fetchDownload(path, fallbackFilename) {
  const res = await fetch(`${BASE}${path}`, {
    method: 'GET',
    credentials: 'include'
  });
  if (!res.ok) {
    if (res.status === 401) onUnauthorized?.();
    const body = await res.json().catch(() => ({}));
    throw new Error(body.message ?? `Gagal mengunduh file (${res.status})`);
  }
  const blob = await res.blob();
  const disp = res.headers.get('Content-Disposition') ?? '';
  const match = disp.match(/filename="?([^";]+)"?/i);
  const filename = match?.[1] ?? fallbackFilename;
  triggerBlobDownload(blob, filename);
  return { filename };
}

export async function downloadDatabaseBackup(format = 'sql') {
  const fmt = format === 'json' ? 'json' : 'sql';
  if (USE_MOCK) {
    await tunggu(300);
    const ts = new Date().toISOString().replace(/[:.]/g, '-');
    const content = fmt === 'json'
      ? JSON.stringify({ generated_at: new Date().toISOString(), mode: 'mock', tables: {} }, null, 2)
      : `-- SMART HATCHERY MOCK BACKUP (${new Date().toISOString()})\nSET NAMES utf8mb4;\n`;
    const filename = `smart_hatchery_backup_mock_${ts}.${fmt}`;
    triggerBlobDownload(new Blob([content], { type: fmt === 'json' ? 'application/json' : 'application/sql' }), filename);
    return { filename };
  }
  return fetchDownload(`/settings/backup?format=${encodeURIComponent(fmt)}`, `smart_hatchery_backup.${fmt}`);
}

function buildMockYearCycles() {
  const sekarang = Date.now();
  const list = [];
  const totalBatch = 15; // Simulasi 1 tahun beternak (~15 batch @ 21-24 hari)
  for (let i = 0; i < totalBatch; i++) {
    const id = totalBatch - i;
    const isRunning = i === 0;
    const isStopped = i === 5 || i === 11;
    const startMs = sekarang - (i * 25 + (isRunning ? 12 : 23)) * 86400000;
    const finishMs = startMs + 21 * 86400000;
    const lastDay = isRunning ? 13 : isStopped ? 9 : 21;
    const endMs = isRunning ? null : isStopped ? startMs + 9 * 86400000 : finishMs;
    const status = isRunning ? 'running' : isStopped ? 'stopped' : 'finished';
    const dLabel = new Date(startMs).toLocaleDateString('id-ID', { day: '2-digit', month: 'short', year: 'numeric' });
    const r = acak(id * 97)();
    const avgT = +(37.45 + (r - 0.5) * 0.2).toFixed(2);
    const avgH = +(58 + (r - 0.5) * 6).toFixed(1);
    list.push({
      id,
      batch_name: `Inkubasi #${id} (${dLabel})`,
      status,
      start_day: 1,
      last_day: lastDay,
      total_days: 21,
      started_at: new Date(startMs).toISOString(),
      finish_at: new Date(finishMs).toISOString(),
      ended_at: endMs ? new Date(endMs).toISOString() : null,
      target_temperature: 37.5,
      avg_temp: avgT,
      min_temp: +(avgT - 0.45).toFixed(2),
      max_temp: +(avgT + 0.55).toFixed(2),
      avg_humidity: avgH,
      min_humidity: +(avgH - 5.2).toFixed(1),
      max_humidity: +(avgH + 6.4).toFixed(1),
      sample_count: lastDay * 1440,
      alert_count: isStopped ? 3 : Math.floor(r * 3),
      notes: ''
    });
  }
  return list;
}

export async function getIncubationCycles({ from, to, status } = {}) {
  if (USE_MOCK) {
    await tunggu(200);
    let d = buildMockYearCycles();
    if (from) d = d.filter((c) => new Date(c.started_at) >= new Date(from));
    if (to) d = d.filter((c) => new Date(c.started_at) <= new Date(to));
    if (status && status !== 'semua') d = d.filter((c) => c.status === status);
    return d;
  }
  const q = new URLSearchParams();
  if (from) q.set('from', from);
  if (to) q.set('to', to);
  if (status && status !== 'semua') q.set('status', status);
  const qs = q.toString();
  return request('/incubation-cycles' + (qs ? `?${qs}` : ''));
}

export async function downloadAllCyclesReport({ from, to, status, format = 'csv' } = {}) {
  const fmt = format === 'json' ? 'json' : 'csv';
  if (USE_MOCK) {
    const cycles = await getIncubationCycles({ from, to, status });
    const filename = `rekap_inkubasi_mock.${fmt}`;
    if (fmt === 'json') {
      const content = JSON.stringify({ generated_at: new Date().toISOString(), total_cycles: cycles.length, cycles }, null, 2);
      triggerBlobDownload(new Blob([content], { type: 'application/json' }), filename);
    } else {
      const header = 'ID,Nama Batch,Status,Hari Mulai,Hari Terakhir,Mulai,Berakhir,Target Suhu (C),Rata2 Suhu (C),Rata2 Kelembapan (%),Peringatan';
      const rows = cycles.map((c) => `${c.id},"${c.batch_name}",${c.status},${c.start_day},${c.last_day},${c.started_at},${c.ended_at ?? '-'},${c.target_temperature},${c.avg_temp},${c.avg_humidity},${c.alert_count}`);
      triggerBlobDownload(new Blob(['\uFEFF' + [header, ...rows].join('\n')], { type: 'text/csv;charset=utf-8' }), filename);
    }
    return { filename };
  }
  const q = new URLSearchParams({ format: fmt });
  if (from) q.set('from', from);
  if (to) q.set('to', to);
  if (status && status !== 'semua') q.set('status', status);
  return fetchDownload(`/incubation-cycles/report?${q.toString()}`, `rekap_inkubasi.${fmt}`);
}

export async function downloadCycleReport(cycleId, format = 'csv') {
  const fmt = format === 'json' ? 'json' : 'csv';
  if (USE_MOCK) {
    const cycles = buildMockYearCycles();
    const cy = cycles.find((c) => c.id === Number(cycleId)) ?? cycles[0];
    const filename = `laporan_inkubasi_${cy.id}.${fmt}`;
    if (fmt === 'json') {
      triggerBlobDownload(new Blob([JSON.stringify({ generated_at: new Date().toISOString(), cycle: cy }, null, 2)], { type: 'application/json' }), filename);
    } else {
      const csvText = `\uFEFFLAPORAN SIKLUS INKUBASI\nBatch,"${cy.batch_name}"\nStatus,${cy.status}\nHari,${cy.start_day} s/d ${cy.last_day}\nRata-rata Suhu,${cy.avg_temp} C\nRata-rata Kelembapan,${cy.avg_humidity}%\nPeringatan,${cy.alert_count}\n`;
      triggerBlobDownload(new Blob([csvText], { type: 'text/csv;charset=utf-8' }), filename);
    }
    return { filename };
  }
  return fetchDownload(`/incubation-cycles/${encodeURIComponent(cycleId)}/report?format=${encodeURIComponent(fmt)}`, `laporan_inkubasi_${cycleId}.${fmt}`);
}

// ---------- Riwayat data sensor untuk grafik ----------
// GET /telemetry/history?from=&to=&max_points= → [{ t, temperature, humidity, lamp_intensity }]
// Backend sebaiknya merata-ratakan data supaya jumlah titik tidak melebihi max_points.
function acak(seed) {
  let a = seed >>> 0;
  return () => {
    a = (a + 0x6d2b79f5) >>> 0;
    let t = Math.imul(a ^ (a >>> 15), 1 | a);
    t = (t + Math.imul(t ^ (t >>> 7), 61 | t)) ^ t;
    return ((t ^ (t >>> 14)) >>> 0) / 4294967296;
  };
}

export async function getHistory({ from, to, maxPoints = 120 } = {}) {
  if (USE_MOCK) {
    await tunggu(250);
    const t0 = new Date(from).getTime();
    const t1 = new Date(to).getTime();
    const hasil = [];
    for (let i = 0; i < maxPoints; i++) {
      const tms = t0 + (i * (t1 - t0)) / (maxPoints - 1);
      const jam = tms / 3600000;
      const r = acak(Math.round(tms / 60000))();
      const loncat = jam % 22 > 19.2 && jam % 22 < 19.9 ? 1.3 : 0; // sesekali suhu naik, supaya evaluasi menarik
      const suhu = mockSettings.target_temperature + 0.3 * Math.sin((2 * Math.PI * jam) / 3) + (r - 0.5) * 0.08 + loncat;
      const lembap = mockSettings.target_humidity + 3 * Math.sin((2 * Math.PI * jam) / 5) + (r - 0.5) * 1.1;
      const lampu = Math.min(80, Math.max(0, 60 - (suhu - mockSettings.target_temperature) * 30 + (r - 0.5) * 3));
      hasil.push({
        t: new Date(tms).toISOString(),
        temperature: Math.round(suhu * 100) / 100,
        humidity: Math.round(lembap * 10) / 10,
        lamp_intensity: Math.round(lampu)
      });
    }
    return hasil;
  }
  const q = new URLSearchParams({ from, to, max_points: String(maxPoints) });
  return request('/telemetry/history?' + q.toString());
}
