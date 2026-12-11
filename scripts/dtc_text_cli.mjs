// Bridge for scripts/build_dtc_pack.py: format manual text with the same code
// the web viewer uses (firmware/sdcard/dtc_text.js).
// stdin:  JSON array of [kind, value] with kind step | result | conditions | causes | title
//         (conditions: [text, procedure title]; causes: array of strings)
// stdout: JSON array of the touchscreen's compact block strings, in order.
import { formatter as T } from './load_dtc_text.mjs';

let input = '';
process.stdin.setEncoding('utf8');
for await (const chunk of process.stdin) input += chunk;
const out = JSON.parse(input).map(([kind, value]) => {
  switch (kind) {
    case 'step': return T.packBlocks(T.steps(value));
    case 'result': return T.packBlocks(T.steps(value, { question: false }));
    case 'conditions': return T.packBlocks(T.conditions(value[0], value[1]));
    case 'causes': return T.causes(value).map(c => 'B' + c).join('\n');
    case 'title': return T.title(value);
    default: throw new Error('Unknown text kind: ' + kind);
  }
});
process.stdout.write(JSON.stringify(out));
