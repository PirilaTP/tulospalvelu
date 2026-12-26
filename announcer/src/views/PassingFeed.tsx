import { useMemo, useState } from 'react';
import type { ClassInfo, Passing } from '../api/types';
import { clock, duration, fullName, gap } from '../api/format';
import { topClass } from '../api/settings';

interface Props {
  feed: Passing[];
  classes: ClassInfo[];
  topN: number;
  feedLimit: number;
}

/**
 * "Who just went past." The announcer's primary view: a running list of
 * passings, optionally narrowed to one class or one control.
 */
export function PassingFeed({ feed, classes, topN, feedLimit }: Props) {
  const [classId, setClassId] = useState('');
  const [control, setControl] = useState('');

  // Offer whatever this event actually has: declared controls plus anything a
  // passing has already come through, since KilpSrj.xml often declares none.
  const controls = useMemo(() => {
    const orders = new Set<string>(['finish']);
    for (const c of classes) {
      if (classId && c.classId !== classId) continue;
      for (const ctrl of c.controls) orders.add(String(ctrl.order));
    }
    for (const p of feed) {
      if (!classId || p.classId === classId) orders.add(p.control);
    }
    return [...orders].sort((a, b) =>
      a === 'finish' ? 1 : b === 'finish' ? -1 : Number(a) - Number(b));
  }, [classes, classId, feed]);

  const shown = feed.filter(
    (p) => (!classId || p.classId === classId) && (!control || p.control === control))
    .slice(0, feedLimit);

  return (
    <section className="panel">
      <header className="panel-head">
        <h2>Ohitukset</h2>
        <div className="filters">
          <select value={classId} onChange={(e) => setClassId(e.target.value)}>
            <option value="">Kaikki sarjat</option>
            {classes.map((c) => (
              <option key={c.classId} value={c.classId}>{c.classId}</option>
            ))}
          </select>
          <select value={control} onChange={(e) => setControl(e.target.value)}>
            <option value="">Kaikki pisteet</option>
            {controls.map((c) => (
              <option key={c} value={c}>{c === 'finish' ? 'Maali' : `Väliaika ${c}`}</option>
            ))}
          </select>
        </div>
      </header>

      {shown.length === 0 ? (
        <p className="empty">Ei vielä ohituksia{classId || control ? ' tällä rajauksella' : ''}.</p>
      ) : (
        <ol className="feed">
          {shown.map((p) => (
            <li key={`${p.seq}-${p.kilpno}-${p.control}`} className={`feed-row ${topClass(p.position, topN)}`}>
              <span className="feed-clock">{clock(p.timeOfDay)}</span>
              <span className="feed-pos">{p.position ? `${p.position}.` : ''}</span>
              <span className="feed-name">
                {fullName(p)}
                <small>{p.club}</small>
              </span>
              <span className="feed-meta">
                <em>{p.classId}</em>
                {p.control === 'finish' ? 'Maali' : `VA ${p.control}`}
              </span>
              <span className="feed-time">
                {duration(p.timeMs)}
                <small className={p.behindLeaderMs ? 'behind' : 'leader'}>
                  {p.behindLeaderMs ? gap(p.behindLeaderMs) : 'kärki'}
                </small>
              </span>
            </li>
          ))}
        </ol>
      )}
    </section>
  );
}
