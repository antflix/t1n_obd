// Actual-vs-target chart: both lines on one axis with the gap between them
// shaded, and a deviation strip underneath coloured by how far apart they
// are (in band, close, off). Used by Live data, Trends and the sensor dialog.
import {useEffect, useMemo, useState} from 'preact/hooks';
import {Chart, baseOption, axisStyle, palette} from './chart.jsx';
import {Spinner, Notice, Empty, Segmented, Button} from '../ui.jsx';
import {client, D} from '../lib/api.js';
import {convert, unitLabel, fmtValue, saveFile} from '../lib/format.js';
import {alignPair, pairSummary} from '../lib/pairs.js';

const STATUS_TEXT = {ok: 'On target', warn: 'Close', bad: 'Off target'};

export function pairOption({rows, pair, unit, p = palette(), height = 220, compact = false, group}) {
  const u = unitLabel(unit), cv = v => convert(v, unit), dv = v => convert(v, unit, {delta: true});
  const actual = [], target = [], low = [], band = [], dev = [];
  let prev = null;
  for (const r of rows) {
    // Break the lines where the readings stopped for a while.
    if (prev !== null && r.t - prev > (pair._gapMs || 120000)) {
      const g = prev + 1;
      actual.push([g, null]); target.push([g, null]); low.push([g, null]); band.push([g, null]);
    }
    prev = r.t;
    const a = cv(r.a), t = cv(r.target);
    actual.push([r.t, Number.isFinite(a) ? a : null]);
    target.push([r.t, Number.isFinite(t) ? t : null]);
    const both = Number.isFinite(a) && Number.isFinite(t) && r.status;
    low.push([r.t, both ? Math.min(a, t) : null]);
    band.push([r.t, both ? Math.abs(a - t) : null]);
    dev.push({value: [r.t, Number.isFinite(r.dev) && r.status ? dv(r.dev) : null], itemStyle: {color: p[r.status] || p.faint}});
  }
  const strip = compact ? 46 : 64, gap = 14, top = 26, bottom = compact ? 22 : 30;
  const shade = pair.mode !== 'min'; // a minimum is a floor: the margin above it is not an error
  const mainH = Math.max(60, height - top - strip - gap - bottom);
  const tooltip = {
    ...baseOption(p).tooltip,
    formatter: params => {
      const t = params[0]?.axisValue;
      const r = rows.find(x => x.t === t);
      if (!r) return '';
      const fa = fmtValue(r.a, unit), ft = fmtValue(r.target, unit);
      const fd = Number.isFinite(r.dev) ? fmtValue(r.dev, unit, {delta: true}) : null;
      const s = r.status ? `<br><b style="color:${p[r.status]}">${STATUS_TEXT[r.status]}</b>` : '';
      return `<b>${new Date(t).toLocaleString()}</b><br>Actual <b>${fa.value}</b> ${fa.unit}<br>${pair.targetLabel || 'Target'} <b>${ft.value}</b> ${ft.unit}` +
        (fd ? `<br>Difference <b>${r.dev > 0 ? '+' : ''}${fd.value}</b> ${fd.unit}` : '') + s;
    }
  };
  return {
    ...baseOption(p),
    legend: {top: 0, right: 8, textStyle: {color: p.muted, fontSize: 11}, itemWidth: 14, itemHeight: 3, data: ['Actual', pair.targetLabel || 'Target']},
    tooltip,
    axisPointer: {link: [{xAxisIndex: 'all'}], lineStyle: {color: p.muted, type: 'dashed'}},
    grid: [{left: 52, right: 12, top, height: mainH}, {left: 52, right: 12, top: top + mainH + gap, height: strip}],
    xAxis: [
      {type: 'time', gridIndex: 0, ...axisStyle(p), axisLabel: {show: false}, splitLine: {show: false}},
      {type: 'time', gridIndex: 1, ...axisStyle(p), splitLine: {show: false}, splitNumber: compact ? 3 : 5}
    ],
    yAxis: [
      {type: 'value', gridIndex: 0, scale: true, ...axisStyle(p), splitNumber: compact ? 3 : 4, axisLabel: {...axisStyle(p).axisLabel, showMinLabel: false}},
      {type: 'value', gridIndex: 1, ...axisStyle(p), splitNumber: 1,
        axisLabel: {...axisStyle(p).axisLabel, formatter: v => (v > 0 ? '+' : '') + v.toLocaleString('en-US', {maximumFractionDigits: 1})}}
    ],
    dataZoom: compact ? [] : [{type: 'inside', xAxisIndex: [0, 1]}],
    series: [
      {type: 'line', data: low, stack: 'gap', xAxisIndex: 0, yAxisIndex: 0, symbol: 'none', lineStyle: {opacity: 0}, silent: true, connectNulls: false},
      {type: 'line', data: band, stack: 'gap', xAxisIndex: 0, yAxisIndex: 0, symbol: 'none', lineStyle: {opacity: 0}, silent: true, connectNulls: false,
        areaStyle: shade ? {color: p.warn, opacity: 0.18} : undefined},
      {type: 'line', name: pair.targetLabel || 'Target', data: target, xAxisIndex: 0, yAxisIndex: 0, symbol: 'none', connectNulls: false,
        lineStyle: {width: 1.8, type: [5, 4], color: p.text, opacity: 0.75}, itemStyle: {color: p.text}},
      {type: 'line', name: 'Actual', data: actual, xAxisIndex: 0, yAxisIndex: 0, symbol: 'none', connectNulls: false,
        lineStyle: {width: 2.2, color: p.accent}, itemStyle: {color: p.accent}},
      {type: 'bar', data: dev, xAxisIndex: 1, yAxisIndex: 1, barMaxWidth: 6, barMinWidth: 1, silent: true,
        markLine: {symbol: 'none', silent: true, label: {show: false}, lineStyle: {color: p.border, type: 'solid'}, data: [{yAxis: 0}]}}
    ]
  };
}

export function PairChart({rows, pair, unit, height = 220, compact = false, group}) {
  const p = palette();
  const option = useMemo(() => pairOption({rows, pair, unit, p, height, compact}),
    [rows, pair.key, unit, height, compact, document.documentElement.dataset.theme]);
  return <Chart option={option} height={height} group={group} />;
}

// One-line summary: how much of the time the actual stayed with its target.
export function PairSummary({rows}) {
  const s = pairSummary(rows);
  if (!s) return null;
  const pct = v => Math.round(v * 100) + '%';
  return (
    <div class="pair-summary" aria-label="Time on target">
      <div class="pair-meter">
        <span class="ok" style={{width: pct(s.ok)}} />
        <span class="warn" style={{width: pct(s.warn)}} />
        <span class="bad" style={{width: pct(s.bad)}} />
      </div>
      <span class="small muted">On target {pct(s.ok)} · close {pct(s.warn)} · off {pct(s.bad)}</span>
    </div>
  );
}

// Saved history of both readings, aligned on the scanner's records.
export function usePairHistory(module, pair, range) {
  const [state, setState] = useState({loading: true});
  useEffect(() => {
    let live = true;
    setState({loading: true});
    (async () => {
      try {
        const a = await client.history({module, id: pair.actual, range});
        const t = await client.history({module, id: pair.target, range});
        const toPts = h => (h.points || []).map(q => [q.t * 1000, q.avg]);
        // Records are saved when a value changes and every 30 min, so hold the
        // target for up to 35 min; coarser tiers use their own bucket width.
        const span = range === '1h' || range === '24h' ? 35 * 60e3 : range === '7d' ? 2 * 3600e3 : 26 * 3600e3;
        const rows = alignPair(pair, toPts(a), toPts(t), span);
        live && setState({rows, actual: a.points || [], target: t.points || [], truncated: a.truncated || t.truncated});
      } catch (e) { live && setState({error: e.message}); }
    })();
    return () => { live = false; };
  }, [module, pair.key, range]);
  return state;
}

const RANGES = [{value: '1h', label: '1 h'}, {value: '24h', label: '24 h'}, {value: '7d', label: '7 d'}, {value: '30d', label: '30 d'}, {value: 'all', label: 'All'}];

export function PairHistory({module, pair, unit, height = 280, range: fixedRange}) {
  const [own, setOwn] = useState('24h');
  const range = fixedRange || own;
  const h = usePairHistory(module, pair, range);
  const gapPair = useMemo(() => ({...pair, _gapMs: range === '1h' || range === '24h' ? 40 * 60e3 : range === '7d' ? 3 * 3600e3 : 30 * 3600e3}), [pair.key, range]);
  const csv = () => saveFile(pair.key + '-' + range + '.csv', D.exportCsv([
    {module, id: pair.actual, label: pair.title + ' actual', unit, points: h.actual},
    {module, id: pair.target, label: pair.title + ' ' + (pair.targetLabel || 'target').toLowerCase(), unit, points: h.target}]), 'text/csv');
  return (
    <div>
      {!fixedRange && (
        <div class="row-between" style={{marginBottom: 8}}>
          <Segmented size="sm" options={RANGES} value={own} onChange={setOwn} label="History range" />
          {h.rows?.length > 0 && <Button size="sm" variant="ghost" icon="download" onClick={csv}>CSV</Button>}
        </div>
      )}
      {h.loading ? <Spinner label="Reading saved history from the scanner…" /> : h.error ? <Notice tone="warn">{h.error}</Notice> :
        !h.rows.some(r => Number.isFinite(r.a)) ? <Empty icon="history" title="Nothing saved in this range" /> : (
          <>
            <PairChart rows={h.rows} pair={gapPair} unit={unit} height={height} />
            <PairSummary rows={h.rows} />
            {h.truncated && <p class="faint small">Showing the most recent 200 records in this range.</p>}
          </>
        )}
    </div>
  );
}
