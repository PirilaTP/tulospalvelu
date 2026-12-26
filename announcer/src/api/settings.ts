import { useEffect, useState } from 'react';

/** Announcer preferences, kept in the browser (localStorage). */
export interface Settings {
  /** Positions 1..topN are highlighted in the passing feeds and standings. */
  topN: number;
  /** At most this many passings on the screen; older ones drop off. */
  feedLimit: number;
}

const DEFAULTS: Settings = { topN: 3, feedLimit: 40 };
const KEY = 'announcer.settings';

function load(): Settings {
  try {
    return { ...DEFAULTS, ...JSON.parse(window.localStorage.getItem(KEY) ?? '{}') };
  } catch {
    return DEFAULTS;
  }
}

export function useSettings() {
  const [settings, setSettings] = useState<Settings>(load);
  useEffect(() => {
    window.localStorage.setItem(KEY, JSON.stringify(settings));
  }, [settings]);
  return [settings, setSettings] as const;
}

/** CSS class for a position: top-1, top-2, top-3, or top for the rest of the top N. */
export function topClass(position: number | null | undefined, topN: number): string {
  if (!position || position > topN) return '';
  return position <= 3 ? `top top-${position}` : 'top';
}

/** The current time, ticking every second: for running times. */
export function useNow(intervalMs = 1000): number {
  const [now, setNow] = useState(() => Date.now());
  useEffect(() => {
    const id = window.setInterval(() => setNow(Date.now()), intervalMs);
    return () => window.clearInterval(id);
  }, [intervalMs]);
  return now;
}
