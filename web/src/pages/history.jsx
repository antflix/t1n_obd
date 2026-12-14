import {useEffect, useMemo, useState} from 'preact/hooks';
import {Card, Badge, Icon, Notice, Empty, Spinner, Button, Segmented, Search, useToast} from '../ui.jsx';
import {Chart, baseOption, axisStyle, palette} from '../charts/chart.jsx';
import {client, D, api} from '../lib/api.js';
import {usePoll} from '../lib/store.js';
import {getJson} from '../lib/api.js';
import {convert, unitLabel, fmtValue, fmtBytes, fmtNumber, saveFile} from '../lib/format.js';
import {pref, setPref} from '../lib/idb.js';
import {MODULE_NAMES} from '../lib/faults.js';

const RANGES = [{value: '1h', label: '1 hour'}, {value: '24h', label: '24 hours'}, {value: '7d', label: '7 days'}, {value: '30d', label: '30 days'}, {value: 'all', label: 'All'}];
const DEFAULT = [{module: 0, id: 'coolant'}, {module: 0, id: 'battery'}, {module: 2, id: 'temp'}];

function TrendChart({series, group, range}) {
  const p = palette();
  const option = useMemo(() => {
    const pts = series.points;
    const line = [], low = [], band = [];
    for (const seg of D.splitGaps(pts)) {
      for (const q of seg) { const t = q.t * 1000; line.push(seg.length === 1 ? {value: [t, convert(q.avg, series.unit)], symbol: 'circle', symbolSize: 5} : [t, convert(q.avg, series.unit)]); low.push([t, convert(q.min, series.unit)]); band.push([t, convert(q.max, series.unit) - convert(q.min, series.unit)]); }
      const gap = seg[seg.length - 1].t * 1000 + 1; line.push([gap, null]); low.push([gap, null]); band.push([gap, null]);
    }
    return {
      ...baseOption(p), grid: {left: 54, right: 14, top: 10, bottom: 26},
      tooltip: {...baseOption(p).tooltip, formatter: params => {
        const t = params[0]?.axisValue, q = pts.find(x => x.t * 1000 === t);
        if (!q) return '';
        const f = v => fmtValue(v, series.unit);
        return `<b>${new Date(t).toLocaleString()}</b><br>Average <b>${f(q.avg).value}</b> ${f(q.avg).unit}<br>Low ${f(q.min).value} · High ${f(q.max).value}<br><span style="opacity:.7">${q.count} samples</span>`;
      }},
      xAxis: {type: 'time', ...axisStyle(p), splitLine: {show: false}},
      yAxis: {type: 'value', scale: true, ...axisStyle(p)},
      dataZoom: [{type: 'inside'}],
      series: [
        {type: 'line', data: low, stack: 'b', lineStyle: {opacity: 0}, symbol: 'none', silent: true},
        {type: 'line', data: band, stack: 'b', lineStyle: {opacity: 0}, symbol: 'none', areaStyle: {color: series.color, opacity: 0.18}, silent: true},
        {type: 'line', data: line, symbol: pts.length < 40 ? 'circle' : 'none', symbolSize: 4, connectNulls: false, lineStyle: {width: 2, color: series.color}, itemStyle: {color: series.color}}
      ]
    };
  }, [series.points, range, document.documentElement.dataset.theme]);
  return <Chart option={option} height={200} group={group} />;
}

function useClockStatus() {
  return usePoll('history-status', () => getJson('/api/history/status', 8000), 30000);
}

export function History() {
  const status = useClockStatus();
  const toast = useToast();
  const [range, setRange] = useState(() => pref('trend.range', '7d'));
  const [picked, setPicked] = useState(() => pref('trend.picked', DEFAULT));
  const [catalog, setCatalog] = useState({});
  const [data, setData] = useState({});
  const [picker, setPicker] = useState(false);
  const [query, setQuery] = useState('');
  const p = palette();
  useEffect(() => { setPref('trend.range', range); setPref('trend.picked', picked); }, [range, picked]);
  useEffect(() => {
    let live = true;
    (async () => {
      for (const m of [0, 2, 1, 3, 4, 5]) {
        if (!live) return;
        try { const r = await client.latest(m); live && setCatalog(c => ({...c, [m]: r.items})); }
        catch { live && setCatalog(c => ({...c, [m]: []})); }
      }
    })();
    return () => { live = false; };
  }, []);
  useEffect(() => {
    let live = true;
    setData({});
    (async () => {
      for (const s of picked) {
        const key = s.module + ':' + s.id;
        try { const h = await client.history({module: s.module, id: s.id, range}); live && setData(d => ({...d, [key]: {points: h.points, truncated: h.truncated}})); }
        catch (e) { live && setData(d => ({...d, [key]: {error: e.message}})); }
      }
    })();
    return () => { live = false; };
  }, [range, picked.map(s => s.module + ':' + s.id).join()]);
  const meta = (s) => (catalog[s.module] || []).find(i => i.id === s.id) || D.metricCatalog[s.module]?.find(i => i.id === s.id) || {label: s.id, unit: ''};
  const toggle = (module, id) => {
    const has = picked.some(s => s.module === module && s.id === id);
    setPicked(has ? picked.filter(s => !(s.module === module && s.id === id)) : [...picked, {module, id}].slice(-8));
  };
  const exportAll = () => {
    const series = picked.map(s => ({module: s.module, id: s.id, label: meta(s).label, unit: meta(s).unit, points: data[s.module + ':' + s.id]?.points || []})).filter(s => s.points.length);
    saveFile('antlink-trends-' + range + '.csv', D.exportCsv(series), 'text/csv');
  };
  const st = status.data;
  const q = query.trim().toLowerCase();
  return (
    <div class="stack">
      <div class="page-head">
        <div><h2>Trends</h2><p>Readings saved on the scanner over days and weeks: the line is the average, the shaded band is the low-to-high range. Spot slow changes like a weakening battery or a cooling system running warmer.</p></div>
        <div class="page-actions">
          <Segmented options={RANGES} value={range} onChange={setRange} label="Range" />
          <Button icon="layers" variant="primary" onClick={() => setPicker(!picker)}>{picker ? 'Done' : 'Choose readings'}</Button>
          <Button icon="download" onClick={exportAll}>CSV</Button>
        </div>
      </div>
      {st && !st.clock?.valid && <Notice tone="warn" title="The scanner's clock is not set" action={<Button size="sm" onClick={async () => { try { await api.syncClock(); toast('Scanner clock set from this device', 'ok'); status.refresh(); } catch (e) { toast(e.message, 'bad'); } }}>Set from this device</Button>}>Saved readings need the time of day. Set it once from this phone or computer.</Notice>}
      {picker && (
        <Card title="Choose up to 8 readings" icon="layers" actions={<Search value={query} onInput={setQuery} placeholder="Filter" />}>
          {[0, 2, 1, 3, 4, 5].map(m => {
            const items = (catalog[m] || []).filter(i => !q || i.label.toLowerCase().includes(q));
            if (!items.length) return null;
            return (
              <div style={{marginBottom: 14}}>
                <h3 class="small muted" style={{textTransform: 'uppercase', letterSpacing: '.05em', marginBottom: 8}}>{MODULE_NAMES[m]}</h3>
                <div class="presets">{items.map(i => { const on = picked.some(s => s.module === m && s.id === i.id); return <button type="button" class={'chip' + (on ? ' on' : '')} onClick={() => toggle(m, i.id)}>{i.label}</button>; })}</div>
              </div>
            );
          })}
          {!Object.values(catalog).some(l => l.length) && <Spinner label="Loading saved readings…" />}
        </Card>
      )}
      {!picked.length ? <Card><Empty icon="history" title="No readings selected" action={<Button variant="primary" onClick={() => setPicker(true)}>Choose readings</Button>} /></Card> : (
        <div class="grid grid-2">
          {picked.map((s, i) => {
            const m = meta(s), d = data[s.module + ':' + s.id];
            const color = p.series[i % p.series.length];
            const pts = d?.points || [];
            const last = pts[pts.length - 1];
            return (
              <Card title={m.label} subtitle={MODULE_NAMES[s.module] + (last ? ' · latest ' + fmtValue(last.avg, m.unit).value + ' ' + unitLabel(m.unit) : '')} actions={<Button size="sm" variant="ghost" icon="x" aria-label={'Remove ' + m.label} onClick={() => toggle(s.module, s.id)} />}>
                {!d ? <Spinner label="Reading from the scanner…" /> : d.error ? <Notice tone="warn">{d.error}</Notice> : !pts.length ? <Empty icon="history" title="Nothing saved in this range" /> :
                  <TrendChart series={{points: pts, unit: m.unit, color}} group="trends" range={range} />}
                {d?.truncated && <p class="faint small">Showing the most recent 200 records in this range.</p>}
              </Card>
            );
          })}
        </div>
      )}
      {st && (
        <p class="faint small">Storage: {fmtBytes(st.usedBytes)} of {fmtBytes(st.capacityBytes)} · {(st.tiers || []).map(t => t.name + ' ' + fmtNumber(t.records, 0)).join(' · ')} records · a reading is saved when it changes (at most every {st.recording?.minimumChangeSeconds} s) and every {Math.round((st.recording?.heartbeatSeconds || 0) / 60)} min.</p>
      )}
    </div>
  );
}
