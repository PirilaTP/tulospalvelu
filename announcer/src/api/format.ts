/**
 * Formatting helpers. The API deliberately ships raw numbers — elapsed
 * milliseconds and epoch milliseconds — and leaves presentation to the client.
 */

/** Elapsed milliseconds as H:MM:SS or M:SS, the way results are read out loud. */
export function duration(ms: number | null | undefined): string {
  if (ms === null || ms === undefined) return '';
  const total = Math.floor(ms / 1000);
  const h = Math.floor(total / 3600);
  const m = Math.floor((total % 3600) / 60);
  const s = total % 60;
  const pad = (n: number) => String(n).padStart(2, '0');
  return h > 0 ? `${h}:${pad(m)}:${pad(s)}` : `${m}:${pad(s)}`;
}

/** A gap, signed: "+1:23". Empty for the leader. */
export function gap(ms: number | null | undefined): string {
  if (ms === null || ms === undefined || ms === 0) return '';
  return `+${duration(ms)}`;
}

/** Epoch milliseconds as a local wall clock, HH:MM:SS. */
export function clock(epochMs: number | null | undefined): string {
  if (!epochMs) return '';
  return new Date(epochMs).toLocaleTimeString('fi-FI', { hour12: false });
}

export function fullName(c: { firstName: string; lastName: string }): string {
  return `${c.firstName} ${c.lastName}`.trim();
}

const STATUS_LABELS: Record<string, string> = {
  REGISTERED: '',
  FINISHED: '',
  DNS: 'Ei lähtenyt',
  DNF: 'Keskeytti',
  DSQ: 'Hylätty',
  NOT_COMPETING: 'Ei kilpaile',
  RUNNING: '',
  OPEN: '',
};

export function statusLabel(status: string): string {
  return STATUS_LABELS[status] ?? status;
}
