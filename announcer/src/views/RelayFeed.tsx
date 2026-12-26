import { useMemo, useState } from 'react';
import type { RelayClassInfo, RelayPassing } from '../api/types';
import { clock, duration, gap } from '../api/format';
import { topClass } from '../api/settings';

interface Props {
  feed: RelayPassing[];
  classes: RelayClassInfo[];
  topN: number;
  feedLimit: number;
}

/** Relay passings as they happen: which team, which leg and point, team position and gap. */
export function RelayFeed({ feed, classes, topN, feedLimit }: Props) {
  const [classId, setClassId] = useState('');
  const [leg, setLeg] = useState(0);
  const legs = useMemo(
    () => Math.max(0, ...classes.filter((c) => !classId || c.classId === classId).map((c) => c.legs.length)),
    [classes, classId]);
  const shown = feed.filter((p) => (!classId || p.classId === classId) && (!leg || p.leg === leg))
    .slice(0, feedLimit);

  return (
    <section className="panel">
      <header className="panel-head">
        <h2>Ohitukset</h2>
        <div className="filters">
          <select value={classId} onChange={(e) => setClassId(e.target.value)}>
            <option value="">Kaikki sarjat</option>
            {classes.map((c) => <option key={c.classId} value={c.classId}>{c.classId}</option>)}
          </select>
          <select value={leg} onChange={(e) => setLeg(Number(e.target.value))}>
            <option value={0}>Kaikki osuudet</option>
            {Array.from({ length: legs }, (_, i) => i + 1).map((l) => (
              <option key={l} value={l}>{l}. osuus</option>
            ))}
          </select>
        </div>
      </header>
      {shown.length === 0 ? (
        <p className="empty">Ei vielä ohituksia{classId || leg ? ' tällä rajauksella' : ''}.</p>
      ) : (
        <ol className="feed">
          {shown.map((p) => (
            <li key={`${p.seq}-${p.bib}-${p.leg}-${p.control}`} className={`feed-row ${topClass(p.teamPosition, topN)}`}>
              <span className="feed-clock">{clock(p.timeOfDay)}</span>
              <span className="feed-pos">{p.teamPosition ? `${p.teamPosition}.` : ''}</span>
              <span className="feed-name">
                {p.teamName}
                <small>
                  {p.leg}. os. {`${p.firstName} ${p.lastName}`.trim()}
                  {p.legTimeMs !== null && (
                    <span className="leg-time">
                      {' · osuus '}{duration(p.legTimeMs)}{p.legPosition ? ` (${p.legPosition}.)` : ''}
                    </span>
                  )}
                </small>
              </span>
              <span className="feed-meta">
                <em>{p.classId}</em>
                {p.control !== 'finish' ? `VA ${p.control}`
                  : classes.find((c) => c.classId === p.classId)?.legs.length === p.leg ? 'Maali' : 'Vaihto'}
              </span>
              <span className="feed-time">
                {duration(p.teamTimeMs)}
                <small className={p.behindMs ? 'behind' : 'leader'}>
                  {p.behindMs ? gap(p.behindMs) : 'kärki'}
                </small>
              </span>
            </li>
          ))}
        </ol>
      )}
    </section>
  );
}
