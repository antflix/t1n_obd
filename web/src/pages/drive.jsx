import {useEffect, useMemo, useRef, useState} from 'preact/hooks';
import {Card, Badge, Icon, Notice, Empty, Spinner, Button, Segmented, Progress, Search, Tabs, Toggle} from '../ui.jsx';
import {Chart, baseOption, axisStyle, palette} from '../charts/chart.jsx';
import {download, getJson} from '../lib/api.js';
import {idb, pref, setPref} from '../lib/idb.js';
import {parseDriveLog, valueAt, PRESETS, SOURCE_LABELS, stats} from '../lib/drivelog.js';
import {LOG_TARGETS} from '../lib/pairs.js';
import {DriveWheels} from '../charts/van.jsx';
import {convert, unitLabel, fmtDuration, fmtDate, fmtNumber, fmtBytes, fmtClock, digitsFor, saveFile} from '../lib/format.js';

const MAX_LANES = 10;

// Fetch a drive log once and keep it on this device (unless it is still recording).
export async function loadDrive(name, onProgress) {
  let listing = null;
  try { listing = await getJson('/api/drives', 8000); } catch { /* offline */ }
  const file = listing?.drives?.find(d => d.name === name);
  const recording = listing?.current === name && listing?.recording;
  const keys = await idb.keys();
  const key = file ? 'drive:' + name + ':' + file.bytes : keys.find(k => String(k).startsWith('drive:' + name + ':'));
  let text = key && !recording ? await idb.get(key) : null;
  if (!text) {
    if (!file) throw new Error(listing ? 'This drive is no longer on the scanner and was not saved on this device.' : 'Scanner unreachable and this drive is not saved on this device.');
    text = await download('/api/drives/file?name=' + encodeURIComponent(name), {onProgress: (got, total) => onProgress?.((total || file.bytes) ? got / (total || file.bytes) : null)});
    if (!recording) {
      for (const k of keys) if (String(k).startsWith('drive:' + name + ':') && k !== key) idb.del(k);
      idb.set(key, text);
    }
  }
  const log = parseDriveLog(text, name);
  log.bytes = text.length; log.recording = recording; log.text = text;
  return log;
}

export function useDrive(name) {
  const [state, setState] = useState({loading: true, progress: null});
  useEffect(() => {
    if (!name) { setState({loading: false}); return; }
    let live = true;
    setState({loading: true, progress: null});
    loadDrive(name, progress => live && setState(s => ({...s, progress})))
      .then(log => live && setState({loading: false, log}))
      .catch(e => live && setState({loading: false, error: e.message}));
    return () => { live = false; };
  }, [name]);
  return state;
}

function timeLabel(log, t, clock) {
  if (clock && log.meta.started) return new Date(log.meta.started.getTime() + t * 1000).toLocaleTimeString([], {hour: 'numeric', minute: '2-digit', second: '2-digit'});
  return fmtClock(t);
}

function laneHeight(ch, merged) { return ch.kind === 'numeric' ? (merged ? 140 : 118) : ch.kind === 'category' ? Math.min(merged ? 120 : 96, 26 + ch.categories.length * 11) : 42; }

// Gear names in driving order, so a merged gear lane reads bottom (R) to top (5).
const GEAR_ORDER = ['R2', 'R1', 'R', 'P', 'N', '1', '2', '3', '4', '5'];
const gearSort = (a, b) => (GEAR_ORDER.indexOf(a) + 1 || 99) - (GEAR_ORDER.indexOf(b) + 1 || 99) || String(a).localeCompare(String(b));

// A reading and its target share one lane when both are selected: the target
// dashed, the actual solid, and the gap between them shaded.
export function buildLanes(log, selected) {
  const absorbed = new Set();
  for (const id of selected) {
    const link = LOG_TARGETS.get(id), ch = log.channels.get(id), tch = link && log.channels.get(link.target);
    if (ch && tch && selected.includes(link.target) && ch.kind === tch.kind && ch.kind !== 'state') absorbed.add(link.target);
  }
  const lanes = [];
  for (const id of selected) {
    const ch = log.channels.get(id);
    if (!ch || absorbed.has(id)) continue;
    const link = LOG_TARGETS.get(id);
    const target = link && absorbed.has(link.target) ? log.channels.get(link.target) : null;
    lanes.push({ch, target, pair: target ? link.pair : null,
      categories: ch.kind === 'category' ? (target ? [...new Set([...ch.categories, ...target.categories])].sort(gearSort) : ch.categories) : null});
  }
  return lanes;
}

function seriesData(ch, cats) {
  const out = new Array(ch.t.length);
  const num = ch.kind === 'numeric', remap = ch.kind === 'category' && cats && cats !== ch.categories;
  for (let i = 0; i < ch.t.length; i++) {
    const v = ch.v[i];
    out[i] = [ch.t[i], Number.isFinite(v) ? (num ? convert(v, ch.unit) : remap ? cats.indexOf(ch.categories[v]) : v) : null];
  }
  return out;
}

function StackedChart({log, selected, colors, clock, showEvents, zoom, onZoom, onCursor}) {
  const p = palette();
  const lanes = useMemo(() => buildLanes(log, selected), [log, selected.join()]);
  const option = useMemo(() => {
    const top0 = 8, gap = 22, left = 64, right = 18;
    let top = top0;
    const grids = [], xAxes = [], yAxes = [], series = [], titles = [];
    lanes.forEach((lane, i) => {
      const ch = lane.ch, tch = lane.target, cats = lane.categories;
      const h = laneHeight(ch, !!tch);
      grids.push({left, right, top: top + 16, height: h - 16});
      titles.push({text: ch.label + (tch ? '  vs.  ' + (lane.pair.targetLabel || 'target').toLowerCase() + ' (dashed)' : '') + (ch.unit && ch.kind === 'numeric' ? '  ·  ' + unitLabel(ch.unit) : ''), left: left + 2, top: top, textStyle: {fontSize: 11.5, fontWeight: 600, color: colors[ch.id] || p.text}});
      const last = i === lanes.length - 1;
      xAxes.push({type: 'value', gridIndex: i, min: 0, max: Math.ceil(log.duration), ...axisStyle(p), splitLine: {show: true, lineStyle: {color: p.grid}},
        axisLabel: {...axisStyle(p).axisLabel, show: last, formatter: v => timeLabel(log, v, clock)}, axisPointer: {label: {show: last, formatter: q => timeLabel(log, q.value, clock)}}});
      const y = {type: 'value', gridIndex: i, ...axisStyle(p), splitNumber: 3};
      if (ch.kind === 'numeric') Object.assign(y, {scale: true, axisLabel: {...y.axisLabel, formatter: v => fmtNumber(v, Math.abs(v) < 10 ? 1 : 0)}});
      else if (ch.kind === 'state') Object.assign(y, {min: -0.15, max: 1.15, interval: 1, axisLabel: {...y.axisLabel, formatter: v => (v === 1 ? 'On' : v === 0 ? 'Off' : '')}});
      else Object.assign(y, {min: -0.5, max: cats.length - 0.5, interval: 1, axisLabel: {...y.axisLabel, formatter: v => cats[Math.round(v)] ?? ''}});
      yAxes.push(y);
      const color = colors[ch.id] || p.series[i % p.series.length];
      series.push({
        name: ch.label, type: 'line', xAxisIndex: i, yAxisIndex: i, data: seriesData(ch, cats), showSymbol: false, step: ch.kind === 'numeric' ? false : 'end',
        sampling: ch.kind === 'numeric' && ch.t.length > 2000 ? 'lttb' : undefined, connectNulls: false, lineStyle: {width: 1.6, color}, itemStyle: {color},
        areaStyle: ch.kind === 'state' ? {color, opacity: 0.22} : ch.kind === 'numeric' ? {color, opacity: 0.06} : undefined, large: true,
        markLine: showEvents && i === 0 && log.events.length ? {symbol: 'none', silent: false, animation: false, label: {show: false},
          lineStyle: {color: p.muted, type: 'dotted', width: 1, opacity: 0.7}, emphasis: {label: {show: true, formatter: q => q.data.text.slice(0, 60), color: p.text, backgroundColor: p.surface, padding: 4}},
          data: log.events.map(e => ({xAxis: e.t, text: e.text}))} : undefined
      });
      if (tch) {
        const tcolor = p.text;
        series.push({name: tch.label, type: 'line', xAxisIndex: i, yAxisIndex: i, data: seriesData(tch, cats), showSymbol: false, step: ch.kind === 'numeric' ? false : 'end',
          sampling: tch.t.length > 2000 ? 'lttb' : undefined, connectNulls: false, lineStyle: {width: 1.5, type: [5, 4], color: tcolor, opacity: 0.8}, itemStyle: {color: tcolor}, z: 3});
        if (ch.kind === 'numeric') {
          const low = [], band = [];
          for (let k = 0; k < ch.t.length; k++) {
            const a = convert(ch.v[k], ch.unit), b = convert(valueAt(tch, ch.t[k]), tch.unit), ok = Number.isFinite(a) && Number.isFinite(b);
            low.push([ch.t[k], ok ? Math.min(a, b) : null]); band.push([ch.t[k], ok ? Math.abs(a - b) : null]);
          }
          series.push({type: 'line', xAxisIndex: i, yAxisIndex: i, data: low, stack: 'gap' + i, symbol: 'none', lineStyle: {opacity: 0}, silent: true, connectNulls: false, sampling: low.length > 2000 ? 'lttb' : undefined});
          series.push({type: 'line', xAxisIndex: i, yAxisIndex: i, data: band, stack: 'gap' + i, symbol: 'none', lineStyle: {opacity: 0}, silent: true, connectNulls: false,
            sampling: band.length > 2000 ? 'lttb' : undefined, areaStyle: {color: p.warn, opacity: 0.2}});
        }
      }
      top += h + gap;
    });
    const all = lanes.map((_, i) => i);
    return {
      ...baseOption(p), title: titles, grid: grids, xAxis: xAxes, yAxis: yAxes, series,
      tooltip: {show: true, trigger: 'axis', showContent: false},
      axisPointer: {link: [{xAxisIndex: 'all'}], snap: false, lineStyle: {color: p.muted, type: 'dashed'}},
      dataZoom: [{type: 'inside', xAxisIndex: all, ...(zoom || {})}, {type: 'slider', xAxisIndex: all, height: 20, bottom: 6, borderColor: p.border, textStyle: {color: p.muted},
        labelFormatter: v => timeLabel(log, v, clock), ...(zoom || {})}],
      _height: top + 34
    };
  }, [log, selected.join(), clock, showEvents, zoom, document.documentElement.dataset.theme]);
  const raf = useRef(0);
  const events = useMemo(() => ({
    updateAxisPointer: e => {
      const x = e.axesInfo?.find(a => a.axisDim === 'x')?.value;
      if (!Number.isFinite(x)) return;
      cancelAnimationFrame(raf.current);
      raf.current = requestAnimationFrame(() => onCursor(x));
    },
    datazoom: () => {}
  }), []);
  if (!lanes.length) return <Empty icon="logs" title="Pick readings to chart">Choose a preset or tick channels on the left.</Empty>;
  return <Chart option={option} height={option._height} onEvents={events} notMerge />;
}

function CursorReadout({log, selected, colors, t, clock}) {
  if (!Number.isFinite(t)) return <p class="muted small">Move across the chart to read every value at that moment.</p>;
  return (
    <div>
      <div class="row-between small" style={{marginBottom: 6}}><b>At {timeLabel(log, t, clock)}</b><span class="muted">{fmtClock(t)} into the drive</span></div>
      <div class="cursor-readout">
        {selected.map(id => {
          const ch = log.channels.get(id);
          if (!ch) return null;
          const v = valueAt(ch, t);
          const text = !Number.isFinite(v) ? '—' : ch.kind === 'numeric' ? fmtNumber(convert(v, ch.unit), digitsFor(ch.unit, convert(v, ch.unit))) + ' ' + unitLabel(ch.unit) : ch.kind === 'state' ? (v ? 'On' : 'Off') : ch.categories[v];
          return <div style={{'--c': colors[id]}}><span class="muted">{ch.label}</span><b>{text}</b></div>;
        })}
      </div>
    </div>
  );
}

function ChannelPicker({log, selected, setSelected, colors}) {
  const [query, setQuery] = useState('');
  const groups = new Map();
  const q = query.trim().toLowerCase();
  for (const ch of log.channels.values()) {
    if (q && !(ch.label + ' ' + ch.key + ' ' + ch.source).toLowerCase().includes(q)) continue;
    const g = SOURCE_LABELS[ch.source] || ch.source;
    if (!groups.has(g)) groups.set(g, []);
    groups.get(g).push(ch);
  }
  const toggle = id => setSelected(selected.includes(id) ? selected.filter(x => x !== id) : selected.length >= MAX_LANES ? selected : [...selected, id]);
  return (
    <Card class="channel-panel" title="Channels" icon="layers" subtitle={selected.length + ' of ' + MAX_LANES + ' selected'} pad={false}>
      <div style={{padding: '0 12px 8px'}}><Search value={query} onInput={setQuery} placeholder={'Search ' + log.channels.size + ' channels'} /></div>
      <div class="channel-list">
        {[...groups].map(([g, list]) => (
          <div class="channel-group">
            <h4>{g}</h4>
            {list.sort((a, b) => a.label.localeCompare(b.label)).map(ch => {
              const on = selected.includes(ch.id);
              return (
                <button type="button" class={'channel' + (on ? ' on' : '')} onClick={() => toggle(ch.id)} aria-pressed={on} disabled={!on && selected.length >= MAX_LANES}>
                  <span class="swatch" style={on ? {background: colors[ch.id]} : null} />
                  <span class="name" title={ch.label}>{ch.label}</span>
                  <span class="u">{ch.kind === 'numeric' ? unitLabel(ch.unit) : ch.kind === 'state' ? 'on/off' : 'state'}</span>
                </button>
              );
            })}
          </div>
        ))}
      </div>
    </Card>
  );
}

const XY_PRESETS = [
  {label: 'Boost vs. RPM', x: 'ECU.rpm', y: 'ECU.boost', c: 'ECU.load'},
  {label: 'Rail pressure vs. RPM', x: 'ECU.rpm', y: 'ECU.rail', c: 'ECU.fuelQty'},
  {label: 'Air mass vs. RPM', x: 'ECU.rpm', y: 'ECU.maf', c: 'ECU.boost'},
  {label: 'Gear ratios (RPM vs. speed)', x: 'ECU.speed', y: 'ECU.rpm', c: 'TCM.gear'},
  {label: 'Turbine vs. output shaft', x: 'TCM.outputRpm', y: 'TCM.turbineRpm', c: 'TCM.gear'},
  {label: 'Converter slip vs. torque', x: 'TCM.engineTorque', y: 'TCM.converterSlip', c: 'TCM.tccActive'}
];

function XYPlot({log}) {
  const p = palette();
  const numeric = [...log.channels.values()].filter(c => c.kind !== 'state' || true).sort((a, b) => a.label.localeCompare(b.label));
  const first = XY_PRESETS.find(x => log.channels.has(x.x) && log.channels.has(x.y)) || {x: numeric[0]?.id, y: numeric[1]?.id, c: ''};
  const [sel, setSel] = useState(first);
  const X = log.channels.get(sel.x), Y = log.channels.get(sel.y), C = log.channels.get(sel.c);
  const option = useMemo(() => {
    if (!X || !Y) return null;
    const pts = [];
    const times = Y.t.length >= X.t.length ? Y.t : X.t;
    const step = Math.max(1, Math.floor(times.length / 8000));
    for (let i = 0; i < times.length; i += step) {
      const t = times[i], xv = valueAt(X, t), yv = valueAt(Y, t);
      if (!Number.isFinite(xv) || !Number.isFinite(yv)) continue;
      const cv = C ? valueAt(C, t) : 0;
      pts.push([X.kind === 'numeric' ? convert(xv, X.unit) : xv, Y.kind === 'numeric' ? convert(yv, Y.unit) : yv, C && C.kind === 'numeric' ? convert(cv, C.unit) : cv, t]);
    }
    const cvals = pts.map(q => q[2]).filter(Number.isFinite);
    const cat = C && C.kind !== 'numeric';
    return {
      ...baseOption(p), grid: {left: 60, right: C ? 90 : 20, top: 20, bottom: 50},
      tooltip: {trigger: 'item', backgroundColor: p.surface, borderColor: p.border, textStyle: {color: p.text},
        formatter: q => `${X.label}: ${fmtNumber(q.data[0], 2)}<br>${Y.label}: ${fmtNumber(q.data[1], 2)}${C ? '<br>' + C.label + ': ' + (cat ? C.categories?.[q.data[2]] ?? (q.data[2] ? 'On' : 'Off') : fmtNumber(q.data[2], 1)) : ''}<br><span style="opacity:.7">${fmtClock(q.data[3])}</span>`},
      xAxis: {type: 'value', scale: true, name: X.label + (X.unit ? ' (' + unitLabel(X.unit) + ')' : ''), nameLocation: 'middle', nameGap: 30, ...axisStyle(p),
        axisLabel: {...axisStyle(p).axisLabel, formatter: X.kind === 'category' ? v => X.categories[v] ?? '' : undefined}},
      yAxis: {type: 'value', scale: true, name: Y.label + (Y.unit ? ' (' + unitLabel(Y.unit) + ')' : ''), ...axisStyle(p),
        axisLabel: {...axisStyle(p).axisLabel, formatter: Y.kind === 'category' ? v => Y.categories[v] ?? '' : undefined}},
      visualMap: C ? (cat ? {type: 'piecewise', dimension: 2, right: 4, top: 'middle', textStyle: {color: p.muted}, pieces: (C.categories || ['Off', 'On']).map((label, i) => ({value: i, label, color: p.series[i % p.series.length]}))}
        : {type: 'continuous', dimension: 2, min: Math.min(...cvals), max: Math.max(...cvals), right: 4, top: 'middle', calculable: true, text: [C.label.slice(0, 14), ''], textStyle: {color: p.muted}, inRange: {color: ['#2f6fdf', '#2ec4d6', '#c3d14b', '#f2ab37', '#f2555e']}}) : undefined,
      dataZoom: [{type: 'inside', xAxisIndex: 0}, {type: 'inside', yAxisIndex: 0}],
      series: [{type: 'scatter', data: pts, symbolSize: 4, large: pts.length > 3000, itemStyle: {opacity: 0.6, color: C ? undefined : p.series[0]}}]
    };
  }, [sel.x, sel.y, sel.c, document.documentElement.dataset.theme]);
  const select = (key, label) => (
    <label class="field" style={{minWidth: 180, flex: 1}}>{label}
      <select class="input" value={sel[key] || ''} onChange={e => setSel({...sel, [key]: e.currentTarget.value})}>
        {key === 'c' && <option value="">None</option>}
        {numeric.map(c => <option value={c.id}>{(SOURCE_LABELS[c.source] || c.source) + ' · ' + c.label}</option>)}
      </select>
    </label>
  );
  return (
    <div class="stack">
      <div class="presets">{XY_PRESETS.filter(x => log.channels.has(x.x) && log.channels.has(x.y)).map(x => <button type="button" class={'chip' + (sel.x === x.x && sel.y === x.y ? ' on' : '')} onClick={() => setSel(x)}>{x.label}</button>)}</div>
      <div class="row" style={{alignItems: 'flex-end'}}>{select('x', 'Horizontal (X)')}{select('y', 'Vertical (Y)')}{select('c', 'Color by')}</div>
      {option ? <Chart option={option} height={440} /> : <Empty title="Choose two channels" />}
      <p class="muted small">Each dot is one moment of the drive. Tight bands mean consistent behavior; scattered dots or a second cluster can point to a fault, a sensor dropout or a different operating mode.</p>
    </div>
  );
}

function OperatingMap({log}) {
  const p = palette();
  const rpm = log.channels.get('ECU.rpm'), load = log.channels.get('ECU.load') || log.channels.get('ECU.pedal1');
  const option = useMemo(() => {
    if (!rpm || !load) return null;
    const rb = 250, lb = 10, rbins = 18, lbins = 10;
    const grid = Array.from({length: rbins * lbins}, () => 0);
    for (let t = 0; t < log.duration; t += 1) {
      const r = valueAt(rpm, t), l = valueAt(load, t);
      if (!Number.isFinite(r) || !Number.isFinite(l) || r < 300) continue;
      const i = Math.min(rbins - 1, Math.floor(r / rb)), j = Math.min(lbins - 1, Math.max(0, Math.floor(l / lb)));
      grid[i * lbins + j] += 1;
    }
    const data = [];
    grid.forEach((v, k) => v && data.push([Math.floor(k / lbins), k % lbins, v]));
    const max = Math.max(1, ...data.map(d => d[2]));
    return {
      ...baseOption(p), grid: {left: 56, right: 20, top: 16, bottom: 74},
      tooltip: {trigger: 'item', backgroundColor: p.surface, borderColor: p.border, textStyle: {color: p.text},
        formatter: q => `${q.data[0] * rb}–${(q.data[0] + 1) * rb} rpm · ${q.data[1] * lb}–${(q.data[1] + 1) * lb}% ${load.label.toLowerCase()}<br><b>${fmtDuration(q.data[2])}</b>`},
      xAxis: {type: 'category', data: Array.from({length: rbins}, (_, i) => String(i * rb)), name: 'Engine RPM', nameLocation: 'middle', nameGap: 28, ...axisStyle(p), splitArea: {show: false}},
      yAxis: {type: 'category', data: Array.from({length: lbins}, (_, i) => i * lb + '%'), name: load.label, ...axisStyle(p)},
      visualMap: {min: 0, max, orient: 'horizontal', left: 'center', bottom: 4, calculable: true, textStyle: {color: p.muted}, inRange: {color: [p.surface, '#2f6fdf', '#2ec4d6', '#f2ab37', '#f2555e']}, formatter: v => fmtDuration(v)},
      series: [{type: 'heatmap', data, itemStyle: {borderColor: p.bg, borderWidth: 1}}]
    };
  }, [log, document.documentElement.dataset.theme]);
  if (!option) return null;
  return (
    <Card title="Engine operating map" icon="grid" subtitle={'Time spent at each RPM and ' + load.label.toLowerCase()}>
      <Chart option={option} height={340} />
    </Card>
  );
}

function Statistics({log}) {
  const p = palette();
  const rows = [...log.channels.values()].filter(c => c.kind === 'numeric' && c.stats?.n).sort((a, b) => (a.source + a.label).localeCompare(b.source + b.label));
  const [pick, setPick] = useState(rows.find(r => r.id === 'ECU.coolant')?.id || rows[0]?.id);
  const [query, setQuery] = useState('');
  const ch = log.channels.get(pick);
  const hist = useMemo(() => {
    if (!ch) return null;
    const lo = convert(ch.stats.min, ch.unit), hi = convert(ch.stats.max, ch.unit);
    const bins = 24, width = (hi - lo) / bins || 1, counts = Array(bins).fill(0);
    for (let i = 0; i < ch.v.length; i++) {
      const v = convert(ch.v[i], ch.unit);
      if (!Number.isFinite(v)) continue;
      const dt = i + 1 < ch.t.length ? Math.min(60, ch.t[i + 1] - ch.t[i]) : 1;
      counts[Math.min(bins - 1, Math.floor((v - lo) / width))] += dt;
    }
    return {
      ...baseOption(p), grid: {left: 52, right: 14, top: 14, bottom: 36},
      tooltip: {...baseOption(p).tooltip, axisPointer: {type: 'shadow'}, formatter: q => `${q[0].name} ${unitLabel(ch.unit)}<br><b>${fmtDuration(q[0].value)}</b>`},
      xAxis: {type: 'category', data: counts.map((_, i) => fmtNumber(lo + (i + 0.5) * width, digitsFor(ch.unit, lo + i * width))), name: unitLabel(ch.unit), nameLocation: 'middle', nameGap: 24, ...axisStyle(p)},
      yAxis: {type: 'value', ...axisStyle(p), axisLabel: {...axisStyle(p).axisLabel, formatter: v => fmtDuration(v)}},
      series: [{type: 'bar', data: counts, barCategoryGap: '8%', itemStyle: {color: p.series[0], borderRadius: [3, 3, 0, 0]}}]
    };
  }, [pick, document.documentElement.dataset.theme]);
  const q = query.trim().toLowerCase();
  const f = (v, unit) => fmtNumber(convert(v, unit), digitsFor(unit, convert(v, unit)));
  return (
    <div class="stack">
      {ch && <Card title={'Time spent at each value · ' + ch.label} icon="logs" subtitle="Click any row below to change the reading">{hist && <Chart option={hist} height={240} />}</Card>}
      <OperatingMap log={log} />
      <Card title="Summary of every reading" icon="table" actions={<Search value={query} onInput={setQuery} placeholder="Filter" />} pad={false}>
        <div class="table-wrap" style={{maxHeight: 560}}>
          <table class="table">
            <thead><tr><th>Reading</th><th>Unit</th><th class="r">Min</th><th class="r">Average</th><th class="r">Max</th><th class="r">95th %</th><th class="r">Samples</th></tr></thead>
            <tbody>
              {rows.filter(r => !q || r.label.toLowerCase().includes(q)).map(r => (
                <tr class={'clickable'} onClick={() => setPick(r.id)} style={r.id === pick ? {background: 'var(--accent-soft)'} : null}>
                  <td><span class="muted small">{SOURCE_LABELS[r.source] || r.source} · </span>{r.label}</td>
                  <td class="muted">{unitLabel(r.unit)}</td>
                  <td class="r">{f(r.stats.min, r.unit)}</td><td class="r"><b>{f(r.stats.avg, r.unit)}</b></td><td class="r">{f(r.stats.max, r.unit)}</td>
                  <td class="r">{f(r.stats.p95, r.unit)}</td><td class="r muted">{r.stats.n.toLocaleString()}</td>
                </tr>
              ))}
            </tbody>
          </table>
        </div>
      </Card>
    </div>
  );
}

function DataTable({log, selected, clock}) {
  const [step, setStep] = useState(5);
  const [page, setPage] = useState(0);
  const chans = selected.map(id => log.channels.get(id)).filter(Boolean);
  const times = useMemo(() => { const out = []; for (let t = 0; t <= log.duration; t += step) out.push(t); return out; }, [step, log]);
  const cell = (ch, t) => {
    const v = valueAt(ch, t);
    if (!Number.isFinite(v)) return '';
    return ch.kind === 'numeric' ? fmtNumber(convert(v, ch.unit), digitsFor(ch.unit, convert(v, ch.unit))) : ch.kind === 'state' ? (v ? 'On' : 'Off') : ch.categories[v];
  };
  const exportCsv = () => {
    const head = ['elapsed_s', 'time', ...chans.map(c => c.label + (c.unit ? ' (' + unitLabel(c.unit) + ')' : ''))];
    const lines = [head.map(h => '"' + h.replace(/"/g, '""') + '"').join(',')];
    for (const t of times) lines.push([t, log.meta.started ? new Date(log.meta.started.getTime() + t * 1000).toISOString() : '', ...chans.map(c => cell(c, t).replace(/,/g, ''))].join(','));
    saveFile(log.meta.name.replace('.csv', '') + '-every-' + step + 's.csv', lines.join('\r\n') + '\r\n', 'text/csv');
  };
  const per = 200, pages = Math.ceil(times.length / per);
  if (!chans.length) return <Empty icon="table" title="Pick channels on the Charts tab first" />;
  return (
    <Card title="Readings table" icon="table" subtitle="Values held from the latest reading at each time step" actions={<>
      <Segmented size="sm" value={step} onChange={v => { setStep(v); setPage(0); }} options={[{value: 1, label: '1 s'}, {value: 5, label: '5 s'}, {value: 30, label: '30 s'}, {value: 60, label: '1 min'}]} />
      <Button size="sm" icon="download" onClick={exportCsv}>Export</Button></>} pad={false}>
      <div class="table-wrap" style={{maxHeight: 600}}>
        <table class="table">
          <thead><tr><th>Time</th>{chans.map(c => <th class="r">{c.label}{c.unit && c.kind === 'numeric' ? ' (' + unitLabel(c.unit) + ')' : ''}</th>)}</tr></thead>
          <tbody>{times.slice(page * per, page * per + per).map(t => <tr><td class="mono">{timeLabel(log, t, clock)}</td>{chans.map(c => <td class="r">{cell(c, t)}</td>)}</tr>)}</tbody>
        </table>
      </div>
      {pages > 1 && <div class="row-between" style={{padding: '10px 18px'}}><Button size="sm" icon="left" disabled={!page} onClick={() => setPage(page - 1)}>Earlier</Button><span class="muted small">Page {page + 1} of {pages}</span><Button size="sm" disabled={page >= pages - 1} onClick={() => setPage(page + 1)}>Later</Button></div>}
    </Card>
  );
}

function Events({log, onJump, clock}) {
  const [query, setQuery] = useState('');
  const q = query.trim().toLowerCase();
  const list = log.events.filter(e => !q || e.text.toLowerCase().includes(q));
  return (
    <Card title="Scanner activity during this drive" icon="clock" subtitle="Click an event to see the readings around it" actions={<Search value={query} onInput={setQuery} placeholder="Filter events" />} pad={false}>
      <div class="events">
        {list.map(e => <div class="event-row" onClick={() => onJump(e.t)}><time>{timeLabel(log, e.t, clock)}</time><span>{e.text}</span></div>)}
        {!list.length && <div class="card-body"><Empty title="No matching events" /></div>}
      </div>
    </Card>
  );
}

export function DriveView({name}) {
  const state = useDrive(name);
  const [tab, setTab] = useState('charts');
  const [selected, setSelectedRaw] = useState(() => pref('drive.channels', PRESETS[0].channels));
  const [clock, setClock] = useState(() => pref('drive.clock', true));
  const [showEvents, setShowEvents] = useState(false);
  const [cursor, setCursor] = useState(NaN);
  const [zoom, setZoom] = useState(null);
  const setSelected = s => { setSelectedRaw(s); setPref('drive.channels', s); };
  const p = palette();
  const log = state.log;
  const valid = log ? selected.filter(id => log.channels.has(id)) : [];
  const colors = Object.fromEntries(valid.map((id, i) => [id, p.series[i % p.series.length]]));
  if (state.loading) return <Card title={'Loading ' + name} icon="download" subtitle="The scanner sends the whole log once; it is then kept on this device">{state.progress !== null ? <Progress value={state.progress} /> : <Spinner label="Requesting the drive log…" />}</Card>;
  if (state.error) return <Notice tone="bad" title="Could not open this drive">{state.error}</Notice>;
  const trip = log.channels.get('trip.miles'), gal = log.channels.get('trip.gallons'), spd = log.channels.get('ECU.speed');
  const miles = trip ? trip.stats.max : NaN, gallons = gal ? gal.stats.max : NaN;
  const applyPreset = pr => setSelected(pr.channels.filter(id => log.channels.has(id)));
  const jump = t => { setZoom({startValue: Math.max(0, t - 45), endValue: Math.min(log.duration, t + 90)}); setTab('charts'); setCursor(t); };
  return (
    <div class="stack">
      <div class="page-head">
        <div>
          <p class="small muted" style={{margin: 0}}><a href="#/logs">Drive logs</a> · {name}</p>
          <h2>Drive #{log.meta.number ?? Number(name.replace(/\D/g, ''))}{log.meta.started ? ' · ' + fmtDate(log.meta.started, {year: true}) : ''}</h2>
          <p>{fmtDuration(log.duration)} · {log.channels.size} channels · {log.events.length} events · firmware {log.meta.firmware || '—'}{log.recording ? ' · still recording' : ''}</p>
        </div>
        <div class="page-actions">
          <Button icon="download" onClick={() => saveFile(name, log.text, 'text/csv')}>Raw CSV</Button>
        </div>
      </div>
      <div class="grid grid-4">
        <div class="stat"><span class="stat-label">Distance</span><span class="stat-value">{fmtNumber(miles, 2)}<small>mi</small></span><span class="stat-foot">{fmtDuration(log.duration)}</span></div>
        <div class="stat"><span class="stat-label">Fuel economy</span><span class="stat-value">{gallons > 0.02 ? fmtNumber(miles / gallons, 1) : '—'}<small>mpg</small></span><span class="stat-foot">{fmtNumber(gallons, 3)} gal (ECU estimate)</span></div>
        <div class="stat"><span class="stat-label">Speed</span><span class="stat-value">{spd ? fmtNumber(convert(spd.stats.max, spd.unit), 0) : '—'}<small>{spd ? unitLabel(spd.unit) : ''} max</small></span><span class="stat-foot">{spd ? fmtNumber(convert(spd.stats.avg, spd.unit), 1) + ' average' : ''}</span></div>
        <div class="stat"><span class="stat-label">Coolant</span>{(() => { const c = log.channels.get('ECU.coolant'); return c ? <><span class="stat-value">{fmtNumber(convert(c.stats.max, c.unit), 0)}<small>{unitLabel(c.unit)} max</small></span><span class="stat-foot">from {fmtNumber(convert(c.stats.min, c.unit), 0)} {unitLabel(c.unit)}</span></> : <span class="stat-value">—</span>; })()}</div>
      </div>
      <Tabs value={tab} onChange={setTab} tabs={[{value: 'charts', label: 'Charts', icon: 'logs'}, {value: 'xy', label: 'Compare (X-Y)', icon: 'scatter'}, {value: 'stats', label: 'Statistics', icon: 'grid'}, {value: 'wheels', label: 'Wheels', icon: 'wheel'}, {value: 'events', label: 'Events', icon: 'clock', count: log.events.length}, {value: 'table', label: 'Table', icon: 'table'}]} />
      {tab === 'charts' && (
        <div class="analyzer">
          <ChannelPicker log={log} selected={valid} setSelected={setSelected} colors={colors} />
          <div class="stack">
            <div class="presets">{PRESETS.filter(pr => pr.channels.some(id => log.channels.has(id))).map(pr => <button type="button" class="chip" onClick={() => applyPreset(pr)}><Icon name={pr.icon} size={14} />{pr.label}</button>)}</div>
            <Card pad={true} actions={null}>
              <div class="row-between" style={{marginBottom: 8}}>
                <div class="row">
                  <Toggle checked={clock} onChange={v => { setClock(v); setPref('drive.clock', v); }} label="Clock time" disabled={!log.meta.started} />
                  <Toggle checked={showEvents} onChange={setShowEvents} label="Event markers" />
                </div>
                <Button size="sm" variant="ghost" icon="refresh" onClick={() => setZoom({start: 0, end: 100})}>Reset zoom</Button>
              </div>
              <StackedChart log={log} selected={valid} colors={colors} clock={clock} showEvents={showEvents} zoom={zoom} onCursor={setCursor} />
            </Card>
            <Card title="Cursor" icon="pin"><CursorReadout log={log} selected={valid} colors={colors} t={cursor} clock={clock} /></Card>
          </div>
        </div>
      )}
      {tab === 'xy' && <Card title="Compare two readings" icon="scatter"><XYPlot log={log} /></Card>}
      {tab === 'stats' && <Statistics log={log} />}
      {tab === 'wheels' && <DriveWheels log={log} />}
      {tab === 'events' && <Events log={log} onJump={jump} clock={clock} />}
      {tab === 'table' && <DataTable log={log} selected={valid} clock={clock} />}
    </div>
  );
}
