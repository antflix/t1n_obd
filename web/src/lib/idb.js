// Minimal IndexedDB key/value store for large reference data (fault library,
// downloaded drive logs). Everything here is a cache of scanner files: losing
// it only means downloading again.
const DB = 'antlink', STORE = 'kv';
let opening;

function open() {
  if (!('indexedDB' in globalThis)) return Promise.reject(new Error('IndexedDB unavailable'));
  opening ||= new Promise((resolve, reject) => {
    const request = indexedDB.open(DB, 1);
    request.onupgradeneeded = () => request.result.createObjectStore(STORE);
    request.onsuccess = () => resolve(request.result);
    request.onerror = () => { opening = null; reject(request.error); };
  });
  return opening;
}

function tx(mode, fn) {
  return open().then(db => new Promise((resolve, reject) => {
    const t = db.transaction(STORE, mode);
    const request = fn(t.objectStore(STORE));
    t.oncomplete = () => resolve(request?.result);
    t.onerror = () => reject(t.error);
    t.onabort = () => reject(t.error);
  }));
}

export const idb = {
  get: key => tx('readonly', s => s.get(key)).catch(() => undefined),
  set: (key, value) => tx('readwrite', s => s.put(value, key)).catch(() => undefined),
  del: key => tx('readwrite', s => s.delete(key)).catch(() => undefined),
  keys: () => tx('readonly', s => s.getAllKeys()).catch(() => [])
};

// Small preferences live in localStorage.
export function pref(key, fallback) {
  try { const v = localStorage.getItem('antlink.' + key); return v === null ? fallback : JSON.parse(v); } catch { return fallback; }
}
export function setPref(key, value) {
  try { localStorage.setItem('antlink.' + key, JSON.stringify(value)); } catch { /* private mode */ }
}
