import { useEffect, useMemo, useState } from 'react';
import { availableOrders, type ClassInfo, type Competitor } from '../api/types';
import { duration, fullName, gap, statusLabel } from '../api/format';

interface Props {
  competitors: Map<number, Competitor>;
  classes: ClassInfo[];
}

/**
 * Standings for one class at one timing point. Not just the finish: picking an
 * intermediate point gives the order out on the course, which is what an
 * announcer talks about while the race is still running.
 */
export function ResultList({ competitors, classes }: Props) {
  const [classId, setClassId] = useState('');
  const [order, setOrder] = useState(0);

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

  const { ranked, other } = useMemo(() => {
    const inClass = inClassAll;
    const withTime = inClass
      .map((c) => ({ competitor: c, split: c.splits.find((s) => s.order === order) }))
      .filter((row) => row.split !== undefined)
      .sort((a, b) => a.split!.timeMs - b.split!.timeMs);
    // Retirements and disqualifications hold no placement but still belong on
    // the list — an announcer needs to know why someone is missing.
    const decided = inClass.filter(
      (c) => c.status === 'DNF' || c.status === 'DSQ' || c.status === 'DNS');
    return { ranked: withTime, other: decided };
  }, [inClassAll, order]);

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
        </div>
      </header>

      {ranked.length === 0 ? (
        <p className="empty">Ei vielä aikoja tälle pisteelle.</p>
      ) : (
        <table className="results">
          <thead>
            <tr><th>Sija</th><th>Nimi</th><th>Seura</th><th>Aika</th><th>Ero</th></tr>
          </thead>
          <tbody>
            {ranked.map(({ competitor, split }) => (
              <tr key={competitor.kilpno}>
                <td className="num">{split!.position ?? ''}</td>
                <td>{fullName(competitor)}</td>
                <td className="club">{competitor.club}</td>
                <td className="num time">{duration(split!.timeMs)}</td>
                <td className="num behind">{gap(split!.behindLeaderMs)}</td>
              </tr>
            ))}
          </tbody>
        </table>
      )}

      {other.length > 0 && (
        <table className="results secondary">
          <tbody>
            {other.map((c) => (
              <tr key={c.kilpno}>
                <td className="num" />
                <td>{fullName(c)}</td>
                <td className="club">{c.club}</td>
                <td colSpan={2} className="status">{statusLabel(c.status)}</td>
              </tr>
            ))}
          </tbody>
        </table>
      )}
    </section>
  );
}
