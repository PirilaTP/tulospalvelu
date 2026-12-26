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

export interface LiveEvent {
  connection: 'connecting' | 'connected' | 'error' | 'offline';
  error: string | null;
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

const FEED_LIMIT = 200;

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

/**
 * Subscribes to one event and keeps a live model of it.
 *
 * <p>The whole reason this is short: competitor state is retained, so
 * subscribing delivers the current standings and then only the changes. There
 * is no snapshot fetch, no replay, no reconciliation — just apply what arrives.
 */
export function useLiveEvent() {
  const [broker, setBroker] = useState(defaultBroker);
  const [prefix, setPrefix] = useState(defaultPrefix);
  const [state, setState] = useState<LiveEvent>({
    connection: 'connecting',
    error: null,
    event: null,
    online: null,
    classes: [],
    competitors: new Map(),
    feed: [],
    relayClasses: [],
    teams: new Map(),
    relayFeed: [],
    summary: null,
  });
  const clientRef = useRef<MqttClient | null>(null);

  useEffect(() => {
    window.localStorage.setItem('announcer.broker', broker);
    window.localStorage.setItem('announcer.prefix', prefix);

    setState((s) => ({
      ...s,
      connection: 'connecting',
      error: null,
      event: null,
      online: null,
      classes: [],
      competitors: new Map(),
      feed: [],
      relayClasses: [],
      teams: new Map(),
      relayFeed: [],
      summary: null,
    }));

    const client = mqtt.connect(broker, {
      clean: true,
      reconnectPeriod: 3000,
      connectTimeout: 8000,
    });
    clientRef.current = client;

    client.on('connect', () => {
      setState((s) => ({ ...s, connection: 'connected', error: null }));
      client.subscribe(`${prefix}/v1/+/#`, { qos: 1 });
    });
    client.on('reconnect', () => setState((s) => ({ ...s, connection: 'connecting' })));
    client.on('close', () => setState((s) => ({ ...s, connection: 'offline' })));
    client.on('error', (err) =>
      setState((s) => ({ ...s, connection: 'error', error: String(err.message ?? err) })));

    client.on('message', (topic, payload) => {
      const parts = topic.split('/');
      // {prefix...}/v1/{eventId}/{kind}/...
      const v1 = parts.indexOf('v1');
      if (v1 < 0) return;
      const kind = parts[v1 + 2];
      const rest = parts.slice(v1 + 3);

      // An empty retained payload is a tombstone: the competitor left this topic.
      if (payload.length === 0 && kind === 'team') {
        const bib = Number(rest[1]);
        setState((s) => {
          const teams = new Map(s.teams);
          teams.delete(bib);
          return { ...s, teams };
        });
        return;
      }
      if (payload.length === 0) {
        if (kind === 'competitor') {
          const kilpno = Number(rest[1]);
          setState((s) => {
            if (!s.competitors.has(kilpno)) return s;
            const competitors = new Map(s.competitors);
            competitors.delete(kilpno);
            return { ...s, competitors };
          });
        }
        return;
      }

      let data: unknown;
      try {
        data = JSON.parse(new TextDecoder().decode(payload));
      } catch {
        return;
      }

      if (kind === 'meta' && rest[0] === 'event') {
        setState((s) => ({ ...s, event: data as EventInfo }));
      } else if (kind === 'meta' && rest[0] === 'summary') {
        setState((s) => ({ ...s, summary: data as Summary }));
      } else if (kind === 'meta' && rest[0] === 'online') {
        setState((s) => ({ ...s, online: data as OnlineStatus }));
      } else if (kind === 'meta' && rest[0] === 'class' && Array.isArray((data as RelayClassInfo).legs)) {
        const info = data as RelayClassInfo;
        setState((s) => ({
          ...s,
          relayClasses: [...s.relayClasses.filter((c) => c.classId !== info.classId), info]
            .sort((a, b) => a.classId.localeCompare(b.classId)),
        }));
      } else if (kind === 'team') {
        const t = data as RelayTeam;
        setState((s) => {
          const previous = s.teams.get(t.bib);
          if (previous && previous.seq > t.seq) return s;
          const teams = new Map(s.teams);
          teams.set(t.bib, t);
          return { ...s, teams };
        });
      } else if (kind === 'passing' && rest.length === 3) {
        // Relay: passing/{class}/{leg}/{control}
        const p = data as RelayPassing;
        setState((s) => ({ ...s, relayFeed: [p, ...s.relayFeed].slice(0, FEED_LIMIT) }));
      } else if (kind === 'meta' && rest[0] === 'class') {
        const info = data as ClassInfo;
        setState((s) => ({
          ...s,
          classes: [...s.classes.filter((c) => c.classId !== info.classId), info]
            .sort((a, b) => a.classId.localeCompare(b.classId)),
        }));
      } else if (kind === 'competitor') {
        const c = data as Competitor;
        setState((s) => {
          // QoS 1 is at-least-once and can reorder; seq decides what is current.
          const previous = s.competitors.get(c.kilpno);
          if (previous && previous.seq > c.seq) return s;
          const competitors = new Map(s.competitors);
          competitors.set(c.kilpno, c);
          return { ...s, competitors };
        });
      } else if (kind === 'passing') {
        const p = data as Passing;
        setState((s) => ({ ...s, feed: [p, ...s.feed].slice(0, FEED_LIMIT) }));
      }
    });

    return () => {
      clientRef.current = null;
      client.end(true);
    };
  }, [broker, prefix]);

  const classIds = useMemo(
    () => state.classes.map((c) => c.classId),
    [state.classes],
  );

  return { ...state, classIds, broker, setBroker, prefix, setPrefix };
}
