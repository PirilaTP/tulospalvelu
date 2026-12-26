import { useState } from 'react';
import { useLiveEvent } from './api/useLiveEvent';
import { PassingFeed } from './views/PassingFeed';
import { ResultList } from './views/ResultList';
import { HeadToHead } from './views/HeadToHead';
import { RelayFeed } from './views/RelayFeed';
import { RelayStandings } from './views/RelayStandings';
import { SummaryView } from './views/SummaryView';
import { useSettings } from './api/settings';

type Tab = 'feed' | 'results' | 'duel' | 'summary';

const TABS: { id: Tab; label: string }[] = [
  { id: 'feed', label: 'Ohitukset' },
  { id: 'results', label: 'Tilanne' },
  { id: 'duel', label: 'Kärkitaistelu' },
  { id: 'summary', label: 'Yleistilanne' },
];

export function App() {
  const live = useLiveEvent();
  const relay = live.event?.type === 'relay';
  const [tab, setTab] = useState<Tab>('feed');
  // The head-to-head comparison is for individual competitions.
  const tabs = relay ? TABS.filter((t) => t.id !== 'duel') : TABS;
  const [settingsOpen, setSettingsOpen] = useState(false);
  const [brokerDraft, setBrokerDraft] = useState(live.broker);
  const [prefixDraft, setPrefixDraft] = useState(live.prefix);
  const [settings, setSettings] = useSettings();
  const [topDraft, setTopDraft] = useState(String(settings.topN));
  const [limitDraft, setLimitDraft] = useState(String(settings.feedLimit));

  // Two independent links: to the broker, and from webadmin to the timing
  // system. Showing them separately is the difference between "the race is
  // quiet" and "we stopped hearing about it".
  const brokerUp = live.connection === 'connected';
  const timingUp = live.online?.online && live.online.connectedToTimingSystem;

  return (
    <div className="app">
      <header className="topbar">
        <div className="title">
          <h1>{live.event?.name ?? 'Kuuluttajanäkymä'}</h1>
          {live.event && (
            <small>
              {live.event.eventId} · {relay ? 'viesti' : `osuus ${live.event.stage}`} · {live.event.eventDate}
            </small>
          )}
        </div>

        <nav className="tabs">
          {tabs.map((t) => (
            <button
              key={t.id}
              type="button"
              className={tab === t.id ? 'tab on' : 'tab'}
              onClick={() => setTab(t.id)}
            >
              {t.label}
            </button>
          ))}
        </nav>

        <div className="connection">
          <span className={brokerUp ? 'dot up' : 'dot down'} title={live.broker}>
            {brokerUp ? 'Broker' : live.connection === 'connecting' ? 'Yhdistetään…' : 'Ei yhteyttä'}
          </span>
          <span className={timingUp ? 'dot up' : 'dot down'}>
            {timingUp ? 'Ajanotto' : 'Ajanotto poikki'}
          </span>
          <button type="button" className="gear" onClick={() => setSettingsOpen((o) => !o)}>
            ⚙
          </button>
        </div>
      </header>

      {settingsOpen && (
        <form
          className="settings"
          onSubmit={(e) => {
            e.preventDefault();
            live.setBroker(brokerDraft.trim());
            live.setPrefix(prefixDraft.trim());
            setSettings({
              topN: Math.max(0, Number(topDraft) || 0),
              feedLimit: Math.max(5, Number(limitDraft) || 40),
            });
            setSettingsOpen(false);
          }}
        >
          <label>
            Broker (WebSocket)
            <input value={brokerDraft} onChange={(e) => setBrokerDraft(e.target.value)}
                   placeholder="ws://kisakone:8083" />
          </label>
          <label>
            Topic-etuliite
            <input value={prefixDraft} onChange={(e) => setPrefixDraft(e.target.value)}
                   placeholder="tp" />
          </label>
          <label>
            Korostettavat kärkisijat
            <input type="number" min={0} max={20} value={topDraft}
                   onChange={(e) => setTopDraft(e.target.value)} />
          </label>
          <label>
            Ohituksia näytöllä enintään
            <input type="number" min={5} max={200} value={limitDraft}
                   onChange={(e) => setLimitDraft(e.target.value)} />
          </label>
          <button type="submit">Tallenna</button>
        </form>
      )}

      {live.error && <p className="error">Yhteysvirhe: {live.error}</p>}

      <main>
        {tab === 'summary' && <SummaryView summary={live.summary} relay={relay} />}
        {relay && tab === 'feed' && (
          <RelayFeed feed={live.relayFeed} classes={live.relayClasses}
                     topN={settings.topN} feedLimit={settings.feedLimit} />
        )}
        {relay && tab === 'results' && (
          <RelayStandings teams={live.teams} classes={live.relayClasses} topN={settings.topN} />
        )}
        {!relay && tab === 'feed' && (
          <PassingFeed feed={live.feed} classes={live.classes}
                       topN={settings.topN} feedLimit={settings.feedLimit} />
        )}
        {!relay && tab === 'results' && (
          <ResultList competitors={live.competitors} classes={live.classes} topN={settings.topN} />
        )}
        {!relay && tab === 'duel' && (
          <HeadToHead competitors={live.competitors} classes={live.classes} />
        )}
      </main>

      <footer className="footer">
        {relay
          ? `${live.teams.size} joukkuetta · ${live.relayClasses.length} sarjaa ·`
          : `${live.competitors.size} kilpailijaa · ${live.classes.length} sarjaa ·`}
        {live.summary && ` maalissa ${live.summary.total.finished}, avoinna ${live.summary.total.open} ·`}
        {' '}esimerkkisovellus Tulospalvelun MQTT-rajapinnalle
      </footer>
    </div>
  );
}
