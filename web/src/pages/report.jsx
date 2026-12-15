// Vehicle health report: one printable page (Save as PDF from the print
// dialog) with fault codes, the latest start-up check, performance against
// target, wheel balance and recent drives.
import {useMemo} from 'preact/hooks';
import {Card, Badge, Notice, Empty, Spinner, Button, Icon} from '../ui.jsx';
import {useStatus, useFaults, useWarnings, useStartupCheck} from '../lib/store.js';
import {usePack} from '../lib/usepack.js';
import {enrichFault, MODULE_NAMES} from '../lib/faults.js';
import {useDriveIndex} from './logs.jsx';
import {useDrive} from './drive.jsx';
import {driveSummary, SUMMARY_ROWS} from '../lib/drivesummary.js';
import {StartupList, startupSummary, VanWheels, wheelHeadline, pct} from '../charts/van.jsx';
import {WHEELS, levelOf} from '../lib/wheels.js';
import {convert, unitLabel, fmtNumber, fmtDuration, fmtDate} from '../lib/format.js';

function Section({title, icon, children, subtitle}) {
  return <Card title={title} icon={icon} subtitle={subtitle} class="report-section">{children}</Card>;
}

function FaultSection() {
  const faults = useFaults();
  const {pack} = usePack();
  const modules = faults.data?.modules || [];
  const codes = modules.flatMap(m => m.codes.map(c => ({...enrichFault(pack, m.module, c), scanned: m.lastScanEpoch})));
  return (
    <Section title="Fault codes" icon="fault" subtitle={faults.data ? codes.length + ' stored across ' + modules.length + ' scanned module' + (modules.length === 1 ? '' : 's') : null}>
      {!faults.data ? <Spinner label="Reading fault codes…" /> : !codes.length ? <p class="report-ok"><Icon name="check" size={16} /> No fault codes stored in any scanned module.</p> : (
        <table class="table report-table">
          <thead><tr><th>Module</th><th>Code</th><th>Description</th><th>Status</th></tr></thead>
          <tbody>{codes.map(f => (
            <tr>
              <td>{MODULE_NAMES[f.module]}</td><td><b>{f.code}</b></td>
              <td>{f.title || '—'}{(f.summary || f.subLabel) && <div class="small muted">{f.summary || f.subLabel}</div>}</td>
              <td><Badge tone={f.state?.tone || 'warn'}>{f.state?.label || 'Stored'}</Badge></td>
            </tr>
          ))}</tbody>
        </table>
      )}
    </Section>
  );
}

function StartupSection() {
  const feed = useStartupCheck();
  const d = feed.data, s = startupSummary(d);
  return (
    <Section title="Start-up check" icon="shield" subtitle={s ? 'Engine started ' + s.when + ' · ' + s.title : null}>
      {!d ? <Spinner label="Loading…" /> : !d.active ? <p class="muted">No start-up check since the scanner powered up.</p> : <StartupList checks={d.checks || []} />}
    </Section>
  );
}

function WarningsSection() {
  const {data} = useWarnings();
  const list = data?.warnings || [];
  if (!list.length) return null;
  return (
    <Section title="Performance watch" icon="sparkle" subtitle="Actual vs. target, checked while driving since the scanner powered up">
      <table class="table report-table">
        <tbody>{list.map(w => <tr><td>{w.label}</td><td>{w.episodes ? w.episodes + ' episode' + (w.episodes === 1 ? '' : 's') + ', worst ' + fmtNumber(w.worstPsi, 1) + ' psi' : 'No episodes'}</td>
          <td class="r"><Badge tone={w.active ? 'bad' : w.episodes ? 'warn' : 'ok'}>{w.active ? 'Active' : w.episodes ? 'Seen' : 'OK'}</Badge></td></tr>)}</tbody>
      </table>
    </Section>
  );
}

function LastDriveSection({name}) {
  const state = useDrive(name);
  const s = useMemo(() => (state.log ? driveSummary(state.log) : null), [state.log]);
  if (!name) return null;
  if (state.loading) return <Section title="Latest drive" icon="van"><Spinner label="Loading the latest drive log…" /></Section>;
  if (state.error) return <Section title="Latest drive" icon="van"><Notice tone="warn">{state.error}</Notice></Section>;
  const val = (key, unit, digits) => {
    const v = s[key];
    if (!Number.isFinite(v)) return '—';
    if (unit === 's') return fmtDuration(v);
    if (key === 'idleShare') return fmtNumber(v * 100, 0) + '%';
    if (unit === '%') return fmtNumber(v, digits) + '%';
    return fmtNumber(convert(v, unit), digits) + ' ' + unitLabel(unit);
  };
  const w = s.wheels;
  const wheels = w ? WHEELS.map((id, i) => ({id, label: w.samples ? pct(w.average[i]) : '—', unit: '',
    level: w.ready ? levelOf(w.average[i]) : 'unknown', sub: 'average'})) : null;
  const head = w?.ready ? wheelHeadline({moving: true, level: wheels.map(x => x.level), share: w.average}) : null;
  return (
    <>
      <Section title={'Latest drive · #' + (s.number ?? '')} icon="van" subtitle={(s.started ? fmtDate(s.started, {year: true}) + ' · ' : '') + fmtDuration(s.duration)}>
        <div class="report-cols">
          <table class="table report-table">
            <tbody>{SUMMARY_ROWS.filter(([, , key]) => Number.isFinite(s[key])).map(([label, unit, key, digits]) => <tr><td>{label}</td><td class="r tnum">{val(key, unit, digits)}</td></tr>)}</tbody>
          </table>
          {s.pairs.length > 0 && (
            <table class="table report-table">
              <thead><tr><th>Actual vs. target</th><th class="r">On target</th><th class="r">Off</th></tr></thead>
              <tbody>{s.pairs.map(({pair, summary}) => (
                <tr><td>{pair.title}</td><td class="r tnum">{Math.round(summary.ok * 100)}%</td>
                  <td class={'r tnum ' + (summary.bad > 0.15 ? 'text-bad' : summary.bad > 0.05 ? 'text-warn' : '')}>{Math.round(summary.bad * 100)}%</td></tr>
              ))}</tbody>
            </table>
          )}
        </div>
      </Section>
      {wheels && (
        <Section title="Wheel balance" icon="wheel" subtitle={'Latest drive, ' + w.samples + ' moving readings'}>
          <div class="wheels-layout">
            <VanWheels wheels={wheels} height={300} />
            <div class="wheels-text">{head ? <><strong class={'text-' + head.tone}>{head.title.replace('All four wheels match', 'All four wheels matched')}</strong><p class="muted small">{head.explain}</p></> :
              <p class="muted small">Not enough moving readings for an average.</p>}</div>
          </div>
        </Section>
      )}
    </>
  );
}

function DrivesSection({rows}) {
  const recent = rows.slice(-10).reverse();
  if (!recent.length) return null;
  const real = rows;
  const miles = real.reduce((a, r) => a + (r.miles || 0), 0), gallons = real.reduce((a, r) => a + (r.gallons || 0), 0);
  return (
    <Section title="Recent drives" icon="logs" subtitle={real.length + ' drives · ' + fmtNumber(miles, 1) + ' mi · ' + (gallons > 0.05 ? fmtNumber(miles / gallons, 1) + ' mpg overall' : '')}>
      <table class="table report-table">
        <thead><tr><th>Drive</th><th>Started</th><th class="r">Time</th><th class="r">Miles</th><th class="r">MPG</th><th class="r">Top mph</th></tr></thead>
        <tbody>{recent.map(r => <tr><td>#{Number(r.name.replace(/\D/g, ''))}</td><td>{r.started ? fmtDate(r.started) : '—'}</td><td class="r">{fmtDuration(r.duration)}</td>
          <td class="r">{fmtNumber(r.miles, 1)}</td><td class="r">{r.mpg ? fmtNumber(r.mpg, 1) : '—'}</td><td class="r">{fmtNumber(r.maxMph, 0)}</td></tr>)}</tbody>
      </table>
    </Section>
  );
}

export function Report() {
  const status = useStatus();
  const index = useDriveIndex();
  const rows = index.rows.filter(r => r.duration > 60);
  const last = rows[rows.length - 1]?.name;
  const now = new Date();
  return (
    <div class="stack report">
      <div class="page-head">
        <div>
          <h2>Vehicle health report</h2>
          <p>2001–2003 Sprinter · OM612 CDI · 5-speed automatic · {now.toLocaleString(undefined, {dateStyle: 'long', timeStyle: 'short'})}{status.data?.firmware ? ' · scanner ' + status.data.firmware : ''}</p>
        </div>
        <div class="page-actions no-print">
          <Button variant="primary" icon="print" onClick={() => window.print()}>Print or save as PDF</Button>
        </div>
      </div>
      <p class="muted small no-print" style={{margin: 0}}>In the print dialog choose "Save as PDF" to keep a copy. Charts and colours print as shown.</p>
      <FaultSection />
      <StartupSection />
      <WarningsSection />
      {index.loading ? <Spinner label="Loading drives…" /> : !rows.length ? <Empty icon="logs" title="No drives recorded yet" /> : <LastDriveSection name={last} />}
      <DrivesSection rows={rows} />
      <p class="faint small report-foot">Generated by AntLink from the scanner's own records.</p>
    </div>
  );
}
