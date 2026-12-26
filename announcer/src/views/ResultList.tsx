import { useEffect, useMemo, useState } from 'react';
import { availableOrders, type ClassInfo, type Competitor } from '../api/types';
import { clock, duration, fullName, gap, statusLabel } from '../api/format';
import { topClass, useNow } from '../api/settings';

interface Props {
  competitors: Map<number, Competitor>;
  classes: ClassInfo[];
  topN: number;
}

/**
 * Standings for one class at one timing point. Not just the finish: picking an
 * intermediate point gives the order out on the course, which is what an
 * announcer talks about while the race is still running.
 *
 * <p>Below the ranked rows, in grey, those still to come: a runner on the
 * course with the running time in brackets and the position it would give if
 * they reached the point now, then those not started yet with their start time.
 *
 * <p>"Osuusajat" orders by the time from the previous point instead (from the
 * start for the first one), with the position and gap on that stretch.
 *
 * <p>On a narrow screen the club goes under the name and the gap under the time.
 */
export function ResultList({ competitors, classes, topN }: Props) {
  const [classId, setClassId] = useState('');
  const [order, setOrder] = useState(0);
  const [segments, setSegments] = useState(false);
  const now = useNow();

  useEffect(() => {
    if (!classId && classes.length > 0) setClassId(classes[0].classId);
  }, [classes, classId]);

  const selectedClass = classes.find((c) => c.classId === classId);

  const inClassAll = useMemo(
    () => [...competitors.values()].filter((c) => c.classId === classId),
    [competitors, classId]);

  const orders = useMemo(
    () => availableOrders(selectedClass?.controls ?? [], inClassAll),
    [selectedClass, inClassAll]);

  const distanceOf = (order: number) =>
    selectedClass?.controls.find((c) => c.order === order)?.distanceKm ?? null;

  const { ranked, other, coming } = useMemo(() => {
    const withTime = inClassAll
      .map((c) => ({ competitor: c, split: c.splits.find((s) => s.order === order) }))
      .filter((row) => row.split !== undefined)
      .sort((a, b) => a.split!.timeMs - b.split!.timeMs);
    // Retirements and disqualifications hold no placement but still belong on
    // the list — an announcer needs to know why someone is missing.
    const decided = inClassAll.filter(
      (c) => c.status === 'DNF' || c.status === 'DSQ' || c.status === 'DNS');
    const waiting = inClassAll.filter((c) => c.status === 'REGISTERED'
      && !c.splits.some((s) => s.order === order));
    return { ranked: withTime, other: decided, coming: waiting };
  }, [inClassAll, order]);

  const { onCourse, notStarted } = useMemo(() => {
    const started = coming.filter((c) => c.startTime !== null && c.startTime <= now)
      .map((c) => ({ competitor: c, elapsed: now - c.startTime! }))
      .sort((a, b) => b.elapsed - a.elapsed);
    const later = coming.filter((c) => c.startTime === null || c.startTime > now)
      .sort((a, b) => (a.startTime ?? Infinity) - (b.startTime ?? Infinity));
    return { onCourse: started, notStarted: later };
  }, [coming, now]);

  // Osuusajat: the time from the previous point (the start for the first).
  const segmentRows = useMemo(() => {
    const i = orders.indexOf(order);
    const prev = i > 0 ? orders[i - 1] : null;
    const rows = inClassAll.flatMap((c) => {
      const split = c.splits.find((s) => s.order === order);
      if (!split) return [];
      const before = prev === null ? 0 : c.splits.find((s) => s.order === prev)?.timeMs;
      if (before === undefined) return [];
      return [{ competitor: c, split, segment: split.timeMs - before }];
    }).sort((a, b) => a.segment - b.segment);
    const best = rows.length > 0 ? rows[0].segment : 0;
    return rows.map((r) => ({
      ...r,
      segmentPosition: 1 + rows.filter((o) => o.segment < r.segment).length,
      segmentBehind: r.segment - best,
    }));
  }, [inClassAll, orders, order]);

  const prevLabel = (() => {
    const i = orders.indexOf(order);
    if (i <= 0) return 'lähdöstä';
    return orders[i - 1] === 0 ? 'maalista' : `VA ${orders[i - 1]}:stä`;
  })();

  const wouldBe = (elapsed: number) => 1 + ranked.filter((r) => r.split!.timeMs < elapsed).length;

  return (
    <section className="panel">
      <header className="panel-head">
        <h2>Tilanne</h2>
        <div className="filters">
          <select value={classId} onChange={(e) => setClassId(e.target.value)}>
            {classes.map((c) => (
              <option key={c.classId} value={c.classId}>{c.classId}</option>
            ))}
          </select>
          <select value={order} onChange={(e) => setOrder(Number(e.target.value))}>
            {orders.map((o) => (
              <option key={o} value={o}>
                {o === 0 ? 'Maali' : `Väliaika ${o}`}
                {distanceOf(o) ? ` (${distanceOf(o)} km)` : ''}
              </option>
            ))}
          </select>
          <select className="mode" value={segments ? 'leg' : 'total'}
                  onChange={(e) => setSegments(e.target.value === 'leg')}>
            <option value="total">Kokonaisaika</option>
            <option value="leg">Osuusajat</option>
          </select>
        </div>
      </header>

      {segments ? (
        segmentRows.length === 0 ? (
          <p className="empty">Ei vielä osuusaikoja tälle pisteelle.</p>
        ) : (
          <table className="results">
            <thead>
              <tr>
                <th>Sija</th><th>Nimi</th><th className="wide">Seura</th>
                <th className="num">Osuus {prevLabel}</th><th className="num wide">Ero</th>
                <th className="num">Aika</th>
              </tr>
            </thead>
            <tbody>
              {segmentRows.map(({ competitor, split, segment, segmentPosition, segmentBehind }) => (
                <tr key={competitor.kilpno} className={topClass(segmentPosition, topN)}>
                  <td className="num pos">{segmentPosition}</td>
                  <td>{fullName(competitor)}<small className="sub">{competitor.club}</small></td>
                  <td className="club wide">{competitor.club}</td>
                  <td className="num time">
                    {duration(segment)}<small className="sub behind">{gap(segmentBehind)}</small>
                  </td>
                  <td className="num behind wide">{gap(segmentBehind)}</td>
                  <td className="num other">
                    {duration(split.timeMs)}{split.position ? ` (${split.position}.)` : ''}
                  </td>
                </tr>
              ))}
            </tbody>
          </table>
        )
      ) : ranked.length === 0 && coming.length === 0 ? (
        <p className="empty">Ei vielä aikoja tälle pisteelle.</p>
      ) : (
        <table className="results">
          <thead>
            <tr>
              <th>Sija</th><th>Nimi</th><th className="wide">Seura</th>
              <th className="num">Aika</th><th className="num wide">Ero</th>
            </tr>
          </thead>
          <tbody>
            {ranked.map(({ competitor, split }) => (
              <tr key={competitor.kilpno} className={topClass(split!.position, topN)}>
                <td className="num pos">{split!.position ?? ''}</td>
                <td>{fullName(competitor)}<small className="sub">{competitor.club}</small></td>
                <td className="club wide">{competitor.club}</td>
                <td className="num time">
                  {duration(split!.timeMs)}<small className="sub behind">{gap(split!.behindLeaderMs)}</small>
                </td>
                <td className="num behind wide">{gap(split!.behindLeaderMs)}</td>
              </tr>
            ))}
            {onCourse.map(({ competitor, elapsed }, i) => (
              <tr key={competitor.kilpno} className={i === 0 ? 'pending first' : 'pending'}>
                <td className="num">({wouldBe(elapsed)}.)</td>
                <td>{fullName(competitor)}<small className="sub">{competitor.club}</small></td>
                <td className="club wide">{competitor.club}</td>
                <td className="num time">({duration(elapsed)})<small className="sub">radalla</small></td>
                <td className="num wide">radalla</td>
              </tr>
            ))}
            {notStarted.map((competitor, i) => (
              <tr key={competitor.kilpno}
                  className={i === 0 && onCourse.length === 0 ? 'pending first' : 'pending'}>
                <td className="num" />
                <td>{fullName(competitor)}<small className="sub">{competitor.club}</small></td>
                <td className="club wide">{competitor.club}</td>
                <td className="num time">{competitor.startTime ? `lähtö ${clock(competitor.startTime)}` : ''}</td>
                <td className="num wide">ei lähtenyt vielä</td>
              </tr>
            ))}
          </tbody>
        </table>
      )}

      {!segments && other.length > 0 && (
        <table className="results secondary">
          <tbody>
            {other.map((c) => (
              <tr key={c.kilpno}>
                <td className="num" />
                <td>{fullName(c)}<small className="sub">{c.club}</small></td>
                <td className="club wide">{c.club}</td>
                <td colSpan={2} className="status">{statusLabel(c.status)}</td>
              </tr>
            ))}
          </tbody>
        </table>
      )}
    </section>
  );
}
