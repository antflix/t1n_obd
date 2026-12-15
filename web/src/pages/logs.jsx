import {useEffect, useMemo, useState} from 'preact/hooks';
import {Card, Badge, Icon, Notice, Empty, Spinner, Button, Segmented, Progress} from '../ui.jsx';
import {Chart, baseOption, axisStyle, palette} from '../charts/chart.jsx';
import {useDrives} from '../lib/store.js';
import {getText} from '../lib/api.js';
import {idb} from '../lib/idb.js';
import {parseIndex} from '../lib/drivelog.js';
import {fmtDuration, fmtDate, fmtBytes, fmtNumber} from '../lib/format.js';
import {go} from '../lib/router.js';

export function useDriveIndex() {
  const [state, setState] = useState({loading: true, rows: []});
  useEffect(() => {
    let live = true;
    getText('/api/drives/file?name=index.csv', 20000)
      .then(t => { const rows = parseIndex(t); idb.set('drives:index', t); live && setState({loading: false, rows}); })
      .catch(async e => { const cached = await idb.get('drives:index'); live && setState({loading: false, rows: cached ? parseIndex(cached) : [], error: e.message, cached: !!cached}); });
    return () => { live = false; };
  }, []);
  return state;
}

function Overview({rows}) {
  const p = palette();
  const [metric, setMetric] = useState('mpg');
  const real = rows.filter(r => r.duration > 60);
  const option = useMemo(() => {
    const labels = real.map(r => r.started ? fmtDate(r.started, {time: false}) : '#' + Number(r.name.replace(/\D/g, '')));
    const val = r => metric === 'mpg' ? r.mpg : metric === 'miles' ? r.miles : metric === 'time' ? r.duration / 60 : r.maxMph;
    const unit = {mpg: 'mpg', miles: 'mi', time: 'min', speed: 'mph'}[metric];
    const avg = metric === 'mpg' ? real.reduce((a, r) => a + (r.miles || 0), 0) / Math.max(0.001, real.reduce((a, r) => a + (r.gallons || 0), 0)) : null;
    return {
      ...baseOption(p), grid: {left: 44, right: 14, top: 16, bottom: 52},
      tooltip: {...baseOption(p).tooltip, axisPointer: {type: 'shadow'}, formatter: q => {
        const r = real[q[0].dataIndex];
        return `<b>${r.started ? r.started.toLocaleString() : r.name}</b><br>${fmtNumber(r.miles, 2)} mi · ${fmtDuration(r.duration)}<br>${r.mpg ? fmtNumber(r.mpg, 1) + ' mpg' : 'mpg —'} · top ${fmtNumber(r.maxMph, 0)} mph`;
      }},
      xAxis: {type: 'category', data: labels, ...axisStyle(p), axisLabel: {...axisStyle(p).axisLabel, rotate: labels.length > 10 ? 35 : 0}},
      yAxis: {type: 'value', name: unit, ...axisStyle(p)},
      dataZoom: real.length > 24 ? [{type: 'inside', startValue: real.length - 24}] : [],
      series: [{type: 'bar', data: real.map(val), barMaxWidth: 28, itemStyle: {borderRadius: [5, 5, 0, 0], color: p.series[metric === 'mpg' ? 2 : metric === 'miles' ? 0 : metric === 'time' ? 4 : 1]},
        markLine: avg ? {symbol: 'none', label: {formatter: 'avg ' + avg.toFixed(1), color: p.muted}, lineStyle: {color: p.muted, type: 'dashed'}, data: [{yAxis: avg}]} : undefined}]
    };
  }, [rows, metric, document.documentElement.dataset.theme]);
  const scatter = useMemo(() => ({
    ...baseOption(p), grid: {left: 44, right: 14, top: 16, bottom: 40},
    tooltip: {trigger: 'item', backgroundColor: p.surface, borderColor: p.border, textStyle: {color: p.text},
      formatter: q => `${q.data[3]}<br>${q.data[0].toFixed(1)} mph average · ${q.data[1].toFixed(1)} mpg<br>${q.data[2].toFixed(1)} mi`},
    xAxis: {type: 'value', name: 'Average speed (mph)', nameLocation: 'middle', nameGap: 26, ...axisStyle(p)},
    yAxis: {type: 'value', name: 'mpg', ...axisStyle(p)},
    series: [{type: 'scatter', data: real.filter(r => r.mpg && r.miles > 0.3).map(r => [r.miles / (r.duration / 3600), r.mpg, r.miles, r.started ? r.started.toLocaleString() : r.name]),
      symbolSize: d => 8 + Math.min(18, d[2] * 2), itemStyle: {color: p.series[2], opacity: 0.8}}]
  }), [rows, document.documentElement.dataset.theme]);
  return (
    <div class="grid grid-main">
      <Card title="Drive history" icon="logs" actions={<Segmented size="sm" value={metric} onChange={setMetric} options={[{value: 'mpg', label: 'MPG'}, {value: 'miles', label: 'Miles'}, {value: 'time', label: 'Time'}, {value: 'speed', label: 'Top speed'}]} />}>
        <Chart option={option} height={260} />
      </Card>
      <Card title="Economy vs. speed" icon="scatter" subtitle="Bigger dots are longer drives">
        <Chart option={scatter} height={260} />
      </Card>
    </div>
  );
}

export function Logs() {
  const drives = useDrives();
  const index = useDriveIndex();
  const [cached, setCached] = useState(new Set());
  useEffect(() => { idb.keys().then(keys => setCached(new Set(keys.filter(k => String(k).startsWith('drive:')).map(k => String(k).split(':')[1])))); }, []);
  const d = drives.data;
  const files = new Map((d?.drives || []).map(x => [x.name, x]));
  const rows = index.rows.slice().reverse();
  for (const f of files.values()) if (!rows.some(r => r.name === f.name)) rows.unshift({name: f.name, bytes: f.bytes, started: null});
  const real = index.rows.filter(r => r.duration > 60);
  const miles = real.reduce((a, r) => a + (r.miles || 0), 0), gallons = real.reduce((a, r) => a + (r.gallons || 0), 0);
  const seconds = real.reduce((a, r) => a + (r.duration || 0), 0);
  return (
    <div class="stack">
      <div class="page-head">
        <div><h2>Drive logs</h2><p>Every drive is recorded automatically: each reading as it changes, transmission checks and the scanner's activity. Open a drive to chart and compare anything it captured.</p></div>
        <div class="page-actions">{real.length > 1 && <Button icon="layers" onClick={() => go('/logs/compare')}>Compare drives</Button>}<a class="btn btn-secondary" href="/api/drives/file?name=index.csv" download="drive-index.csv"><Icon name="download" size={16} /><span>Summary CSV</span></a></div>
      </div>
      {d?.recording && <Notice tone="ok" icon="live" title={'Recording ' + d.current}>{fmtNumber(d.rows, 0)} readings and {d.events} events so far. Open it after the drive ends for the complete log.</Notice>}
      {index.error && <Notice tone="warn" title={index.cached ? 'Showing the drive list saved on this device' : 'Drive summary unavailable'}>{index.error}</Notice>}
      <div class="grid grid-4">
        <div class="stat"><span class="stat-label"><Icon name="van" size={15} />Drives</span><span class="stat-value">{real.length}</span><span class="stat-foot">over a minute long</span></div>
        <div class="stat"><span class="stat-label"><Icon name="gauge" size={15} />Distance</span><span class="stat-value">{fmtNumber(miles, 1)}<small>mi</small></span><span class="stat-foot">{fmtDuration(seconds)} driving</span></div>
        <div class="stat"><span class="stat-label"><Icon name="leaf" size={15} />Average economy</span><span class="stat-value">{gallons > 0.05 ? fmtNumber(miles / gallons, 1) : '—'}<small>mpg</small></span><span class="stat-foot">{fmtNumber(gallons, 2)} gal used</span></div>
        <div class="stat"><span class="stat-label"><Icon name="layers" size={15} />Storage</span><span class="stat-value">{fmtBytes(d?.totalBytes)}</span>
          {d ? <><Progress value={d.totalBytes} max={d.capBytes} /><span class="stat-foot">of {fmtBytes(d.capBytes)} · oldest drives are removed when full</span></> : <span class="stat-foot">—</span>}</div>
      </div>
      {real.length > 1 && <Overview rows={index.rows} />}
      <Card title="Drives" icon="table" subtitle="Open a drive to analyze it. Drives you open are kept on this device." pad={false}>
        {index.loading && drives.loading ? <div class="card-body"><Spinner label="Loading drives…" /></div> : !rows.length ? <div class="card-body"><Empty icon="logs" title="No drives recorded yet">A log starts when the engine starts and the scanner connects.</Empty></div> : (
          <div class="table-wrap">
            <table class="table">
              <thead><tr><th>Drive</th><th>Started</th><th class="r">Time</th><th class="r">Miles</th><th class="r">MPG</th><th class="r">Top mph</th><th class="r">Size</th><th></th></tr></thead>
              <tbody>
                {rows.map(r => {
                  const onCard = files.has(r.name), here = cached.has(r.name), can = onCard || here;
                  return (
                    <tr class={can ? 'clickable' : ''} onClick={() => can && go('/logs/' + r.name)} style={can ? null : {opacity: 0.55}}>
                      <td><b>#{Number(r.name.replace(/\D/g, ''))}</b>{d?.current === r.name && <> <Badge tone="ok" dot>Recording</Badge></>}</td>
                      <td>{r.started ? fmtDate(r.started, {year: false}) : <span class="faint">—</span>}</td>
                      <td class="r">{fmtDuration(r.duration)}</td>
                      <td class="r">{fmtNumber(r.miles, 1)}</td>
                      <td class="r">{r.mpg ? fmtNumber(r.mpg, 1) : '—'}</td>
                      <td class="r">{fmtNumber(r.maxMph, 0)}</td>
                      <td class="r muted">{fmtBytes(files.get(r.name)?.bytes ?? r.bytes)}</td>
                      <td class="r">{onCard ? <Icon name="right" /> : here ? <Badge tone="info">On this device</Badge> : <Badge>Removed</Badge>}</td>
                    </tr>
                  );
                })}
              </tbody>
            </table>
          </div>
        )}
      </Card>
    </div>
  );
}
