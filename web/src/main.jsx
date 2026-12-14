import {render} from 'preact';
import {useEffect, useState} from 'preact/hooks';
import './styles.css';
import {Icon, ToastHost, Button, useToast} from './ui.jsx';
import {useStatus, useAlerts, connectionState} from './lib/store.js';
import {api} from './lib/api.js';
import {pref, setPref} from './lib/idb.js';
import {fmtValue} from './lib/format.js';
import markWhite from '../public/icons/mark-white.png';
import wordWhite from '../public/icons/word-white.png';
import markNavy from '../public/icons/mark-navy.png';
import wordNavy from '../public/icons/word-navy.png';
import {Dashboard} from './pages/dashboard.jsx';
import {Live} from './pages/live.jsx';
import {Faults} from './pages/faults.jsx';
import {Guide} from './pages/guide.jsx';
import {Library} from './pages/library.jsx';
import {Logs} from './pages/logs.jsx';
import {DriveView} from './pages/drive.jsx';
import {History} from './pages/history.jsx';
import {Tests} from './pages/tests.jsx';
import {System} from './pages/system.jsx';

function parseRoute(hash) {
  const parts = hash.replace(/^#\/?/, '').split('?')[0].split('/').filter(Boolean).map(decodeURIComponent);
  const query = new URLSearchParams(hash.split('?')[1] || '');
  return {page: parts[0] || 'home', parts, query};
}

function useRoute() {
  const [hash, setHash] = useState(location.hash);
  useEffect(() => {
    const onChange = () => { setHash(location.hash); document.querySelector('.main')?.scrollTo?.(0, 0); };
    addEventListener('hashchange', onChange);
    return () => removeEventListener('hashchange', onChange);
  }, []);
  return parseRoute(hash);
}

const NAV = [
  {page: 'home', label: 'Dashboard', icon: 'home', mobile: true},
  {page: 'live', label: 'Live data', icon: 'live', mobile: true},
  {page: 'faults', label: 'Fault codes', icon: 'fault', mobile: true},
  {page: 'guide', label: 'Troubleshoot', icon: 'wrench'},
  {page: 'logs', label: 'Drive logs', icon: 'logs', mobile: true},
  {page: 'history', label: 'Trends', icon: 'history'},
  {page: 'tests', label: 'Actuator tests', icon: 'test'},
  {page: 'library', label: 'Code library', icon: 'book'},
  {page: 'system', label: 'Scanner', icon: 'settings'}
];

function Brand() {
  const dark = document.documentElement.dataset.theme !== 'light';
  return (
    <a class="brand" href="#/" aria-label="AntLink home">
      <img src={dark ? markWhite : markNavy} alt="" class="brand-mark" />
      <img src={dark ? wordWhite : wordNavy} alt="AntLink" class="brand-word" />
    </a>
  );
}

function ConnectionPill() {
  const status = useStatus();
  const c = connectionState(status);
  return (
    <a class={'conn tone-' + c.tone} href="#/system" title={c.detail}>
      <i class="dot" /><span class="conn-label">{c.label}</span>
    </a>
  );
}

function ThemeToggle({onChange}) {
  const theme = document.documentElement.dataset.theme;
  const next = theme === 'light' ? 'dark' : 'light';
  return <Button variant="ghost" icon={theme === 'light' ? 'moon' : 'sun'} aria-label={'Switch to ' + next + ' theme'} title={'Switch to ' + next + ' theme'}
    onClick={() => { setPref('theme', next); document.documentElement.dataset.theme = next; onChange(); }} />;
}

// Critical alerts (overheat, charging) take over the top of every page until acknowledged.
function CriticalAlerts() {
  const {data} = useAlerts();
  const toast = useToast();
  const [busy, setBusy] = useState('');
  const active = (data?.rules || []).filter(r => r.active && !r.acknowledged);
  if (!active.length) return null;
  return (
    <div class="critical" role="alert">
      {active.map(r => {
        const v = fmtValue(r.value, r.unit);
        return (
          <div class="critical-row">
            <Icon name="fault" size={22} />
            <div class="critical-text">
              <strong>{r.label}: {v.value} {v.unit}</strong>
              <span>{r.action}</span>
            </div>
            <Button variant="light" disabled={busy === r.id} onClick={async () => {
              setBusy(r.id);
              try { await api.ackAlert(r.id, r.generation); toast('Alert acknowledged. It returns if the reading stays out of range.', 'ok'); }
              catch (e) { toast('Could not acknowledge: ' + e.message, 'bad'); }
              finally { setBusy(''); }
            }}>Acknowledge</Button>
          </div>
        );
      })}
    </div>
  );
}

function MoreSheet({open, onClose, route}) {
  if (!open) return null;
  return (
    <div class="sheet-backdrop" onClick={onClose}>
      <nav class="sheet" onClick={e => e.stopPropagation()} aria-label="More pages">
        <div class="sheet-grip" />
        {NAV.filter(n => !n.mobile).map(n => (
          <a href={'#/' + n.page} class={route.page === n.page ? 'on' : ''} onClick={onClose}><Icon name={n.icon} size={22} /><span>{n.label}</span></a>
        ))}
        <a href="/classic" onClick={onClose}><Icon name="external" size={22} /><span>Classic page</span></a>
      </nav>
    </div>
  );
}

function Page({route}) {
  const {page, parts, query} = route;
  switch (page) {
    case 'home': return <Dashboard />;
    case 'live': return <Live module={parts[1]} />;
    case 'faults': return <Faults focus={parts[1] ? {module: Number(parts[1]), code: parts[2]} : null} />;
    case 'guide': return <Guide family={parts[1]} code={parts[2]} proc={query.get('p')} sub={query.get('s')} kind={query.get('k')} />;
    case 'library': return <Library family={parts[1]} code={parts[2]} />;
    case 'logs': return parts[1] ? <DriveView name={parts[1]} /> : <Logs />;
    case 'history': return <History />;
    case 'tests': return <Tests testId={parts[1] ? Number(parts[1]) : null} />;
    case 'system': return <System />;
    default: return <Dashboard />;
  }
}

function App() {
  const route = useRoute();
  const [more, setMore] = useState(false);
  const [, rerender] = useState(0);
  const nav = NAV.find(n => n.page === route.page) || NAV[0];
  useEffect(() => { document.title = (route.page === 'home' ? '' : nav.label + ' · ') + 'AntLink'; }, [route.page]);
  useEffect(() => {
    const f = () => rerender(n => n + 1);
    const mq = matchMedia('(prefers-color-scheme: light)');
    const auto = () => { if (pref('theme', 'auto') === 'auto') { document.documentElement.dataset.theme = mq.matches ? 'light' : 'dark'; f(); } };
    window.addEventListener('antlink-theme', f); mq.addEventListener?.('change', auto);
    return () => { window.removeEventListener('antlink-theme', f); mq.removeEventListener?.('change', auto); };
  }, []);
  return (
    <div class="shell">
      <aside class="sidebar">
        <Brand />
        <nav class="side-nav" aria-label="Main">
          {NAV.map(n => <a href={'#/' + n.page} class={route.page === n.page ? 'on' : ''} aria-current={route.page === n.page ? 'page' : undefined}><Icon name={n.icon} /><span>{n.label}</span></a>)}
        </nav>
        <div class="side-foot">
          <a href="/classic" class="side-link"><Icon name="external" size={15} />Classic scanner page</a>
        </div>
      </aside>
      <div class="main">
        <header class="topbar">
          <div class="topbar-brand"><Brand /></div>
          <h1 class="topbar-title">{nav.label}</h1>
          <div class="topbar-right"><ConnectionPill /><ThemeToggle onChange={() => rerender(n => n + 1)} /></div>
        </header>
        <CriticalAlerts />
        <main class="content" id="content"><Page route={route} /></main>
      </div>
      <nav class="tabbar" aria-label="Main">
        {NAV.filter(n => n.mobile).map(n => <a href={'#/' + n.page} class={route.page === n.page ? 'on' : ''}><Icon name={n.icon} size={22} /><span>{n.label.split(' ')[0]}</span></a>)}
        <button type="button" class={!NAV.find(n => n.page === route.page)?.mobile ? 'on' : ''} onClick={() => setMore(true)}><Icon name="more" size={22} /><span>More</span></button>
      </nav>
      <MoreSheet open={more} onClose={() => setMore(false)} route={route} />
    </div>
  );
}

render(<ToastHost><App /></ToastHost>, document.getElementById('app'));

if ('serviceWorker' in navigator && window.isSecureContext) {
  addEventListener('load', () => navigator.serviceWorker.register('/sw.js').catch(() => {}));
}
