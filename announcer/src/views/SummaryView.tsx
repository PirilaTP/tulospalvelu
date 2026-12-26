import type { Summary, SummaryCounts } from '../api/types';

interface Props {
  summary: Summary | null;
  relay: boolean;
}

/** How far the competition is: by class and for the whole event (meta/summary). */
export function SummaryView({ summary, relay }: Props) {
  const row = (c: SummaryCounts, total = false) => (
    <tr key={c.classId ?? 'total'} className={total ? 'total' : ''}>
      <td>{total ? 'Koko kisa' : c.classId}</td>
      <td className="num">{c.entries}</td>
      <td className="num">{c.notStarted}</td>
      <td className="num">{c.onCourse}</td>
      <td className="num">{c.finished}</td>
      <td className="num">{c.dns}</td>
      <td className="num">{c.dnf}</td>
      <td className="num">{c.dsq}</td>
      <td className="num open">{c.open}</td>
    </tr>
  );
  return (
    <section className="panel">
      <header className="panel-head">
        <h2>Yleistilanne</h2>
        <span className="hint">{relay ? 'joukkueita' : 'kilpailijoita'}; avoinna = lähtemättä + radalla</span>
      </header>
      {!summary ? (
        <p className="empty">Ei vielä yhteenvetoa.</p>
      ) : (
        <div className="scroll-x">
          <table className="results">
            <thead>
              <tr>
                <th>Sarja</th><th className="num">{relay ? 'Joukkueita' : 'Ilmoitt.'}</th>
                <th className="num">Lähtemättä</th><th className="num">Radalla</th>
                <th className="num">Maalissa</th><th className="num">Ei lähtenyt</th>
                <th className="num">Keskeytti</th><th className="num">Hylätty</th>
                <th className="num">Avoinna</th>
              </tr>
            </thead>
            <tbody>
              {row(summary.total, true)}
              {summary.classes.map((c) => row(c))}
            </tbody>
          </table>
        </div>
      )}
    </section>
  );
}
