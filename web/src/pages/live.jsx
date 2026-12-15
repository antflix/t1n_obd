import {useEffect, useMemo, useState} from 'preact/hooks';
import {Card, Badge, Icon, Notice, Empty, Spinner, Button, Search, Segmented, Modal, Toggle} from '../ui.jsx';
import {Chart, Sparkline, baseOption, axisStyle, palette} from '../charts/chart.jsx';
import {useStatus, useSensors, useModules, useSessionSamples, connectionState} from '../lib/store.js';
import {client, D} from '../lib/api.js';
import {convert, unitLabel, fmtValue, fmtAgo, fmtDate, convertText, saveFile} from '../lib/format.js';
import {pref, setPref} from '../lib/idb.js';
import {MODULE_NAMES} from '../lib/faults.js';
import {pairsFor, pairStatus, alignPair, PAIRS} from '../lib/pairs.js';
import {PairChart, PairHistory} from '../charts/pairchart.jsx';
import {WheelsCard} from '../charts/van.jsx';

const CATEGORY_ORDER = ['Engine & driving', 'Temperatures', 'Air & boost', 'Fuel & injection', 'Transmission', 'Wheels & brakes', 'Electrical', 'Climate', 'Controls & status', 'Other readings', 'Raw readings'];

function useSaved(module, enabled) {
  const [saved, setSaved] = useState({loading: true, items: []});
  useEffect(() => {
    if (!enabled) return;
    let live = true;
    setSaved({loading: true, items: []});
    client.latest(module).then(r => live && setSaved({loading: false, items: r.items})).catch(e => live && setSaved({loading: false, items: [], error: e.message}));
    return () => { live = false; };
  }, [module, enabled]);
  return saved;
}

function SensorTile({item, module, live, pinned, onPin, onOpen, samples}) {
  const f = fmtValue(item.value, item.unit);
  const stale = live ? !D.sensorFresh(item, item._received, Date.now()) : true;
  const state = item.state === 'bad' || item.state === 'critical' ? 'bad' : item.state === 'warn' ? 'warn' : '';
  const buf = samples(module, item.id);
  const values = buf ? buf.v.slice(-60).map(v => convert(v, item.unit)) : [];
  return (
    <div class={'sensor' + (stale ? ' stale' : '') + (pinned ? ' pinned' : '') + (state ? ' state-' + state : '')} role="button" tabIndex={0}
      onClick={() => onOpen(item)} onKeyDown={e => (e.key === 'Enter' || e.key === ' ') && (e.preventDefault(), onOpen(item))}>
      <span class="sensor-label" title={item.label}>{item.label}</span>
      <button type="button" class="btn btn-ghost btn-sm btn-icon sensor-pin" aria-label={(pinned ? 'Unpin ' : 'Pin ') + item.label + ' to the live chart'} aria-pressed={pinned}
        onClick={e => { e.stopPropagation(); onPin(item); }}><Icon name="pin" size={14} /></button>
      <span class="sensor-value">{f.value}{f.unit && <small>{f.unit}</small>}</span>
      {live && values.length > 1 ? <Sparkline values={values} width={180} height={26} color={state ? 'var(--' + state + ')' : 'var(--accent)'} /> : null}
      <span class="sensor-foot">{live ? (stale ? 'Stale' : convertText(item.expected) || 'Live') : item.recordedEpoch ? 'Recorded ' + fmtDate(new Date(item.recordedEpoch * 1000)) : 'No reading'}</span>
    </div>
  );
}

const STATUS_LABEL = {ok: 'On target', warn: 'Close', bad: 'Off target'};

function bufPoints(buf) { return buf ? buf.t.map((t, i) => [t, buf.v[i]]) : []; }

function PairPanel({pair, actual, target, received, live, samples, sampleModule, onHistory}) {
  const a = fmtValue(actual?.value, actual?.unit), t = fmtValue(target?.value, target?.unit);
  const fresh = live && D.sensorFresh(actual, received, Date.now()) && D.sensorFresh(target, received, Date.now());
  const numeric = pair.mode !== 'gear';
  const an = numeric ? Number(actual?.value) : String(actual?.value ?? '').trim(), tn = numeric ? Number(target?.value) : String(target?.value ?? '').trim();
  const status = fresh ? pairStatus(pair, an, tn) : null;
  const delta = numeric && live ? D.pairDelta(actual, target, {receivedMs: received}) : {valid: false};
  const d = delta.valid ? fmtValue(delta.value, delta.unit, {delta: true}) : null;
  const ba = live && numeric ? samples(sampleModule, pair.actual) : null, bt = live && numeric ? samples(sampleModule, pair.target) : null;
  const key = (ba?.t.length || 0) + ':' + (ba?.t[ba.t.length - 1] || 0) + ':' + (bt?.t[bt.t.length - 1] || 0);
  const rows = useMemo(() => (ba && bt ? alignPair(pair, bufPoints(ba), bufPoints(bt), 5000) : []), [key, pair.key]);
  const idleOff = fresh && numeric && pair.applies && !pair.applies(an, tn);
  return (
    <div class={'pair' + (status ? ' pair-' + status : '')}>
      <div class="row-between">
        <strong>{pair.title}</strong>
        {status ? <Badge tone={status} dot>{STATUS_LABEL[status]}</Badge> : idleOff ? <Badge tone="neutral">Not idling</Badge> : null}
      </div>
      <div class="pair-values">
        <div><span class="pair-k">Actual</span><span class="pair-v tnum">{a.value}<small>{a.unit}</small></span></div>
        <div><span class="pair-k">{pair.targetLabel || 'Target'}</span><span class="pair-v pair-v-target tnum">{t.value}<small>{t.unit}</small></span></div>
        {d && <div><span class="pair-k">Difference</span><span class={'pair-v tnum' + (status ? ' text-' + status : '')}>{delta.value > 0 ? '+' : ''}{d.value}<small>{d.unit}</small></span></div>}
      </div>
      {numeric && live && (rows.length > 1 ? <PairChart rows={rows} pair={pair} unit={actual?.unit} height={190} compact /> :
        <p class="faint small pair-wait">Collecting readings for the trend…</p>)}
      {numeric && <div class="pair-foot"><Button size="sm" variant="ghost" icon="history" onClick={() => onHistory(pair)}>Saved history</Button></div>}
    </div>
  );
}

function PairModal({pair, module, unit, onClose}) {
  return (
    <Modal open title={pair.title + ': actual vs. ' + (pair.targetLabel || 'target').toLowerCase()} onClose={onClose} wide>
      <PairHistory module={module} pair={pair} unit={unit} height={320} />
    </Modal>
  );
}

function LiveChart({pins, module, samples, onClear}) {
  const p = palette();
  const series = pins.map(id => ({id, buf: samples(module, id)})).filter(s => s.buf);
  const units = [...new Set(series.map(s => unitLabel(s.buf.unit)))];
  const option = useMemo(() => ({
    ...baseOption(p),
    legend: {top: 0, textStyle: {color: p.muted}, icon: 'roundRect', itemWidth: 12, itemHeight: 4},
    grid: {left: 48, right: units.length > 1 ? 48 : 16, top: 32, bottom: 26},
    tooltip: {...baseOption(p).tooltip, valueFormatter: v => (Number.isFinite(v) ? v.toLocaleString('en-US', {maximumFractionDigits: 2}) : '—')},
    xAxis: {type: 'time', ...axisStyle(p), splitLine: {show: false}},
    yAxis: units.slice(0, 2).map((u, i) => ({type: 'value', name: u, scale: true, position: i ? 'right' : 'left', ...axisStyle(p), splitLine: {show: i === 0, lineStyle: {color: p.grid}}})),
    series: series.map(s => ({name: s.buf.label + (s.buf.unit ? ' (' + unitLabel(s.buf.unit) + ')' : ''), type: 'line', showSymbol: false, smooth: 0.2, lineStyle: {width: 2},
      yAxisIndex: Math.min(1, units.indexOf(unitLabel(s.buf.unit))), data: s.buf.t.map((t, i) => [t, convert(s.buf.v[i], s.buf.unit)])}))
  }), [series.map(s => s.buf.t.length).join(), pins.join(), document.documentElement.dataset.theme]);
  return (
    <Card title="Live chart" icon="live" subtitle="Pinned readings while this page is open" actions={<Button size="sm" variant="ghost" icon="x" onClick={onClear}>Clear pins</Button>}>
      {series.length ? <Chart option={option} height={260} /> : <p class="muted small">Waiting for fresh readings from the pinned sensors…</p>}
    </Card>
  );
}

const RANGES = [{value: '1h', label: '1 h'}, {value: '24h', label: '24 h'}, {value: '7d', label: '7 d'}, {value: '30d', label: '30 d'}, {value: 'all', label: 'All'}];

export function HistoryChart({module, id, label, unit, height = 260}) {
  const [range, setRange] = useState('24h');
  const [state, setState] = useState({loading: true});
  useEffect(() => {
    let live = true;
    setState({loading: true});
    client.history({module, id, range}).then(h => live && setState({data: h})).catch(e => live && setState({error: e.message}));
    return () => { live = false; };
  }, [module, id, range]);
  const p = palette();
  const pts = state.data?.points || [];
  const option = useMemo(() => {
    if (!pts.length) return null;
    const segs = D.splitGaps(pts);
    const line = [], low = [], band = [];
    for (const seg of segs) {
      for (const q of seg) {
        const t = q.t * 1000;
        line.push([t, convert(q.avg, unit)]); low.push([t, convert(q.min, unit)]); band.push([t, convert(q.max, unit) - convert(q.min, unit)]);
      }
      line.push([seg[seg.length - 1].t * 1000 + 1, null]); low.push([seg[seg.length - 1].t * 1000 + 1, null]); band.push([seg[seg.length - 1].t * 1000 + 1, null]);
    }
    return {
      ...baseOption(p), grid: {left: 50, right: 14, top: 14, bottom: 46},
      tooltip: {...baseOption(p).tooltip, formatter: params => {
        const t = params[0]?.axisValue, q = pts.find(x => x.t * 1000 === t);
        if (!q) return '';
        const f = v => fmtValue(v, unit);
        return `<b>${new Date(t).toLocaleString()}</b><br>Average ${f(q.avg).value} ${f(q.avg).unit}<br>Range ${f(q.min).value} – ${f(q.max).value}<br><span style="opacity:.7">${q.count} samples · ${['recent', '15-min', 'daily'][q.tier]} record</span>`;
      }},
      xAxis: {type: 'time', ...axisStyle(p), splitLine: {show: false}},
      yAxis: {type: 'value', scale: true, name: unitLabel(unit), ...axisStyle(p)},
      dataZoom: [{type: 'inside'}, {type: 'slider', height: 18, bottom: 6, borderColor: p.border, textStyle: {color: p.muted}}],
      series: [
        {type: 'line', data: low, stack: 'band', lineStyle: {opacity: 0}, symbol: 'none', silent: true, connectNulls: false},
        {type: 'line', data: band, stack: 'band', lineStyle: {opacity: 0}, symbol: 'none', areaStyle: {color: p.series[0], opacity: 0.16}, silent: true, connectNulls: false},
        {type: 'line', name: label, data: line, symbol: 'none', lineStyle: {width: 2, color: p.series[0]}, connectNulls: false}
      ]
    };
  }, [state.data, document.documentElement.dataset.theme]);
  return (
    <div>
      <div class="row-between" style={{marginBottom: 8}}>
        <Segmented size="sm" options={RANGES} value={range} onChange={setRange} label="History range" />
        {pts.length > 0 && <Button size="sm" variant="ghost" icon="download" onClick={() => saveFile(id + '-' + range + '.csv', D.exportCsv([{module, id, label, unit, points: pts}]), 'text/csv')}>CSV</Button>}
      </div>
      {state.loading ? <Spinner label="Reading saved history from the scanner…" /> : state.error ? <Notice tone="warn">{state.error}</Notice> :
        option ? <Chart option={option} height={height} /> : <Empty icon="history" title="No saved history in this range">The scanner saves a reading when it changes (at most every 10 s) and every 30 min.</Empty>}
    </div>
  );
}

function SensorModal({item, module, moduleId, live, samples, onClose}) {
  if (!item) return null;
  const f = fmtValue(item.value, item.unit);
  const buf = samples(module, item.id);
  const p = palette();
  const option = buf && buf.t.length > 1 ? {
    ...baseOption(p), grid: {left: 50, right: 12, top: 12, bottom: 24},
    xAxis: {type: 'time', ...axisStyle(p), splitLine: {show: false}}, yAxis: {type: 'value', scale: true, ...axisStyle(p)},
    series: [{type: 'line', showSymbol: false, data: buf.t.map((t, i) => [t, convert(buf.v[i], item.unit)]), areaStyle: {opacity: 0.12}, lineStyle: {width: 2}}]
  } : null;
  const numeric = Number.isFinite(Number(item.value)) || item.recordedEpoch;
  const pair = PAIRS.find(pr => pr.module === moduleId && pr.mode !== 'gear' && (pr.actual === item.id || pr.target === item.id));
  return (
    <Modal open title={item.label} onClose={onClose} wide>
      <div class="row" style={{alignItems: 'baseline', gap: 14, marginBottom: 6}}>
        <span style={{fontSize: 40, fontWeight: 800, letterSpacing: '-.02em'}} class="tnum">{f.value}</span><span class="muted" style={{fontSize: 18}}>{f.unit}</span>
        <Badge tone={live && D.sensorFresh(item, item._received, Date.now()) ? 'ok' : 'neutral'}>{live ? (D.sensorFresh(item, item._received, Date.now()) ? 'Live' : 'Stale') : 'Recorded'}</Badge>
      </div>
      {item.expected && <Notice icon="info" title="What's normal">{convertText(item.expected)}</Notice>}
      {live && <><h3 class="mt" style={{fontSize: 14, marginBottom: 6}}>This session</h3>{option ? <Chart option={option} height={180} /> : <p class="muted small">Collecting readings… keep this page open.</p>}</>}
      {numeric && (pair ? <><h3 class="mt" style={{fontSize: 14, marginBottom: 6}}>Saved history with {pair.actual === item.id ? (pair.targetLabel || 'target').toLowerCase() : 'actual'}</h3><PairHistory module={moduleId} pair={pair} unit={item.unit} /></> :
        <><h3 class="mt" style={{fontSize: 14, marginBottom: 6}}>Saved history</h3><HistoryChart module={moduleId} id={item.id} label={item.label} unit={item.unit} /></>)}
      <p class="faint small mt">Sensor ID <code>{item.id}</code>{item.sampleMs ? ' · sampled ' + fmtAgo(item.ageMs) : ''}</p>
    </Modal>
  );
}

export function Live({module: moduleParam}) {
  const status = useStatus();
  const modules = useModules();
  const sensors = useSensors(true);
  const samples = useSessionSamples();
  const activeId = status.data?.moduleId;
  const [view, setView] = useState(moduleParam !== undefined ? Number(moduleParam) : null);
  const module = view ?? activeId ?? 0;
  const live = sensors.data?.moduleId === module && activeId === module;
  const saved = useSaved(module, !live);
  const [query, setQuery] = useState('');
  const [open, setOpen] = useState(null);
  const [showRaw, setShowRaw] = useState(false);
  const [pins, setPins] = useState(() => pref('pins.' + module, []));
  useEffect(() => setPins(pref('pins.' + module, [])), [module]);
  const togglePin = item => {
    const next = pins.includes(item.id) ? pins.filter(x => x !== item.id) : [...pins, item.id].slice(-8);
    setPins(next); setPref('pins.' + module, next);
  };
  const items = live ? sensors.data.items.map(i => ({...i, _received: sensors.data.received})) : saved.items;
  const byId = new Map(items.map(i => [i.id, i]));
  const q = query.trim().toLowerCase();
  const filtered = items.filter(i => !q || (i.label + ' ' + i.id).toLowerCase().includes(q));
  const groups = new Map();
  for (const item of filtered) {
    const cat = D.sensorCategory(module, item);
    if (cat === 'Raw readings' && !showRaw && !q) continue;
    if (!groups.has(cat)) groups.set(cat, []);
    groups.get(cat).push(item);
  }
  const ordered = [...groups].sort((a, b) => CATEGORY_ORDER.indexOf(a[0]) - CATEGORY_ORDER.indexOf(b[0]));
  const pairs = pairsFor(module).filter(pr => byId.has(pr.actual) && byId.has(pr.target));
  const [pairOpen, setPairOpen] = useState(null);
  const c = connectionState(status);
  const modList = modules.data?.modules || MODULE_NAMES.map((n, id) => ({id, name: n}));
  const streaming = live && items.some(i => D.sensorFresh(i, i._received, Date.now()));
  const rawCount = items.filter(i => D.sensorCategory(module, i) === 'Raw readings').length;
  return (
    <div class="stack">
      <div class="page-head">
        <div>
          <h2>Live data</h2>
          <p>{streaming ? 'Streaming from ' + (sensors.data.module || MODULE_NAMES[module]) + '. Tap a reading for its history; pin readings to chart them together.' :
            live ? (sensors.data.module || MODULE_NAMES[module]) + ' is not answering yet' + (status.data?.status ? ' (' + status.data.status.toLowerCase() + ')' : '') + '. Turn the key on; readings appear here as soon as it responds.' :
            'The scanner is currently talking to ' + (status.data?.module || 'no module') + '. Showing the last values saved for ' + MODULE_NAMES[module] + '.'}</p>
        </div>
        <div class="page-actions"><Badge tone={streaming ? 'ok' : live ? 'warn' : c.tone === 'off' ? 'bad' : 'neutral'} dot>{streaming ? 'Live' : live ? 'Waiting for vehicle' : 'Saved values'}</Badge></div>
      </div>
      <div class="toolbar">
        <Segmented options={modList.map(m => ({value: m.id, label: MODULE_NAMES[m.id] || m.name}))} value={module} onChange={v => { setView(v); location.hash = '#/live/' + v; }} label="Module" />
        <Search value={query} onInput={setQuery} placeholder="Find a reading" />
        {rawCount > 0 && <Toggle checked={showRaw} onChange={setShowRaw} label={'Raw values (' + rawCount + ')'} />}
      </div>
      {!live && module === activeId && sensors.error && <Notice tone="warn" title="Live readings unavailable">{sensors.error.message}</Notice>}
      {pins.length > 0 && live && <LiveChart pins={pins} module={sensors.data.module} samples={samples} onClear={() => { setPins([]); setPref('pins.' + module, []); }} />}
      {pairs.length > 0 && (
        <Card title="Actual vs. target" icon="gauge" subtitle="Dashed: what the computer asks for. Solid: what it gets. The strip underneath is the difference: green on target, amber close, red off.">
          <div class="pairs">{pairs.map(pr => <PairPanel pair={pr} actual={byId.get(pr.actual)} target={byId.get(pr.target)} received={sensors.data?.received} live={live}
            samples={samples} sampleModule={live ? sensors.data.module : module} onHistory={setPairOpen} />)}</div>
        </Card>
      )}
      {module <= 2 && <WheelsCard />}
      {(live ? false : saved.loading) ? <Spinner label="Loading saved values…" /> :
        !items.length ? <Empty icon="live" title={live ? 'No readings yet' : 'No saved values for this module'}>{live ? 'Readings appear once the module answers.' : saved.error || 'Values are saved while the scanner is connected to this module.'}</Empty> :
          ordered.map(([cat, list]) => (
            <section class="sensor-group">
              <h3>{cat} <span class="faint">· {list.length}</span></h3>
              <div class="sensors">
                {list.map(item => <SensorTile item={item} module={live ? sensors.data.module : module} live={live} pinned={pins.includes(item.id)} onPin={togglePin} onOpen={setOpen} samples={samples} />)}
              </div>
            </section>
          ))}
      {pairOpen && <PairModal pair={pairOpen} module={module} unit={byId.get(pairOpen.actual)?.unit} onClose={() => setPairOpen(null)} />}
      {open && <SensorModal item={byId.get(open.id) || open} module={live ? sensors.data.module : module} moduleId={module} live={live} samples={samples} onClose={() => setOpen(null)} />}
    </div>
  );
}
