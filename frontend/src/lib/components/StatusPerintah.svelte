<script>
  import Ikon from '$lib/components/Ikon.svelte';
  import { live } from '$lib/live.svelte.js';

  // Status perintah dari objek last_command: dispatched -> executed / failed
  let { id } = $props();
  let last = $derived(live.data?.last_command);
  let s = $derived(last && last.id === id ? last.status : 'dispatched');
</script>

{#if s === 'executed'}
  <p role="status" class="text-sm text-good"><Ikon nama="ok" /> Perintah berhasil dijalankan oleh alat.</p>
{:else if s === 'failed'}
  <p role="alert" class="text-sm text-bad"><Ikon nama="bahaya" /> Perintah kontrol gagal dijalankan (ditolak alat atau tidak dikonfirmasi > 60 detik).</p>
{:else}
  <p role="status" class="text-sm text-ink2"><Ikon nama="pasir" /> Terkirim ke alat, menunggu konfirmasi (maks. 60 detik)…</p>
{/if}
