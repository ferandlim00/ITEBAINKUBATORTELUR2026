<script>
  import Ikon from '$lib/components/Ikon.svelte';
  import StatusBadge from './StatusBadge.svelte';
  import StatusPerintah from './StatusPerintah.svelte';
  import { siapAnimasi } from '$lib/transisi.svelte.js';
  import { durasiText, hariKe, tanggalText } from '$lib/format.js';

  // inc: { status: idle|running|finished, current_day, total_days, started_at, finish_at, stage }
  let { inc, now, terkunci = false, sibuk = false, hasil = null, onkirim } = $props();

  const LOCKDOWN_HARI = 3; // hari 19-21 (kontrak v2.1)
  const tahap = { turning: 'Masa pembalikan telur (Setter)', lockdown: 'Lockdown, persiapan menetas' };

  let konfirmasi = $state(false);
  let konfirmasiMulai = $state(false);
  let hariMulai = $state(1);
  let hariSesuaikan = $state(1);
  let tampilFormHari = $state(false);

  let total = $derived(inc.total_days ?? 21);
  let sisa = $derived(inc.finish_at ? Math.round((new Date(inc.finish_at).getTime() - now) / 1000) : 0);
  let hari = $derived(inc.current_day ?? (inc.started_at ? Math.min(hariKe(inc.started_at, now), total) : 0));
  let persen = $derived(inc.status === 'finished' ? 100 : Math.min(100, Math.round((hari / total) * 100)));
  let batasLockdown = $derived(((total - LOCKDOWN_HARI) / total) * 100);
  let gradienIsi = $derived(`linear-gradient(to right, #2dd4bf 0%, #4ade80 ${batasLockdown * 0.6}%, #a3e635 ${batasLockdown * 0.88}%, #fbbf24 ${batasLockdown}%, #f59e0b 100%)`);

  let siap = $state(false);
  $effect(() => {
    if (!siapAnimasi()) return;
    const id = setTimeout(() => (siap = true), 300);
    return () => clearTimeout(id);
  });
  $effect(() => {
    if (hari >= 1 && hari <= total && !tampilFormHari) {
      hariSesuaikan = hari;
    }
  });

  let tampilPersen = $derived(siap ? persen : 0);
  let clampMulai = $derived(Math.min(Math.max(Math.round(Number(hariMulai) || 1), 1), total));
  let clampSesuaikan = $derived(Math.min(Math.max(Math.round(Number(hariSesuaikan) || 1), 1), total));

  function berhenti() {
    konfirmasi = false;
    onkirim('stop');
  }

  function mulaiSekarang() {
    konfirmasiMulai = false;
    onkirim('start', clampMulai);
  }

  function terapkanSesuaikanHari() {
    tampilFormHari = false;
    onkirim('set_day', clampSesuaikan);
  }
</script>

<section class="kartu p-4">
  <div class="flex flex-wrap items-center justify-between gap-2">
    <h2 class="text-lg font-semibold">Proses inkubasi</h2>
    {#if inc.status === 'running'}
      <StatusBadge tone="ok" icon="↻" label="Berjalan" />
    {:else if inc.status === 'finished'}
      <StatusBadge tone="ok" icon="✓" label="Selesai" />
    {:else}
      <StatusBadge tone="mute" icon="⏸" label="Belum dimulai" />
    {/if}
  </div>

  {#if inc.status === 'finished'}
    <p role="status" class="mt-3 rounded-xl border border-good/60 bg-good/10 p-3 font-medium text-good">
      <Ikon nama="ok" /> Inkubasi selesai. Telur sudah memasuki waktu menetas.
    </p>
  {/if}

  {#if inc.status !== 'idle'}
    <div class="mt-4">
      <div class="flex items-baseline justify-between">
        <span class="text-lg font-semibold">Hari ke {hari} dari {total}</span>
        <span class="text-base text-ink2">{persen}%</span>
      </div>
      <div class="relative mt-1 h-6 overflow-hidden rounded-full" role="progressbar" aria-label="Kemajuan inkubasi"
        aria-valuemin="0" aria-valuemax={total} aria-valuenow={hari}
        style="background: linear-gradient(to right, rgb(255 255 255 / 0.08) {batasLockdown - 5}%, rgb(251 191 36 / 0.2) {batasLockdown + 5}%)">
        <div class="isi-bar absolute inset-0" style="background: {gradienIsi}; clip-path: inset(0 {100 - tampilPersen}% 0 0 round 999px); filter: drop-shadow(0 0 8px rgb(52 211 153 / 0.35))"></div>
      </div>
      <div class="mt-1 flex text-sm text-ink2">
        <span style="width: {batasLockdown}%">Pembalikan (hari 1–{total - LOCKDOWN_HARI})</span>
        <span class="flex-1 text-right">Lockdown ({total - LOCKDOWN_HARI + 1}–{total})</span>
      </div>
    </div>
  {/if}

  {#if inc.status === 'running'}
    <dl class="mt-4 grid grid-cols-1 gap-y-2 text-sm sm:grid-cols-3">
      <div><dt class="text-mute">Waktu acuan mulai</dt><dd class="font-medium">{tanggalText(inc.started_at)}</dd></div>
      <div><dt class="text-mute">Sisa waktu</dt><dd class="font-medium">{durasiText(sisa)}</dd></div>
      <div><dt class="text-mute">Tahapan</dt><dd class="font-medium">{tahap[inc.stage] ?? 'Sedang diproses'}</dd></div>
    </dl>
  {:else if inc.status === 'idle'}
    <p class="mt-3 text-sm text-mute">Inkubasi belum dimulai. Pilih hari awal (default Hari ke-1, atau sesuaikan jika memindahkan telur yang sudah diinkubasi sebelumnya) lalu tekan Mulai.</p>
  {/if}

  <div class="mt-4">
    {#if inc.status === 'running' && konfirmasi}
      <div class="rounded-xl border border-bad/60 bg-bad/10 p-3 text-sm text-bad">
        <p class="font-medium"><Ikon nama="bahaya" /> Yakin menghentikan inkubasi?</p>
        <p class="mt-1">Pemanasan dan pembalikan telur akan berhenti. Telur bisa rusak jika terlalu lama tanpa pemanas.</p>
        <div class="mt-3 grid grid-cols-2 gap-2 sm:flex">
          <button type="button" onclick={berhenti} class="tombol tombol-bahaya">Ya, hentikan</button>
          <button type="button" onclick={() => (konfirmasi = false)} class="tombol tombol-sekunder">Batal</button>
        </div>
      </div>
    {:else if inc.status === 'running'}
      <div class="flex flex-wrap items-center gap-2">
        <button type="button" onclick={() => { hariSesuaikan = hari || 1; tampilFormHari = !tampilFormHari; }}
          disabled={terkunci || sibuk} class="tombol tombol-sekunder w-full sm:w-auto">
          Sesuaikan hari berjalan
        </button>
        <button type="button" onclick={() => (konfirmasi = true)} disabled={terkunci || sibuk} class="tombol tombol-garis-bahaya w-full sm:w-auto">
          {sibuk ? 'Mengirim…' : 'Berhenti'}
        </button>
      </div>

      {#if tampilFormHari}
        <div class="mt-3 rounded-xl border border-line bg-white/[0.02] p-3 text-sm">
          <label for="sesuaikan-hari" class="block font-medium">Ubah posisi hari siklus (1–{total})</label>
          <p class="mt-0.5 text-xs text-mute">
            Digunakan bila telur masuk di tengah jalan atau koreksi hari. Hari 1–18 = Fase Setter (pembalikan aktif), Hari 19–21 = Fase Lockdown.
          </p>
          <div class="mt-2.5 flex flex-wrap items-center gap-2">
            <select id="sesuaikan-hari" bind:value={hariSesuaikan} class="input sm:w-56">
              {#each Array.from({ length: total }, (_, i) => i + 1) as d}
                <option value={d}>Hari ke-{d} {d >= 19 ? '(Lockdown)' : '(Setter)'}</option>
              {/each}
            </select>
            <button type="button" onclick={terapkanSesuaikanHari} disabled={terkunci || sibuk} class="tombol">
              Terapkan Hari ke-{clampSesuaikan}
            </button>
            <button type="button" onclick={() => (tampilFormHari = false)} class="tombol tombol-sekunder">Batal</button>
          </div>
        </div>
      {/if}
    {:else if konfirmasiMulai}
      <div class="rounded-xl border border-ember/60 bg-ember/10 p-3 text-sm text-ink">
        <p class="font-medium"><Ikon nama="info" /> Konfirmasi mulai siklus inkubasi dari <strong>Hari ke-{clampMulai}</strong>?</p>
        <p class="mt-1 text-mute">
          Pastikan rak telur & wadah air kelembapan sudah siap.
          {#if clampMulai >= 19}
            Siklus langsung dimulai pada <strong>Fase Lockdown (Hari ke-{clampMulai}/21)</strong> — pembalikan otomatis dihentikan.
          {:else}
            Siklus dimulai pada <strong>Hari ke-{clampMulai}/21 (Fase Setter)</strong> dengan sisa {total - clampMulai + 1} hari.
          {/if}
        </p>
        <div class="mt-3 grid grid-cols-2 gap-2 sm:flex">
          <button type="button" onclick={mulaiSekarang} class="tombol">Ya, mulai (Hari ke-{clampMulai})</button>
          <button type="button" onclick={() => (konfirmasiMulai = false)} class="tombol tombol-sekunder">Batal</button>
        </div>
      </div>
    {:else}
      <div class="flex flex-col gap-2.5 sm:flex-row sm:items-end">
        <div class="sm:w-60">
          <label for="hari-mulai" class="block text-xs font-medium text-ink2">Mulai dari hari ke-</label>
          <select id="hari-mulai" bind:value={hariMulai} disabled={terkunci || sibuk} class="input mt-1">
            {#each Array.from({ length: total }, (_, i) => i + 1) as d}
              <option value={d}>Hari ke-{d} {d === 1 ? '(Awal Baru)' : d >= 19 ? '(Lockdown)' : '(Lanjutan Setter)'}</option>
            {/each}
          </select>
        </div>
        <button type="button" onclick={() => (konfirmasiMulai = true)} disabled={terkunci || sibuk} class="tombol w-full sm:w-auto">
          {sibuk ? 'Mengirim…' : inc.status === 'finished' ? `Mulai inkubasi baru (H-${clampMulai})` : `Mulai (Hari ke-${clampMulai})`}
        </button>
      </div>
    {/if}
    {#if terkunci}<p class="mt-2 text-sm text-mute">Tidak tersedia: perangkat tidak terhubung atau data kedaluwarsa.</p>{/if}
    {#if hasil}
      {#if hasil.ok && hasil.id}<div class="mt-2"><StatusPerintah id={hasil.id} /></div>
      {:else}<p role="status" class="mt-2 text-sm {hasil.ok ? 'text-good' : 'text-bad'}"><Ikon nama={hasil.ok ? 'ok' : 'bahaya'} /> {hasil.teks}</p>{/if}
    {/if}
  </div>
</section>
