// Scanner HTTP access. Viewing only ever issues GETs; every POST below is
// called from an explicit, confirmed user action.
import T1NData from '../../../firmware/sdcard/t1n-data.js';

export const D = T1NData;
export const client = T1NData.createClient();

// The scanner runs one saved-history query at a time and answers a second
// one with HISTORY_QUERY_BUSY. Run ours one after another, and wait and
// retry if the scanner's own screen happens to be querying.
const rawHistory = client.history.bind(client);
let historyQueue = Promise.resolve();
client.history = query => {
  const run = async () => {
    for (let attempt = 0; ; attempt++) {
      try { return await rawHistory(query); }
      catch (error) {
        if (attempt < 5 && /BUSY|in progress/i.test((error.code || '') + ' ' + error.message)) { await new Promise(r => setTimeout(r, 400 * (attempt + 1))); continue; }
        throw error;
      }
    }
  };
  const result = historyQueue.then(run);
  historyQueue = result.catch(() => {});
  return result;
};

export class ApiError extends Error {
  constructor(message, {status = 0, code = ''} = {}) { super(message); this.status = status; this.code = code; }
}

// The scanner's web server answers one request at a time; queue ours so a
// slow reply never makes the next one time out while it waits for a socket.
let queue = Promise.resolve();
function serial(task) {
  const result = queue.then(task);
  queue = result.catch(() => {});
  return result;
}

function withTimeout(path, options = {}, ms = 12000) {
  return serial(() => rawFetch(path, options, ms));
}

async function rawFetch(path, options, ms) {
  const controller = new AbortController();
  const timer = setTimeout(() => controller.abort(), ms);
  try {
    return await fetch(path, {cache: 'no-store', ...options, signal: controller.signal});
  } catch (error) {
    if (error.name === 'AbortError') throw new ApiError('The scanner did not answer in time', {code: 'TIMEOUT'});
    throw new ApiError('Scanner unreachable', {code: 'OFFLINE'});
  } finally { clearTimeout(timer); }
}

export async function getJson(path, ms) {
  const response = await withTimeout(path, {}, ms);
  let data;
  try { data = await response.json(); } catch { throw new ApiError('Scanner returned an unreadable reply', {status: response.status, code: 'INVALID_JSON'}); }
  if (!response.ok) throw new ApiError(data?.error || 'Request failed (' + response.status + ')', {status: response.status, code: data?.code});
  return data;
}

export async function getText(path, ms) {
  const response = await withTimeout(path, {}, ms);
  if (!response.ok) throw new ApiError('Request failed (' + response.status + ')', {status: response.status});
  return response.text();
}

export async function postForm(path, fields = {}, ms = 15000) {
  const response = await withTimeout(path, {
    method: 'POST', headers: {'Content-Type': 'application/x-www-form-urlencoded'}, body: new URLSearchParams(fields)
  }, ms);
  const text = await response.text();
  let data = text;
  try { data = JSON.parse(text); } catch { /* plain-text reply */ }
  if (!response.ok) throw new ApiError((data && data.error) || (typeof data === 'string' && data) || 'Request failed (' + response.status + ')', {status: response.status, code: data?.code});
  return data;
}

// Download with progress; used for drive logs and the fault library.
export function download(path, options = {}) {
  return serial(() => downloadNow(path, options));
}

async function downloadNow(path, {onProgress, type = 'text', ms = 180000} = {}) {
  const response = await rawFetch(path, {}, ms);
  if (!response.ok) {
    let message = 'Download failed (' + response.status + ')';
    try { const j = await response.json(); message = j.error || message; } catch { /* ignore */ }
    throw new ApiError(message, {status: response.status});
  }
  const total = Number(response.headers.get('Content-Length')) || 0;
  if (!response.body || !onProgress) return type === 'text' ? response.text() : response.arrayBuffer();
  const reader = response.body.getReader();
  const chunks = [];
  let received = 0;
  for (;;) {
    const {done, value} = await reader.read();
    if (done) break;
    chunks.push(value); received += value.length;
    onProgress(received, total);
  }
  const all = new Uint8Array(received);
  let at = 0;
  for (const c of chunks) { all.set(c, at); at += c.length; }
  return type === 'text' ? new TextDecoder().decode(all) : all.buffer;
}

export const api = {
  status: () => getJson('/api/status'),
  modules: () => getJson('/api/modules'),
  monitor: () => getJson('/api/monitor/status'),
  alerts: () => getJson('/api/alerts'),
  warnings: () => getJson('/api/warnings'),
  drives: () => getJson('/api/drives'),
  historyStatus: () => getJson('/api/history/status'),
  sd: () => getJson('/api/sd/status'),
  wifi: () => getJson('/api/wifi'),
  wifiScan: () => getJson('/api/wifi/scan', 20000),
  dtcPack: () => getJson('/api/dtc-pack'),
  lines: () => getJson('/api/hardware/lines'),
  relay: () => getJson('/api/relay/status'),
  clock: () => getJson('/api/monitor/clock'),
  testsStatus: () => getJson('/api/tests/status', 9000),
  testsCatalog: () => getJson('/operator-tests.json'),
  display: () => getJson('/api/display/status'),
  activityLog: () => getText('/api/activity-log'),
  rawLog: () => getText('/log'),
  ackAlert: (id, generation) => postForm('/api/alerts/ack', {id, generation: String(generation)}),
  syncClock: () => postForm('/api/history/clock', {epoch: String(Math.floor(Date.now() / 1000))}),
  sdTest: () => postForm('/api/sd/test'),
  clearActivity: () => postForm('/api/activity-log/clear'),
  saveWifi: (ssid, password) => postForm('/wifi/save', {ssid, password}),
  forgetWifi: ssid => postForm('/api/wifi/forget', {ssid}),
  updateStatus: () => getJson('/api/update/status'),
  checkUpdate: () => postForm('/api/update/check'),
  installUpdate: () => postForm('/api/update/install', {confirm: 'install'}),
  saveTireSensors: ids => postForm('/api/tpms/config', {fl: ids.FL, fr: ids.FR, rl: ids.RL, rr: ids.RR}),
  saveTireAlert: a => postForm('/api/tpms/alert', {enabled: a.enabled ? '1' : '0', sound: a.sound ? '1' : '0', frontMin: String(a.frontMin), rearMin: String(a.rearMin), diff: String(a.diff)}),
  testAction: fields => postForm('/api/tests/action', fields, 9000)
};

// Firmware upload keeps the existing multipart contract of /update.
export function uploadFirmware(file, onProgress) {
  return new Promise((resolve, reject) => {
    const xhr = new XMLHttpRequest();
    const form = new FormData();
    form.append('firmware', file, file.name);
    xhr.open('POST', '/api/update');
    xhr.upload.onprogress = e => e.lengthComputable && onProgress?.(e.loaded, e.total);
    xhr.onload = () => (xhr.status >= 200 && xhr.status < 300 ? resolve(xhr.responseText) : reject(new ApiError(xhr.responseText || 'Upload failed (' + xhr.status + ')', {status: xhr.status})));
    xhr.onerror = () => reject(new ApiError('Upload interrupted. If the scanner restarts it may have installed the image; check the version before retrying.'));
    xhr.send(form);
  });
}
