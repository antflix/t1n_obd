// Two drives side by side: a summary table with the change, any reading
// overlaid by elapsed time or by distance, and how long each drive spent
// at each value of that reading.
import {useMemo, useState} from 'preact/hooks';
import {Card, Badge, Notice, Empty, Spinner, Button, Segmented, Progress} from '../ui.jsx';
import {Chart, baseOption, axisStyle, palette} from '../charts/chart.jsx';
import {useDriveIndex} from './logs.jsx';
import {useDrive} from './drive.jsx';
import {useDrives} from '../lib/store.js';
import {valueAt} from '../lib/drivelog.js';
import {driveSummary, SUMMARY_ROWS} from '../lib/drivesummary.js';
import {WHEELS, WHEEL_NAMES} from '../lib/wheels.js';
import {pct} from '../charts/van.jsx';
import {convert, unitLabel, fmtNumber, fmtDuration, fmtDate, digitsFor} from '../lib/format.js';
import {go} from '../lib/router.js';

const OVERLAY = ['ECU.speed', 'ECU.rpm', 'ECU.pedal1', 'ECU.load', 'ECU.boost', 'ECU.maf', 'ECU.rail', 'ECU.coolant', 'ECU.oilTemp', 'TCM.temp', 'TCM.converterSlip', 'calc.mpg', 'ECU.fuelRate', 'ECU.battery'];

function driveLabel(r) {
  const n = Number(String(r.name).replace(/\D/g, ''));
  return '#' + n + (r.started ? ' · ' + fmtDate(r.started) : '') + (r.miles ? ' · ' + fmtNumber(r.miles, 1) + ' mi' : '');
}

function DrivePicker({label, value, rows, onChange}) {
  return (
    <label class="field compare-pick">
      <span class="field-label">{label}</span>
      <select class="input" value={value || ''} onChange={e => onChange(e.currentTarget.value)}>
        <option value="" disabled>Choose a drive</option>
        {rows.map(r => <option value={r.name}>{driveLabel(r)}</option>)}
      </select>
    </label>
  );
}

// Shares are stored 0..1; loads and pedal are already percent.
const SHARE_KEYS = new Set(['idleShare']);
function shown(s, key, unit) {
  const v = s[key];
  if (!Number.isFinite(v)) return NaN;
  if (SHARE_KEYS.has(key)) return v * 100;
  return unit === 's' || unit === '%' ? v : convert(v, unit);
}

function change(d, unit, digits, u) {
  if (!Number.isFinite(d)) return '—';
  const text = unit === 's' ? fmtDuration(Math.abs(d)) : fmtNumber(Math.abs(d), digits) + u;
  const zero = unit === 's' ? Math.abs(d) < 1 : Math.abs(d) < 0.5 * Math.pow(10, -digits);
  return zero ? 'same' : (d > 0 ? '+' : '−') + text;
}

function SummaryTable({a, b}) {
  const rows = SUMMARY_ROWS.filter(([, , key]) => Number.isFinite(a[key]) || Number.isFinite(b[key]));
  return (
    <div class="table-wrap">
      <table class="table compare-table">
        <thead><tr><th></th><th class="r">Drive A</th><th class="r">Drive B</th><th class="r">Change</th></tr></thead>
        <tbody>
          {rows.map(([label, unit, key, digits, better]) => {
            const va = shown(a, key, unit), vb = shown(b, key, unit);
            const u = unit === 's' ? '' : unit === '%' ? '%' : ' ' + unitLabel(unit);
            const f = v => (!Number.isFinite(v) ? '—' : unit === 's' ? fmtDuration(v) : fmtNumber(v, digits) + u);
            const d = vb - va;
            const tone = !Number.isFinite(d) || !better || Math.abs(d) < 0.5 * Math.pow(10, -digits) ? '' : (d > 0) === (better === 'high') ? 'text-ok' : 'text-warn';
            return (
              <tr>
                <td>{label}</td><td class="r tnum">{f(va)}</td><td class="r tnum">{f(vb)}</td>
                <td class={'r tnum ' + tone}>{change(d, unit, digits, u)}</td>
              </tr>
            );
          })}
        </tbody>
      </table>
    </div>
  );
}

function PairTable({a, b}) {
  const keys = [...new Set([...a.pairs, ...b.pairs].map(x => x.pair.key))];
  if (!keys.length) return null;
  const get = (s, k) => s.pairs.find(x => x.pair.key === k);
  const onTarget = x => (x ? Math.round(x.summary.ok * 100) + '%' : '—');
  return (
    <Card title="Time on target" icon="gauge" subtitle="Share of each drive where the reading stayed within its band of the computer's target" pad={false}>
      <div class="table-wrap">
        <table class="table compare-table">
          <thead><tr><th></th><th class="r">Drive A</th><th class="r">Drive B</th><th class="r">Change</th></tr></thead>
          <tbody>
            {keys.map(k => {
              const xa = get(a, k), xb = get(b, k), pair = (xa || xb).pair;
              const d = xa && xb ? Math.round((xb.summary.ok - xa.summary.ok) * 100) : NaN;
              return <tr><td>{pair.title}</td><td class="r tnum">{onTarget(xa)}</td><td class="r tnum">{onTarget(xb)}</td>
                <td class={'r tnum ' + (!Number.isFinite(d) || Math.abs(d) < 3 ? '' : d > 0 ? 'text-ok' : 'text-warn')}>{Number.isFinite(d) ? (d ? (d > 0 ? '+' : '−') + Math.abs(d) + ' pts' : 'same') : '—'}</td></tr>;
            })}
            {(a.wheels?.ready || b.wheels?.ready) && WHEELS.map((id, w) => {
              const f = s => (s.wheels?.ready ? pct(s.wheels.average[w]) : '—');
              return <tr><td>{WHEEL_NAMES[id]} wheel vs. others</td><td class="r tnum">{f(a)}</td><td class="r tnum">{f(b)}</td><td></td></tr>;
            })}
          </tbody>
        </table>
      </div>
    </Card>
  );
}

function Overlay({la, lb}) {
  const p = palette();
  const ids = OVERLAY.filter(id => la.channels.get(id)?.kind === 'numeric' && lb.channels.get(id)?.kind === 'numeric');
  const [channel, setChannel] = useState(ids[0]);
  const distanceOk = la.channels.has('trip.miles') && lb.channels.has('trip.miles');
  const [axis, setAxis] = useState('time');
  const id = ids.includes(channel) ? channel : ids[0];
  const option = useMemo(() => {
    if (!id) return null;
    const ca = la.channels.get(id), cb = lb.channels.get(id);
    const unit = ca.unit;
    const byDistance = axis === 'distance' && distanceOk;
    const data = (log, ch) => {
      const trip = log.channels.get('trip.miles');
      const out = [];
      const step = Math.max(1, Math.floor(ch.t.length / 3000));
      for (let i = 0; i < ch.t.length; i += step) {
        const x = byDistance ? valueAt(trip, ch.t[i]) : ch.t[i] / 60;
        if (Number.isFinite(x)) out.push([x, Number.isFinite(ch.v[i]) ? convert(ch.v[i], unit) : null]);
      }
      return out;
    };
    return {
      ...baseOption(p), grid: {left: 52, right: 16, top: 30, bottom: 50},
      legend: {top: 0, textStyle: {color: p.muted}, icon: 'roundRect', itemWidth: 12, itemHeight: 4},
      tooltip: {...baseOption(p).tooltip, valueFormatter: v => (Number.isFinite(v) ? fmtNumber(v, digitsFor(unit, v)) + ' ' + unitLabel(unit) : '—')},
      xAxis: {type: 'value', name: byDistance ? 'mi' : 'min', ...axisStyle(p), splitLine: {show: false}, min: 0},
      yAxis: {type: 'value', name: unitLabel(unit), scale: true, ...axisStyle(p)},
      dataZoom: [{type: 'inside'}, {type: 'slider', height: 18, bottom: 6, borderColor: p.border, textStyle: {color: p.muted}}],
      series: [
        {name: 'Drive A', type: 'line', showSymbol: false, lineStyle: {width: 1.6, color: p.series[0]}, itemStyle: {color: p.series[0]}, data: data(la, ca)},
        {name: 'Drive B', type: 'line', showSymbol: false, lineStyle: {width: 1.6, color: p.series[1]}, itemStyle: {color: p.series[1]}, data: data(lb, cb)}
      ]
    };
  }, [la, lb, id, axis, document.documentElement.dataset.theme]);
  const hist = useMemo(() => {
    if (!id) return null;
    const ca = la.channels.get(id), cb = lb.channels.get(id), unit = ca.unit;
    const lo = Math.min(ca.stats.p5 ?? ca.stats.min, cb.stats.p5 ?? cb.stats.min), hi = Math.max(ca.stats.max, cb.stats.max);
    if (!(hi > lo)) return null;
    const bins = 16, width = (hi - lo) / bins;
    const shares = (ch, end) => {
      const out = new Array(bins).fill(0);
      let all = 0;
      for (let i = 0; i < ch.t.length; i++) {
        const dt = Math.min((i + 1 < ch.t.length ? ch.t[i + 1] : end) - ch.t[i], 30), v = ch.v[i];
        if (!(dt > 0) || !Number.isFinite(v)) continue;
        out[Math.max(0, Math.min(bins - 1, Math.floor((v - lo) / width)))] += dt; all += dt;
      }
      return out.map(x => (all ? +(x / all * 100).toFixed(1) : 0));
    };
    const labels = Array.from({length: bins}, (_, i) => fmtNumber(convert(lo + (i + 0.5) * width, unit), digitsFor(unit, convert(hi, unit))));
    return {
      ...baseOption(p), grid: {left: 40, right: 12, top: 30, bottom: 34},
      legend: {top: 0, textStyle: {color: p.muted}, icon: 'roundRect', itemWidth: 12, itemHeight: 4},
      tooltip: {...baseOption(p).tooltip, axisPointer: {type: 'shadow'}, valueFormatter: v => v + '% of the time'},
      xAxis: {type: 'category', data: labels, name: unitLabel(unit), nameLocation: 'middle', nameGap: 22, ...axisStyle(p)},
      yAxis: {type: 'value', name: '%', ...axisStyle(p)},
      series: [{name: 'Drive A', type: 'bar', data: shares(ca, la.duration), itemStyle: {color: p.series[0]}},
        {name: 'Drive B', type: 'bar', data: shares(cb, lb.duration), itemStyle: {color: p.series[1]}}]
    };
  }, [la, lb, id, document.documentElement.dataset.theme]);
  if (!ids.length) return <Empty icon="logs" title="No readings in common">These drives recorded different readings.</Empty>;
  return (
    <Card title="Overlay" icon="layers" subtitle="Both drives on one chart. By distance lines up the same route; by time lines up the start."
      actions={<Segmented size="sm" value={distanceOk ? axis : 'time'} onChange={setAxis} label="Line up by"
        options={[{value: 'time', label: 'Time'}, ...(distanceOk ? [{value: 'distance', label: 'Distance'}] : [])]} />}>
      <div class="presets" style={{marginBottom: 10}}>
        {ids.map(x => <button type="button" class={'chip' + (x === id ? ' on' : '')} aria-pressed={x === id} onClick={() => setChannel(x)}>{la.channels.get(x).label}</button>)}
      </div>
      {option && <Chart option={option} height={300} />}
      {hist && <><p class="small muted" style={{margin: '14px 0 0'}}>Time spent at each value</p><Chart option={hist} height={220} /></>}
    </Card>
  );
}

function Loading({label, state}) {
  if (state.error) return <Notice tone="bad" title={'Could not open ' + label}>{state.error}</Notice>;
  return <Card title={'Loading ' + label} icon="download">{state.progress !== null && state.progress !== undefined ? <Progress value={state.progress} /> : <Spinner label="Requesting the drive log…" />}</Card>;
}

export function Compare({a: aParam, b: bParam}) {
  const index = useDriveIndex();
  const drives = useDrives();
  const onCard = new Set((drives.data?.drives || []).map(d => d.name));
  const rows = index.rows.filter(r => r.duration > 60 && (onCard.has(r.name) || !drives.data)).slice().reverse();
  const a = aParam || rows[1]?.name, b = bParam || rows[0]?.name;
  const set = (which, name) => go('/logs/compare?' + new URLSearchParams({a: which === 'a' ? name : a || '', b: which === 'b' ? name : b || ''}));
  // Load one after the other: the scanner serves one file at a time.
  const sa = useDrive(a);
  const sb = useDrive(sa.loading ? null : b);
  const summaries = useMemo(() => (sa.log && sb.log ? [driveSummary(sa.log), driveSummary(sb.log)] : null), [sa.log, sb.log]);
  return (
    <div class="stack">
      <div class="page-head">
        <div>
          <p class="small muted" style={{margin: 0}}><a href="#/logs">Drive logs</a> · Compare</p>
          <h2>Compare drives</h2>
          <p>Pick two drives, for example the same route a week apart, to see what changed.</p>
        </div>
      </div>
      {index.loading ? <Spinner label="Loading drives…" /> : rows.length < 2 ? <Empty icon="logs" title="Two drives needed">Comparison needs at least two drives over a minute long.</Empty> : (
        <>
          <div class="compare-picks">
            <DrivePicker label={<><Badge tone="info">A</Badge> Earlier drive</>} value={a} rows={rows} onChange={v => set('a', v)} />
            <Button variant="ghost" icon="refresh" aria-label="Swap drives" title="Swap drives" onClick={() => go('/logs/compare?' + new URLSearchParams({a: b, b: a}))} />
            <DrivePicker label={<><Badge tone="warn">B</Badge> Later drive</>} value={b} rows={rows} onChange={v => set('b', v)} />
          </div>
          {!sa.log ? <Loading label={'drive A'} state={sa} /> : !sb.log ? <Loading label={'drive B'} state={sb} /> : summaries && (
            <>
              <div class="grid grid-main">
                <Card title="Summary" icon="table" subtitle={'A: ' + (sa.log.meta.started ? fmtDate(sa.log.meta.started) : a) + ' · B: ' + (sb.log.meta.started ? fmtDate(sb.log.meta.started) : b)} pad={false}>
                  <SummaryTable a={summaries[0]} b={summaries[1]} />
                </Card>
                <PairTable a={summaries[0]} b={summaries[1]} />
              </div>
              <Overlay la={sa.log} lb={sb.log} />
            </>
          )}
        </>
      )}
    </div>
  );
}
