// Shared polling. Each endpoint has one poller no matter how many components
// watch it; pollers pause while the page is hidden and stop when unwatched.
import {useEffect, useState, useCallback} from 'preact/hooks';
import {getJson, D} from './api.js';

const feeds = new Map();

function feed(key, fetcher, interval) {
  let f = feeds.get(key);
  if (!f) {
    f = {key, fetcher, interval, data: undefined, error: null, at: 0, watchers: 0, timer: 0, inflight: null, listeners: new Set()};
    feeds.set(key, f);
  }
  f.interval = Math.min(f.interval || interval, interval);
  return f;
}

function emit(f) { for (const l of f.listeners) l(); }

async function tick(f) {
  if (f.inflight) return f.inflight;
  f.inflight = (async () => {
    try { f.data = await f.fetcher(); f.error = null; f.at = Date.now(); }
    catch (error) { f.error = error; }
    finally { f.inflight = null; emit(f); }
  })();
  return f.inflight;
}

function schedule(f) {
  clearTimeout(f.timer);
  if (!f.watchers) return;
  f.timer = setTimeout(async () => {
    if (!document.hidden) await tick(f);
    schedule(f);
  }, f.interval);
}

document.addEventListener('visibilitychange', () => {
  if (!document.hidden) for (const f of feeds.values()) if (f.watchers) { tick(f); schedule(f); }
});

export function usePoll(key, fetcher, interval = 5000, {enabled = true} = {}) {
  const [, force] = useState(0);
  useEffect(() => {
    if (!enabled) return;
    const f = feed(key, fetcher, interval);
    const listener = () => force(n => n + 1);
    f.listeners.add(listener);
    f.watchers++;
    if (!f.at || Date.now() - f.at > interval) tick(f);
    schedule(f);
    return () => { f.listeners.delete(listener); f.watchers--; if (!f.watchers) clearTimeout(f.timer); };
  }, [key, enabled, interval]);
  const f = feeds.get(key);
  const refresh = useCallback(() => { const x = feeds.get(key); return x ? tick(x) : Promise.resolve(); }, [key]);
  return {data: f?.data, error: f?.error, loading: !f?.at && !f?.error, at: f?.at || 0, refresh};
}

export const fetchers = {
  status: () => getJson('/api/status', 8000),
  alerts: () => getJson('/api/alerts', 8000),
  warnings: () => getJson('/api/warnings', 8000),
  monitor: () => getJson('/api/monitor/status', 8000),
  modules: () => getJson('/api/modules', 8000),
  faults: () => getJson('/api/monitor/faults', 12000),
  drives: () => getJson('/api/drives', 8000),
  wheels: () => getJson('/api/wheels', 8000),
  startupCheck: () => getJson('/api/startup-check', 8000),
  tpms: () => getJson('/api/tpms', 8000),
  sensors: async () => {
    const data = await getJson('/api/sensors', 8000);
    const received = Date.now();
    const items = (data.items || []).map(D.normalizeSensor);
    recordSamples(data.module, items, received);
    return {module: data.module, moduleId: data.moduleId, items, received};
  }
};

export const useStatus = () => usePoll('status', fetchers.status, 3000);
export const useAlerts = () => usePoll('alerts', fetchers.alerts, 5000);
export const useWarnings = () => usePoll('warnings', fetchers.warnings, 10000);
export const useMonitor = () => usePoll('monitor', fetchers.monitor, 10000);
export const useModules = () => usePoll('modules', fetchers.modules, 60000);
export const useFaults = () => usePoll('faults', fetchers.faults, 20000);
export const useDrives = () => usePoll('drives', fetchers.drives, 15000);
export const useWheels = (enabled = true) => usePoll('wheels', fetchers.wheels, 2000, {enabled});
export const useStartupCheck = () => usePoll('startupCheck', fetchers.startupCheck, 5000);
export const useTpms = (enabled = true) => usePoll('tpms', fetchers.tpms, 5000, {enabled});
export const useSensors = (enabled = true) => usePoll('sensors', fetchers.sensors, 2000, {enabled});

// ---- session sample buffer -------------------------------------------------
// Live readings seen while this page is open, for sparklines and the live
// chart. Kept in memory only (never saved, never mixed with recorded logs).
const SAMPLE_WINDOW_MS = 15 * 60 * 1000;
const samples = new Map();
const sampleListeners = new Set();

function recordSamples(module, items, received) {
  for (const item of items) {
    if (!D.sensorFresh(item, received, received)) continue;
    const value = Number(item.value);
    if (!Number.isFinite(value) || String(item.value).trim() === '') continue;
    const key = module + '|' + item.id;
    let buf = samples.get(key);
    if (!buf) { buf = {t: [], v: [], unit: item.unit, label: item.label}; samples.set(key, buf); }
    const t = received - (Number.isFinite(item.ageMs) ? item.ageMs : 0);
    if (buf.t.length && t <= buf.t[buf.t.length - 1]) continue;
    buf.t.push(t); buf.v.push(value); buf.unit = item.unit;
    while (buf.t.length && buf.t[0] < received - SAMPLE_WINDOW_MS) { buf.t.shift(); buf.v.shift(); }
  }
  for (const l of sampleListeners) l();
}

export function sessionSamples(module, id) { return samples.get(module + '|' + id); }
export function useSessionSamples() {
  const [, force] = useState(0);
  useEffect(() => { const l = () => force(n => n + 1); sampleListeners.add(l); return () => sampleListeners.delete(l); }, []);
  return sessionSamples;
}

// Connection state derived from the status feed.
export function connectionState(status) {
  if (status.error && !status.data) return {tone: 'off', label: 'Scanner offline', detail: status.error.message};
  if (!status.data) return {tone: 'idle', label: 'Connecting…', detail: ''};
  const s = status.data;
  if (status.error) return {tone: 'off', label: 'Scanner offline', detail: status.error.message};
  if (s.connected) return {tone: 'ok', label: s.module || 'Connected', detail: s.polling ? 'Live data streaming' : 'Session open'};
  if (s.busy) return {tone: 'busy', label: 'Connecting…', detail: s.status || ''};
  return {tone: 'warn', label: 'Vehicle not responding', detail: s.status || s.error || ''};
}
