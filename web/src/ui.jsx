import {useEffect, useState, useRef} from 'preact/hooks';
import {createContext} from 'preact';
import {useContext} from 'preact/hooks';

// Stroke icons, 24x24 grid.
const ICONS = {
  home: 'M3 10.5 12 3l9 7.5V20a1 1 0 0 1-1 1h-5v-6H9v6H4a1 1 0 0 1-1-1z',
  live: 'M3 12h4l3-8 4 16 3-8h4',
  fault: 'M12 3 2 20h20L12 3zM12 10v4M12 17.5v.01',
  wrench: 'M14.7 6.3a4 4 0 0 0-5.4 5.2L3 17.8V21h3.2l6.3-6.3a4 4 0 0 0 5.2-5.4l-2.6 2.6-2.5-.5-.5-2.5z',
  logs: 'M4 19V5M4 19h16M8 15l3-4 3 2 5-6',
  history: 'M3 12a9 9 0 1 0 3-6.7L3 8M3 3v5h5M12 7v5l3 2',
  test: 'M9 3h6M10 3v6l-5 9a2 2 0 0 0 1.7 3h10.6A2 2 0 0 0 19 18l-5-9V3M7.5 14h9',
  settings: 'M12 15a3 3 0 1 0 0-6 3 3 0 0 0 0 6zM19.4 15a1.7 1.7 0 0 0 .3 1.8l.1.1a2 2 0 1 1-2.8 2.8l-.1-.1a1.7 1.7 0 0 0-1.8-.3 1.7 1.7 0 0 0-1 1.5V21a2 2 0 1 1-4 0v-.1a1.7 1.7 0 0 0-1.1-1.5 1.7 1.7 0 0 0-1.8.3l-.1.1a2 2 0 1 1-2.8-2.8l.1-.1a1.7 1.7 0 0 0 .3-1.8 1.7 1.7 0 0 0-1.5-1H3a2 2 0 1 1 0-4h.1a1.7 1.7 0 0 0 1.5-1.1 1.7 1.7 0 0 0-.3-1.8l-.1-.1a2 2 0 1 1 2.8-2.8l.1.1a1.7 1.7 0 0 0 1.8.3H9a1.7 1.7 0 0 0 1-1.5V3a2 2 0 1 1 4 0v.1a1.7 1.7 0 0 0 1 1.5 1.7 1.7 0 0 0 1.8-.3l.1-.1a2 2 0 1 1 2.8 2.8l-.1.1a1.7 1.7 0 0 0-.3 1.8V9a1.7 1.7 0 0 0 1.5 1H21a2 2 0 1 1 0 4h-.1a1.7 1.7 0 0 0-1.5 1z',
  book: 'M4 5a2 2 0 0 1 2-2h13v16H6a2 2 0 0 0-2 2zM4 21a2 2 0 0 1 2-2h13v2H6M8 7h7',
  wifi: 'M2 8.8a15 15 0 0 1 20 0M5 12.5a10 10 0 0 1 14 0M8.5 16a5 5 0 0 1 7 0M12 19.5v.01',
  chip: 'M7 7h10v10H7zM10 3v4M14 3v4M10 17v4M14 17v4M3 10h4M3 14h4M17 10h4M17 14h4',
  download: 'M12 3v12M7 10l5 5 5-5M4 21h16',
  upload: 'M12 21V9M7 14l5-5 5 5M4 3h16',
  search: 'M11 18a7 7 0 1 0 0-14 7 7 0 0 0 0 14zM21 21l-5-5',
  x: 'M6 6l12 12M18 6 6 18',
  right: 'M9 6l6 6-6 6',
  left: 'M15 6l-6 6 6 6',
  down: 'M6 9l6 6 6-6',
  up: 'M6 15l6-6 6 6',
  check: 'M5 12.5l4.5 4.5L19 7',
  info: 'M12 21a9 9 0 1 0 0-18 9 9 0 0 0 0 18zM12 11v5M12 7.5v.01',
  refresh: 'M20 11a8 8 0 0 0-14.3-4.6L4 8M4 4v4h4M4 13a8 8 0 0 0 14.3 4.6L20 16M20 20v-4h-4',
  play: 'M7 4.5v15l12-7.5z',
  stop: 'M6 6h12v12H6z',
  pause: 'M8 5v14M16 5v14',
  moon: 'M20 14.5A8 8 0 0 1 9.5 4 8 8 0 1 0 20 14.5z',
  sun: 'M12 16a4 4 0 1 0 0-8 4 4 0 0 0 0 8zM12 2v2M12 20v2M4.9 4.9l1.4 1.4M17.7 17.7l1.4 1.4M2 12h2M20 12h2M4.9 19.1l1.4-1.4M17.7 6.3l1.4-1.4',
  more: 'M5 12h.01M12 12h.01M19 12h.01',
  menu: 'M4 6h16M4 12h16M4 18h16',
  thermo: 'M14 14.8V4a2 2 0 1 0-4 0v10.8a4 4 0 1 0 4 0z',
  gauge: 'M12 14l4-4M3.3 17a9 9 0 1 1 17.4 0',
  fuel: 'M4 21V5a2 2 0 0 1 2-2h6a2 2 0 0 1 2 2v16M3 21h12M4 10h10M14 8l3 3v6a1.5 1.5 0 0 0 3 0V8l-3-3',
  bolt: 'M13 2 4 14h7l-1 8 9-12h-7z',
  gear: 'M12 8v8M8 8v8M16 8v4h-8M6 4h12a2 2 0 0 1 2 2v12a2 2 0 0 1-2 2H6a2 2 0 0 1-2-2V6a2 2 0 0 1 2-2z',
  wind: 'M3 8h11a3 3 0 1 0-3-3M3 12h15a3 3 0 1 1-3 3M3 16h7',
  leaf: 'M5 21c0-9 5-14 15-16-1 10-6 15-15 16zM5 21l7-7',
  wheel: 'M12 21a9 9 0 1 0 0-18 9 9 0 0 0 0 18zM12 15a3 3 0 1 0 0-6 3 3 0 0 0 0 6zM12 3v6M12 15v6M3 12h6M15 12h6',
  filter: 'M3 5h18l-7 8v6l-4 2v-8z',
  pin: 'M12 17v5M8 3h8l-1 6 3 3v2H6v-2l3-3z',
  external: 'M14 4h6v6M20 4l-9 9M18 14v5a1 1 0 0 1-1 1H5a1 1 0 0 1-1-1V7a1 1 0 0 1 1-1h5',
  copy: 'M9 9h11v11H9zM5 15H4V4h11v1',
  trash: 'M4 7h16M10 11v6M14 11v6M5 7l1 13h12l1-13M9 7V4h6v3',
  clock: 'M12 21a9 9 0 1 0 0-18 9 9 0 0 0 0 18zM12 7v5l3 2',
  battery: 'M3 8h15v8H3zM21 11v2M6 11v2',
  layers: 'M12 3l9 5-9 5-9-5zM3 13l9 5 9-5',
  table: 'M3 5h18v14H3zM3 10h18M3 15h18M9 5v14',
  scatter: 'M4 20h16M4 20V4M8 15h.01M11 11h.01M15 13h.01M17 7h.01M9 8h.01M14 17h.01',
  grid: 'M4 4h7v7H4zM13 4h7v7h-7zM4 13h7v7H4zM13 13h7v7h-7z',
  flag: 'M5 21V4M5 4h11l-2 4 2 4H5',
  shield: 'M12 3l8 3v6c0 5-3.5 8-8 9-4.5-1-8-4-8-9V6z',
  sparkle: 'M12 3l2 5 5 2-5 2-2 5-2-5-5-2 5-2z',
  print: 'M7 9V3h10v6M7 17H4v-7h16v7h-3M7 14h10v7H7z',
  bell: 'M6 16V11a6 6 0 1 1 12 0v5l2 2H4zM10 21h4',
  speaker: 'M4 9v6h4l5 4V5L8 9zM16 9a4 4 0 0 1 0 6M19 6a8 8 0 0 1 0 12',
  link: 'M10 14a4 4 0 0 0 5.7 0l3-3a4 4 0 0 0-5.7-5.7l-1 1M14 10a4 4 0 0 0-5.7 0l-3 3a4 4 0 0 0 5.7 5.7l1-1',
  van: 'M2 17V8a2 2 0 0 1 2-2h9v11M13 9h4l4 4v4h-2M6 19a2 2 0 1 0 0-4 2 2 0 0 0 0 4zM17 19a2 2 0 1 0 0-4 2 2 0 0 0 0 4zM8 17h7'
};

export function Icon({name, size = 18, class: cls = '', title}) {
  return (
    <svg class={'icon ' + cls} width={size} height={size} viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8"
      stroke-linecap="round" stroke-linejoin="round" aria-hidden={title ? undefined : 'true'} role={title ? 'img' : undefined}>
      {title && <title>{title}</title>}
      <path d={ICONS[name] || ICONS.info} />
    </svg>
  );
}

export function Card({title, icon, actions, children, class: cls = '', subtitle, pad = true, id}) {
  return (
    <section class={'card ' + cls} id={id}>
      {(title || actions) && (
        <header class="card-head">
          <div class="card-title">{icon && <Icon name={icon} />}<div><h2>{title}</h2>{subtitle && <p class="card-sub">{subtitle}</p>}</div></div>
          {actions && <div class="card-actions">{actions}</div>}
        </header>
      )}
      <div class={pad ? 'card-body' : 'card-body flush'}>{children}</div>
    </section>
  );
}

export function Badge({tone = 'neutral', children, dot}) {
  return <span class={'badge tone-' + tone}>{dot && <i class="dot" />}{children}</span>;
}

export function Button({icon, children, variant = 'secondary', size, class: cls = '', ...props}) {
  return (
    <button type="button" class={['btn', 'btn-' + variant, size && 'btn-' + size, !children && 'btn-icon', cls].filter(Boolean).join(' ')} {...props}>
      {icon && <Icon name={icon} size={size === 'sm' ? 15 : 17} />}{children && <span>{children}</span>}
    </button>
  );
}

export function Segmented({options, value, onChange, size, label}) {
  return (
    <div class={'segmented' + (size ? ' seg-' + size : '')} role="radiogroup" aria-label={label}>
      {options.map(o => {
        const v = typeof o === 'object' ? o.value : o, l = typeof o === 'object' ? o.label : o;
        return <button type="button" role="radio" aria-checked={v === value} class={v === value ? 'on' : ''} onClick={() => onChange(v)}>{typeof o === 'object' && o.icon && <Icon name={o.icon} size={15} />}{l}</button>;
      })}
    </div>
  );
}

export function Empty({icon = 'info', title, children, action}) {
  return (
    <div class="empty">
      <div class="empty-icon"><Icon name={icon} size={26} /></div>
      <h3>{title}</h3>
      {children && <p>{children}</p>}
      {action}
    </div>
  );
}

export function Spinner({label}) {
  return <div class="spinner-row" role="status"><span class="spinner" />{label && <span>{label}</span>}</div>;
}

export function Progress({value, max = 1, label}) {
  const pct = max ? Math.max(0, Math.min(100, value / max * 100)) : 0;
  return (
    <div class="progress" role="progressbar" aria-valuenow={Math.round(pct)} aria-valuemin="0" aria-valuemax="100" aria-label={label}>
      <div class="progress-bar" style={{width: pct + '%'}} />
    </div>
  );
}

export function Notice({tone = 'info', icon, title, children, action}) {
  return (
    <div class={'notice tone-' + tone} role={tone === 'bad' ? 'alert' : 'status'}>
      <Icon name={icon || (tone === 'ok' ? 'check' : tone === 'info' ? 'info' : 'fault')} />
      <div class="notice-body">{title && <strong>{title}</strong>}{children && <div>{children}</div>}</div>
      {action}
    </div>
  );
}

export function Toggle({checked, onChange, label, disabled}) {
  return (
    <label class={'toggle' + (disabled ? ' disabled' : '')}>
      <input type="checkbox" checked={checked} disabled={disabled} onChange={e => onChange(e.currentTarget.checked)} />
      <span class="toggle-track"><span class="toggle-thumb" /></span>
      {label && <span>{label}</span>}
    </label>
  );
}

export function Search({value, onInput, placeholder = 'Search', autoFocus}) {
  return (
    <label class="search">
      <Icon name="search" size={16} />
      <input type="search" value={value} placeholder={placeholder} autoFocus={autoFocus} onInput={e => onInput(e.currentTarget.value)} aria-label={placeholder} />
      {value && <button type="button" class="search-clear" onClick={() => onInput('')} aria-label="Clear search"><Icon name="x" size={14} /></button>}
    </label>
  );
}

// Arc gauge for headline readings.
export function Gauge({value, min = 0, max = 100, label, unit, display, zones = [], size = 150}) {
  const r = 52, c = 2 * Math.PI * r, arc = 0.75;
  const frac = Number.isFinite(value) ? Math.max(0, Math.min(1, (value - min) / (max - min))) : 0;
  const zoneTone = zones.find(z => Number.isFinite(value) && value >= z.from && value <= z.to)?.tone;
  return (
    <div class={'gauge' + (zoneTone ? ' tone-' + zoneTone : '')} style={{width: size + 'px'}}>
      <svg viewBox="0 0 120 120" width={size} height={size} aria-hidden="true">
        <circle cx="60" cy="60" r={r} class="gauge-track" stroke-dasharray={`${c * arc} ${c}`} transform="rotate(135 60 60)" />
        {zones.map(z => {
          const a = Math.max(0, (z.from - min) / (max - min)), b = Math.min(1, (z.to - min) / (max - min));
          return b > a && <circle cx="60" cy="60" r={r + 7} class={'gauge-zone tone-' + z.tone} stroke-dasharray={`0 ${c * arc * a * (r + 7) / r} ${c * arc * (b - a) * (r + 7) / r} ${c * 2}`} transform="rotate(135 60 60)" />;
        })}
        <circle cx="60" cy="60" r={r} class="gauge-value" stroke-dasharray={`${c * arc * frac} ${c}`} transform="rotate(135 60 60)" />
      </svg>
      <div class="gauge-text">
        <strong>{display ?? (Number.isFinite(value) ? Math.round(value) : '—')}</strong>
        <span>{unit}</span>
      </div>
      <div class="gauge-label">{label}</div>
    </div>
  );
}

// ---- modal / confirm / toast -----------------------------------------------
export function Modal({open, onClose, title, children, footer, wide, tone}) {
  const ref = useRef(null);
  useEffect(() => {
    if (!open) return;
    const prev = document.activeElement;
    const onKey = e => { if (e.key === 'Escape') onClose?.(); };
    document.addEventListener('keydown', onKey);
    setTimeout(() => ref.current?.querySelector('button, input, select, textarea, [tabindex]')?.focus(), 30);
    document.body.classList.add('modal-open');
    return () => { document.removeEventListener('keydown', onKey); document.body.classList.remove('modal-open'); prev?.focus?.(); };
  }, [open]);
  if (!open) return null;
  return (
    <div class="modal-backdrop" onClick={e => { if (e.target === e.currentTarget) onClose?.(); }}>
      <div class={'modal' + (wide ? ' modal-wide' : '') + (tone ? ' tone-' + tone : '')} role="dialog" aria-modal="true" aria-label={title} ref={ref}>
        <header class="modal-head"><h2>{title}</h2>{onClose && <button type="button" class="btn btn-ghost btn-icon" onClick={onClose} aria-label="Close"><Icon name="x" /></button>}</header>
        <div class="modal-body">{children}</div>
        {footer && <footer class="modal-foot">{footer}</footer>}
      </div>
    </div>
  );
}

const ToastContext = createContext(() => {});
export const useToast = () => useContext(ToastContext);

export function ToastHost({children}) {
  const [toasts, setToasts] = useState([]);
  const push = (message, tone = 'info', ms = 4500) => {
    const id = Math.random();
    setToasts(t => [...t.slice(-3), {id, message, tone}]);
    setTimeout(() => setToasts(t => t.filter(x => x.id !== id)), ms);
  };
  return (
    <ToastContext.Provider value={push}>
      {children}
      <div class="toasts" aria-live="polite">
        {toasts.map(t => <div key={t.id} class={'toast tone-' + t.tone}><Icon name={t.tone === 'ok' ? 'check' : t.tone === 'bad' ? 'fault' : 'info'} /><span>{t.message}</span></div>)}
      </div>
    </ToastContext.Provider>
  );
}

export function KeyValue({rows}) {
  return (
    <dl class="kv">
      {rows.filter(Boolean).map(([k, v]) => <div class="kv-row"><dt>{k}</dt><dd>{v}</dd></div>)}
    </dl>
  );
}

export function Tabs({tabs, value, onChange}) {
  return (
    <div class="tabs" role="tablist">
      {tabs.map(t => (
        <button type="button" role="tab" aria-selected={t.value === value} class={t.value === value ? 'on' : ''} onClick={() => onChange(t.value)}>
          {t.icon && <Icon name={t.icon} size={16} />}<span>{t.label}</span>{t.count !== undefined && <em>{t.count}</em>}
        </button>
      ))}
    </div>
  );
}
