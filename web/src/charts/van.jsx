// Overhead view of the van with each wheel coloured by how far its speed
// strays from the other three, and the start-up check shown after each
// engine start. Both mirror the scanner's own screen.
import {useMemo, useState} from 'preact/hooks';
import {Card, Badge, Icon, Empty, Spinner, Button} from '../ui.jsx';
import {Chart, baseOption, axisStyle, palette} from './chart.jsx';
import {useWheels, useStartupCheck, useTpms} from '../lib/store.js';
import {fmtPsi, tireHeadline} from '../lib/tpms.js';
import {WHEELS, WHEEL_NAMES, evaluateWheels, wheelSession, levelOf} from '../lib/wheels.js';
import {valueAt} from '../lib/drivelog.js';
import {fmtValue, fmtAgo, fmtDate} from '../lib/format.js';

const TONE = {ok: 'ok', watch: 'warn', off: 'bad', unknown: 'neutral'};
const COLOR = {ok: 'var(--ok)', watch: 'var(--warn)', off: 'var(--bad)', low: 'var(--bad)', unknown: 'var(--border-strong)'};
export const pct = v => { const t = Math.abs(v * 100).toFixed(1); return (t === '0.0' ? '±' : v > 0 ? '+' : '−') + t + '%'; };

// Wheel boxes in the drawing: [x, y] of the tyre's top-left corner.
const SPOT = {FL: [78, 78], FR: [220, 78], RL: [78, 286], RR: [220, 286]};

// wheels: [{id, label, sub, level, share, extra, extraLevel, tire, tireLevel}] in FL, FR, RL, RR order.
export function VanWheels({wheels, height = 360}) {
  return (
    <svg class="van" viewBox="0 0 320 420" style={{maxHeight: height}} role="img"
      aria-label={wheels.map(w => WHEEL_NAMES[w.id] + ' ' + w.label + (w.level !== 'unknown' && w.level !== 'ok' ? ', ' + w.level : '')).join('; ')}>
      <text class="van-dir" x="160" y="14" text-anchor="middle">FRONT</text>
      {/* body */}
      <rect class="van-body" x="96" y="30" width="128" height="370" rx="26" />
      <path class="van-glass" d="M108 70 Q160 56 212 70 L206 112 Q160 104 114 112 Z" />
      <rect class="van-roof" x="110" y="124" width="100" height="262" rx="10" />
      <line class="van-seam" x1="110" y1="250" x2="210" y2="250" />
      <rect class="van-mirror" x="84" y="104" width="12" height="8" rx="3" />
      <rect class="van-mirror" x="224" y="104" width="12" height="8" rx="3" />
      {/* axles */}
      <line class="van-axle" x1="100" y1="110" x2="220" y2="110" />
      <line class="van-axle" x1="100" y1="318" x2="220" y2="318" />
      {wheels.map(w => {
        const [x, y] = SPOT[w.id];
        const left = w.id[1] === 'L';
        const lx = left ? x - 10 : x + 32;
        const flagged = w.level === 'watch' || w.level === 'off';
        return (
          <g class={'van-wheel lvl-' + w.level}>
            {flagged && <rect class="van-halo" x={x - 7} y={y - 7} width="36" height="78" rx="12" style={{fill: COLOR[w.level], stroke: COLOR[w.level]}} />}
            <rect x={x} y={y} width="22" height="64" rx="7" style={{fill: COLOR[w.level]}} />
            <line class="van-tread" x1={x + 4} y1={y + 32} x2={x + 18} y2={y + 32} />
            <text class="van-id" x={lx} y={y + 12} text-anchor={left ? 'end' : 'start'}>{WHEEL_NAMES[w.id]}</text>
            <text class="van-speed" x={lx} y={y + 36} text-anchor={left ? 'end' : 'start'}>{w.label}<tspan class="van-unit">{w.unit ? ' ' + w.unit : ''}</tspan></text>
            {w.sub && <text class="van-share" x={lx} y={y + 54} text-anchor={left ? 'end' : 'start'} style={{fill: flagged ? COLOR[w.level] : null}}>{w.sub}</text>}
            {w.extra && <text class="van-avg" x={lx} y={y + 70} text-anchor={left ? 'end' : 'start'} style={{fill: w.extraLevel && w.extraLevel !== 'ok' ? COLOR[w.extraLevel] : null}}>{w.extra}</text>}
            {w.tire && <text class="van-tire" x={lx} y={y + 90} text-anchor={left ? 'end' : 'start'} style={{fill: w.tireLevel && w.tireLevel !== 'unknown' ? COLOR[w.tireLevel] : null}}>{w.tire}</text>}
          </g>
        );
      })}
    </svg>
  );
}

// Headline for a set of wheel results (live or replayed).
export function wheelHeadline({source = 'transmission', fresh = true, moving, turning, level, share, dead}) {
  if (source === 'none') return {title: 'No wheel speeds yet', explain: 'Wheel speeds come from the transmission once it is connected.', tone: 'neutral'};
  if (!fresh) return {title: 'Wheel speeds paused', explain: 'The scanner is reading another module. The picture updates when the transmission answers again.', tone: 'neutral'};
  if (!moving) return {title: 'Drive to compare wheels', explain: 'Above about 8 mph each wheel is compared with the one across its axle and the one on its own side.', tone: 'neutral'};
  let worst = -1;
  for (let i = 0; i < 4; i++) if ((level[i] === 'watch' || level[i] === 'off') && (worst < 0 || Math.abs(share[i]) > Math.abs(share[worst]))) worst = i;
  if (worst < 0) return {title: 'All four wheels match', tone: 'ok',
    explain: turning ? 'Turning: the outside wheels run faster, which is normal and not flagged.' : 'Each wheel is within 2% of its neighbours. Turning and drive-wheel slip are not flagged.'};
  const name = WHEEL_NAMES[WHEELS[worst]];
  return {title: dead?.[worst] ? name + ': no speed signal' : name + ' is ' + Math.round(Math.abs(share[worst]) * 100) + '% ' + (share[worst] > 0 ? 'fast' : 'slow'),
    explain: 'It differs from both the wheel across its axle and the one on its side. Check that tyre\'s size and pressure, then the wheel-speed sensor and its wiring.',
    tone: TONE[level[worst]], worst};
}

// Live wheel speeds from /api/wheels, with tire pressures once sensors are set.
export function WheelsCard({compact = false}) {
  const feed = useWheels(true);
  const tpms = useTpms(true).data;
  const d = feed.data;
  if (!d) return (
    <Card title="Wheel speeds" icon="wheel">{feed.error ? <Empty icon="wheel" title="Wheel speeds unavailable">{feed.error.message}</Empty> : <Spinner label="Reading wheel speeds…" />}</Card>
  );
  const list = d.wheels || WHEELS.map(id => ({id, value: null, kmh: null, share: 0, level: 'unknown', average: 0}));
  const live = d.fresh && d.moving;
  const head = wheelHeadline({...d, level: list.map(w => w.level), share: list.map(w => w.share), dead: list.map(w => w.dead)});
  const wheels = list.map(w => {
    const hasKmh = Number.isFinite(w.kmh);
    const f = hasKmh ? fmtValue(w.kmh, 'km/h', {digits: 0}) : fmtValue(w.value, d.unit === 'km/h' ? 'km/h' : 'rpm', {digits: 0});
    return {id: w.id, label: d.source === 'none' ? '—' : f.value, unit: d.source === 'none' ? '' : f.unit,
      level: live ? w.level : 'unknown', sub: live ? pct(w.share) : '',
      extra: d.averageReady ? 'drive avg ' + pct(w.average) : '', extraLevel: d.averageReady ? levelOf(w.average) : null,
      ...tireLine(tpms, w.id)};
  });
  const tireHead = tireHeadline(tpms);
  const tiresSet = tpms?.wheels?.some(w => w.sensor);
  return (
    <Card title="Wheel speeds" icon="wheel" subtitle={d.source === 'none' ? null : 'From the ' + (d.source === 'abs' ? 'ABS module' : 'transmission') + (Number.isFinite(d.ageMs) ? ', updated ' + fmtAgo(d.ageMs) : '')}
      actions={<Badge tone={live ? TONE[d.overall] || 'neutral' : 'neutral'} dot>{live ? (d.overall === 'ok' ? 'Matched' : d.overall === 'watch' ? 'Watch' : 'Out of line') : d.fresh ? 'Stopped' : 'Paused'}</Badge>}>
      <div class={'wheels-layout' + (compact ? ' compact' : '')}>
        <VanWheels wheels={wheels} height={compact ? 300 : 380} />
        <div class="wheels-text">
          <strong class={'text-' + head.tone}>{head.title}</strong>
          <p class="muted small">{head.explain}</p>
          <p class="faint small">{d.averageReady ? 'Drive average: ' + d.samples + ' moving readings since the engine started.' : 'The drive average builds up after about a minute of driving.'}</p>
          {tireHead && <p class={'small text-' + tireHead.tone} style={{fontWeight: 600}}>{tireHead.text}</p>}
          {tpms && (tiresSet ? <p class="faint small">Tire pressures from the Bluetooth sensors. <a href="#/system?tab=tires">Tire sensors</a></p> :
            <p class="faint small"><a href="#/system?tab=tires">Set up tire sensors</a> to show each tire's pressure here.</p>)}
        </div>
      </div>
    </Card>
  );
}

// Pressure line for one wheel; dimmed when the sensor has been quiet a while.
const TIRE_OLD_MS = 15 * 60 * 1000;
function tireLine(tpms, id) {
  const t = tpms?.wheels?.find(w => w.id === id);
  if (!t?.sensor) return {};
  return {tire: t.heard ? fmtPsi(t) : '— psi', tireLevel: t.heard && t.ageMs <= TIRE_OLD_MS ? t.level : 'unknown'};
}

// ---- drive-log replay ------------------------------------------------------
// The transmission logs each wheel in rpm; rows are taken at each new
// front-left reading, holding the other three from their latest record.
export function logWheelRows(log) {
  const ch = WHEELS.map(id => log.channels.get('TCM.wheel' + id));
  if (ch.some(c => !c || c.kind !== 'numeric')) return null;
  const speed = log.channels.get('TCM.speed');
  const rows = [];
  for (const t of ch[0].t) {
    const s = ch.map(c => valueAt(c, t));
    if (s.every(Number.isFinite)) rows.push({t, s, kmh: speed ? valueAt(speed, t) : NaN});
  }
  return rows;
}

const TCM_MIN_RPM = 100;

export function DriveWheels({log}) {
  const p = palette();
  const rows = useMemo(() => logWheelRows(log), [log]);
  const result = useMemo(() => {
    if (!rows) return null;
    const session = wheelSession(rows.map(r => r.s), TCM_MIN_RPM);
    const series = WHEELS.map(() => []);
    let turning = 0;
    for (const r of rows) {
      const e = evaluateWheels(r.s, TCM_MIN_RPM);
      if (!e.moving) continue;
      if (e.turning) turning++;
      for (let w = 0; w < 4; w++) series[w].push([+(r.t / 60).toFixed(2), e.dead[w] ? null : +(e.share[w] * 100).toFixed(2)]);
    }
    return {session, series, turning};
  }, [rows]);
  const option = useMemo(() => result && result.session.samples ? {
    ...baseOption(p), grid: {left: 44, right: 12, top: 30, bottom: 26},
    legend: {top: 0, textStyle: {color: p.muted}, icon: 'roundRect', itemWidth: 12, itemHeight: 4},
    tooltip: {...baseOption(p).tooltip, trigger: 'axis', valueFormatter: v => (Number.isFinite(v) ? (v > 0 ? '+' : '') + v.toFixed(1) + '%' : '—')},
    xAxis: {type: 'value', name: 'min', ...axisStyle(p), splitLine: {show: false}, min: 0},
    yAxis: {type: 'value', name: '%', ...axisStyle(p)},
    series: WHEELS.map((id, i) => ({name: WHEEL_NAMES[id], type: 'scatter', symbolSize: 4, data: result.series[i], itemStyle: {color: p.series[i]},
      markArea: i ? undefined : {silent: true, itemStyle: {color: p.ok, opacity: 0.07}, data: [[{yAxis: -2}, {yAxis: 2}]]}}))
  } : null, [result, document.documentElement.dataset.theme]);
  if (!rows) return <Card title="Wheel balance" icon="wheel"><Empty icon="wheel" title="No wheel speeds in this drive">The transmission's four wheel speeds were not recorded.</Empty></Card>;
  const {session} = result;
  const wheels = WHEELS.map((id, i) => ({id, label: session.samples ? pct(session.average[i]) : '—', unit: '', level: session.ready ? levelOf(session.average[i]) : 'unknown', sub: 'drive average'}));
  const head = session.ready ? wheelHeadline({moving: true, level: wheels.map(w => w.level), share: session.average}) : null;
  return (
    <Card title="Wheel balance" icon="wheel" subtitle={session.samples + ' moving readings' + (result.turning ? ', ' + result.turning + ' while turning' : '')}>
      <div class="wheels-layout">
        <VanWheels wheels={wheels} height={340} />
        <div class="wheels-text" style={{flex: 2}}>
          {head ? <><strong class={'text-' + head.tone}>{head.title.replace('All four wheels match', 'All four wheels matched')}</strong><p class="muted small">{head.explain}</p></> :
            <p class="muted small">Not enough moving readings for an average (20 needed).</p>}
          {option && <><p class="small muted" style={{margin: '10px 0 0'}}>Each wheel against its neighbours over the drive. The green band is ±2%.</p><Chart option={option} height={220} /></>}
        </div>
      </div>
    </Card>
  );
}

// ---- start-up check --------------------------------------------------------
const STATE_TONE = {pass: 'ok', warn: 'warn', fail: 'bad', skipped: 'neutral', waiting: 'info'};
const STATE_ICON = {pass: 'check', warn: 'fault', fail: 'x', skipped: 'more', waiting: 'clock'};
const STATE_LABEL = {pass: 'Pass', warn: 'Check', fail: 'Fail', skipped: 'Skipped', waiting: 'Checking'};
export const startupTone = s => STATE_TONE[s] || 'neutral';

export function startupDetail(c) {
  const n = (v, unit, digits) => { const f = fmtValue(v, unit, digits === undefined ? {} : {digits}); return f.value + (f.unit ? ' ' + f.unit : ''); };
  if (c.state === 'waiting') return 'Checking…';
  if (c.state === 'skipped') return c.note === 'moved' ? 'Not checked: the van moved before idling' : 'Not checked: no reading';
  switch (c.id) {
    case 'idle': return n(c.value, 'rpm', 0) + ' · target ' + n(c.reference, 'rpm', 0);
    case 'rail': return n(c.value, 'bar', 0) + ' · target ' + n(c.reference, 'bar', 0);
    case 'boostSensor': return n(c.value, 'hPa') + ' · barometer ' + n(c.reference, 'hPa');
    case 'air': return n(c.value, 'kg/h', 0) + ' · target ' + n(c.reference, 'kg/h', 0);
    case 'fuelSupply': return n(c.value, 'bar') + ' · ECU minimum ' + n(c.reference, 'bar');
    case 'charging': return n(c.value, 'V', 1) + (c.note === 'low' ? ' · low' : c.note === 'high' ? ' · high' : '');
    case 'sensorSupply': return n(c.value, 'V', 2) + ' · should be 5.00 V';
    case 'transmission': return c.note === 'limp' ? 'Limp mode active' : 'Answering, not in limp mode';
    case 'faults': {
      const k = Math.round(c.value || 0), s = k === 1 ? '' : 's';
      return c.note === 'unread' ? k + ' new code' + s + ' since the last start' : c.note === 'activeCodes' ? k + ' code' + s + ', at least one active' :
        c.note === 'storedCodes' ? k + ' stored code' + s + ', none active' : 'No fault codes';
    }
    default: return '';
  }
}

export function startupSummary(d) {
  if (!d?.active) return null;
  const checks = d.checks || [];
  const count = s => checks.filter(c => c.state === s).length;
  const when = d.startedEpoch ? fmtDate(new Date(d.startedEpoch * 1000)) : fmtAgo(d.startedAgoMs);
  const title = !d.finished ? 'Checking…' : d.overall === 'fail' ? 'Problem found' : d.overall === 'warn' ? 'Worth a look' : 'All clear';
  return {title, when, pass: count('pass'), warn: count('warn'), fail: count('fail'), skipped: count('skipped'), waiting: count('waiting')};
}

export function StartupList({checks}) {
  return (
    <div class="startup-list">
      {checks.map(c => (
        <div class={'startup-row tone-' + startupTone(c.state)}>
          <span class="startup-icon"><Icon name={STATE_ICON[c.state] || 'info'} size={16} /></span>
          <span class="grow"><span class="title">{c.title}</span><span class="sub">{startupDetail(c)}</span></span>
          <Badge tone={startupTone(c.state)}>{STATE_LABEL[c.state] || c.state}</Badge>
        </div>
      ))}
    </div>
  );
}

export function StartupStrip({checks}) {
  return (
    <div class="startup-strip" aria-hidden="true">
      {checks.map(c => <span class={'startup-icon tone-' + startupTone(c.state)} title={c.title + ': ' + (STATE_LABEL[c.state] || c.state)}><Icon name={STATE_ICON[c.state] || 'info'} size={15} /></span>)}
    </div>
  );
}

export function StartupCheckCard() {
  const feed = useStartupCheck();
  const [all, setAll] = useState(false);
  const d = feed.data;
  const s = startupSummary(d);
  const checks = d?.checks || [];
  const notable = checks.filter(c => c.state === 'fail' || c.state === 'warn');
  const shown = all ? checks : notable;
  const line = s && [s.pass && s.pass + ' passed', s.warn && s.warn + ' to check', s.fail && s.fail + ' failed', s.skipped && s.skipped + ' skipped', s.waiting && s.waiting + ' running'].filter(Boolean).join(' · ');
  return (
    <Card title="Start-up check" icon="shield" subtitle={s ? 'Engine started ' + s.when : 'Runs each time the engine starts'}
      actions={s && <Badge tone={!d.finished ? 'info' : startupTone(d.overall)} dot>{s.title}</Badge>}>
      {!d ? (feed.error ? <Empty icon="shield" title="Start-up check unavailable">{feed.error.message}</Empty> : <Spinner label="Loading…" />) :
        !d.active ? <Empty icon="shield" title="No start-up check yet">The scanner checks idle, fuel, air, charging, sensors, the transmission and fault codes about a minute after each engine start.</Empty> : (
          <>
            <StartupStrip checks={checks} />
            <p class="small muted" style={{margin: '8px 0 0'}}>{line}</p>
            {shown.length > 0 && <div style={{marginTop: 8}}><StartupList checks={shown} /></div>}
            <Button size="sm" variant="ghost" icon={all ? 'up' : 'down'} onClick={() => setAll(!all)} style={{marginTop: 6}}>{all ? 'Fewer details' : 'Show all ' + checks.length}</Button>
          </>
        )}
    </Card>
  );
}
