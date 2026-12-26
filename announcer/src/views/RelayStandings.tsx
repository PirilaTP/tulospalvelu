import { useEffect, useMemo, useState } from 'react';
import type { RelayClassInfo, RelaySplit, RelayTeam, RelayTeamLeg } from '../api/types';
import { clock, duration, gap, statusLabel } from '../api/format';
import { topClass, useNow } from '../api/settings';

interface Props {
  teams: Map<number, RelayTeam>;
  classes: RelayClassInfo[];
  topN: number;
}

const OUT = ['DNF', 'DSQ', 'DNS'];

/** Team: order by team time. Leg: order by the runners' leg times on this leg. */
type Mode = 'team' | 'leg';

/** Where a team is now, as text: "2. os. VA 1", "2. os. vaihto". */
function whereLabel(t: RelayTeam): string {
  if (t.leg === null) return '';
  return `${t.leg}. os. ${t.control === 'finish' ? 'vaihto' : `VA ${t.control}`}`;
}

function runnerName(l: RelayTeamLeg | undefined): string {
  return l ? `${l.firstName} ${l.lastName}`.trim() : '';
}

interface Row { team: RelayTeam; leg: RelayTeamLeg | undefined; split: RelaySplit }

/**
 * Relay standings at one point of one leg. By team time: the teams in order,
 * with the runner on that leg, the leg time and the leg position. By leg time:
 * the runners of the leg in order of their own time from the changeover, with
 * the gap to the best and the team's time and position. The changeover of the
 * last leg is the finish.
 *
 * <p>Below them, in grey, the teams still to come: those whose runner is out on
 * this leg with the running time in brackets and the position it would give
 * now, then those still on an earlier leg or not started.
 *
 * <p>On a narrow screen the runner goes under the team name and the gap under
 * the time (CSS: .wide columns hide, .sub lines show).
 */
export function RelayStandings({ teams, classes, topN }: Props) {
  const [classId, setClassId] = useState('');
  const [leg, setLeg] = useState(1);
  const [control, setControl] = useState('finish');
  const [mode, setMode] = useState<Mode>('team');
  const now = useNow();

  useEffect(() => {
    if (!classId && classes.length > 0) setClassId(classes[0].classId);
  }, [classes, classId]);

  const cls = classes.find((c) => c.classId === classId);
  const legInfo = cls?.legs.find((l) => l.leg === leg);
  const lastLeg = cls ? cls.legs.length : 0;
  const byLeg = mode === 'leg';

  const inClass = useMemo(
    () => [...teams.values()].filter((t) => t.classId === classId),
    [teams, classId]);

  const ranked: Row[] = useMemo(() => {
    const rows = inClass
      .map((t) => {
        const l = t.legs.find((x) => x.leg === leg);
        return { team: t, leg: l, split: l?.splits.find((s) => s.control === control) };
      })
      .filter((r): r is Row => !!r.split && r.split.teamTimeMs !== null);
    return byLeg
      ? rows.sort((a, b) => (a.split.legTimeMs ?? 0) - (b.split.legTimeMs ?? 0))
      : rows.sort((a, b) => a.split.teamTimeMs! - b.split.teamTimeMs!);
  }, [inClass, leg, control, byLeg]);

  const bestLeg = ranked.length > 0 && byLeg ? ranked[0].split.legTimeMs : null;
  const out = inClass.filter((t) => OUT.includes(t.status));

  const { onLeg, behind } = useMemo(() => {
    const rankedBibs = new Set(ranked.map((r) => r.team.bib));
    const waiting = inClass.filter((t) => !rankedBibs.has(t.bib) && !OUT.includes(t.status));
    const running: { team: RelayTeam; runner: string; teamTime: number; legTime: number | null }[] = [];
    const rest: RelayTeam[] = [];
    for (const t of waiting) {
      const classStart = t.legs[0]?.startTimeOfDay ?? null;
      const prev = leg === 1 ? null : t.legs.find((x) => x.leg === leg - 1);
      const prevDone = leg === 1 || prev?.splits.find((s) => s.control === 'finish')?.teamTimeMs != null;
      const l = t.legs.find((x) => x.leg === leg);
      // Out on this leg, and not yet past the selected point.
      if (prevDone && classStart !== null && classStart <= now && l
          && l.splits.find((s) => s.control === 'finish')?.teamTimeMs == null) {
        running.push({
          team: t, runner: runnerName(l), teamTime: now - classStart,
          legTime: l.startTimeOfDay !== null ? now - l.startTimeOfDay : null,
        });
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
    running.sort((a, b) => byLeg ? (b.legTime ?? 0) - (a.legTime ?? 0) : order(a.team, b.team));
    rest.sort(order);
    return { onLeg: running, behind: rest };
  }, [inClass, ranked, leg, now, byLeg]);

  const wouldBe = (time: number | null) => time === null ? null : 1 + ranked.filter((r) =>
    (byLeg ? r.split.legTimeMs ?? 0 : r.split.teamTimeMs!) < time).length;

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
          <select className="mode" value={mode} onChange={(e) => setMode(e.target.value as Mode)}>
            <option value="team">Joukkueen aika</option>
            <option value="leg">Osuusajat</option>
          </select>
        </div>
      </header>

      {inClass.length === 0 ? (
        <p className="empty">Ei joukkueita.</p>
      ) : (
        <table className="results">
          <thead>
            <tr>
              <th>Sija</th><th>Joukkue</th><th className="wide">Juoksija</th>
              <th className="num">{byLeg ? 'Osuus' : 'Aika'}</th><th className="num wide">Ero</th>
              <th className="num">{byLeg ? 'Joukkue' : 'Osuus'}</th>
            </tr>
          </thead>
          <tbody>
            {ranked.map(({ team, leg: l, split }) => {
              const position = byLeg ? split.legPosition : split.teamPosition;
              const behindMs = byLeg
                ? (split.legTimeMs !== null && bestLeg !== null ? split.legTimeMs - bestLeg : null)
                : split.behindMs;
              const main = byLeg ? split.legTimeMs : split.teamTimeMs;
              const other = byLeg ? split.teamTimeMs : split.legTimeMs;
              const otherPos = byLeg ? split.teamPosition : split.legPosition;
              return (
                <tr key={team.bib} className={topClass(position, topN)}>
                  <td className="num pos">{position ?? ''}</td>
                  <td>{team.name}<small className="sub">{runnerName(l)}</small></td>
                  <td className="club wide">{runnerName(l)}</td>
                  <td className="num time">
                    {duration(main)}<small className="sub behind">{gap(behindMs)}</small>
                  </td>
                  <td className="num behind wide">{gap(behindMs)}</td>
                  <td className="num other">{duration(other)}{otherPos ? ` (${otherPos}.)` : ''}</td>
                </tr>
              );
            })}
            {onLeg.map(({ team, runner, teamTime, legTime }, i) => {
              const shown = byLeg ? legTime : teamTime;
              const pos = wouldBe(shown);
              return (
                <tr key={team.bib} className={i === 0 ? 'pending first' : 'pending'}>
                  <td className="num">{pos ? `(${pos}.)` : ''}</td>
                  <td>{team.name}<small className="sub">{runner}</small></td>
                  <td className="club wide">{runner}</td>
                  <td className="num time">{shown !== null ? `(${duration(shown)})` : ''}</td>
                  <td className="num wide" />
                  <td className="num other">{whereLabel(team) || 'radalla'}</td>
                </tr>
              );
            })}
            {behind.map((team, i) => {
              const start = team.legs[0]?.startTimeOfDay ?? null;
              return (
                <tr key={team.bib} className={i === 0 && onLeg.length === 0 ? 'pending first' : 'pending'}>
                  <td className="num" />
                  <td>{team.name}</td>
                  <td className="club wide" />
                  <td className="num time">{team.leg === null && start ? `lähtö ${clock(start)}` : ''}</td>
                  <td className="num wide" />
                  <td className="num other">
                    {whereLabel(team) || (start && start <= now ? '1. osuudella' : 'ei lähtenyt')}
                  </td>
                </tr>
              );
            })}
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
                <td className="status">{statusLabel(t.status)}</td>
              </tr>
            ))}
          </tbody>
        </table>
      )}
    </section>
  );
}
