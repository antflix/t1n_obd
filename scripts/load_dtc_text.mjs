// The formatter is a self-contained browser ES module. Node 18 treats its
// .js filename as CommonJS; use an explicit ES module URL only in host tools.
import { readFile } from 'node:fs/promises';
const source = await readFile(new URL('../firmware/sdcard/dtc_text.js', import.meta.url));
export const formatter = await import('data:text/javascript;base64,' + source.toString('base64'));
