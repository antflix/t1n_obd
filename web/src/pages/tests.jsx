// Actuator and read-only tests. A faithful port of firmware/sdcard/operator-tests.js:
// browsing and reading status never sends a command; every output needs an
// explicit setup confirmation; a test this page started is cancelled if the
// page is left while it is running; recovery needs a physical confirmation.
import {useEffect, useMemo, useRef, useState} from 'preact/hooks';
import {Card, Badge, Icon, Notice, Empty, Spinner, Button, Search} from '../ui.jsx';
import {go} from '../lib/router.js';

async function call(path, options = {}) {
  const controller = new AbortController(), timer = setTimeout(() => controller.abort(), 9000);
  try {
    const res = await fetch(path, {cache: 'no-store', ...options, signal: controller.signal});
    const data = await res.json();
    return {ok: res.ok, data};
  } finally { clearTimeout(timer); }
}

const MODULE_ICON = {HVAC: 'wind', Cluster: 'gauge', Engine: 'gear', Transmission: 'gear', ABS: 'wheel', 'Shift lever': 'gear', 'Auxiliary heater': 'thermo', CTM: 'chip', SSM: 'chip', 'Original radio': 'speaker', 'Rear parking assist': 'van'};

function recoveryText(id, known) {
  if (id === 10) return 'needles returned to normal key-on readings.';
  if (id === 1) return 'blower is off and the normal knob works.';
  if (id === 3) return 'normal fresh-air and recirc controls work.';
  if (id === 28) return 'reversing lamps are off.';
  return known ? 'normal instrument readings and indications are restored.' : 'the physical output is off and normal controls work.';
}

function stateTone(s) {
  if (!s.state || s.state === 'idle') return 'neutral';
  if (s.state === 'stop unconfirmed') return 'bad';
  if (s.active || s.pending) return 'warn';
  if (/fail|declin|error|timeout/i.test(s.state)) return 'bad';
  return 'ok';
}

export function Tests({testId}) {
  const [catalog, setCatalog] = useState(null);
  const [catalogError, setCatalogError] = useState('');
  const [status, setStatus] = useState({});
  const [inFlight, setInFlight] = useState(false);
  const [notice, setNotice] = useState('');
  const [filter, setFilter] = useState('');
  const [setup, setSetup] = useState(false);
  const [normal, setNormal] = useState(false);
  const owner = useRef(0), statusRef = useRef(status), busy = useRef(false);
  statusRef.current = status;
  const selected = testId;

  const currentId = (s = status) => (Number.isInteger(s.id) && s.id > 0 ? s.id : 0);
  const hasCurrent = (s = status) => !!(s.id || s.pending || s.active || (s.state && s.state !== 'idle'));
  const needsAttention = (s = status) => !!(s.pending || s.active || s.state === 'stop unconfirmed');

  const select = id => { setNotice(''); setSetup(false); setNormal(false); go(id === null ? '/tests' : '/tests/' + id); };

  useEffect(() => {
    call('/operator-tests.json').then(r => { if (!r.ok || !Array.isArray(r.data.tests)) throw Error(); setCatalog(r.data.tests); })
      .catch(() => { setCatalog([]); setCatalogError('Test catalog unavailable. Reload the matching firmware/UI assets.'); });
  }, []);

  // Status every second while this page is open (the classic page did the same).
  useEffect(() => {
    let stop = false;
    const refresh = async () => {
      if (busy.current || document.hidden) return;
      try {
        const r = await call('/api/tests/status');
        if (!r.ok) throw Error();
        if (stop) return;
        setStatus(r.data);
      } catch { !stop && setNotice('Scanner status unavailable. Stop may be unconfirmed; reconnect and verify the physical output.'); }
    };
    refresh();
    const timer = setInterval(refresh, 1000);
    return () => { stop = true; clearInterval(timer); };
  }, []);

  // A test that owns diagnostics keeps the view on itself.
  useEffect(() => {
    if (needsAttention() && selected !== currentId()) select(currentId());
  }, [status, selected]);

  // Leaving the page (route change, tab close) cancels a test this page started.
  useEffect(() => {
    const cancelOnLeave = () => {
      const s = statusRef.current;
      if (owner.current && s.pending && owner.current === s.job && s.active) {
        navigator.sendBeacon('/api/tests/action', new URLSearchParams({action: 'cancel', job: owner.current}));
        owner.current = 0;
      }
    };
    window.addEventListener('pagehide', cancelOnLeave);
    return () => { cancelOnLeave(); window.removeEventListener('pagehide', cancelOnLeave); };
  }, []);

  // Drop a selection that isn't runnable and isn't the current job.
  useEffect(() => {
    if (catalog && selected !== null && !catalog.some(t => t.id === selected && t.enabled) && (!hasCurrent() || currentId() !== selected)) {
      if (status.job !== undefined) go('/tests');
    }
  }, [catalog, selected, status]);

  async function action(name, observation = 0) {
    if (busy.current) return;
    if (name === 'start' && !setup) { setNotice('Complete Before you start and check the setup confirmation.'); return; }
    if (name === 'recover' && !normal) { setNotice('Check normal physical operation, then check the recovery confirmation.'); return; }
    const body = new URLSearchParams({action: name, id: selected, job: status.job || 0, confirmed: setup || normal ? 'yes' : 'no', observation});
    busy.current = true; setInFlight(true); setNotice('Sending one request…');
    try {
      const r = await call('/api/tests/action', {method: 'POST', body});
      setStatus(r.data);
      if (r.ok && name === 'start') owner.current = r.data.job;
      setNotice(r.ok ? '' : r.data.error || r.data.message || 'Action declined. Check the active test and setup.');
      if (r.ok && name === 'recover') setNormal(false);
    } catch {
      setNotice('Connection interrupted. The command may have reached the scanner. Recheck status; do not repeat Start. Firmware still attempts bounded cleanup.');
    } finally { busy.current = false; setInFlight(false); }
  }

  const back = () => {
    if (status.pending && currentId() === selected) { setNotice('Stop Test first. If Stop is unconfirmed, retry or explicitly confirm normal physical operation.'); return; }
    select(null);
  };

  const groups = useMemo(() => {
    const out = new Map(), q = filter.trim().toLowerCase();
    for (const t of (catalog || []).filter(t => t.enabled && (t.title + ' ' + t.module + ' ' + t.id).toLowerCase().includes(q))) {
      if (!out.has(t.module)) out.set(t.module, []);
      out.get(t.module).push(t);
    }
    return [...out];
  }, [catalog, filter]);

  const headline = notice || (needsAttention() ? 'A test owns diagnostics. Stop or complete physical recovery before starting another test.' : 'Choose a test. Opening a guide sends no diagnostic commands.');

  if (!catalog) return <Spinner label="Loading tests…" />;

  if (selected === null) {
    const disabled = catalog.filter(t => !t.enabled);
    return (
      <div class="stack">
        <div class="page-head">
          <div><h2>Tests</h2><p>Switch a part on from the scanner and watch, listen or feel whether it works: blower stages, flaps, gauges, lamps and more. Each test explains the setup, what to look for and what the result means.</p></div>
          <div class="page-actions"><Search value={filter} onInput={setFilter} placeholder="Find a test or module" /></div>
        </div>
        <Notice tone={needsAttention() ? 'warn' : notice ? 'warn' : 'info'} title={needsAttention() ? 'A test is running' : undefined}
          action={hasCurrent() ? <Button size="sm" variant={needsAttention() ? 'primary' : 'secondary'} onClick={() => select(currentId())}>{needsAttention() ? 'View current test / Stop & recovery' : 'View last test result'}</Button> : null}>
          {headline}{hasCurrent() && <><br /><span class="small">{status.state} · {status.message}</span></>}
        </Notice>
        {catalogError && <Notice tone="bad">{catalogError}</Notice>}
        {groups.length ? groups.map(([module, tests]) => (
          <Card title={module} icon={MODULE_ICON[module] || 'test'}>
            <div class="test-grid">
              {tests.map(t => (
                <button type="button" class="test-card" onClick={() => select(needsAttention() ? currentId() : t.id)}>
                  <span class="tn">{t.id}</span>
                  <span style={{flex: 1}}><strong>{t.title}</strong><span>{t.kind} · Setup required</span></span>
                  <Icon name="right" size={16} />
                </button>
              ))}
            </div>
          </Card>
        )) : <Card><Empty icon="search" title="No runnable tests match">Try another test name or module.</Empty></Card>}
        {disabled.length > 0 && !filter && (
          <details class="card" style={{padding: '14px 18px'}}>
            <summary class="muted" style={{cursor: 'pointer', fontWeight: 600}}>{disabled.length} tests not available on this firmware</summary>
            <ul class="small muted" style={{margin: '10px 0 0', paddingLeft: 18}}>{disabled.map(t => <li><b>{t.module} · {t.title}</b> — {t.reason}</li>)}</ul>
          </details>
        )}
      </div>
    );
  }

  const same = hasCurrent() && currentId() === selected;
  const known = catalog.find(t => t.id === selected);
  const t = known || (same ? {id: currentId(), enabled: false, title: currentId() ? 'Test #' + currentId() : 'Current diagnostic job', module: 'Current job', kind: 'Status / recovery',
    reason: 'This job is not in the matching browser catalog. Reconnect with matching UI assets; do not start another test while recovery is pending.',
    setup: 'Check the current output and the status below.', run: 'No new test is available from this status view.', watch: 'Verify the physical output and normal controls.',
    stop: 'Use Stop or the explicit physical-recovery confirmation below when available.', implication: 'Keep the job and reply evidence. A command reply does not prove physical recovery.', evidence: ''} : null);
  if (!t) return <Spinner label="Checking the scanner…" />;
  const s = same ? status : {}, active = !!s.active, uncertain = s.state === 'stop unconfirmed', locked = needsAttention();
  const stage = !s.state || s.state === 'idle' ? 0 : active || s.pending ? 1 : 2;

  return (
    <div class="stack">
      <div class="row-between">
        <Button variant="ghost" icon="left" onClick={back}>All tests</Button>
        <Badge tone={stateTone(s)} dot>{s.state || 'Not started'}</Badge>
      </div>
      <div class="page-head" style={{marginBottom: 0}}>
        <div>
          <p class="small" style={{textTransform: 'uppercase', letterSpacing: '.06em', fontWeight: 700}}>{t.module} · #{t.id} · {t.kind}</p>
          <h2>{t.title}</h2>
        </div>
      </div>
      <Notice tone={notice ? 'warn' : locked ? 'warn' : 'info'} role="status">{headline}</Notice>
      {!t.enabled && <Notice tone="bad" title="Unavailable">{t.reason}</Notice>}

      <div class="grid grid-main">
        <div class="stepper">
          <Card>
            <div class={'stepper-item' + (stage > 0 ? ' done' : ' active')}>
              <span class="sn">{stage > 0 ? <Icon name="check" size={16} /> : 1}</span>
              <div>
                <h3>Before you start</h3>
                <p>{t.setup}</p>
                {t.enabled && !locked && (
                  <label class="check" style={{marginTop: 10}}>
                    <input type="checkbox" checked={setup} onChange={e => setSetup(e.currentTarget.checked)} />
                    <span>Setup complete; this is the fitted module and equipment.</span>
                  </label>
                )}
              </div>
            </div>
          </Card>
          <Card>
            <div class={'stepper-item' + (stage === 1 ? ' active' : stage > 1 ? ' done' : '')}>
              <span class="sn">{stage > 1 ? <Icon name="check" size={16} /> : 2}</span>
              <div>
                <h3>Run & observe</h3>
                <p>{t.run}</p>
                <p><b>Watch for:</b> {t.watch}</p>
                <p class="muted small">{t.stop}</p>
                <div class="row" style={{marginTop: 12}}>
                  {t.enabled && !locked && <Button variant="primary" size="lg" icon="play" disabled={inFlight} onClick={() => action('start')}>{same ? 'Run again' : 'Run Test'}</Button>}
                  {same && (s.pending || active || uncertain) && <Button variant="danger" size="lg" icon="stop" disabled={inFlight} onClick={() => action('stop')}>{uncertain ? 'Retry Stop' : t.kind === 'Read only' ? 'Stop read / Back' : 'Stop Test'}</Button>}
                  {same && t.enabled && s.state === 'ready' && <Button variant="primary" disabled={inFlight || (selected === 28 && !s.fresh)} onClick={() => action('next')}>{selected === 28 ? 'Turn lamps ON' : 'Second LCD pattern'}</Button>}
                  {inFlight && <Spinner label="Sending one request…" />}
                </div>
                {same && uncertain && (
                  <div class="notice tone-bad" style={{marginTop: 12, flexDirection: 'column', alignItems: 'stretch'}}>
                    <label class="check"><input type="checkbox" checked={normal} onChange={e => setNormal(e.currentTarget.checked)} /><span>I checked: {recoveryText(selected, !!known)}</span></label>
                    <div><Button variant="danger" onClick={() => action('recover')} disabled={inFlight}>Confirm physical recovery & resume</Button></div>
                  </div>
                )}
              </div>
            </div>
          </Card>
          <Card>
            <div class={'stepper-item' + (stage === 2 ? ' active' : '')} aria-live="polite">
              <span class="sn">3</span>
              <div>
                <h3>Result / what it means</h3>
                <div class="state-big">{s.state || 'Not started'}</div>
                <p>{s.message || 'No command has been sent.'}</p>
                {s.hasSample && (
                  <div class={'notice ' + (s.fresh ? 'tone-info' : 'tone-warn')} style={{display: 'block'}}>
                    <b>{s.fresh ? 'Fresh' : 'STALE / last reply'}</b> · Supply {Number(s.sample.supplyV).toFixed(2)} V · Raw selector {s.sample.selectorRaw}<br />
                    Actual-values lamp bit: {s.sample.actualLamp ? 'set' : 'clear'} · Guided command bit: {s.sample.guidedLampCommand ? 'set' : 'clear'}<br />
                    Plus: {s.sample.plus ? 'set' : 'clear'} · Minus: {s.sample.minus ? 'set' : 'clear'}. <span class="muted">Bits are module readouts, not proof the lamps lit.</span>
                  </div>
                )}
                {same && !active && t.kind === 'Output test' && (
                  <div style={{marginTop: 12}}>
                    <p><b>Did you observe the requested output?</b></p>
                    <div class="row">
                      {[[1, 'Yes', 'check'], [2, 'No', 'x'], [0, 'Not checked', 'info']].map(([value, label, icon]) => (
                        <Button icon={icon} variant={s.observation === value ? 'primary' : 'secondary'} aria-pressed={s.observation === value} disabled={inFlight} onClick={() => action('observe', value)}>{label}</Button>
                      ))}
                    </div>
                  </div>
                )}
                <p style={{marginTop: 12}}>{s.observation === 1 ? 'You observed the output. Confirm normal operation after the test. This does not verify calibration or the whole system.' : t.implication}</p>
                {t.evidence && <p class="muted small">{t.evidence}</p>}
              </div>
            </div>
          </Card>
        </div>
        <div class="stack">
          <Card title="Job details" icon="info">
            {same ? (
              <dl class="kv">
                <div class="kv-row"><dt>Command</dt><dd>{s.command}</dd></div>
                <div class="kv-row"><dt>Cleanup</dt><dd>{s.cleanup}</dd></div>
                <div class="kv-row"><dt>Physical observation</dt><dd>{s.observation === 1 ? 'Observed (your input)' : s.observation === 2 ? 'Not observed (your input)' : 'Not checked'}</dd></div>
                <div class="kv-row"><dt>Job</dt><dd>{s.job}</dd></div>
              </dl>
            ) : <p class="muted">No command has been sent for this test.</p>}
          </Card>
          {same && (
            <Card title="Request evidence" icon="layers">
              <p class="small muted">Start / read reply</p>
              <pre class="log-view" style={{maxHeight: 160}}>{s.startReply || 'No confirmed reply'}</pre>
              <p class="small muted" style={{marginTop: 10}}>Stop / cleanup reply</p>
              <pre class="log-view" style={{maxHeight: 160}}>{s.stopReply || 'No confirmed reply'}</pre>
            </Card>
          )}
          <Notice tone="info" icon="shield">Leaving this page while a test you started is running sends Cancel. The scanner always attempts its own bounded cleanup.</Notice>
        </div>
      </div>
    </div>
  );
}
