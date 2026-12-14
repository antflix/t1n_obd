import {useEffect, useMemo, useState} from 'preact/hooks';
import {Card, Badge, Icon, Notice, Empty, Spinner, Button, Search, Progress, Modal} from '../ui.jsx';
import {usePack} from '../lib/usepack.js';
import {blocks, FAMILY_LABELS, MODULE_FAMILY, guidesFor} from '../lib/dtcpack.js';
import {useFaults, useSensors, useStatus} from '../lib/store.js';
import {D} from '../lib/api.js';
import {enrichFault, relatedMetrics, MODULE_NAMES} from '../lib/faults.js';
import {fmtValue, saveFile, esc} from '../lib/format.js';
import {pref, setPref} from '../lib/idb.js';
import {humanize} from '../lib/drivelog.js';
import {guideLink} from './faults.jsx';
import {go} from '../lib/router.js';

// \x02..\x03 marks bold measurements/names in the manual text.
function Rich({text}) {
  const parts = String(text).split(/(\x02[^\x03]*\x03)/g);
  return <>{parts.map(p => (p[0] === '\x02' ? <b>{p.slice(1, -1)}</b> : p))}</>;
}

export function Blocks({text, numbered = true}) {
  let n = 0;
  return (
    <>
      {blocks(text).map(b => {
        if (b.kind === 'action') { n++; return <div class="blk blk-action">{numbered && <span class="n">{n}</span>}<div><Rich text={b.text} /></div></div>; }
        if (b.kind === 'warning' || b.kind === 'caution' || b.kind === 'note') return <div class={'blk blk-' + b.kind}><Icon name={b.kind === 'note' ? 'info' : 'fault'} size={17} /><div>{b.kind !== 'note' && <b>{b.kind === 'warning' ? 'Warning: ' : 'Caution: '}</b>}<Rich text={b.text} /></div></div>;
        if (b.kind === 'field') return <div class="blk blk-field"><b>{b.label}</b><span><Rich text={b.text} /></span></div>;
        if (b.kind === 'cause') return <li class="blk"><Rich text={b.text} /></li>;
        return <p class={'blk blk-' + b.kind}><Rich text={b.text} /></p>;
      })}
    </>
  );
}

const plain = t => String(t || '').replace(/[\x02\x03]/g, '');

// Buttons for manual steps that this scanner can help with.
function StepHelpers({text, family}) {
  const t = plain(text).toLowerCase();
  const out = [];
  if (/\b(read|record|check)\b[^.]*\bdtc/.test(t)) out.push(<a class="chip" href="#/faults"><Icon name="fault" size={14} />Open fault codes</a>);
  if (/erase[^.]*dtc/.test(t)) out.push(<a class="chip" href="#/faults"><Icon name="trash" size={14} />Clear engine codes</a>);
  if (/actuat|output test|activate/.test(t)) out.push(<a class="chip" href="#/tests"><Icon name="test" size={14} />Actuator tests</a>);
  if (/monitor|observe|with the drb[^.]*(read|display)|data list|sensor (voltage|value)|actual value/.test(t)) out.push(<a class="chip" href={'#/live/' + Math.max(0, MODULE_FAMILY.indexOf(family))}><Icon name="live" size={14} />Live data</a>);
  if (/road test|drive the vehicle/.test(t)) out.push(<a class="chip" href="#/logs"><Icon name="logs" size={14} />Drive logs</a>);
  if (!out.length) return null;
  return <div class="inline-actions"><span class="small muted" style={{alignSelf: 'center'}}>AntLink can help:</span>{out}</div>;
}

function RelatedReadings({family, title}) {
  const status = useStatus();
  const module = MODULE_FAMILY.indexOf(family);
  const related = relatedMetrics(family, title);
  const live = status.data?.moduleId === module;
  const sensors = useSensors(live && related.length > 0);
  if (!related.length || module < 0) return null;
  const items = new Map((sensors.data?.moduleId === module ? sensors.data.items : []).map(i => [i.id, i]));
  return (
    <Card title="Related readings" icon="live" subtitle={live ? 'Live from ' + MODULE_NAMES[module] : 'Live when the scanner is on ' + MODULE_NAMES[module]}>
      <div class="kv">
        {related.map(r => {
          const item = items.get(r.id);
          const fresh = item && D.sensorFresh(item, sensors.data.received, Date.now());
          const f = item ? fmtValue(item.value, item.unit) : null;
          return <div class="kv-row"><dt>{item?.label || humanize(r.id)}{r.role === 'primary' && <> <Badge tone="info">key</Badge></>}</dt><dd>{fresh ? f.value + ' ' + f.unit : <span class="faint">—</span>}</dd></div>;
        })}
      </div>
    </Card>
  );
}

function report(proc, code, family, path, notes) {
  const lines = ['AntLink troubleshooting report', 'Procedure: ' + plain(proc.title), 'Code: ' + (code || '—') + ' (' + (FAMILY_LABELS[family] || family) + ')', 'Date: ' + new Date().toLocaleString(), ''];
  for (const p of path) {
    const s = proc.steps.get(p.step);
    lines.push('Step ' + p.step + ': ' + blocks(s?.text).filter(b => b.kind === 'question').map(b => plain(b.text)).join(' ') + (p.answer ? '  ->  ' + p.answer : ''));
  }
  if (notes) lines.push('', 'Notes:', notes);
  lines.push('', 'Source: ' + proc.sourceFile + (proc.pages ? ' p. ' + proc.pages : ''), 'Imported manual reference; verify against the factory service information.');
  return lines.join('\n');
}

function Runner({pack, family, code, procIndex}) {
  const proc = pack.procedure(procIndex);
  const key = 'guide.' + procIndex;
  const [state, setState] = useState(() => {
    const saved = pref(key, null);
    return saved && saved.path?.length && proc?.steps.has(saved.path[saved.path.length - 1].step) ? saved : {path: [{step: proc?.entryStep}], result: null};
  });
  const [notes, setNotes] = useState(() => pref(key + '.notes', ''));
  const [showMap, setShowMap] = useState(false);
  useEffect(() => { setPref(key, state); }, [state]);
  useEffect(() => { setPref(key + '.notes', notes); }, [notes]);
  if (!proc) return <Notice tone="bad">This procedure is not in the installed fault library.</Notice>;
  const current = state.path[state.path.length - 1];
  const step = proc.steps.get(current.step);
  const visited = new Set(state.path.map(p => p.step));
  const choose = choice => {
    const path = state.path.slice(0, -1).concat({...current, answer: choice.label});
    if (choice.target) setState({path: [...path, {step: choice.target}], result: null});
    else setState({path, result: choice});
    document.querySelector('.step-card')?.scrollIntoView({behavior: 'smooth', block: 'start'});
  };
  const back = () => {
    if (state.result) { setState({path: state.path.map((p, i) => (i === state.path.length - 1 ? {step: p.step} : p)), result: null}); return; }
    if (state.path.length > 1) { const path = state.path.slice(0, -1); path[path.length - 1] = {step: path[path.length - 1].step}; setState({path, result: null}); }
  };
  const restart = () => setState({path: [{step: proc.entryStep}], result: null});
  const finished = !!state.result || (step?.terminal && !step.choices.length);
  const steps = [...proc.steps.keys()].sort((a, b) => a - b);
  const done = Math.min(0.97, visited.size / Math.max(4, Math.min(steps.length, visited.size + 3)));
  return (
    <div class="stack">
      <div class="page-head">
        <div>
          <p class="small muted" style={{margin: 0}}><a href="#/guide">Troubleshoot</a> · {FAMILY_LABELS[family] || family}{code ? ' · ' + code : ''}</p>
          <h2>{plain(proc.title)}</h2>
        </div>
        <div class="page-actions no-print">
          <Button icon="left" onClick={back} disabled={state.path.length < 2 && !state.result}>Back</Button>
          <Button icon="refresh" onClick={restart}>Restart</Button>
          <Button icon="print" onClick={() => window.print()}>Print</Button>
          <Button icon="download" onClick={() => saveFile('troubleshooting-' + (code || 'procedure') + '.txt', report(proc, code, family, state.path, notes))}>Report</Button>
        </div>
      </div>
      <Notice tone="info" icon="book">Factory service-manual procedure (imported). Steps do not operate the scanner. Follow all safety notes, and verify readings against the service information for your exact vehicle.</Notice>
      <div class="guide">
        <div class="stack">
          <Progress value={finished ? 1 : done} label="Progress" />
          {step ? (
            <div class="step-card">
              <div class="step-head">
                <span class="step-num">{step.number}</span>
                <div class="grow"><strong>Step {step.number}</strong><div class="small muted">{state.path.length > 1 ? 'Step ' + state.path.length + ' of your path' : 'Start here'}{step.pages ? ' · manual p. ' + step.pages : ''}</div></div>
                {step.review && <Badge tone="warn">Check against manual</Badge>}
              </div>
              <div class="step-body"><Blocks text={step.text} /></div>
              <StepHelpers text={step.text} family={family} />
              {step.review && step.reviewReason && <div class="inline-actions"><Notice tone="warn">{step.reviewReason}</Notice></div>}
              {!state.result && step.choices.length > 0 && (
                <div class="choices">
                  {step.choices.map(c => {
                    const yes = /^yes/i.test(c.label), no = /^no/i.test(c.label);
                    const goes = blocks(c.text).find(b => b.kind === 'goto');
                    return (
                      <button type="button" class={'choice' + (yes ? ' yes' : no ? ' no' : '')} onClick={() => choose(c)}>
                        <strong>{plain(c.label)}</strong>
                        <span>{c.target ? 'Continue to step ' + c.target : goes ? plain(goes.text) : 'See the result'}</span>
                      </button>
                    );
                  })}
                </div>
              )}
              {state.result && (
                <div style={{padding: '0 20px 20px'}}>
                  <div class="result-card">
                    <div class="row" style={{marginBottom: 8}}><Icon name="check" /><strong>You answered “{plain(state.result.label)}”</strong></div>
                    <div class="step-body" style={{padding: 0}}><Blocks text={state.result.text || 'Procedure complete.'} /></div>
                  </div>
                </div>
              )}
              {finished && <div class="inline-actions"><Button variant="primary" icon="check" onClick={() => go('/faults')}>Back to fault codes</Button><Button icon="refresh" onClick={restart}>Start over</Button></div>}
            </div>
          ) : <Notice tone="bad">Step {current.step} is missing from this procedure.</Notice>}
          <Card title="Your notes" icon="book" subtitle="Saved on this device with your progress">
            <textarea class="input" rows={4} value={notes} placeholder="Measurements, part numbers, what you found…" onInput={e => setNotes(e.currentTarget.value)} />
          </Card>
        </div>
        <div class="stack">
          <Card title="Your path" icon="flag" actions={<Button size="sm" variant="ghost" icon="grid" onClick={() => setShowMap(true)}>Map</Button>}>
            <div class="path">
              {state.path.map((p, i) => {
                const s = proc.steps.get(p.step);
                const q = blocks(s?.text).find(b => b.kind === 'question');
                return (
                  <div class={'path-item' + (i === state.path.length - 1 && !state.result ? ' current' : '')}>
                    <span class="pn">{p.step}</span>
                    <div class="grow"><div>{q ? plain(q.text) : 'Step ' + p.step}</div>{p.answer && <Badge tone={/^yes/i.test(p.answer) ? 'ok' : /^no/i.test(p.answer) ? 'bad' : 'info'}>{plain(p.answer)}</Badge>}</div>
                  </div>
                );
              })}
            </div>
          </Card>
          {proc.conditions && <Card title="When this code sets" icon="info"><div class="stack" style={{gap: 6}}><Blocks text={proc.conditions} numbered={false} /></div></Card>}
          {proc.causes && <Card title="Possible causes" icon="sparkle"><ul style={{margin: 0, paddingLeft: 18}} class="stack small"><Blocks text={proc.causes} /></ul></Card>}
          <RelatedReadings family={family} title={plain(proc.title)} />
          <p class="faint small">{proc.sourceFile}{proc.pages ? ' · pages ' + proc.pages : ''}{proc.sourceId ? ' · ' + proc.sourceId : ''}</p>
        </div>
      </div>
      <Modal open={showMap} onClose={() => setShowMap(false)} title="Procedure map" wide>
        <p class="muted small">Every step in this procedure. Highlighted steps are on your path. Jumping skips the questions in between, so use it to review, not to shortcut a diagnosis.</p>
        <div class="flow">
          {steps.map(n => {
            const s = proc.steps.get(n);
            return <button type="button" class={'flow-node' + (visited.has(n) ? ' visited' : '') + (n === current.step ? ' current' : '') + (s.terminal ? ' terminal' : '')}
              title={plain(blocks(s.text).find(b => b.kind === 'question')?.text || '')} onClick={() => { setState({path: [...state.path.map((p, i) => (i === state.path.length - 1 ? {...p, answer: p.answer || 'Jumped'} : p)), {step: n}], result: null}); setShowMap(false); }}>{n}</button>;
          })}
        </div>
      </Modal>
    </div>
  );
}

function PickProcedure({pack, family, code, sub, kind}) {
  const subFault = sub !== null && sub !== undefined ? {state: 'known', kind: kind || (family === 'cr2' ? 'cr2-mask' : 'egs-symptom'), value: Number(sub)} : null;
  const g = guidesFor(pack, family, code, subFault);
  const list = g.entries.length ? g.entries : g.all || [];
  const records = pack.family(family)?.records.filter(r => r.code === code) || [];
  return (
    <div class="stack">
      <div class="page-head"><div>
        <p class="small muted" style={{margin: 0}}><a href="#/guide">Troubleshoot</a> · {FAMILY_LABELS[family] || family}</p>
        <h2>{code} · {records[0]?.label || 'Troubleshooting'}</h2>
        <p>{g.matched && g.entries.length ? 'These procedures match the failure type the computer reported.' : g.matched ? 'No procedure is verified for the reported failure type; all procedures for this code are listed.' : 'Choose the procedure that matches what you see.'}</p>
      </div></div>
      {!list.length ? <Card><Empty icon="wrench" title="No step-by-step procedure for this code">Check the code reference for its description, or search the web for this code.</Empty></Card> : (
        <Card pad={false}>
          <div class="list">
            {list.map(e => {
              const proc = pack.procedure(e.procedure);
              return (
                <a class="list-item" href={'#/guide/' + family + '/' + encodeURIComponent(code) + '?p=' + e.procedure}>
                  <Icon name="wrench" />
                  <span class="grow"><span class="title">{plain(e.variant || proc?.title)}</span><span class="sub">{proc?.stepCount} steps{e.flags & 2 ? ' · some steps need checking against the manual' : ''}{pref('guide.' + e.procedure, null) ? ' · in progress' : ''}</span></span>
                  <Icon name="right" />
                </a>
              );
            })}
          </div>
        </Card>
      )}
    </div>
  );
}

function GuideHome({pack}) {
  const faults = useFaults();
  const [query, setQuery] = useState('');
  const [family, setFamily] = useState('all');
  const current = (faults.data?.modules || []).flatMap(m => m.codes.map(c => enrichFault(pack, m.module, c))).filter(f => f.guides.entries.length || f.guides.all?.length);
  const library = useMemo(() => pack.families.flatMap(f => f.library.map(l => ({family: f.id, variant: plain(l.variant), aliases: l.aliases.map(plain), procedure: l.procedure}))), [pack]);
  const q = query.trim().toLowerCase();
  const results = library.filter(l => (family === 'all' || l.family === family) && (!q || (l.variant + ' ' + l.aliases.join(' ')).toLowerCase().includes(q)));
  const families = pack.families.filter(f => f.libraryCount);
  return (
    <div class="stack">
      <div class="page-head"><div>
        <h2>Troubleshoot</h2>
        <p>Step-by-step diagnostic procedures from the factory service manuals. Start from a fault code, or search by symptom or component.</p>
      </div></div>
      {current.length > 0 && (
        <Card title="Start from your fault codes" icon="fault" pad={false}>
          <div class="list">
            {current.map(f => (
              <a class="list-item" href={guideLink(f, f.guides.entries.length === 1 ? f.guides.entries[0].procedure : undefined)}>
                <span class={'code tone-' + (f.state?.tone || 'warn')}>{f.code}</span>
                <span class="grow"><span class="title">{f.title}</span><span class="sub">{MODULE_NAMES[f.module]} · {f.details[0] || f.subLabel}</span></span>
                <Badge tone="info">{f.guides.entries.length || f.guides.all.length} procedure{(f.guides.entries.length || f.guides.all.length) === 1 ? '' : 's'}</Badge>
                <Icon name="right" />
              </a>
            ))}
          </div>
        </Card>
      )}
      <Card title="Procedure library" icon="book" subtitle={library.length + ' procedures across ' + families.length + ' systems'}>
        <div class="toolbar">
          <Search value={query} onInput={setQuery} placeholder="Symptom or component, e.g. glow plug, no start, blower" />
          <select class="input" style={{maxWidth: 240}} value={family} onChange={e => setFamily(e.currentTarget.value)} aria-label="System">
            <option value="all">All systems</option>
            {families.map(f => <option value={f.id}>{FAMILY_LABELS[f.id] || f.label} ({f.libraryCount})</option>)}
          </select>
        </div>
        {!results.length ? <Empty icon="search" title="No matching procedures">Try a different word, or search the code library.</Empty> : (
          <div class="list" style={{margin: '0 -18px -18px'}}>
            {results.slice(0, 150).map(l => (
              <a class="list-item" href={'#/guide/' + l.family + '/-?p=' + l.procedure}>
                <Icon name="wrench" />
                <span class="grow"><span class="title">{l.variant}</span><span class="sub">{FAMILY_LABELS[l.family]}{l.aliases.length ? ' · also: ' + l.aliases.slice(0, 3).join(', ') : ''}</span></span>
                <Icon name="right" />
              </a>
            ))}
          </div>
        )}
      </Card>
    </div>
  );
}

export function Guide({family, code, proc, sub, kind}) {
  const {pack, error, progress} = usePack();
  if (error) return <Notice tone="bad" title="Fault library unavailable">{error.message}</Notice>;
  if (!pack) return progress !== null ? <Card title="Downloading the fault library" icon="download" subtitle="One time; it is kept on this device"><Progress value={progress} /></Card> : <Spinner label="Opening the fault library…" />;
  if (proc !== null && proc !== undefined) return <Runner key={proc} pack={pack} family={family} code={code === '-' ? '' : code} procIndex={Number(proc)} />;
  if (family && code) return <PickProcedure pack={pack} family={family} code={code} sub={sub} kind={kind} />;
  return <GuideHome pack={pack} />;
}
