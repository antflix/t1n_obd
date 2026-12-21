import {useEffect, useMemo, useRef, useState} from 'preact/hooks';
import {Card, Badge, Icon, Notice, Empty, Spinner, Button, Segmented, Toggle, KeyValue, Tabs, Progress, Modal, useToast} from '../ui.jsx';
import {api, getJson, getText, uploadFirmware} from '../lib/api.js';
import {usePoll, useStatus, useMonitor, useAlerts, useTpms} from '../lib/store.js';
import {TIRE_WHEELS, TIRE_TONE, parseSensorId, formatSensorId, sameSensor, fmtF} from '../lib/tpms.js';
import {fmtBytes, fmtDuration, fmtAgo, fmtValue, fmtNumber, saveFile} from '../lib/format.js';
import {pref, setPref, idb} from '../lib/idb.js';
import {audioSettings, audioSaveFields, requestAudio} from '../../../firmware/sdcard/audible-alerts.js';

const TABS = [
  {value: 'overview', label: 'Overview', icon: 'chip'},
  {value: 'network', label: 'Wi-Fi', icon: 'wifi'},
  {value: 'tires', label: 'Tire sensors', icon: 'wheel'},
  {value: 'storage', label: 'Storage', icon: 'layers'},
  {value: 'alerts', label: 'Alerts & sound', icon: 'bell'},
  {value: 'logs', label: 'Scanner logs', icon: 'logs'},
  {value: 'update', label: 'Firmware', icon: 'upload'},
  {value: 'app', label: 'App & install', icon: 'settings'}
];

const RESET = {1: 'Power on', 3: 'Software restart', 4: 'Crash (exception)', 5: 'Deep sleep wake', 7: 'Watchdog', 8: 'Watchdog', 9: 'Watchdog', 12: 'Software restart', 15: 'Brownout'};

function Overview() {
  const status = useStatus();
  const monitor = useMonitor();
  const display = usePoll('display', () => getJson('/api/display/status', 8000), 30000);
  const relay = usePoll('relay', () => getJson('/api/relay/status', 8000), 15000);
  const lines = usePoll('lines', () => getJson('/api/hardware/lines', 8000), 15000);
  const s = status.data, m = monitor.data;
  if (!s) return status.error ? <Notice tone="bad">{status.error.message}</Notice> : <Spinner label="Reading scanner status…" />;
  const heapPct = s.freeHeap && s.maxAllocHeap ? s.minFreeHeap / s.freeHeap : 0;
  return (
    <div class="stack">
      <div class="grid grid-4">
        <div class="stat"><span class="stat-label"><Icon name="chip" size={15} />Firmware</span><span class="stat-value" style={{fontSize: 17, wordBreak: 'break-all'}}>{s.firmware}</span></div>
        <div class="stat"><span class="stat-label"><Icon name="clock" size={15} />Running for</span><span class="stat-value">{fmtDuration(s.uptimeMs / 1000)}</span><span class="stat-foot">Last start: {RESET[s.resetReasonCode] || 'code ' + s.resetReasonCode}</span></div>
        <div class="stat"><span class="stat-label"><Icon name="layers" size={15} />Free memory</span><span class="stat-value">{fmtBytes(s.freeHeap)}</span><span class="stat-foot">Lowest {fmtBytes(s.minFreeHeap)} · largest block {fmtBytes(s.maxAllocHeap)}</span></div>
        <div class="stat"><span class="stat-label"><Icon name="link" size={15} />Vehicle link</span><span class="stat-value" style={{fontSize: 17}}>{s.connected ? 'Connected' : s.busy ? 'Connecting' : 'Not responding'}</span><span class="stat-foot">{s.module} · pin {s.obdPin}</span></div>
      </div>
      {!s.connected && s.status && <Notice tone="warn" title={s.status}>{s.error || 'The scanner retries automatically. Key on (or engine running) and check the OBD plug.'}</Notice>}
      <div class="grid grid-2">
        <Card title="Automatic monitoring" icon="shield" subtitle="The scanner visits each module in turn, reads codes and saves readings.">
          {m ? (
            <div class="table-wrap"><table class="table">
              <thead><tr><th>Module</th><th>Codes</th><th>Last scan</th><th class="r">Connects</th><th class="r">Failures</th></tr></thead>
              <tbody>{m.modules.map(x => (
                <tr><td>{x.name}</td><td>{x.dtcSupported ? (x.dtcBaseline ? <Badge tone={x.dtcCount ? 'warn' : 'ok'}>{x.dtcCount}</Badge> : <span class="muted">pending</span>) : <span class="faint">n/a</span>}</td>
                  <td class="muted">{x.dtcLastEpoch ? new Date(x.dtcLastEpoch * 1000).toLocaleString() : '—'}</td><td class="r">{x.connects}</td><td class="r">{x.failures}</td></tr>
              ))}</tbody>
            </table></div>
          ) : <Spinner />}
          {m && <p class="faint small" style={{marginTop: 10}}>Monitoring {m.enabled ? 'on' : 'off'} · {m.dtcEventsSinceBoot} fault events since start{m.error ? ' · last error: ' + m.error : ''}</p>}
        </Card>
        <Card title="Diagnostic channels" icon="link" subtitle="K-line relays and idle line levels per OBD pin">
          {relay.data && lines.data ? (
            <div class="table-wrap"><table class="table">
              <thead><tr><th>OBD pin</th><th>Module</th><th>Relay</th><th>RX / TX idle</th></tr></thead>
              <tbody>{relay.data.channels.map(c => {
                const l = lines.data.lines.find(x => x.obdPin === c.obdPin) || {};
                return <tr><td><b>{c.obdPin}</b></td><td>{l.module || c.module}</td><td>{c.commandedOn ? <Badge tone="ok" dot>On</Badge> : <Badge>Off</Badge>}</td><td>{l.rxHigh ? 'High' : 'Low'} / {l.txHigh ? 'High' : 'Low'}</td></tr>;
              })}</tbody>
            </table></div>
          ) : <Spinner />}
          <p class="faint small" style={{marginTop: 10}}>An idle K-line reads High. A line stuck Low with the key on points to wiring or a module holding the bus.</p>
        </Card>
        <Card title="Engine link counters" icon="gear">
          <KeyValue rows={[
            ['Requests', s.engineLink?.requests], ['Failures', s.engineLink?.failures], ['Session losses', s.engineLink?.sessionLosses],
            ['Last failure', s.engineLink?.lastFailure || '—'], ['Second K-line', s.secondKline?.supported ? (s.secondKline.active ? 'Active' : 'Idle') + ' · ' + s.secondKline.visits + ' visits' : 'Not supported'],
            ['Sensor requests', `${s.sensorHttpRequests} (slowest ${s.sensorHttpMaxMs} ms)`]
          ]} />
        </Card>
        <Card title="Scanner screen" icon="grid">
          {display.data ? <KeyValue rows={[
            ['Screen ready', display.data.uiReady ? 'Yes' : 'No'], ['Layout', display.data.uiLayout],
            ['Touch', display.data.touchReady ? 'Ready' : 'Not ready'], ['Touch reads', fmtNumber(display.data.touchReads, 0) + ' (' + display.data.touchReadFailures + ' failed)'],
            ['Graphics memory free', fmtBytes(display.data.psramFree) + ' of ' + fmtBytes(display.data.psramBytes)]
          ]} /> : <Spinner />}
        </Card>
      </div>
    </div>
  );
}

function Network() {
  const toast = useToast();
  const wifi = usePoll('wifi', () => getJson('/api/wifi', 8000), 5000);
  const [scan, setScan] = useState(null);
  const [scanning, setScanning] = useState(false);
  const [ssid, setSsid] = useState('');
  const [password, setPassword] = useState('');
  const [show, setShow] = useState(false);
  const [saving, setSaving] = useState(false);
  const w = wifi.data;
  const doScan = async () => {
    setScanning(true);
    try { const r = await api.wifiScan(); setScan([...r.networks].sort((a, b) => b.rssi - a.rssi)); }
    catch (e) { toast(e.message, 'bad'); }
    finally { setScanning(false); }
  };
  const save = async e => {
    e.preventDefault();
    if (!confirm('Save "' + ssid + '" and switch to it now? This page will lose the scanner until it joins that network. If it fails, connect to the scanner\'s own access point at 192.168.4.1.')) return;
    setSaving(true);
    try { await api.saveWifi(ssid.trim(), password); toast('Saved. The scanner is joining ' + ssid.trim() + '.', 'ok'); setPassword(''); setSsid(''); }
    catch (err) { toast(err.message, 'bad'); }
    finally { setSaving(false); }
  };
  const forget = async name => {
    const current = w && name === w.ssid;
    if (!confirm('Forget "' + name + '"?' + (current ? ' The scanner is using it now and will switch to another saved network, or to its own access point (192.168.4.1) if none is in range.' : ''))) return;
    try { await api.forgetWifi(name); toast('Forgot ' + name, 'ok'); wifi.refresh?.(); }
    catch (err) { toast(err.message, 'bad'); }
  };
  const saved = w?.saved || [];
  const bars = rssi => (rssi >= -55 ? 4 : rssi >= -67 ? 3 : rssi >= -75 ? 2 : 1);
  return (
    <div class="grid grid-2">
      <Card title="Connection" icon="wifi" actions={w && <Badge tone={w.statusCode === 3 ? 'ok' : 'warn'} dot>{w.status}</Badge>}>
        {w ? <KeyValue rows={[
          ['Network', w.ssid], ['Scanner address', w.stationIP], ['Signal', w.rssi + ' dBm (' + ['', 'weak', 'fair', 'good', 'excellent'][bars(w.rssi)] + ')'],
          ['Settings from', w.source], ['Own access point', w.apIP], ['Last event', w.lastEvent],
          ['Disconnects', w.staDisconnectEvents + (w.disconnectReason >= 0 ? ' · ' + w.disconnectExplanation : '')], ['Connection attempts', w.connectAttempts]
        ]} /> : <Spinner />}
      </Card>
      <Card title="Saved networks" icon="wifi" subtitle="The scanner joins the strongest of these that is in range. Add a phone hotspot to get updates on the road.">
        {w ? (saved.length ? (
          <div class="table-wrap"><table class="table"><tbody>{saved.map(n => (
            <tr><td>{n}</td><td>{n === w.ssid && w.statusCode === 3 ? <Badge tone="ok" dot>Connected</Badge> : n === w.ssid ? <Badge tone="warn">Trying</Badge> : null}</td>
              <td class="r"><Button size="sm" variant="ghost" onClick={() => forget(n)}>Forget</Button></td></tr>
          ))}</tbody></table></div>
        ) : <Notice tone="warn" title="No saved network">Add one below. Until then the scanner only offers its own access point at 192.168.4.1.</Notice>) : <Spinner />}
      </Card>
      <Card title="Add a network" icon="settings" subtitle="Saved on the scanner, up to 8. Saving one switches to it straight away.">
        <form class="stack" style={{gap: 12}} onSubmit={save}>
          <label class="field">Wi-Fi network<input class="input" value={ssid} onInput={e => setSsid(e.currentTarget.value)} required maxLength={32} autocomplete="off" /></label>
          <label class="field">Password
            <div class="row" style={{flexWrap: 'nowrap'}}>
              <input class="input" type={show ? 'text' : 'password'} value={password} onInput={e => setPassword(e.currentTarget.value)} minLength={8} maxLength={63} autocomplete="new-password" placeholder={saved.includes(ssid.trim()) ? 'Blank keeps the saved password' : 'Blank for an open network'} />
              <Button size="sm" variant="ghost" onClick={() => setShow(!show)}>{show ? 'Hide' : 'Show'}</Button>
            </div>
          </label>
          <div class="row"><Button type="submit" variant="primary" disabled={saving || !ssid.trim()}>{saving ? 'Saving…' : 'Save and connect'}</Button><Button icon="search" onClick={doScan} disabled={scanning}>{scanning ? 'Scanning…' : 'Scan nearby'}</Button></div>
        </form>
        {scan && (scan.length ? (
          <div class="table-wrap" style={{marginTop: 14}}><table class="table">
            <thead><tr><th>Network</th><th>Signal</th><th class="r">Channel</th><th /></tr></thead>
            <tbody>{scan.map(n => <tr><td>{n.ssid || <span class="faint">hidden</span>}</td><td><span class="signal" data-bars={bars(n.rssi)}><i /><i /><i /><i /></span> {n.rssi} dBm</td><td class="r">{n.channel}</td><td>{n.ssid && <Button size="sm" variant="ghost" onClick={() => setSsid(n.ssid)}>Use</Button>}</td></tr>)}</tbody>
          </table></div>
        ) : <p class="muted" style={{marginTop: 12}}>Scan completed: no networks found.</p>)}
      </Card>
    </div>
  );
}

// Bluetooth tire sensors. The four tires sit where they are on the van; each
// opens its own picker, and nothing is saved until that picker's Save, whose
// label says exactly what will happen. The nearby list below is read-only.
const TIRE_NAMES = {FL: 'Front left', FR: 'Front right', RL: 'Rear left', RR: 'Rear right'};
const LEVEL_LABEL = {ok: 'OK', watch: 'Check', low: 'Low', unknown: '—'};
const lower = t => t.toLowerCase();
const TREND = {falling: '▼ Falling', rising: '▲ Rising'};

function TireCard({id, x, onOpen, disabled}) {
  const set = !!x.sensor;
  return (
    <button type="button" class={'tire-card tone-' + (x.heard ? TIRE_TONE[x.level] : 'neutral')} onClick={onOpen} disabled={disabled}
      aria-label={TIRE_NAMES[id] + ' tire: ' + (set ? 'sensor ' + x.sensor + ', change' : 'choose a sensor')}>
      <span class="tire-card-head"><span>{TIRE_NAMES[id]}</span>{x.heard && x.level !== 'unknown' && <Badge tone={TIRE_TONE[x.level]}>{LEVEL_LABEL[x.level]}</Badge>}</span>
      <span class="tire-card-psi">{set && x.heard ? (x.pressure ? x.psi.toFixed(1) : '0') : '—'}<small> psi</small></span>
      <span class="tire-card-info faint small">{!set ? '' : !x.heard ? 'Not heard yet' : fmtF(x.tempC) + ' · ' + x.volts.toFixed(2) + ' V · ' + fmtAgo(x.ageMs)}</span>
      <span class={'tire-card-id' + (set ? '' : ' accent')}>{set ? <>Sensor <code>{x.sensor}</code> <Icon name="right" size={15} /></> : <>+ Choose a sensor</>}</span>
    </button>
  );
}

// One tire's sensor picker.
function SensorPicker({wheel, data, onClose}) {
  const toast = useToast();
  const wheels = Object.fromEntries((data.wheels || []).map(w => [w.id, w]));
  const current = wheels[wheel]?.sensor || '';
  // Rows keep the order they were first shown in, so nothing moves under a tap.
  const order = useRef([]);
  for (const n of data.nearby || []) if (!order.current.includes(n.id)) order.current.push(n.id);
  const rows = order.current.map(id => ({id, n: (data.nearby || []).find(n => n.id === id)}));
  const [chosen, setChosen] = useState('');
  const [typed, setTyped] = useState('');
  const [saving, setSaving] = useState(false);
  const [armRemove, setArmRemove] = useState(false);
  const pick = typed.trim() ? typed.trim() : chosen;
  const bytes = parseSensorId(pick);
  const typedBad = typed.trim() && (!bytes || bytes.length < 3);
  const onWheel = bytes && bytes.length ? TIRE_WHEELS.find(w => { const o = parseSensorId(wheels[w]?.sensor); return o && o.length && sameSensor(bytes, o); }) : null;
  const same = onWheel === wheel;
  const name = lower(TIRE_NAMES[wheel]);
  const save = async (id) => {
    const b = parseSensorId(id);
    const next = Object.fromEntries(TIRE_WHEELS.map(w => [w, wheels[w]?.sensor || '']));
    next[wheel] = b && b.length ? formatSensorId(b) : '';
    if (b && b.length) for (const w of TIRE_WHEELS) { const o = parseSensorId(next[w]); if (w !== wheel && o && o.length && sameSensor(b, o)) next[w] = ''; }
    setSaving(true);
    try {
      await api.saveTireSensors(next);
      toast(!next[wheel] ? TIRE_NAMES[wheel] + ': sensor removed' : TIRE_NAMES[wheel] + ': sensor ' + next[wheel] + ' saved' + (onWheel ? ' (moved from ' + lower(TIRE_NAMES[onWheel]) + ')' : ''), 'ok');
      onClose(true);
    } catch (err) { toast(err.message, 'bad'); setSaving(false); }
  };
  const label = !pick ? 'Pick a sensor first' : typedBad ? 'Check the typed ID' : same ? 'Already on this tire' : (onWheel ? 'Move to ' : 'Save to ') + name;
  return (
    <Modal open title={TIRE_NAMES[wheel] + ' tire: choose its sensor'} onClose={() => onClose(false)} wide
      footer={<>
        {current && <Button variant="ghost" class={armRemove ? 'text-bad' : ''} icon="trash" disabled={saving}
          onClick={() => armRemove ? save('') : setArmRemove(true)}>{armRemove ? 'Click again to remove' : 'Remove sensor'}</Button>}
        <span style={{flex: 1}} />
        <Button variant="ghost" onClick={() => onClose(false)}>Cancel</Button>
        <Button variant="primary" icon="check" disabled={saving || !pick || typedBad || same} onClick={() => save(pick)}>{saving ? 'Saving…' : label}</Button>
      </>}>
      <div class="stack" style={{gap: 14}}>
        <p class="muted" style={{margin: 0}}>{current ? <>Now: sensor <code>{current}</code>. Pick a different one and press Save, or Cancel to keep it.</> : 'No sensor yet. Pick one and press Save.'}</p>
        <div class="tire-pick">
          <div>
            <div class="faint small" style={{marginBottom: 6}}>SENSORS HEARD NEARBY</div>
            {rows.length ? <div class="tire-options" role="radiogroup" aria-label="Sensors heard nearby">{rows.map(({id, n}) => {
              const tag = !n ? null : n.trend === 'falling' ? ['accent', TREND.falling] : n.wheel === wheel ? ['ok', '✓ This tire'] :
                n.wheel ? ['warn', 'On ' + lower(TIRE_NAMES[n.wheel])] : n.trend === 'rising' ? ['accent', TREND.rising] : null;
              const on = !typed.trim() && chosen === id;
              return (
                <label class={'tire-option' + (on ? ' on' : '')}>
                  <input type="radio" name="tire-sensor" checked={on} onChange={() => { setChosen(id); setTyped(''); }} />
                  <code>{id}</code>
                  <span class={tag ? 'text-' + tag[0] : ''}>{tag ? tag[1] : ''}</span>
                  <span class="faint small r">{!n ? 'not heard now' : (n.pressure ? n.psi.toFixed(1) + ' psi' : '0 psi') + ' · ' + fmtAgo(n.ageMs)}</span>
                </label>
              );
            })}</div> : <Empty icon="wheel" title="No sensors heard yet">A sensor broadcasts when its wheel turns or its pressure changes. Drive a short way, or let a little air out of this tire to wake it.</Empty>}
          </div>
          <div class="stack" style={{gap: 12}}>
            <div class="tire-help">
              <strong>Which one is it?</strong>
              <p class="small" style={{margin: '6px 0 0'}}>Let a little air out of the {name} tire. Its sensor reports within seconds and is marked <span class="text-accent">▼ Falling</span>.</p>
            </div>
            <label class="stack" style={{gap: 6}}>
              <span class="small muted">Or type the ID your tire app shows</span>
              <input class="input" style={{fontFamily: 'var(--mono)', borderColor: typedBad ? 'var(--bad)' : null}} value={typed} placeholder="AA:75:00"
                maxLength={17} autocomplete="off" spellcheck={false} onInput={e => setTyped(e.currentTarget.value)} aria-label={TIRE_NAMES[wheel] + ' sensor ID'} />
              {typedBad && <span class="small text-bad">Enter at least three pairs, like AA:75:00.</span>}
            </label>
            {pick && !typedBad && !same && <p class="small muted" style={{margin: 0}}>{onWheel
              ? <><code>{formatSensorId(bytes)}</code> is on the {lower(TIRE_NAMES[onWheel])} tire now. Saving moves it here and leaves the {lower(TIRE_NAMES[onWheel])} tire without a sensor.</>
              : <>Save puts sensor <code>{formatSensorId(bytes)}</code> on the {name} tire.</>}</p>}
          </div>
        </div>
      </div>
    </Modal>
  );
}

function TireAlert({alert, onSaved}) {
  const toast = useToast();
  const [draft, setDraft] = useState(null);
  const [saving, setSaving] = useState(false);
  const a = draft || alert;
  const set = (k, v) => setDraft({...a, [k]: v});
  const num = k => <input class="input" type="number" inputmode="decimal" min="0" max="150" step="1" style={{width: 110}} value={a[k]} disabled={!a.enabled}
    onInput={e => set(k, e.currentTarget.value === '' ? '' : Number(e.currentTarget.value))} />;
  const bad = [a.frontMin, a.rearMin].some(v => !Number.isFinite(v) || v < 0 || v > 150) || !Number.isFinite(a.diff) || a.diff < 2 || a.diff > 30;
  const save = async e => {
    e.preventDefault();
    setSaving(true);
    try { await api.saveTireAlert(a); setDraft(null); onSaved(); toast('Low-tire alert saved', 'ok'); }
    catch (err) { toast(err.message, 'bad'); }
    finally { setSaving(false); }
  };
  return (
    <Card title="Low-tire alert" icon="bell" subtitle="Warns on the dashboard, and with a chime if sound is on, when a tire is low.">
      <form class="stack" style={{gap: 14}} onSubmit={save}>
        <div class="row" style={{gap: 24}}>
          <Toggle checked={a.enabled} onChange={v => set('enabled', v)} label="Alert on" />
          <Toggle checked={a.enabled && a.sound} disabled={!a.enabled} onChange={v => set('sound', v)} label="Chime from the speaker" />
        </div>
        <div class="row" style={{gap: 24, alignItems: 'flex-end'}}>
          <label class="stack" style={{gap: 6}}><span class="small muted">Front minimum (psi, 0 = off)</span>{num('frontMin')}</label>
          <label class="stack" style={{gap: 6}}><span class="small muted">Rear minimum (psi, 0 = off)</span>{num('rearMin')}</label>
          <label class="stack" style={{gap: 6}}><span class="small muted">Below the tire across (psi)</span>{num('diff')}</label>
        </div>
        {bad && <p class="small text-bad" style={{margin: 0}}>Minimums must be 0 to 150 psi and the difference 2 to 30 psi.</p>}
        <div class="row">
          <Button type="submit" variant="primary" disabled={saving || !draft || bad}>{saving ? 'Saving…' : 'Save alert settings'}</Button>
          {draft && <Button variant="ghost" onClick={() => setDraft(null)}>Undo changes</Button>}
        </div>
        <p class="faint small" style={{margin: 0}}>Pressures are corrected to 68 °F, so a tire warming up on the road does not hide a slow leak. A tire is marked Check at half the difference and Low at the difference, below its axle's minimum, or reading 0 psi. Tire pressures are also recorded in drive logs.</p>
      </form>
    </Card>
  );
}

function TireSensors() {
  const feed = useTpms();
  const [picking, setPicking] = useState(null);
  const d = feed.data;
  if (!d) return feed.error ? <Notice tone="bad">{feed.error.message}</Notice> : <Spinner label="Reading tire sensors…" />;
  const wheels = Object.fromEntries((d.wheels || []).map(w => [w.id, w]));
  const status = !d.radio ? ['neutral', 'No Bluetooth radio'] : d.failed ? ['bad', 'Bluetooth did not start'] : d.started ? ['ok', 'Listening'] : ['neutral', 'Starting'];
  const nearby = d.nearby || [];
  return (
    <div class="stack">
      {d.low?.active && d.low.text && <Notice tone="bad">{d.low.text} (corrected to 68 °F)</Notice>}
      <Card title="Tire sensors" icon="wheel" subtitle="Click a tire to choose or change its sensor." actions={<Badge tone={status[0]} dot>{status[1]}</Badge>}>
        <div class="faint small tire-front">▲ Front of van</div>
        <div class="tire-grid">{TIRE_WHEELS.map(w => <TireCard id={w} x={wheels[w] || {}} onOpen={() => setPicking(w)} />)}</div>
      </Card>
      {d.alert && <TireAlert alert={d.alert} onSaved={feed.refresh} />}
      <Card title="Heard nearby" icon="search" subtitle={'For reference; assign sensors from the tires above. Since the scanner started: ' + d.packets + ' tire sensor broadcasts' + (Number.isFinite(d.adverts) ? ', ' + (d.adverts - d.packets) + ' from other Bluetooth devices.' : '.')}>
        {nearby.length ? (
          <div class="table-wrap"><table class="table">
            <thead><tr><th>Sensor ID</th><th class="r">Pressure</th><th>Trend</th><th>Heard</th><th class="r">Signal</th><th>On tire</th></tr></thead>
            <tbody>{nearby.map(n => (
              <tr>
                <td style={{fontFamily: 'var(--mono)'}}>{n.id}</td>
                <td class="r">{n.pressure ? n.psi.toFixed(1) + ' psi' : '0 psi'}</td>
                <td class={TREND[n.trend] ? 'text-accent' : 'faint'}>{TREND[n.trend] || '—'}</td>
                <td class="muted">{fmtAgo(n.ageMs)}</td>
                <td class="r muted">{n.rssi} dBm</td>
                <td>{n.wheel ? TIRE_NAMES[n.wheel] : <span class="faint">—</span>}</td>
              </tr>
            ))}</tbody>
          </table></div>
        ) : <Empty icon="wheel" title="No sensors heard yet">A sensor broadcasts when its wheel turns or its pressure changes. Drive a short way, or let a little air out of a tire to wake its sensor.</Empty>}
      </Card>
      {picking && <SensorPicker wheel={picking} data={d} onClose={saved => { setPicking(null); if (saved) feed.refresh(); }} />}
    </div>
  );
}

function Storage() {
  const toast = useToast();
  const sd = usePoll('sd', () => getJson('/api/sd/status', 8000), 15000);
  const hist = usePoll('history-status', () => getJson('/api/history/status', 8000), 30000);
  const drives = usePoll('drives', () => getJson('/api/drives', 8000), 15000);
  const pack = usePoll('dtc-pack', () => getJson('/api/dtc-pack', 8000), 60000);
  const [testing, setTesting] = useState(false);
  const [local, setLocal] = useState(null);
  const loadLocal = async () => {
    const keys = await idb.keys();
    let est = null;
    try { est = await navigator.storage?.estimate?.(); } catch { /* unsupported */ }
    setLocal({keys, est});
  };
  useEffect(() => { loadLocal(); }, []);
  const s = sd.data, h = hist.data, d = drives.data, p = pack.data;
  const flash = s?.storage?.flash;
  const runTest = async () => {
    setTesting(true);
    try { const r = await api.sdTest(); toast(typeof r === 'string' ? r : 'Storage test passed', 'ok'); }
    catch (e) { toast(e.message, 'bad'); }
    finally { setTesting(false); sd.refresh(); }
  };
  const clearLocal = async kind => {
    for (const k of local.keys) if (k.startsWith(kind)) await idb.del(k);
    toast('Cleared from this device', 'ok');
    loadLocal();
  };
  const bar = (used, cap) => <Progress value={used} max={cap} label="Used" />;
  return (
    <div class="grid grid-2">
      <Card title="Scanner storage" icon="layers" actions={<Button size="sm" onClick={runTest} disabled={testing}>{testing ? 'Testing…' : 'Run storage test'}</Button>}>
        {s ? <>
          {flash && <><div class="row-between small"><b>Internal storage</b><span class="muted">{fmtBytes(flash.usedKiB * 1024)} of {fmtBytes(flash.capacityKiB * 1024)}</span></div>{bar(flash.usedKiB, flash.capacityKiB)}</>}
          <div style={{height: 12}} />
          <KeyValue rows={[
            ['Primary storage', s.storage?.primary || (s.mounted ? 'microSD' : 'none')], ['Mounted', s.mounted ? 'Yes' : 'No'],
            ...(s.error ? [['Error', s.error]] : [])
          ]} />
        </> : <Spinner />}
      </Card>
      <Card title="Saved readings (Trends)" icon="history">
        {h ? <>
          <div class="row-between small"><b>History database</b><span class="muted">{fmtBytes(h.usedBytes)} of {fmtBytes(h.capacityBytes)}</span></div>
          {bar(h.usedBytes, h.capacityBytes)}
          <div style={{height: 12}} />
          <KeyValue rows={[
            ...h.tiers.map(t => [t.name === 'recent' ? 'Detailed records' : t.name === '15m' ? '15-minute summaries' : 'Daily summaries', fmtNumber(t.records, 0) + ' / ' + fmtNumber(t.capacity, 0)]),
            ['Write errors', h.writeErrors], ['Corrupt records skipped', h.corruptRecords], ['Clock', h.clock?.valid ? 'Set' : 'Not set']
          ]} />
        </> : <Spinner />}
      </Card>
      <Card title="Drive logs" icon="logs">
        {d ? <><KeyValue rows={[
          ['Recording', d.recording ? 'Yes' + (d.current ? ' · ' + d.current : '') : 'Not recording'],
          ['Logs on scanner', (d.drives || []).length], ['Space used', fmtBytes(d.totalBytes) + ' of ' + fmtBytes(d.capBytes)],
          ['Logs removed for space', d.deletedForSpace], ...(d.writeErrors ? [['Write errors', d.writeErrors]] : [])
        ]} />
        {d.capBytes > 0 && <div style={{marginTop: 10}}><Progress value={d.totalBytes} max={d.capBytes} label="Drive log space" /></div>}</> : <Spinner />}
        <p class="faint small" style={{marginTop: 10}}>Oldest logs are removed automatically to make room. Download logs you want to keep from the Logs page.</p>
      </Card>
      <Card title="Fault library" icon="book">
        {p ? <KeyValue rows={[
          ['Loaded on scanner', p.loaded ? 'Yes' : 'No' + (p.error ? ' · ' + p.error : '')], ['Fault codes', fmtNumber(p.codes, 0)],
          ['Troubleshooting procedures', fmtNumber(p.procedures, 0)], ['Size', fmtBytes(p.bytes)], ['Fingerprint', p.sha256?.slice(0, 12)]
        ]} /> : <Spinner />}
      </Card>
      <Card title="Saved on this device" icon="download" subtitle="Copies kept by this browser so pages open fast and work without the scanner.">
        {local ? <>
          <KeyValue rows={[
            ['Fault library copies', local.keys.filter(k => k.startsWith('dtcpack:') && k !== 'dtcpack:last').length],
            ['Drive logs', local.keys.filter(k => k.startsWith('drive:')).length],
            ...(local.est ? [['Browser storage used', fmtBytes(local.est.usage) + ' of ' + fmtBytes(local.est.quota)]] : [])
          ]} />
          <div class="row" style={{marginTop: 12}}>
            <Button size="sm" icon="trash" onClick={() => clearLocal('drive:')}>Clear saved drive logs</Button>
            <Button size="sm" icon="trash" onClick={() => clearLocal('dtcpack:')}>Clear fault library copy</Button>
          </div>
        </> : <Spinner />}
      </Card>
    </div>
  );
}

function ClockCard() {
  const toast = useToast();
  const clock = usePoll('clock', () => getJson('/api/monitor/clock', 8000), 15000);
  const c = clock.data;
  const drift = c?.valid ? c.epoch - Math.floor((Date.now() - (Date.now() - clock.at)) / 1000) : null;
  const sync = async () => {
    try { await api.syncClock(); toast('Scanner clock set from this device', 'ok'); clock.refresh(); }
    catch (e) { toast(e.message, 'bad'); }
  };
  return (
    <Card title="Scanner clock" icon="clock" actions={<Button size="sm" onClick={sync}>Set from this device</Button>}>
      {c ? <KeyValue rows={[
        ['Clock', c.valid ? new Date(c.epoch * 1000).toLocaleString() : 'Not set'],
        ['Difference from this device', drift === null ? '—' : Math.abs(drift) < 3 ? 'In sync' : (drift > 0 ? '+' : '') + drift + ' s'],
        ['Source', c.source], ['Kept after power loss', c.offlinePowerLossSafe ? 'Yes' : 'No — set it again after the scanner loses power']
      ]} /> : <Spinner />}
    </Card>
  );
}

function SafetyAlerts() {
  const alerts = useAlerts();
  const a = alerts.data;
  return (
    <Card title="Built-in safety alerts" icon="shield" subtitle="Always on. The scanner sounds a siren and shows a warning on every screen.">
      {a ? (
        <div class="table-wrap"><table class="table">
          <thead><tr><th>Reading</th><th>Warns below</th><th>Warns above</th><th>Now</th></tr></thead>
          <tbody>{a.rules.map(r => (
            <tr><td><b>{r.label}</b><div class="faint small">{r.action}</div></td>
              <td>{r.low === null ? '—' : fmtValue(r.low, r.unit).value + ' ' + fmtValue(r.low, r.unit).unit}</td>
              <td>{r.high === null ? '—' : fmtValue(r.high, r.unit).value + ' ' + fmtValue(r.high, r.unit).unit}</td>
              <td>{r.active ? <Badge tone="bad" dot>{r.acknowledged ? 'Acknowledged' : 'ALERT'}</Badge> : r.fresh ? <Badge tone="ok">{fmtValue(r.value, r.unit).value} {fmtValue(r.value, r.unit).unit}</Badge> : <span class="faint">no reading</span>}</td></tr>
          ))}</tbody>
        </table></div>
      ) : <Spinner />}
    </Card>
  );
}

// Sound and custom alerts. Every control applies as it is changed, like the
// dashboard screen: the wanted settings are sent with the current revision,
// one request at a time, and a refused change shows the firmware's reason.
const TONES = ['Chime', 'Double beep', 'Soft pulse', 'Rising notes'];
// Per measurement: stepper size, and a sensible starting rule [direction, threshold, recovery].
const RULE_STEP = [1, 1, 0.1, 100, 0.5, 1, 1, 50, 1];
const RULE_START = [[0, 220, 5.4], [0, 250, 9], [1, 12, 0.3], [0, 23000, 145], [0, 30, 1], [1, 30, 3], [0, 150, 5.4], [0, 4000, 100], [0, 75, 2]];
const DELAYS = [2000, 5000, 10000, 30000];
const unitOf = s => (s.unit === 'F' ? '°F' : s.unit);
const num = v => String(Math.round(Number(v) * 1000) / 1000);
const ruleText = (r, s) => `${s.label} ${Number(r.direction) ? 'below' : 'above'} ${num(r.threshold)} ${unitOf(s)}`;
const ruleOk = (r, s) => {
  const t = Number(r.threshold), h = Number(r.hysteresis), d = Number(r.debounce);
  return Number.isFinite(t) && Number.isFinite(h) && t >= s.min && t <= s.max && h > 0 && h <= (s.max - s.min) / 2 &&
    (Number(r.direction) ? t + h <= s.max : t - h >= s.min) && d >= 1000 && d <= 30000;
};

function RuleEditor({index, rule, sensors, onSave, onClose}) {
  const [r, setR] = useState(() => ({...rule, enabled: 1}));
  const s = sensors[r.sensor], u = unitOf(s), ok = ruleOk(r, s), below = !!Number(r.direction);
  const set = (k, v) => setR(x => ({...x, [k]: v}));
  const pick = n => { const [direction, threshold, hysteresis] = RULE_START[n]; setR(x => ({...x, sensor: n, direction, threshold, hysteresis})); };
  const back = below ? Number(r.threshold) + Number(r.hysteresis) : Number(r.threshold) - Number(r.hysteresis);
  const field = (k, label, min, max) => (
    <label class="stack" style={{gap: 6}}><span class="small muted">{label} ({u})</span>
      <input class="input" type="number" inputmode="decimal" step={RULE_STEP[r.sensor]} min={min} max={max} value={r[k]}
        onInput={e => set(k, e.currentTarget.value === '' ? '' : Number(e.currentTarget.value))} /></label>
  );
  return (
    <Modal open title={'Custom alert ' + (index + 1)} onClose={onClose} wide
      footer={<>
        <Toggle checked={!!r.enabled} onChange={v => set('enabled', Number(v))} label={r.enabled ? 'Alert on' : 'Alert off'} />
        <span style={{flex: 1}} />
        <Button variant="ghost" onClick={onClose}>Cancel</Button>
        <Button variant="primary" icon="check" disabled={!ok} onClick={() => onSave(r)}>Save alert</Button>
      </>}>
      <div class="stack" style={{gap: 16}}>
        <p style={{margin: 0}}><b>{ok ? `Alert when ${s.label} goes ${below ? 'below' : 'above'} ${num(r.threshold)} ${u} for ${Number(r.debounce) / 1000} seconds. It clears when back ${below ? 'above' : 'below'} ${num(back)} ${u}.`
          : `Check the numbers: ${s.label} can be set from ${num(s.min)} to ${num(s.max)} ${u}, and the clear point must stay inside that range.`}</b></p>
        <div class="stack" style={{gap: 6}}><span class="small muted">Watch</span>
          <Segmented label="Measurement" value={Number(r.sensor)} onChange={pick} options={sensors.map((x, n) => ({value: n, label: x.label}))} /></div>
        <div class="row" style={{gap: 24, alignItems: 'flex-end', flexWrap: 'wrap'}}>
          <div class="stack" style={{gap: 6}}><span class="small muted">Alert when it goes</span>
            <Segmented label="Direction" value={Number(r.direction)} onChange={v => set('direction', v)} options={[{value: 0, label: 'Above'}, {value: 1, label: 'Below'}]} /></div>
          {field('threshold', 'Threshold', s.min, s.max)}
          {field('hysteresis', 'Clears after recovering by', 0, (s.max - s.min) / 2)}
          <div class="stack" style={{gap: 6}}><span class="small muted">For at least</span>
            <Segmented label="Delay" value={Number(r.debounce)} onChange={v => set('debounce', v)} options={DELAYS.map(d => ({value: d, label: d / 1000 + ' s'}))} /></div>
        </div>
      </div>
    </Modal>
  );
}

function AudioSettings() {
  const toast = useToast();
  const [view, setView] = useState(null);
  const [error, setError] = useState(null);
  const [editing, setEditing] = useState(null);
  const [, force] = useState(0);
  const viewRef = useRef(null), want = useRef(null), flight = useRef(null), previewNext = useRef(null), timer = useRef(null);

  const settingsOf = v => audioSettings(v);
  const differs = (a, b) => JSON.stringify({...a, revision: 0}) !== JSON.stringify({...b, revision: 0});
  const refresh = async () => {
    try {
      const v = await requestAudio(fetch); viewRef.current = v; setView(v); setError(null);
      const f = flight.current;
      if (f && (v.response !== f.response || Date.now() > f.until)) {
        flight.current = null;
        if (f.save && v.revision === f.revision) { want.current = null; toast(v.message || 'Not saved', 'bad'); }
        else if (!f.save && v.message.startsWith('Test Sound unavailable')) toast(v.message, 'bad');
      }
      pump();
    } catch (err) { setError(err.message); }
    force(n => n + 1);
  };
  const soon = ms => { clearTimeout(timer.current); timer.current = setTimeout(refresh, ms); };
  const pump = async () => {
    const v = viewRef.current;
    if (!v || flight.current) return;
    let fields = null, save = false;
    if (want.current && differs(want.current, settingsOf(v))) { fields = audioSaveFields({...want.current, revision: v.revision}); save = true; }
    else if (want.current) want.current = null;
    if (!fields && previewNext.current !== null) { fields = {action: 'preview', tone: String(previewNext.current)}; previewNext.current = null; }
    if (!fields) return;
    flight.current = {response: v.response, revision: v.revision, save, until: Date.now() + 5000};
    try { await requestAudio(fetch, fields); }
    catch (err) {
      flight.current = null; if (save) want.current = null;
      toast(err.status === 409 ? 'Settings changed on the scanner; showing them now.' : err.message, 'bad');
    }
    soon(250);
  };
  useEffect(() => {
    let stop = false, t;
    const poll = async () => { if (!document.hidden && !flight.current) await refresh(); if (!stop) t = setTimeout(poll, 1500); };
    poll();
    return () => { stop = true; clearTimeout(t); clearTimeout(timer.current); };
  }, []);

  if (!view) return <Card title="Sound and custom alerts" icon="speaker">{error ? <Notice tone="warn">{error}</Notice> : <Spinner label="Loading sound settings…" />}</Card>;
  const shown = want.current || settingsOf(view);
  const apply = change => { const next = JSON.parse(JSON.stringify(shown)); change(next); want.current = next; force(n => n + 1); pump(); };
  const busy = !!flight.current || !!want.current;
  const on = shown.rules.filter(r => r.enabled).length;
  let note = null;
  if (error) note = ['bad', error + ' Showing the last settings read.'];
  else if (!view.ready) note = ['warn', 'Speaker unavailable (' + view.hardware + '). Warnings still show on the dashboard.'];
  else if (!shown.enabled) note = ['warn', 'Alert sounds are off: nothing will sound, not even the critical siren. Warnings still show.'];
  else if (shown.customMute) note = ['warn', 'Custom alert sound is off: only the critical siren will sound.'];
  else if (view.saveFailed) note = ['bad', 'The scanner could not save to memory. Change a setting again to retry.'];

  return (
    <>
      <Card title="Sound" icon="speaker" subtitle={busy ? 'Saving…' : 'Changes save as you make them.'}>
        <div class="stack" style={{gap: 16}}>
          {note && <Notice tone={note[0]}>{note[1]}</Notice>}
          <div class="row" style={{gap: 28, flexWrap: 'wrap'}}>
            <Toggle checked={!!shown.enabled} disabled={!view.ready && !shown.enabled} onChange={v => apply(s => { s.enabled = Number(v); })} label="Alert sounds" />
            <Toggle checked={!shown.customMute} onChange={v => apply(s => { s.customMute = Number(!v); })} label="Custom alert sound" />
          </div>
          <label class="field" style={{maxWidth: 420}}>Volume · {shown.volume}%
            <input type="range" min="0" max="100" step="10" value={shown.volume} onChange={e => apply(s => { s.volume = Number(e.currentTarget.value); })} /></label>
          <div class="stack" style={{gap: 6}}>
            <span class="small muted">Custom alert tone · click one to hear it</span>
            <div class="row" style={{gap: 8, flexWrap: 'wrap'}}>{TONES.map((t, i) => (
              <Button icon="speaker" variant={shown.tone === i ? 'primary' : 'secondary'} disabled={!view.ready}
                onClick={() => { if (shown.tone !== i) apply(s => { s.tone = i; }); previewNext.current = i; pump(); }}>{t}</Button>
            ))}</div>
          </div>
          <p class="faint small" style={{margin: 0}}>The critical siren for coolant, oil and charging cannot be changed. The speaker button on the dashboard's top bar turns custom alert sound on and off.</p>
        </div>
      </Card>
      <Card title="Custom alerts" icon="bell" subtitle={on + ' of 4 on. Each watches one reading and sounds the custom tone.'}>
        <div class="stack" style={{gap: 10}}>
          {shown.rules.map((r, i) => {
            const s = view.sensors[r.sensor], live = view.rules[i], u = unitOf(view.sensors[live.sensor]);
            const reading = live.value === null ? null : num(live.value) + ' ' + u;
            const status = !r.enabled ? ['neutral', 'Off'] : live.active ? ['bad', (live.acknowledged ? 'ALERT · silenced' : 'ALERT') + (reading ? ' · ' + reading : '')]
              : live.fresh && reading ? ['ok', 'Watching · now ' + reading] : ['neutral', 'Waiting for a reading'];
            return (
              <div class="rule-card row" style={{gap: 14, flexWrap: 'wrap', borderColor: live.active ? 'var(--bad)' : null}}>
                <div class="stack" style={{gap: 4, flex: 1, minWidth: 220}}>
                  <b class={r.enabled ? '' : 'muted'}>{ruleText(r, s)}</b>
                  <span><Badge tone={status[0]} dot={live.active}>{status[1]}</Badge></span>
                </div>
                {live.active && !live.acknowledged && <Button variant="danger" size="sm" onClick={async () => {
                  try { await requestAudio(fetch, {action: 'ack', id: live.id, generation: String(live.generation)}); soon(250); } catch (err) { toast(err.message, 'bad'); }
                }}>Silence</Button>}
                <Toggle checked={!!r.enabled} onChange={v => apply(x => { x.rules[i].enabled = Number(v); })} label={r.enabled ? 'On' : 'Off'} />
                <Button size="sm" onClick={() => setEditing(i)}>Edit</Button>
              </div>
            );
          })}
        </div>
      </Card>
      {editing !== null && <RuleEditor index={editing} rule={shown.rules[editing]} sensors={view.sensors} onClose={() => setEditing(null)}
        onSave={r => { const i = editing; setEditing(null); apply(x => { x.rules[i] = {...r, threshold: Number(r.threshold), hysteresis: Number(r.hysteresis)}; }); }} />}
    </>
  );
}

function LogPanel({title, icon, path, exportPath, clear, subtitle}) {
  const toast = useToast();
  const [text, setText] = useState('');
  const [paused, setPaused] = useState(false);
  const [error, setError] = useState('');
  const [filter, setFilter] = useState('');
  const box = useRef(null);
  useEffect(() => {
    if (paused) return;
    let stop = false, timer;
    const tick = async () => {
      if (!document.hidden && !window.getSelection()?.toString()) {
        try {
          const t = await getText(path, 10000);
          if (stop) return;
          const el = box.current, atBottom = !el || el.scrollHeight - el.scrollTop - el.clientHeight < 40;
          setText(t); setError('');
          if (atBottom) requestAnimationFrame(() => { if (box.current) box.current.scrollTop = box.current.scrollHeight; });
        } catch (e) { !stop && setError(e.message); }
      }
      if (!stop) timer = setTimeout(tick, 3000);
    };
    tick();
    return () => { stop = true; clearTimeout(timer); };
  }, [paused, path]);
  const shown = useMemo(() => {
    if (!filter.trim()) return text;
    const q = filter.toLowerCase();
    return text.split('\n').filter(l => l.toLowerCase().includes(q)).join('\n');
  }, [text, filter]);
  return (
    <Card title={title} icon={icon} subtitle={subtitle} actions={
      <div class="row">
        <input class="input" style={{width: 160, height: 32}} placeholder="Filter lines" value={filter} onInput={e => setFilter(e.currentTarget.value)} aria-label="Filter lines" />
        <Button size="sm" icon={paused ? 'play' : 'pause'} onClick={() => setPaused(!paused)}>{paused ? 'Resume' : 'Pause'}</Button>
        <Button size="sm" icon="copy" onClick={async () => { try { await navigator.clipboard.writeText(shown); toast('Copied', 'ok'); } catch { toast('Copy failed. Pause the log and select the text manually.', 'bad'); } }}>Copy</Button>
        <Button size="sm" icon="download" onClick={() => saveFile(exportPath, text)}>Save</Button>
        {clear && <Button size="sm" variant="ghost" icon="trash" onClick={async () => { if (!confirm('Clear the ' + title.toLowerCase() + ' on the scanner?')) return; try { await clear(); setText(''); toast('Cleared', 'ok'); } catch (e) { toast(e.message, 'bad'); } }}>Clear</Button>}
      </div>
    }>
      {error && <Notice tone="warn">{error}</Notice>}
      <pre class="log-view" ref={box} style={{minHeight: 320, maxHeight: '62vh'}}>{shown || (text ? 'No lines match.' : 'Loading…')}</pre>
    </Card>
  );
}

// Online update: the scanner fetches a signed update over its own internet
// connection and installs it only when asked, with the van stopped.
function OnlineUpdate() {
  const toast = useToast();
  const u = usePoll('update', () => getJson('/api/update/status', 8000), 3000);
  const [asking, setAsking] = useState(false);
  const d = u.data;
  const run = async (action, done) => {
    setAsking(true);
    try { await action(); if (done) toast(done, 'ok'); u.refresh?.(); }
    catch (e) { toast(e.message, 'bad'); }
    finally { setAsking(false); }
  };
  const install = () => {
    if (!confirm('Install version ' + d.latest + ' now? The scanner pauses diagnostics, downloads the update and restarts (about a minute). If the new version does not start properly it goes back to this one by itself.')) return;
    run(api.installUpdate, 'Downloading the update…');
  };
  if (!d) return <div style={{gridColumn: '1 / -1'}}><Card title="Online update" icon="download">{u.error ? <Notice tone="warn">{u.error.message}</Notice> : <Spinner />}</Card></div>;
  const offer = d.state === 'available', working = ['checking', 'downloading', 'restarting'].includes(d.state);
  const tone = d.state === 'failed' ? 'warn' : offer ? 'ok' : 'neutral';
  const label = {checking: 'Checking', 'up-to-date': 'Up to date', available: 'Update available', downloading: 'Downloading', restarting: 'Restarting', failed: 'Problem', idle: 'Not checked yet'}[d.state];
  return (
    <div style={{gridColumn: '1 / -1'}}>
      <Card title="Online update" icon="download" actions={<Badge tone={tone} dot>{label}</Badge>}
        subtitle={'Checks when the scanner starts, when the van wakes up and once a day, over whichever saved Wi-Fi has internet.' + (d.checkedAgoS != null ? ' Last check ' + fmtAgo(d.checkedAgoS * 1000) + '.' : '')}>
        {d.rolledBack && <Notice tone="warn" title={'Version ' + d.rolledBack + ' did not start properly'}>The scanner went back to {d.installed} by itself and will not offer that version again.</Notice>}
        {d.pendingVerify && <Notice tone="info" title="Checking the new version">The scanner keeps this version once the screen is up and it has run for a minute.</Notice>}
        {offer || d.state === 'downloading' || d.state === 'restarting' ? <>
          <p><b>Version {d.latest}</b>{d.notes.length ? ' — what\'s new:' : ''}</p>
          {d.notes.length > 0 && <ul>{d.notes.map(n => <li>{n}</li>)}</ul>}
        </> : <p class="muted">{d.message || 'No check has run yet.'}</p>}
        {offer && d.message && d.message !== 'A new version is ready to install.' && <Notice tone="warn">{d.message}</Notice>}
        {d.state === 'downloading' && <div style={{marginTop: 12}}><Progress value={d.percent / 100} label="Downloading" /><p class="small muted">Downloading {d.percent}%…</p></div>}
        {d.state === 'restarting' && <Notice tone="ok">Installed. The scanner restarts as soon as the van is stopped.</Notice>}
        <div class="row" style={{marginTop: 12}}>
          {offer && <Button variant="primary" icon="download" disabled={asking || d.moving || !d.online} onClick={install}>Update now</Button>}
          {!working && <Button icon="refresh" disabled={asking || !d.online} onClick={() => run(api.checkUpdate)}>Check for updates</Button>}
          {offer && d.moving && <span class="small muted">Stop the van to install.</span>}
          {!d.online && <span class="small muted">The scanner is not on a Wi-Fi network with internet. Add one on the Wi-Fi tab.</span>}
        </div>
      </Card>
    </div>
  );
}

function Update() {
  const toast = useToast();
  const status = useStatus();
  const [file, setFile] = useState(null);
  const [progress, setProgress] = useState(null);
  const [result, setResult] = useState('');
  const [before] = useState(() => status.data?.firmware);
  const upload = async () => {
    if (!file) return;
    if (!/\.bin$/i.test(file.name)) { toast('Choose a .bin firmware file', 'bad'); return; }
    if (!confirm('Install ' + file.name + '? The scanner stops diagnostics, installs and restarts. Keep it powered until it comes back.')) return;
    setResult(''); setProgress(0);
    try { const r = await uploadFirmware(file, (a, b) => setProgress(a / b)); setResult(r); }
    catch (e) { setResult(e.message); }
    finally { setProgress(null); }
  };
  return (
    <div class="grid grid-2">
      <OnlineUpdate />
      <Card title="Installed firmware" icon="chip">
        <div class="stat-value" style={{fontSize: 22, wordBreak: 'break-all'}}>{status.data?.firmware || '…'}</div>
        <p class="muted small">{status.error ? 'Scanner not answering (restarting?)' : 'Confirmed running · updates every few seconds'}{before && status.data?.firmware && before !== status.data.firmware ? ' · changed since this page opened' : ''}</p>
      </Card>
      <Card title="Install from a file" icon="upload" subtitle="Choose the P4 application image (t1n_obd.ino.bin from a release build).">
        <label class="dropzone">
          <input type="file" accept=".bin" onChange={e => setFile(e.currentTarget.files[0] || null)} />
          <Icon name="upload" size={26} />
          <span>{file ? <><b>{file.name}</b> · {fmtBytes(file.size)}</> : 'Choose a .bin file'}</span>
        </label>
        {progress !== null && <div style={{marginTop: 12}}><Progress value={progress} label="Uploading" /><p class="small muted">Uploading {Math.round(progress * 100)}%…</p></div>}
        <div class="row" style={{marginTop: 12}}><Button variant="primary" disabled={!file || progress !== null} onClick={upload}>Upload & install</Button></div>
      </Card>
      {result && <div style={{gridColumn: '1 / -1'}}><Notice tone={/fail|error|busy|interrupted/i.test(result) ? 'warn' : 'info'} title="Scanner reply">{result}<br /><span class="small">Check the running version above after the restart.</span></Notice></div>}
    </div>
  );
}

function AppSettings() {
  const toast = useToast();
  const [units, setUnits] = useState(() => pref('units', 'us'));
  const [theme, setTheme] = useState(() => pref('theme', 'auto'));
  const ios = /iPad|iPhone|iPod/.test(navigator.userAgent) || (navigator.platform === 'MacIntel' && navigator.maxTouchPoints > 1);
  const standalone = matchMedia('(display-mode: standalone)').matches || navigator.standalone;
  const applyTheme = t => {
    setTheme(t); setPref('theme', t);
    document.documentElement.dataset.theme = t === 'auto' ? (matchMedia('(prefers-color-scheme: light)').matches ? 'light' : 'dark') : t;
    window.dispatchEvent(new Event('antlink-theme'));
  };
  return (
    <div class="grid grid-2">
      <Card title="Display" icon="settings">
        <div class="stack" style={{gap: 14}}>
          <label class="field">Units<Segmented options={[{value: 'us', label: 'US (°F, psi, mph)'}, {value: 'metric', label: 'Metric'}]} value={units} onChange={v => { setUnits(v); setPref('units', v); toast('Units changed', 'ok'); setTimeout(() => location.reload(), 300); }} /></label>
          <label class="field">Theme<Segmented options={[{value: 'auto', label: 'Automatic'}, {value: 'dark', label: 'Dark', icon: 'moon'}, {value: 'light', label: 'Light', icon: 'sun'}]} value={theme} onChange={applyTheme} /></label>
        </div>
      </Card>
      <Card title="Put AntLink on your home screen" icon="download" subtitle={standalone ? 'You are using the installed app.' : 'Opens full screen like an app, with its own icon.'}>
        {ios ? (
          <ol class="install-steps">
            <li>Open this page in <b>Safari</b>.</li>
            <li>Tap <b>Share</b> <Icon name="upload" size={15} />, then <b>Add to Home Screen</b>.</li>
            <li>Tap <b>Add</b>. AntLink opens full screen from its icon.</li>
          </ol>
        ) : (
          <ol class="install-steps">
            <li>Open this page in <b>Chrome</b> (Android) or Chrome/Edge (computer).</li>
            <li>Open the <b>⋮</b> menu and choose <b>Add to Home screen</b> (or <b>Install</b> on a computer).</li>
            <li>Open AntLink from the new icon whenever you're on the van's Wi-Fi.</li>
          </ol>
        )}
        <p class="faint small">The scanner serves plain HTTP on the van's network, so Android adds a shortcut rather than a full offline app, and saved copies (drive logs, the fault library) live in the browser's storage. The scanner must be reachable for live data.</p>
      </Card>
      <Card title="Other scanner pages" icon="link">
        <div class="link-list">
          <a href="/session"><Icon name="download" />Session CSV<span class="faint small">Download using a code from the scanner screen</span></a>
          <a href="/wifi"><Icon name="wifi" />Wi-Fi setup<span class="faint small">Works without this app, for changing networks</span></a>
        </div>
      </Card>
      <Card title="About AntLink" icon="info">
        <p>An open diagnostic app for the T1N Sprinter (2002–2006): live data, fault codes with step-by-step troubleshooting, drive logs, trends and output tests — on any phone or computer on the van's Wi-Fi.</p>
        <p class="faint small">App build {document.documentElement.dataset.build || '—'}. Fault descriptions and procedures come from the fault library loaded on the scanner.</p>
      </Card>
    </div>
  );
}

export function System() {
  const [tab, setTab] = useState(() => {
    const q = new URLSearchParams(location.hash.split('?')[1] || '');
    return TABS.some(t => t.value === q.get('tab')) ? q.get('tab') : pref('system.tab', 'overview');
  });
  useEffect(() => setPref('system.tab', tab), [tab]);
  return (
    <div class="stack">
      <div class="page-head"><div><h2>System</h2><p>Scanner health, network, tire sensors, storage, alert sounds, logs and updates.</p></div></div>
      <Tabs tabs={TABS} value={tab} onChange={setTab} />
      {tab === 'overview' && <Overview />}
      {tab === 'network' && <Network />}
      {tab === 'tires' && <TireSensors />}
      {tab === 'storage' && <><Storage /><ClockCard /></>}
      {tab === 'alerts' && <div class="stack"><AudioSettings /><SafetyAlerts /></div>}
      {tab === 'logs' && <div class="stack">
        <LogPanel title="Activity log" icon="logs" subtitle="Plain-language scanner events: connections, module visits, faults." path="/api/activity-log" exportPath="antlink-activity-log.txt" clear={api.clearActivity} />
        <LogPanel title="Raw transport log" icon="chip" subtitle="K-line bytes for advanced troubleshooting." path="/log" exportPath="antlink-raw-log.txt" />
      </div>}
      {tab === 'update' && <Update />}
      {tab === 'app' && <AppSettings />}
    </div>
  );
}
