import type { Summary, SummaryCounts } from '../api/types';

interface Props {
  summary: Summary | null;
  relay: boolean;
}

/** A header: the long label, or the short one on a narrow screen. */
function Label({ long, short }: { long: string; short: string }) {
  return <><span className="long">{long}</span><span className="short">{short}</span></>;
}

/** How far the competition is: by class and for the whole event (meta/summary). */
export function SummaryView({ summary, relay }: Props) {
  const row = (c: SummaryCounts, total = false) => (
    <tr key={c.classId ?? 'total'} className={total ? 'total' : ''}>
      <td>{total ? <Label long="Koko kisa" short="Kaikki" /> : c.classId}</td>
      <td className="num wide">{c.entries}</td>
      <td className="num">{c.notStarted}</td>
      <td className="num">{c.onCourse}</td>
      <td className="num">{c.finished}</td>
      <td className="num wide">{c.dns}</td>
      <td className="num wide">{c.dnf}</td>
      <td className="num wide">{c.dsq}</td>
      <td className="num narrow">{c.dns + c.dnf + c.dsq}</td>
      <td className="num open">{c.open}</td>
    </tr>
  );
  return (
    <section className="panel">
      <header className="panel-head">
        <h2>Yleistilanne</h2>
        <span className="hint">
          {relay ? 'joukkueita' : 'kilpailijoita'}; avoinna = lähtemättä + radalla
          <span className="narrow-inline">
            ; odot. = ei vielä lähtenyt, pois = ei lähtenyt, keskeytti tai hylätty
          </span>
        </span>
      </header>
      {!summary ? (
        <p className="empty">Ei vielä yhteenvetoa.</p>
      ) : (
        <div className="scroll-x">
          <table className="results">
            <thead>
              <tr>
                <th>Sarja</th>
                <th className="num wide">{relay ? 'Joukkueita' : 'Ilmoitt.'}</th>
                <th className="num"><Label long="Lähtemättä" short="Odot." /></th>
                <th className="num"><Label long="Radalla" short="Rad." /></th>
                <th className="num"><Label long="Maalissa" short="Maal." /></th><th className="num wide">Ei lähtenyt</th>
                <th className="num wide">Keskeytti</th><th className="num wide">Hylätty</th>
                <th className="num narrow" title="Ei lähtenyt, keskeytti tai hylätty">Pois</th>
                <th className="num"><Label long="Avoinna" short="Avoin" /></th>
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
