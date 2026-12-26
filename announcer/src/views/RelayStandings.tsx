import { useEffect, useMemo, useState } from 'react';
import type { RelayClassInfo, RelayTeam } from '../api/types';
import { duration, gap, statusLabel } from '../api/format';

interface Props {
  teams: Map<number, RelayTeam>;
  classes: RelayClassInfo[];
}

/**
 * Relay standings at one point of one leg: the teams in order of team time,
 * with the runner on that leg, the leg time and the leg position. The
 * changeover of the last leg is the finish.
 */
export function RelayStandings({ teams, classes }: Props) {
  const [classId, setClassId] = useState('');
  const [leg, setLeg] = useState(1);
  const [control, setControl] = useState('finish');

  useEffect(() => {
    if (!classId && classes.length > 0) setClassId(classes[0].classId);
  }, [classes, classId]);

  const cls = classes.find((c) => c.classId === classId);
  const legInfo = cls?.legs.find((l) => l.leg === leg);
  const lastLeg = cls ? cls.legs.length : 0;

  const inClass = useMemo(
    () => [...teams.values()].filter((t) => t.classId === classId),
    [teams, classId]);

  const ranked = useMemo(() => inClass
    .map((t) => {
      const l = t.legs.find((x) => x.leg === leg);
      return { team: t, leg: l, split: l?.splits.find((s) => s.control === control) };
    })
    .filter((r) => r.split && r.split.teamTimeMs !== null)
    .sort((a, b) => a.split!.teamTimeMs! - b.split!.teamTimeMs!), [inClass, leg, control]);

  const out = inClass.filter((t) => t.status === 'DNF' || t.status === 'DSQ' || t.status === 'DNS');

  return (
    <section className="panel">
      <header className="panel-head">
        <h2>Tilanne</h2>
        <div className="filters">
          <select value={classId} onChange={(e) => { setClassId(e.target.value); setLeg(1); setControl('finish'); }}>
            {classes.map((c) => <option key={c.classId} value={c.classId}>{c.classId}</option>)}
          </select>
          <select value={leg} onChange={(e) => setLeg(Number(e.target.value))}>
            {cls?.legs.map((l) => (
              <option key={l.leg} value={l.leg}>{l.leg}. osuus{l.distanceKm ? ` (${l.distanceKm} km)` : ''}</option>
            ))}
          </select>
          <select value={control} onChange={(e) => setControl(e.target.value)}>
            {legInfo?.controls.filter((c) => c.isPublic).map((c) => (
              <option key={c.order} value={String(c.order)}>
                Väliaika {c.order}{c.distanceKm ? ` (${c.distanceKm} km)` : ''}
              </option>
            ))}
            <option value="finish">{leg === lastLeg ? 'Maali' : 'Vaihto'}</option>
          </select>
        </div>
      </header>

      {ranked.length === 0 ? (
        <p className="empty">Ei vielä aikoja tälle pisteelle.</p>
      ) : (
        <table className="results">
          <thead>
            <tr><th>Sija</th><th>Joukkue</th><th>Juoksija</th><th>Aika</th><th>Ero</th><th>Osuus</th></tr>
          </thead>
          <tbody>
            {ranked.map(({ team, leg: l, split }) => (
              <tr key={team.bib}>
                <td className="num">{split!.teamPosition ?? ''}</td>
                <td>{team.name}</td>
                <td className="club">{l ? `${l.firstName} ${l.lastName}`.trim() : ''}</td>
                <td className="num time">{duration(split!.teamTimeMs)}</td>
                <td className="num behind">{gap(split!.behindMs)}</td>
                <td className="num">
                  {duration(split!.legTimeMs)}
                  {split!.legPosition ? ` (${split!.legPosition}.)` : ''}
                </td>
              </tr>
            ))}
          </tbody>
        </table>
      )}

      {out.length > 0 && (
        <table className="results secondary">
          <tbody>
            {out.map((t) => (
              <tr key={t.bib}>
                <td className="num" />
                <td>{t.name}</td>
                <td colSpan={4} className="status">{statusLabel(t.status)}</td>
              </tr>
            ))}
          </tbody>
        </table>
      )}
    </section>
  );
}
