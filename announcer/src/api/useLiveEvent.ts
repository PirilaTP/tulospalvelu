import { useEffect, useMemo, useRef, useState } from 'react';
import mqtt, { type MqttClient } from 'mqtt';
import type {
  ClassInfo,
  Competitor,
  EventInfo,
  OnlineStatus,
  Passing,
  RelayClassInfo,
  RelayPassing,
  RelayTeam,
  Summary,
} from './types';

/** Everything known of one event (one {prefix}/v1/{eventId} tree). */
export interface EventState {
  eventId: string;
  event: EventInfo | null;
  online: OnlineStatus | null;
  classes: ClassInfo[];
  /** Everyone currently in the competition, keyed by kilpno. */
  competitors: Map<number, Competitor>;
  /** Most recent passings first, newest-capped. */
  feed: Passing[];
  /** Relay: classes with their legs, teams by bib, passings newest first. */
  relayClasses: RelayClassInfo[];
  teams: Map<number, RelayTeam>;
  relayFeed: RelayPassing[];
  summary: Summary | null;
}

export interface LiveEvent extends EventState {
  connection: 'connecting' | 'connected' | 'error' | 'offline';
  error: string | null;
}

const FEED_LIMIT = 200;

function emptyEvent(eventId: string): EventState {
  return {
    eventId, event: null, online: null, classes: [], competitors: new Map(), feed: [],
    relayClasses: [], teams: new Map(), relayFeed: [], summary: null,
  };
}

/** Default to the machine serving this page — webadmin and the broker are usually the same box. */
function defaultBroker(): string {
  const params = new URLSearchParams(window.location.search);
  const fromUrl = params.get('broker');
  if (fromUrl) return fromUrl;
  const stored = window.localStorage.getItem('announcer.broker');
  if (stored) return stored;
  const scheme = window.location.protocol === 'https:' ? 'wss' : 'ws';
  return `${scheme}://${window.location.hostname}:8083`;
}

function defaultPrefix(): string {
  return new URLSearchParams(window.location.search).get('prefix')
    ?? window.localStorage.getItem('announcer.prefix')
    ?? 'tp';
}

const byClassId = <T extends { classId: string }>(a: T, b: T) => a.classId.localeCompare(b.classId);

/** One message applied to the state of its event. */
function apply(s: EventState, kind: string, rest: string[], payload: Uint8Array): EventState {
  // An empty retained payload is a tombstone: the entry left this topic.
  if (payload.length === 0) {
    if (kind === 'team') {
      const teams = new Map(s.teams);
      teams.delete(Number(rest[1]));
      return { ...s, teams };
    }
    if (kind === 'competitor') {
      const kilpno = Number(rest[1]);
      if (!s.competitors.has(kilpno)) return s;
      const competitors = new Map(s.competitors);
      competitors.delete(kilpno);
      return { ...s, competitors };
    }
    return s;
  }
  let data: unknown;
  try {
    data = JSON.parse(new TextDecoder().decode(payload));
  } catch {
    return s;
  }
  if (kind === 'meta' && rest[0] === 'event') return { ...s, event: data as EventInfo };
  if (kind === 'meta' && rest[0] === 'summary') return { ...s, summary: data as Summary };
  if (kind === 'meta' && rest[0] === 'online') return { ...s, online: data as OnlineStatus };
  if (kind === 'meta' && rest[0] === 'class') {
    if (Array.isArray((data as RelayClassInfo).legs)) {
      const info = data as RelayClassInfo;
      return { ...s, relayClasses: [...s.relayClasses.filter((c) => c.classId !== info.classId), info].sort(byClassId) };
    }
    const info = data as ClassInfo;
    return { ...s, classes: [...s.classes.filter((c) => c.classId !== info.classId), info].sort(byClassId) };
  }
  if (kind === 'team') {
    const t = data as RelayTeam;
    const previous = s.teams.get(t.bib);
    if (previous && previous.seq > t.seq) return s;
    const teams = new Map(s.teams);
    teams.set(t.bib, t);
    return { ...s, teams };
  }
  if (kind === 'competitor') {
    const c = data as Competitor;
    // QoS 1 is at-least-once and can reorder; seq decides what is current.
    const previous = s.competitors.get(c.kilpno);
    if (previous && previous.seq > c.seq) return s;
    const competitors = new Map(s.competitors);
    competitors.set(c.kilpno, c);
    return { ...s, competitors };
  }
  if (kind === 'passing' && rest.length === 3) {
    // Relay: passing/{class}/{leg}/{control}
    return { ...s, relayFeed: [data as RelayPassing, ...s.relayFeed].slice(0, FEED_LIMIT) };
  }
  if (kind === 'passing') {
    return { ...s, feed: [data as Passing, ...s.feed].slice(0, FEED_LIMIT) };
  }
  return s;
}

/**
 * The event to show: ?event= if given, else the one being published now
 * (online, most recently up), else the one heard of last. A broker keeps the
 * retained state of earlier events too, e.g. when the timing system switches
 * from one competition to another; their feed is offline (its last will).
 */
function pickEvent(events: Map<string, EventState>, wanted: string | null): string | null {
  if (wanted && events.has(wanted)) return wanted;
  let best: EventState | null = null;
  for (const e of events.values()) {
    if (!e.online?.online) continue;
    if (!best || (e.online.since ?? 0) > (best.online?.since ?? 0)) best = e;
  }
  if (best) return best.eventId;
  const ids = [...events.keys()];
  return ids.length > 0 ? ids[ids.length - 1] : null;
}

/**
 * Subscribes to the events under a prefix and keeps a live model of each; one
 * of them is shown (pickEvent).
 *
 * <p>The whole reason this is short: competitor state is retained, so
 * subscribing delivers the current standings and then only the changes. There
 * is no snapshot fetch, no replay, no reconciliation — just apply what arrives.
 */
export function useLiveEvent() {
  const [broker, setBroker] = useState(defaultBroker);
  const [prefix, setPrefix] = useState(defaultPrefix);
  const [wanted] = useState(() => new URLSearchParams(window.location.search).get('event'));
  const [connection, setConnection] = useState<LiveEvent['connection']>('connecting');
  const [error, setError] = useState<string | null>(null);
  const [events, setEvents] = useState<Map<string, EventState>>(new Map());
  const clientRef = useRef<MqttClient | null>(null);

  useEffect(() => {
    window.localStorage.setItem('announcer.broker', broker);
    window.localStorage.setItem('announcer.prefix', prefix);
    setConnection('connecting');
    setError(null);
    setEvents(new Map());

    const client = mqtt.connect(broker, {
      clean: true,
      reconnectPeriod: 3000,
      connectTimeout: 8000,
    });
    clientRef.current = client;

    client.on('connect', () => {
      setConnection('connected');
      setError(null);
      client.subscribe(`${prefix}/v1/+/#`, { qos: 1 });
    });
    client.on('reconnect', () => setConnection('connecting'));
    client.on('close', () => setConnection('offline'));
    client.on('error', (err) => {
      setConnection('error');
      setError(String(err.message ?? err));
    });

    client.on('message', (topic, payload) => {
      const parts = topic.split('/');
      // {prefix...}/v1/{eventId}/{kind}/...
      const v1 = parts.indexOf('v1');
      if (v1 < 0) return;
      const eventId = parts[v1 + 1];
      const kind = parts[v1 + 2];
      const rest = parts.slice(v1 + 3);
      setEvents((all) => {
        const before = all.get(eventId) ?? emptyEvent(eventId);
        const after = apply(before, kind, rest, payload);
        if (after === before && all.has(eventId)) return all;
        return new Map(all).set(eventId, after);
      });
    });

    return () => {
      clientRef.current = null;
      client.end(true);
    };
  }, [broker, prefix]);

  const activeId = pickEvent(events, wanted);
  const active = (activeId && events.get(activeId)) || emptyEvent('');

  const classIds = useMemo(() => active.classes.map((c) => c.classId), [active.classes]);

  return {
    ...active, connection, error, classIds, broker, setBroker, prefix, setPrefix,
    eventIds: [...events.keys()],
  };
}
