import { useEffect, useMemo, useState } from 'react';
import { availableOrders, type ClassInfo, type Competitor } from '../api/types';
import { duration, fullName, gap, statusLabel } from '../api/format';

interface Props {
  competitors: Map<number, Competitor>;
  classes: ClassInfo[];
}

const MAX_TRACKED = 5;

/**
 * Side-by-side splits for a handful of competitors — the "who is winning this
 * duel" view. The fastest time at each point is highlighted, so the lead
 * changing hands is visible at a glance.
 */
export function HeadToHead({ competitors, classes }: Props) {
  const [classId, setClassId] = useState('');
  const [tracked, setTracked] = useState<number[]>([]);

  useEffect(() => {
    if (!classId && classes.length > 0) setClassId(classes[0].classId);
  }, [classes, classId]);

  useEffect(() => setTracked([]), [classId]);

  const inClass = useMemo(
    () => [...competitors.values()]
      .filter((c) => c.classId === classId)
      .sort((a, b) => fullName(a).localeCompare(fullName(b))),
    [competitors, classId]);

  const selected = tracked
    .map((k) => competitors.get(k))
    .filter((c): c is Competitor => c !== undefined);

  const controls = classes.find((c) => c.classId === classId)?.controls ?? [];
  const orders = useMemo(
    () => availableOrders(controls, inClass),
    [controls, inClass]);

  /** Fastest time per point among the selected competitors. */
  const best = useMemo(() => {
    const m = new Map<number, number>();
    for (const c of selected) {
      for (const split of c.splits) {
        const current = m.get(split.order);
        if (current === undefined || split.timeMs < current) m.set(split.order, split.timeMs);
      }
    }
    return m;
  }, [selected]);

  function toggle(kilpno: number) {
    setTracked((t) => t.includes(kilpno)
      ? t.filter((k) => k !== kilpno)
      : t.length < MAX_TRACKED ? [...t, kilpno] : t);
  }

  return (
    <section className="panel">
      <header className="panel-head">
        <h2>Kärkitaistelu</h2>
        <div className="filters">
          <select value={classId} onChange={(e) => setClassId(e.target.value)}>
            {classes.map((c) => (
              <option key={c.classId} value={c.classId}>{c.classId}</option>
            ))}
          </select>
          <span className="hint">Valitse enintään {MAX_TRACKED} kilpailijaa</span>
        </div>
      </header>

      <div className="picker">
        {inClass.map((c) => (
          <button
            key={c.kilpno}
            type="button"
            className={tracked.includes(c.kilpno) ? 'chip on' : 'chip'}
            onClick={() => toggle(c.kilpno)}
          >
            {fullName(c)}
          </button>
        ))}
      </div>

      {selected.length === 0 ? (
        <p className="empty">Valitse kilpailijoita yltä.</p>
      ) : (
        <div className="scroll-x">
          <table className="results matrix">
            <thead>
              <tr>
                <th>Piste</th>
                {selected.map((c) => (
                  <th key={c.kilpno}>
                    {fullName(c)}
                    <small>{c.clubShort || c.club}</small>
                  </th>
                ))}
              </tr>
            </thead>
            <tbody>
              {orders.map((order) => (
                <tr key={order}>
                  <th scope="row">{order === 0 ? 'Maali' : `VA ${order}`}</th>
                  {selected.map((c) => {
                    const split = c.splits.find((s) => s.order === order);
                    if (!split) return <td key={c.kilpno} className="num pending">–</td>;
                    const fastest = best.get(order) === split.timeMs;
                    return (
                      <td key={c.kilpno} className={fastest ? 'num best' : 'num'}>
                        <span className="time">{duration(split.timeMs)}</span>
                        <small>
                          {split.position ? `${split.position}.` : ''}
                          {' '}
                          {gap(split.timeMs - (best.get(order) ?? split.timeMs))}
                        </small>
                      </td>
                    );
                  })}
                </tr>
              ))}
              {/* Only when someone actually has something to report — a row of
                  blanks for a field that is all still running is just noise. */}
              {selected.some((c) => statusLabel(c.status)) && (
                <tr>
                  <th scope="row">Tila</th>
                  {selected.map((c) => (
                    <td key={c.kilpno} className="status">{statusLabel(c.status)}</td>
                  ))}
                </tr>
              )}
            </tbody>
          </table>
        </div>
      )}
    </section>
  );
}
