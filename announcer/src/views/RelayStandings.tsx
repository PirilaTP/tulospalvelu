import { useEffect, useMemo, useState } from 'react';
import type { RelayClassInfo, RelayTeam } from '../api/types';
import { clock, duration, gap, statusLabel } from '../api/format';
import { topClass, useNow } from '../api/settings';

interface Props {
  teams: Map<number, RelayTeam>;
  classes: RelayClassInfo[];
  topN: number;
}

const OUT = ['DNF', 'DSQ', 'DNS'];

/** Where a team is now, as text: "2. os. VA 1", "2. os. vaihto". */
function whereLabel(t: RelayTeam): string {
  if (t.leg === null) return '';
  return `${t.leg}. os. ${t.control === 'finish' ? 'vaihto' : `VA ${t.control}`}`;
}

/**
 * Relay standings at one point of one leg: the teams in order of team time,
 * with the runner on that leg, the leg time and the leg position. The
 * changeover of the last leg is the finish.
 *
 * <p>Below them, in grey, the teams still to come: those whose runner is out on
 * this leg with the running team time in brackets and the position it would
 * give now, then those still on an earlier leg or not started.
 */
export function RelayStandings({ teams, classes, topN }: Props) {
  const [classId, setClassId] = useState('');
  const [leg, setLeg] = useState(1);
  const [control, setControl] = useState('finish');
  const now = useNow();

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

  const out = inClass.filter((t) => OUT.includes(t.status));

  const { onLeg, behind } = useMemo(() => {
    const rankedBibs = new Set(ranked.map((r) => r.team.bib));
    const waiting = inClass.filter((t) => !rankedBibs.has(t.bib) && !OUT.includes(t.status));
    const running: { team: RelayTeam; runner: string; teamTime: number }[] = [];
    const rest: RelayTeam[] = [];
    for (const t of waiting) {
      const classStart = t.legs[0]?.startTimeOfDay ?? null;
      const prev = leg === 1 ? null : t.legs.find((x) => x.leg === leg - 1);
      const prevDone = leg === 1 || prev?.splits.find((s) => s.control === 'finish')?.teamTimeMs != null;
      const l = t.legs.find((x) => x.leg === leg);
      // Out on this leg, and not yet past the selected point.
      if (prevDone && classStart !== null && classStart <= now && l
          && l.splits.find((s) => s.control === 'finish')?.teamTimeMs == null) {
        running.push({ team: t, runner: `${l.firstName} ${l.lastName}`.trim(), teamTime: now - classStart });
      } else {
        rest.push(t);
      }
    }
    // The team time runs the same for everyone in the class (one start), so:
    // furthest first (leg, then point), then whoever got there first.
    const progress = (t: RelayTeam) => t.leg === null ? -1
      : t.leg * 10 + (t.control === 'finish' ? 9 : Number(t.control));
    const order = (a: RelayTeam, b: RelayTeam) => progress(b) - progress(a)
      || (a.teamTimeMs ?? Infinity) - (b.teamTimeMs ?? Infinity) || a.bib - b.bib;
    running.sort((a, b) => order(a.team, b.team));
    rest.sort(order);
    return { onLeg: running, behind: rest };
  }, [inClass, ranked, leg, now]);

  const wouldBe = (teamTime: number) => 1 + ranked.filter((r) => r.split!.teamTimeMs! < teamTime).length;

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

      {inClass.length === 0 ? (
        <p className="empty">Ei joukkueita.</p>
      ) : (
        <table className="results">
          <thead>
            <tr><th>Sija</th><th>Joukkue</th><th>Juoksija</th><th>Aika</th><th>Ero</th><th>Osuus</th></tr>
          </thead>
          <tbody>
            {ranked.map(({ team, leg: l, split }) => (
              <tr key={team.bib} className={topClass(split!.teamPosition, topN)}>
                <td className="num pos">{split!.teamPosition ?? ''}</td>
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
            {onLeg.map(({ team, runner, teamTime }, i) => (
              <tr key={team.bib} className={i === 0 ? 'pending first' : 'pending'}>
                <td className="num">({wouldBe(teamTime)}.)</td>
                <td>{team.name}</td>
                <td className="club">{runner}</td>
                <td className="num time">({duration(teamTime)})</td>
                <td className="num" colSpan={2}>{whereLabel(team) || 'radalla'}</td>
              </tr>
            ))}
            {behind.map((team, i) => (
              <tr key={team.bib} className={i === 0 && onLeg.length === 0 ? 'pending first' : 'pending'}>
                <td className="num" />
                <td>{team.name}</td>
                <td className="club" />
                <td className="num time">
                  {team.leg === null && team.legs[0]?.startTimeOfDay
                    ? `lähtö ${clock(team.legs[0].startTimeOfDay)}` : ''}
                </td>
                <td className="num" colSpan={2}>{whereLabel(team) || (team.legs[0]?.startTimeOfDay
                    && team.legs[0].startTimeOfDay <= now ? '1. osuudella' : 'ei lähtenyt vielä')}</td>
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
