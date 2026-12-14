// Renders app icons and header marks from brand/antlink-logo.png with headless
// Chromium (no image libraries needed). Run: node tools/make-icons.mjs
import {createRequire} from 'node:module';
import {readFileSync, writeFileSync} from 'node:fs';
const require = createRequire(import.meta.url);
const {chromium} = require('playwright');
const root = new URL('..', import.meta.url).pathname;
const logo = 'data:image/png;base64,' + readFileSync(root + 'brand/antlink-logo.png').toString('base64');
const browser = await chromium.launch();
const page = await browser.newPage();
await page.setContent('<canvas id=c></canvas>');
const out = await page.evaluate(async ({logo}) => {
  const img = new Image(); img.src = logo; await img.decode();
  const W = img.width, H = img.height;
  const src = document.createElement('canvas'); src.width = W; src.height = H;
  const sx = src.getContext('2d'); sx.drawImage(img, 0, 0);
  const data = sx.getImageData(0, 0, W, H).data;
  const dark = (x, y) => { const i = (y * W + x) * 4; return data[i + 3] > 128 && data[i] < 110 && data[i + 1] < 110 && data[i + 2] < 110; };
  // Rows that contain dark pixels; the van and the word are separated by a blank band.
  const rows = []; for (let y = 0; y < H; y++) { let n = 0; for (let x = 0; x < W; x += 2) if (dark(x, y)) n++; rows.push(n); }
  let split = 0, best = 0;
  for (let y = Math.floor(H * 0.5); y < Math.floor(H * 0.8); y++) { let run = 0; while (y + run < H && rows[y + run] === 0) run++; if (run > best) { best = run; split = y + (run >> 1); } }
  const bbox = (y0, y1) => { let x0 = W, x1 = 0, t = H, b = 0; for (let y = y0; y < y1; y++) for (let x = 0; x < W; x++) if (dark(x, y)) { if (x < x0) x0 = x; if (x > x1) x1 = x; if (y < t) t = y; if (y > b) b = y; } return {x: x0, y: t, w: x1 - x0 + 1, h: b - t + 1}; };
  const van = bbox(0, split), word = bbox(split, H);
  // Recolor a region: dark -> color, light -> transparent.
  function mark(box, width, color) {
    const h = Math.round(width * box.h / box.w);
    const c = document.createElement('canvas'); c.width = width; c.height = h;
    const x = c.getContext('2d'); x.imageSmoothingQuality = 'high'; x.drawImage(img, box.x, box.y, box.w, box.h, 0, 0, width, h);
    const d = x.getImageData(0, 0, width, h);
    for (let i = 0; i < d.data.length; i += 4) {
      const lum = (d.data[i] + d.data[i + 1] + d.data[i + 2]) / 3, a = d.data[i + 3] / 255;
      const alpha = Math.max(0, Math.min(1, (235 - lum) / 190)) * a;
      d.data[i] = color[0]; d.data[i + 1] = color[1]; d.data[i + 2] = color[2]; d.data[i + 3] = Math.round(alpha * 255);
    }
    x.putImageData(d, 0, 0); return c;
  }
  const navy = '#151c24', white = [255, 255, 255];
  function icon(size, {pad, radius, bg = navy}) {
    const c = document.createElement('canvas'); c.width = c.height = size;
    const x = c.getContext('2d');
    x.fillStyle = bg;
    if (radius) { x.beginPath(); x.roundRect(0, 0, size, size, radius * size); x.fill(); } else x.fillRect(0, 0, size, size);
    const g = x.createLinearGradient(0, 0, 0, size); g.addColorStop(0, 'rgba(61,139,253,0.28)'); g.addColorStop(1, 'rgba(61,139,253,0)');
    x.fillStyle = g; if (radius) { x.beginPath(); x.roundRect(0, 0, size, size, radius * size); x.fill(); } else x.fillRect(0, 0, size, size);
    const w = Math.round(size * (1 - 2 * pad));
    const m = mark(van, w, white);
    x.drawImage(m, (size - m.width) / 2, (size - m.height) / 2 + size * 0.02);
    return c.toDataURL('image/png');
  }
  return {
    'icon-192.png': icon(192, {pad: 0.14, radius: 0.22}),
    'icon-512.png': icon(512, {pad: 0.14, radius: 0.22}),
    'maskable-512.png': icon(512, {pad: 0.2, radius: 0}),
    'apple-touch-icon.png': icon(180, {pad: 0.14, radius: 0}),
    'favicon-32.png': icon(32, {pad: 0.08, radius: 0.2}),
    'mark-white.png': mark(van, 160, white).toDataURL('image/png'),
    'word-white.png': mark(word, 260, white).toDataURL('image/png'),
    'mark-navy.png': mark(van, 160, [21, 28, 36]).toDataURL('image/png'),
    'word-navy.png': mark(word, 260, [21, 28, 36]).toDataURL('image/png')
  };
}, {logo});
for (const [name, url] of Object.entries(out)) writeFileSync(root + 'public/icons/' + name, Buffer.from(url.split(',')[1], 'base64'));
await browser.close();
console.log('Icons written:', Object.keys(out).join(', '));
