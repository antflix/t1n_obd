import {useEffect, useMemo, useState} from 'preact/hooks';
import {Card, Badge, Gauge, Icon, Notice, Empty, Spinner, Button} from '../ui.jsx';
import {Chart, baseOption, axisStyle, palette} from '../charts/chart.jsx';
import {useStatus, useSensors, useMonitor, useFaults, useWarnings, useDrives, connectionState} from '../lib/store.js';
import {client, D, getText} from '../lib/api.js';
import {convert, unitLabel, fmtValue, fmtDuration, fmtDate, fmtAgo, fmtNumber} from '../lib/format.js';
import {parseIndex} from '../lib/drivelog.js';
import {usePack} from '../lib/usepack.js';
import {enrichFault, MODULE_NAMES, MODULE_DETAIL} from '../lib/faults.js';
import {go} from '../lib/router.js';
import {WheelsCard, StartupCheckCard} from '../charts/van.jsx';

const GAUGES = [
  {id: 'rpm', label: 'Engine speed', unit: 'rpm', min: 0, max: 4500, zones: [{from: 3800, to: 4500, tone: 'bad'}]},
  {id: 'coolant', label: 'Coolant', unit: '°C', min: 40, max: 125, zones: [{from: 75, to: 105, tone: 'ok'}, {from: 105, to: 115, tone: 'warn'}, {from: 115, to: 125, tone: 'bad'}]},
  {id: 'oilTemp', label: 'Engine oil', unit: '°C', min: 40, max: 140, zones: [{from: 80, to: 115, tone: 'ok'}, {from: 115, to: 130, tone: 'warn'}, {from: 130, to: 140, tone: 'bad'}]},
  {id: 'battery', label: 'Battery', unit: 'V', min: 10, max: 16, zones: [{from: 10, to: 12, tone: 'bad'}, {from: 12, to: 12.4, tone: 'warn'}, {from: 12.4, to: 14.8, tone: 'ok'}, {from: 14.8, to: 15.2, tone: 'warn'}, {from: 15.2, to: 16, tone: 'bad'}]},
  {id: 'boost', label: 'Boost / MAP', unit: 'hPa', min: 900, max: 2600, zones: []},
  {id: 'speed', label: 'Speed', unit: 'km/h', min: 0, max: 140, zones: []}
];

function useLastRecorded(enabled) {
  const [saved, setSaved] = useState(null);
  useEffect(() => {
    if (!enabled) return;
    let live = true;
    client.latest(0).then(r => live && setSaved(r)).catch(() => live && setSaved({items: [], error: true}));
    return () => { live = false; };
  }, [enabled]);
  return saved;
}

function VehicleCard() {
  const status = useStatus();
  const engineLive = status.data?.moduleId === 0;
  const sensors = useSensors(true);
  const c = connectionState(status);
  const fresh = new Map();
  if (sensors.data && sensors.data.moduleId === 0) {
    for (const item of sensors.data.items) if (D.sensorFresh(item, sensors.data.received, Date.now())) fresh.set(item.id, item);
  }
  const live = fresh.size > 0;
  const saved = useLastRecorded(!live);
  const savedMap = new Map((saved?.items || []).map(i => [i.id, i]));
  const newest = Math.max(0, ...(saved?.items || []).map(i => i.recordedEpoch || 0));
  return (
    <Card class="vehicle" title={null}>
      <div class="vehicle-top">
        <div>
          <p class="muted small" style={{margin: 0}}>2001–2003 Sprinter · OM612 CDI · 5-speed automatic</p>
          <h2>{live ? 'Engine running' : c.tone === 'off' ? 'Scanner offline' : 'Engine not responding'}</h2>
          <p class="muted small" style={{margin: '2px 0 0'}}>{live ? 'Live readings from the engine computer' : newest ? 'Showing last recorded values · ' + fmtDate(new Date(newest * 1000)) : c.detail}</p>
        </div>
        <Badge tone={live ? 'ok' : c.tone === 'off' ? 'bad' : 'warn'} dot>{live ? 'Live' : 'Last recorded'}</Badge>
      </div>
      <div class="gauges">
        {GAUGES.map(g => {
          const item = live ? fresh.get(g.id) : savedMap.get(g.id);
          const raw = item ? Number(item.value) : NaN;
          const v = convert(raw, g.unit);
          const zones = g.zones.map(z => ({...z, from: convert(z.from, g.unit), to: convert(z.to, g.unit)}));
          const f = fmtValue(raw, g.unit);
          return <Gauge label={g.label} unit={unitLabel(g.unit)} value={v} display={f.value} min={convert(g.min, g.unit)} max={convert(g.max, g.unit)} zones={zones} size={140} />;
        })}
      </div>
      {!engineLive && status.data && <p class="muted small" style={{margin: '6px 0 0', textAlign: 'center'}}>The scanner is visiting {status.data.module}. Engine values refresh when it returns.</p>}
    </Card>
  );
}

function ModulesCard() {
  const monitor = useMonitor();
  const faults = useFaults();
  const counts = new Map((faults.data?.modules || []).map(m => [m.module, m.codes.length]));
  const mods = monitor.data?.modules || [];
  const order = [0, 2, 1, 3, 4, 5];
  return (
    <Card title="Vehicle systems" icon="layers" subtitle="Automatic scanning status">
      <div class="modchips">
        {order.map(id => {
          const m = mods.find(x => x.id === id);
          const n = counts.get(id);
          const tone = n ? 'bad' : m?.connects ? 'ok' : '';
          return (
            <a class={'modchip tone-' + tone} href={n ? '#/faults' : '#/live/' + id}>
              <strong>{MODULE_NAMES[id]}</strong>
              <span>{MODULE_DETAIL[id]}</span>
              <span>{n ? <Badge tone="bad">{n} code{n === 1 ? '' : 's'}</Badge> : m?.dtcSupported ? (m.dtcBaseline ? <Badge tone="ok">No codes</Badge> : <Badge>Not scanned</Badge>) : <Badge>Live data</Badge>}</span>
            </a>
          );
        })}
      </div>
    </Card>
  );
}

function FaultsCard() {
  const faults = useFaults();
  const {pack} = usePack();
  const codes = (faults.data?.modules || []).flatMap(m => m.codes.map(f => enrichFault(pack, m.module, f)));
  return (
    <Card title="Fault codes" icon="fault" actions={<Button size="sm" variant="ghost" icon="right" onClick={() => go('/faults')}>All</Button>} pad={false}>
      {faults.loading ? <div class="card-body"><Spinner label="Reading saved fault scans…" /></div> :
        faults.error && !faults.data ? <div class="card-body"><Notice tone="warn">{faults.error.message}</Notice></div> :
          !codes.length ? <div class="card-body"><Empty icon="check" title="No fault codes">The last engine and transmission scans reported no stored codes.</Empty></div> :
            <div class="list">
              {codes.slice(0, 6).map(f => (
                <a class="list-item" href={'#/faults/' + f.module + '/' + f.code}>
                  <span class={'code tone-' + (f.state?.tone || 'warn')}>{f.code}</span>
                  <span class="grow"><span class="title">{f.title || 'Loading description…'}</span><span class="sub">{MODULE_NAMES[f.module]}{f.state ? ' · ' + f.state.label : ''}{(f.summary || f.details[0]) ? ' · ' + (f.summary || f.details[0]) : ''}</span></span>
                  <Icon name="right" />
                </a>
              ))}
            </div>}
    </Card>
  );
}

function WarningsCard() {
  const {data} = useWarnings();
  const warnings = data?.warnings || [];
  if (!warnings.length) return null;
  return (
    <Card title="Performance watch" icon="sparkle" subtitle="Actual vs. target, checked while driving">
      <div class="list">
        {warnings.map(w => (
          <div class="list-item" style={{padding: '10px 0'}}>
            <span class="grow"><span class="title">{w.label}</span>
              <span class="sub">{w.episodes ? w.episodes + ' episode' + (w.episodes === 1 ? '' : 's') + ' · worst ' + fmtNumber(w.worstPsi, 1) + ' psi' : 'No episodes this power-up'}{w.lastActiveAgoMs != null ? ' · ' + fmtAgo(w.lastActiveAgoMs) : ''}</span></span>
            <Badge tone={w.active ? 'bad' : w.episodes ? 'warn' : 'ok'}>{w.active ? 'Active' : w.episodes ? 'Seen' : 'OK'}</Badge>
          </div>
        ))}
      </div>
    </Card>
  );
}

function DrivesCard() {
  const drives = useDrives();
  const [index, setIndex] = useState(null);
  useEffect(() => {
    getText('/api/drives/file?name=index.csv', 15000).then(t => setIndex(parseIndex(t))).catch(() => setIndex([]));
  }, []);
  const rows = (index || []).filter(r => r.duration > 60);
  const last = rows[rows.length - 1];
  const recent = rows.slice(-12);
  const p = palette();
  const option = useMemo(() => recent.length ? {
    ...baseOption(p), grid: {left: 34, right: 8, top: 10, bottom: 22},
    tooltip: {...baseOption(p).tooltip, trigger: 'axis', axisPointer: {type: 'shadow'}, valueFormatter: v => (Number.isFinite(v) ? v.toFixed(1) + ' mpg' : '—')},
    xAxis: {type: 'category', data: recent.map(r => r.started ? fmtDate(r.started, {time: false}) : r.name.replace(/\D/g, '').replace(/^0+/, '#')), ...axisStyle(p)},
    yAxis: {type: 'value', ...axisStyle(p), splitNumber: 3},
    series: [{type: 'bar', data: recent.map(r => r.mpg), barMaxWidth: 22, itemStyle: {borderRadius: [5, 5, 0, 0], color: p.series[0]}}]
  } : null, [index]);
  const d = drives.data;
  return (
    <Card title="Driving" icon="van" actions={<Button size="sm" variant="ghost" icon="right" onClick={() => go('/logs')}>Logs</Button>}>
      {d?.recording && <Notice tone="ok" icon="live" title="Recording this drive">{d.current} · {fmtNumber(d.rows, 0)} readings</Notice>}
      {!index ? <Spinner label="Loading drive summary…" /> : !last ? <Empty icon="logs" title="No drives yet">A drive log starts automatically when the engine starts.</Empty> : (
        <>
          <div class="grid grid-3" style={{gap: 8, marginTop: d?.recording ? 12 : 0}}>
            <div><div class="stat-label">Last drive</div><div class="stat-value" style={{fontSize: 20}}>{fmtNumber(last.miles, 1)}<small>mi</small></div><div class="stat-foot">{fmtDuration(last.duration)}</div></div>
            <div><div class="stat-label">Economy</div><div class="stat-value" style={{fontSize: 20}}>{last.mpg ? fmtNumber(last.mpg, 1) : '—'}<small>mpg</small></div><div class="stat-foot">{fmtNumber(last.gallons, 2)} gal</div></div>
            <div><div class="stat-label">Top speed</div><div class="stat-value" style={{fontSize: 20}}>{fmtNumber(last.maxMph, 0)}<small>mph</small></div><div class="stat-foot">{last.started ? fmtDate(last.started) : last.name}</div></div>
          </div>
          {option && <><p class="muted small" style={{margin: '14px 0 0'}}>Fuel economy, recent drives</p><Chart option={option} height={150} /></>}
        </>
      )}
    </Card>
  );
}

function QuickActions() {
  const items = [
    ['wrench', 'Troubleshoot a code', 'Step-by-step factory procedures', '/guide'],
    ['live', 'Watch live data', 'Every sensor, with charts', '/live'],
    ['test', 'Run an actuator test', 'Blower, A/C clutch, gauges…', '/tests'],
    ['history', 'Long-term trends', 'Days and weeks of readings', '/history']
  ];
  return (
    <Card title="Tools" icon="sparkle" pad={false}>
      <div class="list">
        {items.map(([icon, title, sub, path]) => (
          <a class="list-item" href={'#' + path}><Icon name={icon} /><span class="grow"><span class="title">{title}</span><span class="sub">{sub}</span></span><Icon name="right" /></a>
        ))}
      </div>
    </Card>
  );
}

export function Dashboard() {
  return (
    <div class="stack">
      <div class="hero">
        <VehicleCard />
        <div class="stack"><FaultsCard /><StartupCheckCard /></div>
      </div>
      <div class="grid grid-3">
        <WheelsCard compact />
        <DrivesCard />
        <div class="stack"><WarningsCard /><QuickActions /></div>
      </div>
      <ModulesCard />
    </div>
  );
}
