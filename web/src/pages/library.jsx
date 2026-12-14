import {useMemo, useState} from 'preact/hooks';
import {Card, Badge, Icon, Notice, Empty, Spinner, Button, Search, Progress} from '../ui.jsx';
import {usePack} from '../lib/usepack.js';
import {FAMILY_LABELS} from '../lib/dtcpack.js';
import {searchUrl} from '../lib/faults.js';

const plain = t => String(t || '').replace(/[\x02\x03]/g, '');

function CodeDetail({pack, family, code}) {
  const f = pack.family(family);
  const records = f?.records.filter(r => r.code === code) || [];
  const guides = f?.guides.filter(g => g.code === code) || [];
  if (!records.length && !guides.length) return <Notice tone="warn">{code} is not in the {FAMILY_LABELS[family] || family} reference.</Notice>;
  return (
    <div class="stack">
      <div class="page-head">
        <div>
          <p class="small muted" style={{margin: 0}}><a href="#/library">Code library</a> · {FAMILY_LABELS[family]}</p>
          <h2><span class="code tone-info" style={{fontSize: 20}}>{code}</span> {records[0]?.label}</h2>
        </div>
        <div class="page-actions">
          {guides.length > 0 && <a class="btn btn-primary" href={'#/guide/' + family + '/' + encodeURIComponent(code)}><Icon name="wrench" size={16} /><span>Troubleshoot</span></a>}
          <a class="btn btn-secondary" href={searchUrl({code, family})} target="_blank" rel="noopener noreferrer"><Icon name="search" size={16} /><span>Search the web</span></a>
        </div>
      </div>
      <Card title="Failure types" icon="layers" subtitle="The computer reports one of these alongside the code" pad={false}>
        <div class="table-wrap">
          <table class="table">
            <thead><tr><th>Type</th><th>Meaning</th><th>Notes</th></tr></thead>
            <tbody>
              {records.map(r => (
                <tr>
                  <td class="mono">{r.subFault === null ? '—' : family === 'cr2' ? 'mask ' + r.subFault : 'symptom ' + r.subFault}</td>
                  <td>{r.definition || r.meaning || r.label}</td>
                  <td class="muted small">{r.notes}</td>
                </tr>
              ))}
            </tbody>
          </table>
        </div>
      </Card>
      {guides.length > 0 && (
        <Card title="Troubleshooting procedures" icon="wrench" pad={false}>
          <div class="list">
            {guides.map(g => (
              <a class="list-item" href={'#/guide/' + family + '/' + encodeURIComponent(code) + '?p=' + g.procedure}>
                <Icon name="wrench" /><span class="grow"><span class="title">{plain(g.variant)}</span><span class="sub">{pack.procedure(g.procedure)?.stepCount} steps{g.values.length ? ' · for failure type ' + g.values.join(', ') : ''}</span></span><Icon name="right" />
              </a>
            ))}
          </div>
        </Card>
      )}
      {records[0]?.page ? <p class="faint small">Reference: {pack.source}, page {records[0].page}</p> : null}
    </div>
  );
}

export function Library({family, code}) {
  const {pack, error, progress} = usePack();
  const [query, setQuery] = useState('');
  const [fam, setFam] = useState('all');
  const index = useMemo(() => {
    if (!pack) return [];
    const out = [];
    for (const f of pack.families) {
      const seen = new Map();
      for (const r of f.records) if (!seen.has(r.code)) seen.set(r.code, {family: f.id, code: r.code, label: r.label, guides: 0});
      for (const g of f.guides) { const e = seen.get(g.code); if (e) e.guides++; }
      out.push(...seen.values());
    }
    return out;
  }, [pack]);
  if (error) return <Notice tone="bad" title="Fault library unavailable">{error.message}</Notice>;
  if (!pack) return progress !== null ? <Card title="Downloading the fault library" icon="download"><Progress value={progress} /></Card> : <Spinner label="Opening the fault library…" />;
  if (family && code) return <CodeDetail pack={pack} family={family} code={code} />;
  const q = query.trim().toLowerCase();
  const results = index.filter(e => (fam === 'all' || e.family === fam) && (!q || (e.code + ' ' + e.label).toLowerCase().includes(q)));
  return (
    <div class="stack">
      <div class="page-head"><div>
        <h2>Code library</h2>
        <p>Look up any fault code for every system on the T1N, including ones the scanner can't read yet. {index.length.toLocaleString()} codes from {pack.source}.</p>
      </div></div>
      <div class="toolbar">
        <Search value={query} onInput={setQuery} placeholder="Code or words, e.g. P0100 or glow" autoFocus />
        <select class="input" style={{maxWidth: 240}} value={fam} onChange={e => setFam(e.currentTarget.value)} aria-label="System">
          <option value="all">All systems</option>
          {pack.families.filter(f => f.recordCount).map(f => <option value={f.id}>{FAMILY_LABELS[f.id] || f.label}</option>)}
        </select>
      </div>
      <Card pad={false}>
        {!results.length ? <Empty icon="search" title="No matching codes" /> : (
          <div class="table-wrap">
            <table class="table">
              <thead><tr><th>Code</th><th>Description</th><th>System</th><th class="r">Guide</th></tr></thead>
              <tbody>
                {results.slice(0, 300).map(e => (
                  <tr class="clickable" onClick={() => { location.hash = '#/library/' + e.family + '/' + encodeURIComponent(e.code); }}>
                    <td><span class="code">{e.code}</span></td>
                    <td>{e.label}</td>
                    <td class="muted small">{FAMILY_LABELS[e.family]}</td>
                    <td class="r">{e.guides ? <Badge tone="info">{e.guides}</Badge> : ''}</td>
                  </tr>
                ))}
              </tbody>
            </table>
          </div>
        )}
        {results.length > 300 && <p class="muted small" style={{padding: '10px 18px'}}>Showing 300 of {results.length}. Refine the search to narrow it down.</p>}
      </Card>
    </div>
  );
}
