<script>
  import Ikon from '$lib/components/Ikon.svelte';
  import StatusBadge from '$lib/components/StatusBadge.svelte';
  import {
    getAuditLogs,
    getIncubationCycles,
    downloadCycleReport,
    downloadAllCyclesReport
  } from '$lib/api.js';
  import { tanggalText } from '$lib/format.js';

  let tab = $state('rekap'); // 'rekap' | 'aktivitas'

  // ---------- Tab 1: Rekap & Download Laporan Per Inkubasi ----------
  const rentangRekap = [
    { hari: 90, teks: '3 bulan terakhir' },
    { hari: 180, teks: '6 bulan terakhir' },
    { hari: 365, teks: '1 tahun terakhir' },
    { hari: 0, teks: 'Semua waktu' }
  ];
  const statusLabel = {
    running: { label: 'Berjalan', tone: 'ok', icon: '▶' },
    finished: { label: 'Selesai', tone: 'good', icon: '✓' },
    stopped: { label: 'Dihentikan', tone: 'warn', icon: '■' }
  };

  let cycles = $state(null);
  let cyclesError = $state('');
  let cyclesLoading = $state(false);
  let rekapHari = $state(365);
  let rekapStatus = $state('semua');
  let unduhSibuk = $state('');
  let unduhInfo = $state('');

  function rangeFromDays(hari) {
    if (!hari) return undefined;
    return new Date(Date.now() - hari * 86400 * 1000).toISOString();
  }

  async function muatRekap() {
    cyclesLoading = true;
    cyclesError = '';
    try {
      cycles = await getIncubationCycles({
        from: rangeFromDays(rekapHari),
        status: rekapStatus
      });
    } catch (e) {
      cyclesError = e.message;
    } finally {
      cyclesLoading = false;
    }
  }

  async function unduhSatu(id, fmt) {
    unduhSibuk = `${id}-${fmt}`;
    unduhInfo = '';
    try {
      const res = await downloadCycleReport(id, fmt);
      unduhInfo = `Berhasil mengunduh ${res.filename}`;
    } catch (e) {
      cyclesError = e.message;
    } finally {
      unduhSibuk = '';
    }
  }

  async function unduhSemua(fmt) {
    unduhSibuk = `all-${fmt}`;
    unduhInfo = '';
    try {
      const res = await downloadAllCyclesReport({
        from: rangeFromDays(rekapHari),
        status: rekapStatus,
        format: fmt
      });
      unduhInfo = `Berhasil mengunduh ${res.filename}`;
    } catch (e) {
      cyclesError = e.message;
    } finally {
      unduhSibuk = '';
    }
  }

  let ringkas = $derived.by(() => {
    const list = cycles ?? [];
    const selesai = list.filter((c) => c.status === 'finished').length;
    const suhuList = list.map((c) => c.avg_temp).filter((v) => v != null);
    const avgSuhu = suhuList.length
      ? (suhuList.reduce((a, b) => a + b, 0) / suhuList.length).toFixed(2)
      : '-';
    const totalAlert = list.reduce((a, c) => a + (c.alert_count ?? 0), 0);
    return { total: list.length, selesai, avgSuhu, totalAlert };
  });

  $effect(() => {
    if (tab === 'rekap') muatRekap();
  });

  // ---------- Tab 2: Log Aktivitas Operator ----------
  const jenis = {
    login: 'Login',
    command: 'Perintah ke perangkat',
    access_denied: 'Akses ditolak',
    config_change: 'Perubahan konfigurasi'
  };
  const rentang = [
    { jam: 1, teks: '1 jam terakhir' },
    { jam: 24, teks: '24 jam terakhir' },
    { jam: 24 * 7, teks: '7 hari terakhir' },
    { jam: 0, teks: 'Semua waktu' }
  ];
  const PER_HALAMAN = 15;

  let logs = $state(null);
  let error = $state('');
  let memuat = $state(false);
  let filterJenis = $state('semua');
  let filterJam = $state(24 * 7);
  let halaman = $state(1);

  async function muatLogs() {
    memuat = true; error = '';
    try {
      logs = await getAuditLogs({
        from: filterJam === 0 ? undefined : new Date(Date.now() - filterJam * 3600 * 1000).toISOString(),
        event: filterJenis === 'semua' ? undefined : filterJenis,
        page: halaman,
        limit: PER_HALAMAN
      });
    } catch (e) {
      error = e.message;
    } finally {
      memuat = false;
    }
  }

  $effect(() => {
    if (tab === 'aktivitas') muatLogs();
  });
</script>

<div class="flex flex-wrap items-center justify-between gap-3">
  <h1 class="text-2xl font-semibold">Riwayat &amp; Rekap</h1>
  <div class="pilih-segmen">
    <button type="button" onclick={() => (tab = 'rekap')} class="pilih-segmen-opsi" data-terpilih={tab === 'rekap'}>
      Rekap Per Inkubasi
    </button>
    <button type="button" onclick={() => (tab = 'aktivitas')} class="pilih-segmen-opsi" data-terpilih={tab === 'aktivitas'}>
      Log Aktivitas
    </button>
  </div>
</div>

{#if tab === 'rekap'}
  <div class="mt-4 flex flex-wrap items-end justify-between gap-3 text-sm">
    <div class="grid grid-cols-1 gap-3 sm:flex sm:flex-wrap sm:items-center sm:gap-4">
      <label class="flex flex-col gap-1 sm:flex-row sm:items-center sm:gap-2">Periode:
        <select bind:value={rekapHari} class="input-kecil w-full sm:w-auto">
          {#each rentangRekap as r}<option value={r.hari}>{r.teks}</option>{/each}
        </select>
      </label>
      <label class="flex flex-col gap-1 sm:flex-row sm:items-center sm:gap-2">Status siklus:
        <select bind:value={rekapStatus} class="input-kecil w-full sm:w-auto">
          <option value="semua">Semua</option>
          <option value="finished">Selesai (21 Hari)</option>
          <option value="running">Sedang Berjalan</option>
          <option value="stopped">Dihentikan</option>
        </select>
      </label>
    </div>

    <div class="flex flex-wrap gap-2">
      <button type="button" disabled={!!unduhSibuk || !cycles?.length} onclick={() => unduhSemua('csv')}
        class="tombol tombol-kecil">
        {unduhSibuk === 'all-csv' ? 'Menyiapkan…' : 'Download Rekap Semua (CSV)'}
      </button>
      <button type="button" disabled={!!unduhSibuk || !cycles?.length} onclick={() => unduhSemua('json')}
        class="tombol tombol-sekunder tombol-kecil">
        {unduhSibuk === 'all-json' ? 'Menyiapkan…' : 'JSON'}
      </button>
    </div>
  </div>

  {#if unduhInfo}
    <p class="mt-3 rounded border border-good/50 bg-good/10 px-3 py-2 text-sm text-good">{unduhInfo}</p>
  {/if}

  {#if cyclesError}
    <p class="mt-4 rounded border border-bad/60 bg-bad/10 p-3 text-bad"><Ikon nama="bahaya" /> {cyclesError}</p>
  {:else if cyclesLoading && !cycles}
    <p class="mt-4 text-mute">Memuat rekap siklus inkubasi…</p>
  {:else if cycles}
    <div class="mt-4 grid grid-cols-2 gap-3 sm:grid-cols-4">
      <div class="kartu p-3.5">
        <p class="text-xs text-mute">Total Batch Inkubasi</p>
        <p class="mt-1 text-2xl font-bold text-ink">{ringkas.total}</p>
      </div>
      <div class="kartu p-3.5">
        <p class="text-xs text-mute">Selesai Penuh (21 Hr)</p>
        <p class="mt-1 text-2xl font-bold text-good">{ringkas.selesai}</p>
      </div>
      <div class="kartu p-3.5">
        <p class="text-xs text-mute">Rata-rata Suhu</p>
        <p class="mt-1 text-2xl font-bold text-ember2">{ringkas.avgSuhu}{ringkas.avgSuhu !== '-' ? '°C' : ''}</p>
      </div>
      <div class="kartu p-3.5">
        <p class="text-xs text-mute">Total Peringatan</p>
        <p class="mt-1 text-2xl font-bold text-warn">{ringkas.totalAlert}</p>
      </div>
    </div>

    {#if cycles.length === 0}
      <p class="mt-4 kartu p-4 text-mute">
        Belum ada siklus inkubasi tercatat pada periode ini. Siklus baru akan otomatis terekam saat inkubasi dijalankan.
      </p>
    {:else}
      <!-- Tampilan Kartu (Ponsel) -->
      <ul class="mt-4 space-y-3 md:hidden">
        {#each cycles as c (c.id)}
          {@const st = statusLabel[c.status] ?? { label: c.status, tone: 'ok', icon: '•' }}
          <li class="kartu p-4 text-sm">
            <div class="flex items-start justify-between gap-2">
              <div>
                <p class="font-semibold text-ink">{c.batch_name}</p>
                <p class="mt-0.5 text-xs text-mute">Mulai: {tanggalText(c.started_at)}</p>
                <p class="text-xs text-mute">Selesai: {c.ended_at ? tanggalText(c.ended_at) : `Est. ${tanggalText(c.finish_at)}`}</p>
              </div>
              <StatusBadge tone={st.tone} icon={st.icon} label={st.label} />
            </div>
            <div class="mt-3 grid grid-cols-3 gap-2 rounded-lg bg-white/5 p-2.5 text-xs">
              <div>
                <span class="block text-mute">Hari</span>
                <strong>{c.last_day}/{c.total_days}</strong>
              </div>
              <div>
                <span class="block text-mute">Suhu Rata2</span>
                <strong>{c.avg_temp != null ? `${c.avg_temp}°C` : '-'}</strong>
              </div>
              <div>
                <span class="block text-mute">Lembab / Alert</span>
                <strong>{c.avg_humidity != null ? `${c.avg_humidity}%` : '-'} / {c.alert_count}</strong>
              </div>
            </div>
            <div class="mt-3 flex gap-2">
              <button type="button" disabled={!!unduhSibuk} onclick={() => unduhSatu(c.id, 'csv')}
                class="tombol tombol-kecil flex-1">
                {unduhSibuk === `${c.id}-csv` ? 'Mengunduh…' : 'Download CSV'}
              </button>
              <button type="button" disabled={!!unduhSibuk} onclick={() => unduhSatu(c.id, 'json')}
                class="tombol tombol-sekunder tombol-kecil">
                JSON
              </button>
            </div>
          </li>
        {/each}
      </ul>

      <!-- Tampilan Tabel (Desktop) -->
      <div class="mt-4 hidden overflow-x-auto kartu md:block">
        <table class="w-full min-w-[46rem] text-left text-sm">
          <thead class="border-b border-line bg-white/5">
            <tr>
              <th class="p-3">Batch Inkubasi</th>
              <th class="p-3">Periode</th>
              <th class="p-3">Status</th>
              <th class="p-3">Hari</th>
              <th class="p-3">Suhu (Rata2 / Min–Maks)</th>
              <th class="p-3">Lembab</th>
              <th class="p-3">Alert</th>
              <th class="p-3 text-right">Unduh Laporan</th>
            </tr>
          </thead>
          <tbody>
            {#each cycles as c (c.id)}
              {@const st = statusLabel[c.status] ?? { label: c.status, tone: 'ok', icon: '•' }}
              <tr class="border-b border-line last:border-0">
                <td class="p-3 font-medium text-ink">{c.batch_name}</td>
                <td class="p-3 text-xs text-ink2">
                  <div>Mulai: {tanggalText(c.started_at)}</div>
                  <div class="text-mute">{c.ended_at ? `Akhir: ${tanggalText(c.ended_at)}` : `Est: ${tanggalText(c.finish_at)}`}</div>
                </td>
                <td class="p-3"><StatusBadge tone={st.tone} icon={st.icon} label={st.label} /></td>
                <td class="whitespace-nowrap p-3">{c.last_day}/{c.total_days}</td>
                <td class="whitespace-nowrap p-3">
                  {#if c.avg_temp != null}
                    <strong>{c.avg_temp}°C</strong>
                    <span class="text-xs text-mute">({c.min_temp}–{c.max_temp})</span>
                  {:else}
                    <span class="text-mute">-</span>
                  {/if}
                </td>
                <td class="whitespace-nowrap p-3">{c.avg_humidity != null ? `${c.avg_humidity}%` : '-'}</td>
                <td class="p-3">{c.alert_count}</td>
                <td class="whitespace-nowrap p-3 text-right">
                  <div class="inline-flex gap-1.5">
                    <button type="button" disabled={!!unduhSibuk} onclick={() => unduhSatu(c.id, 'csv')}
                      class="tombol tombol-kecil">
                      {unduhSibuk === `${c.id}-csv` ? '…' : 'CSV'}
                    </button>
                    <button type="button" disabled={!!unduhSibuk} onclick={() => unduhSatu(c.id, 'json')}
                      class="tombol tombol-sekunder tombol-kecil">
                      JSON
                    </button>
                  </div>
                </td>
              </tr>
            {/each}
          </tbody>
        </table>
      </div>
    {/if}
  {/if}
{:else}
  <div class="mt-4 grid grid-cols-1 gap-3 text-sm sm:flex sm:flex-wrap sm:items-center sm:gap-4">
    <label class="flex flex-col gap-1 sm:flex-row sm:items-center sm:gap-2">Rentang waktu:
      <select bind:value={filterJam} onchange={() => (halaman = 1)} class="input-kecil w-full sm:w-auto">
        {#each rentang as r}<option value={r.jam}>{r.teks}</option>{/each}
      </select>
    </label>
    <label class="flex flex-col gap-1 sm:flex-row sm:items-center sm:gap-2">Jenis kejadian:
      <select bind:value={filterJenis} onchange={() => (halaman = 1)} class="input-kecil w-full sm:w-auto">
        <option value="semua">Semua</option>
        {#each Object.entries(jenis) as [kode, teks]}<option value={kode}>{teks}</option>{/each}
      </select>
    </label>
    {#if memuat}<span class="text-mute sm:ml-auto">Memuat…</span>{/if}
  </div>

  {#if error}
    <p class="mt-4 rounded border border-bad/60 bg-bad/10 p-3 text-bad"><Ikon nama="bahaya" /> Gagal memuat riwayat: {error}.</p>
  {:else if !logs}
    <p class="mt-4 text-mute">Memuat riwayat…</p>
  {:else if logs.length === 0}
    <p class="mt-6 kartu p-4 text-mute">
      {halaman > 1 ? 'Tidak ada data lagi di halaman ini.' : 'Tidak ada kejadian untuk filter ini. Coba perluas rentang waktu.'}
    </p>
  {:else}
    <ul class="mt-4 space-y-2.5 md:hidden">
      {#each logs as l (l.id)}
        <li class="kartu p-3.5 text-sm">
          <div class="flex items-center justify-between gap-2">
            <span class="font-semibold text-ink">
              {#if l.event === 'access_denied'}<Ikon nama="bahaya" class="text-warn" /> {/if}{jenis[l.event] ?? l.event}
            </span>
            <span class="rounded-md bg-white/5 px-2 py-0.5 text-xs text-ink2">{l.user}</span>
          </div>
          <p class="mt-1.5 text-ink2">{l.detail}</p>
          <p class="mt-1.5 text-xs text-mute">{tanggalText(l.timestamp)}</p>
        </li>
      {/each}
    </ul>

    <div class="mt-4 hidden overflow-x-auto kartu md:block">
      <table class="w-full min-w-[32rem] text-left text-sm">
        <thead class="border-b border-line bg-white/5">
          <tr><th class="p-3">Waktu</th><th class="p-3">Pengguna</th><th class="p-3">Kejadian</th><th class="p-3">Keterangan</th></tr>
        </thead>
        <tbody>
          {#each logs as l (l.id)}
            <tr class="border-b border-line last:border-0">
              <td class="whitespace-nowrap p-3">{tanggalText(l.timestamp)}</td>
              <td class="p-3">{l.user}</td>
              <td class="p-3">{#if l.event === 'access_denied'}<Ikon nama="bahaya" class="text-warn" /> {/if}{jenis[l.event] ?? l.event}</td>
              <td class="p-3">{l.detail}</td>
            </tr>
          {/each}
        </tbody>
      </table>
    </div>
  {/if}

  <div class="mt-4 grid grid-cols-[1fr_auto_1fr] items-center gap-2 text-sm sm:flex sm:gap-3">
    <button type="button" onclick={() => (halaman -= 1)} disabled={halaman === 1 || memuat}
      class="tombol tombol-sekunder tombol-kecil w-full sm:w-auto"><Ikon nama="kiri" /> Sebelumnya</button>
    <span class="px-2 text-center text-ink2">Hal. {halaman}</span>
    <button type="button" onclick={() => (halaman += 1)} disabled={!logs || logs.length < PER_HALAMAN || memuat}
      class="tombol tombol-sekunder tombol-kecil w-full sm:w-auto">Berikutnya <Ikon nama="kanan" /></button>
  </div>
{/if}
