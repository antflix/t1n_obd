import {useEffect, useMemo, useState} from 'preact/hooks';
import {Card, Badge, Icon, Notice, Empty, Spinner, Button, Modal, Progress, Segmented, useToast} from '../ui.jsx';
import {Chart, baseOption, axisStyle, palette} from '../charts/chart.jsx';
import {useFaults, useMonitor} from '../lib/store.js';
import {client, D} from '../lib/api.js';
import {usePack} from '../lib/usepack.js';
import {enrichFault, relatedMetrics, searchUrl, MODULE_NAMES, MODULE_DETAIL, EVENT_LABELS, EVENT_TONE} from '../lib/faults.js';
import {fmtDate, fmtAgo} from '../lib/format.js';
import {humanize} from '../lib/drivelog.js';
import {go} from '../lib/router.js';

export function guideLink(f, procedure) {
  const q = new URLSearchParams();
  if (procedure !== undefined) q.set('p', procedure);
  if (f.subFault?.state === 'known' && Number.isInteger(f.subFault.value)) { q.set('s', f.subFault.value); q.set('k', f.subFault.kind); }
  return '#/guide/' + f.family + '/' + encodeURIComponent(f.code) + (q.toString() ? '?' + q : '');
}

function FaultCard({f, open, onToggle}) {
  const related = relatedMetrics(f.family, f.title, ...f.details, ...(f.guides.entries || []).map(g => g.variant));
  const guideCount = f.guides.entries.length;
  return (
    <article class="fault-card" id={'fault-' + f.module + '-' + f.code}>
      <div class="fault-head" role="button" tabIndex={0} aria-expanded={open} onClick={onToggle} onKeyDown={e => (e.key === 'Enter' || e.key === ' ') && (e.preventDefault(), onToggle())}>
        <span class={'code tone-' + (f.state?.tone || 'warn')}>{f.code}</span>
        <div class="fault-title">
          <strong>{f.title || 'Loading description…'}</strong>
          <span>{f.summary || f.subLabel}</span>
        </div>
        <div class="row" style={{gap: 6}}>
          {f.notificationId ? <Badge tone="info">New</Badge> : null}
          {f.state && <Badge tone={f.state.tone}>{f.state.label}</Badge>}
          <Icon name={open ? 'up' : 'down'} />
        </div>
      </div>
      {open && (
        <div class="fault-body">
          <div class="grid grid-2" style={{gap: 18}}>
            <div>
              <h4>What the computer reported</h4>
              {f.details.length ? <ul style={{margin: 0, paddingLeft: 18}}>{f.details.map(d => <li>{d}</li>)}</ul> : <p class="muted">{!f.libraryLoaded ? 'Loading the fault library…' : f.unmatched ? 'The fault library has no description for this failure type.' : f.known ? 'The failure type has not been read yet, so the exact cause is not narrowed down.' : 'This code is not in the reference catalog for ' + f.familyLabel + '.'}</p>}
              {f.meaning && <><h4 style={{marginTop: 14}}>What it means</h4><p>{f.meaning}</p></>}
              {f.notes.map(n => <p class="muted small" style={{marginTop: 6}}>{n}</p>)}
              {f.state && <p class="small muted" style={{marginTop: 8}}><Icon name="info" size={14} class="inline" /> {f.state.detail}.</p>}
            </div>
            <div>
              <h4>Next steps</h4>
              <div class="row" style={{gap: 8}}>
                {guideCount > 0 ? <Button variant="primary" icon="wrench" onClick={() => { location.hash = guideLink(f, guideCount === 1 ? f.guides.entries[0].procedure : undefined); }}>
                  {guideCount === 1 ? 'Start troubleshooting' : 'Troubleshoot (' + guideCount + ' procedures)'}</Button>
                  : !f.libraryLoaded ? <Badge>Loading procedures…</Badge> : <Badge>No factory procedure for this failure</Badge>}
                <a class="btn btn-secondary" href={searchUrl(f)} target="_blank" rel="noopener noreferrer"><Icon name="search" size={16} /><span>Search the web</span></a>
                <Button variant="ghost" icon="book" onClick={() => go('/library/' + f.family + '/' + encodeURIComponent(f.code))}>Reference</Button>
              </div>
              {f.guides.matched && f.guides.all?.length > guideCount && <p class="small muted" style={{marginTop: 8}}>{f.guides.all.length - guideCount} other procedure{f.guides.all.length - guideCount === 1 ? '' : 's'} for {f.code} cover different failure types.</p>}
              {related.length > 0 && (
                <>
                  <h4>Readings to check</h4>
                  <div class="row" style={{gap: 6}}>{related.map(r => <a class="chip" href={'#/live/' + f.module}>{humanize(r.id)}{r.role === 'primary' && <Badge tone="info">key</Badge>}</a>)}</div>
                </>
              )}
            </div>
          </div>
          {f.module === 2 && <div class="freeze" dangerouslySetInnerHTML={{__html: D.freezeFrameHtml(f)}} />}
          <details>
            <summary class="small muted" style={{cursor: 'pointer'}}>Technical details</summary>
            <p class="small muted mono" style={{marginTop: 8}}>{f.subLabel} · raw status 0x{f.rawStatus} · raw code {f.rawCode} · {f.familyLabel}</p>
          </details>
        </div>
      )}
    </article>
  );
}

function ClearDialog({open, onClose, onDone, clear}) {
  const [checks, setChecks] = useState({parked: false, engine: false, ignition: false, recorded: false});
  const [state, setState] = useState({busy: false, message: ''});
  const ready = Object.values(checks).every(Boolean);
  const run = async () => {
    setState({busy: true, message: 'Sending one clear command to the engine computer…'});
    try {
      const r = await client.clearEngineFaults({onProgress: message => setState({busy: true, message})});
      setState({busy: false, message: r.message, done: true, verified: r.verified});
      onDone();
    } catch (e) { setState({busy: false, message: 'Not cleared: ' + e.message, error: true}); }
  };
  const box = (key, label) => <label class="check"><input type="checkbox" checked={checks[key]} disabled={state.busy || state.done} onChange={e => setChecks({...checks, [key]: e.currentTarget.checked})} /><span>{label}</span></label>;
  return (
    <Modal open={open} onClose={state.busy ? null : onClose} title="Clear engine codes" tone="bad" footer={state.done ? <Button variant="primary" onClick={onClose}>Done</Button> : <>
      <Button onClick={onClose} disabled={state.busy}>Cancel</Button>
      <Button variant="danger" disabled={!ready || state.busy || !clear?.available} onClick={run}>{state.busy ? 'Clearing…' : 'Clear engine codes'}</Button></>}>
      <Notice tone="warn" title="This erases diagnostic evidence">Stored codes and their freeze-frame data are deleted from the engine computer. Codes come back if the fault is still there. Only the engine is cleared; transmission and other modules are not.</Notice>
      <div class="stack" style={{gap: 10, margin: '16px 0'}}>
        {box('parked', 'The van is parked with the parking brake set')}
        {box('engine', 'The engine is OFF')}
        {box('ignition', 'The ignition is ON (key in RUN)')}
        {box('recorded', 'I have written down or exported the current codes')}
      </div>
      {!clear?.available && <Notice tone="info">{clear?.reason || 'Clearing is unavailable right now.'}</Notice>}
      {state.message && <Notice tone={state.error ? 'bad' : state.done ? (state.verified ? 'ok' : 'info') : 'info'}>{state.busy && <Progress value={0.5} />}{state.message}</Notice>}
    </Modal>
  );
}

const EVENT_COLOR = p => ({BASELINE: p.accent, NEW: p.bad, STATUS_CHANGED: p.warn, NOT_REPORTED: p.ok, SUBFAULT_CHANGED: '#a77bf3'});
// Same-moment events of different kinds sit slightly apart so neither hides.
const EVENT_OFFSET = {BASELINE: 0, NEW: 0, STATUS_CHANGED: -5, NOT_REPORTED: 0, SUBFAULT_CHANGED: 5};

function EventsChart({events}) {
  const p = palette();
  const narrow = window.innerWidth < 640;
  const codes = [...new Set(events.map(e => MODULE_NAMES[e.module] + ' ' + e.fault.code))];
  const present = Object.keys(EVENT_LABELS).filter(type => events.some(e => e.type === type && e.epoch));
  const colors = EVENT_COLOR(p);
  const option = useMemo(() => ({
    ...baseOption(p),
    // Legend on top (only the kinds that occur); the y labels size the left margin.
    legend: {top: 0, left: 0, itemWidth: 10, itemHeight: 10, itemGap: 14, icon: 'circle', textStyle: {color: p.muted, fontSize: 12}},
    grid: {left: 4, right: 14, top: narrow && present.length > 2 ? 50 : 30, bottom: 6, containLabel: true},
    tooltip: {trigger: 'item', backgroundColor: p.surface, borderColor: p.border, textStyle: {color: p.text},
      formatter: q => `<b>${q.data.label}</b><br>${EVENT_LABELS[q.data.type] || q.data.type}<br>${new Date(q.data.value[0]).toLocaleString()}`},
    xAxis: {type: 'time', ...axisStyle(p), splitNumber: narrow ? 3 : 6,
      axisLabel: {...axisStyle(p).axisLabel, formatter: {year: '{yyyy}', month: '{MMM} {d}', day: '{MMM} {d}', hour: '{h}:{mm} {A}', minute: '{h}:{mm} {A}'}}},
    yAxis: {type: 'category', data: codes, ...axisStyle(p), axisLabel: {...axisStyle(p).axisLabel, hideOverlap: false}, splitLine: {show: true, lineStyle: {color: p.grid}}},
    dataZoom: [{type: 'inside'}],
    series: present.map(type => ({
      name: EVENT_LABELS[type], type: 'scatter', symbolSize: 13, symbolOffset: [0, EVENT_OFFSET[type]],
      itemStyle: {color: colors[type], borderColor: p.bg, borderWidth: 2},
      data: events.filter(e => e.type === type && e.epoch).map(e => ({value: [e.epoch * 1000, MODULE_NAMES[e.module] + ' ' + e.fault.code], label: MODULE_NAMES[e.module] + ' ' + e.fault.code, type}))
    }))
  }), [events.length, narrow, document.documentElement.dataset.theme]);
  return <Chart option={option} height={Math.max(190, codes.length * 40 + (narrow ? 80 : 60))} />;
}

export function Faults({focus}) {
  const faults = useFaults();
  const monitor = useMonitor();
  const {pack, error: packError, progress} = usePack();
  const toast = useToast();
  const [open, setOpen] = useState(() => new Set(focus ? [focus.module + ':' + focus.code] : []));
  const [clearOpen, setClearOpen] = useState(false);
  const [eventView, setEventView] = useState('chart');
  const data = faults.data;
  useEffect(() => {
    if (focus) setTimeout(() => document.getElementById('fault-' + focus.module + '-' + focus.code)?.scrollIntoView({behavior: 'smooth', block: 'center'}), 200);
  }, [focus?.code, !!data]);
  // Arriving from a "new fault" link opens that code, which marks it read.
  useEffect(() => {
    if (!focus || !data) return;
    const n = (data.notifications || []).find(x => x.module === focus.module && x.fault.code === focus.code);
    if (n) client.acknowledgeFault(n.id).then(() => faults.refresh()).catch(() => {});
  }, [focus?.module, focus?.code, !!data]);
  const toggle = (f) => {
    const key = f.module + ':' + f.code, next = new Set(open);
    if (next.has(key)) next.delete(key); else {
      next.add(key);
      if (f.notificationId) client.acknowledgeFault(f.notificationId).then(() => faults.refresh()).catch(() => {});
    }
    setOpen(next);
  };
  const scanned = (monitor.data?.modules || []).filter(m => m.dtcSupported);
  const modules = data?.modules || [];
  const events = (data?.events || []).slice().sort((a, b) => b.epoch - a.epoch);
  const total = modules.reduce((n, m) => n + m.codes.length, 0);
  const unread = data?.notifications || [];
  const current = new Set(modules.flatMap(m => m.codes.map(c => m.module + ':' + c.code)));
  const gone = unread.filter(n => !current.has(n.module + ':' + n.fault.code));
  const [marking, setMarking] = useState(false);
  const markAll = async () => {
    setMarking(true);
    try { for (const n of unread) await client.acknowledgeFault(n.id); toast('Marked ' + unread.length + ' new code' + (unread.length === 1 ? '' : 's') + ' as read', 'ok'); }
    catch (e) { toast('Could not mark as read: ' + e.message, 'bad'); }
    finally { setMarking(false); faults.refresh(); }
  };
  const exportCodes = () => {
    const lines = ['module,code,description,failure_type,status,last_scan_utc'];
    for (const m of modules) for (const c of m.codes) {
      const f = enrichFault(pack, m.module, c);
      lines.push([MODULE_NAMES[m.module], f.code, f.title, f.details.join(' / ') || f.subLabel, f.state?.label || '', m.lastScanEpoch ? new Date(m.lastScanEpoch * 1000).toISOString() : ''].map(v => '"' + String(v).replace(/"/g, '""') + '"').join(','));
    }
    const blob = new Blob([lines.join('\r\n') + '\r\n'], {type: 'text/csv'});
    const a = document.createElement('a'); a.href = URL.createObjectURL(blob); a.download = 'antlink-fault-codes.csv'; a.click();
  };
  return (
    <div class="stack">
      <div class="page-head">
        <div>
          <h2>Fault codes</h2>
          <p>The scanner reads fault memory automatically whenever it connects. Open a code for what it means and how to fix it.</p>
        </div>
        <div class="page-actions">
          {unread.length > 0 && <Button icon="check" onClick={markAll} disabled={marking}>{marking ? 'Marking…' : 'Mark ' + unread.length + ' as read'}</Button>}
          <Button icon="download" onClick={exportCodes} disabled={!total}>Export</Button>
          <Button icon="refresh" onClick={() => faults.refresh()}>Refresh</Button>
          <Button variant="danger" icon="trash" onClick={() => setClearOpen(true)} disabled={!modules.some(m => m.module === 0)}>Clear engine codes</Button>
        </div>
      </div>
      {packError && <Notice tone="warn" title="Fault descriptions unavailable">{packError.message}. Codes are still shown.</Notice>}
      {progress !== null && !pack && <Notice icon="download" title="Downloading the fault library (one time)"><Progress value={progress} /></Notice>}
      {faults.loading ? <Spinner label="Reading fault memory…" /> : faults.error && !data ? <Notice tone="bad" title="Fault scan results unavailable">{faults.error.message}</Notice> : (
        <>
          {data?.error && <Notice tone="warn">{data.error}</Notice>}
          <div class="grid grid-4">
            <div class="stat"><span class="stat-label">Codes stored</span><span class="stat-value">{total}</span><span class="stat-foot">{modules.length} module{modules.length === 1 ? '' : 's'} scanned</span></div>
            {scanned.slice(0, 3).map(m => (
              <div class="stat"><span class="stat-label">{MODULE_NAMES[m.id]}</span><span class="stat-value">{m.dtcCount ?? 0}<small>codes</small></span>
                <span class="stat-foot">{m.dtcLastEpoch ? 'Scanned ' + fmtDate(new Date(m.dtcLastEpoch * 1000)) : m.dtcBaseline ? 'Scanned' : 'Not scanned yet'}</span></div>
            ))}
          </div>
          {gone.length > 0 && (
            <Card title="New since you last looked" icon="bell" subtitle="Found by the scanner, then gone by the latest scan: an intermittent fault worth checking even though it is not stored now.">
              <div class="stack" style={{gap: 10}}>
                {gone.map(n => { const f = {...enrichFault(pack, n.module, {...n.fault, notificationId: n.id}), module: n.module, state: {tone: 'neutral', label: 'Not in latest scan', detail: 'The latest scan of this module did not report this code'}};
                  return <FaultCard f={f} open={open.has(n.module + ':' + n.fault.code)} onToggle={() => toggle(f)} />; })}
              </div>
            </Card>
          )}
          {!total ? <Card><Empty icon="check" title="No fault codes stored">The most recent scans of every supported module came back clean.</Empty></Card> :
            modules.filter(m => m.codes.length).map(m => (
              <Card title={MODULE_NAMES[m.module] + ' · ' + MODULE_DETAIL[m.module]} icon="chip" subtitle={'Last scan ' + (m.lastScanEpoch ? fmtDate(new Date(m.lastScanEpoch * 1000)) + ' (' + fmtAgo(Date.now() - m.lastScanEpoch * 1000) + ')' : 'time unknown')}>
                <div class="stack" style={{gap: 10}}>
                  {m.codes.map(c => { const f = enrichFault(pack, m.module, c); return <FaultCard f={f} open={open.has(m.module + ':' + c.code)} onToggle={() => toggle(f)} />; })}
                </div>
              </Card>
            ))}
          {events.length > 0 && (
            <Card title="Code history" icon="history" subtitle="When codes appeared, changed or went away" actions={<Segmented size="sm" options={[{value: 'chart', label: 'Timeline'}, {value: 'list', label: 'List'}]} value={eventView} onChange={setEventView} />}>
              {eventView === 'chart' ? <EventsChart events={events} pack={pack} /> : (
                <div class="timeline">
                  {events.slice(0, 80).map(e => {
                    const f = enrichFault(pack, e.module, e.fault);
                    return (
                      <div class={'tl-item tone-' + EVENT_TONE[e.type]}>
                        <div class="tl-time">{e.epoch ? fmtDate(new Date(e.epoch * 1000), {year: true}) : 'Time unknown'}</div>
                        <div><b class="mono">{f.code}</b> · {EVENT_LABELS[e.type] || e.type} · <span class="muted">{MODULE_NAMES[e.module]}{f.title ? ' — ' + f.title : ''}</span></div>
                      </div>
                    );
                  })}
                </div>
              )}
            </Card>
          )}
        </>
      )}
      <ClearDialog open={clearOpen} clear={data?.clear} onClose={() => setClearOpen(false)} onDone={() => { faults.refresh(); toast('Engine clear finished. Check the result above.', 'info'); }} />
    </div>
  );
}
