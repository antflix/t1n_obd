// Wheel-speed balance, a copy of firmware/t1n_obd/wheel_balance.h: a wheel is
// singled out only when it differs from both the wheel across its axle and the
// wheel on its own side, in the same direction. Turning (the outside pair runs
// faster) and drive slip (both rears run faster) are not flagged.
// tests/wheel_balance.py checks both copies against the same vectors.
export const WHEELS = ['FL', 'FR', 'RL', 'RR'];
export const WHEEL_NAMES = {FL: 'Front left', FR: 'Front right', RL: 'Rear left', RR: 'Rear right'};
export const WATCH_SHARE = 0.02, OFF_SHARE = 0.05, DEAD_SHARE = 0.5, TURN_SHARE = 0.015;

export const levelOf = share => (Math.abs(share) >= OFF_SHARE ? 'off' : Math.abs(share) >= WATCH_SHARE ? 'watch' : 'ok');
const RANK = {unknown: 0, ok: 1, watch: 2, off: 3};

// speeds: [FL, FR, RL, RR] in one unit; minMoving in the same unit.
export function evaluateWheels(speeds, minMoving) {
  const r = {level: ['unknown', 'unknown', 'unknown', 'unknown'], share: [0, 0, 0, 0], dead: [false, false, false, false],
    mean: 0, moving: false, turning: false, overall: 'unknown', worst: -1};
  if (speeds.length !== 4 || speeds.some(s => !Number.isFinite(s) || s < 0)) return r;
  const s = speeds.map(Math.fround);
  const m = Math.fround((s[0] + s[1] + s[2] + s[3]) / 4);
  r.mean = m;
  r.moving = m >= minMoving;
  if (!r.moving) return r;
  const frontLR = (s[0] - s[1]) / m, rearLR = (s[2] - s[3]) / m;
  r.turning = frontLR * rearLR > 0 && Math.abs(frontLR) >= TURN_SHARE && Math.abs(rearLR) >= TURN_SHARE;
  let largest = 0;
  r.overall = 'ok';
  for (let w = 0; w < 4; w++) {
    let others = 0;
    for (let o = 0; o < 4; o++) if (o !== w) others += s[o];
    others /= 3;
    r.dead[w] = s[w] < DEAD_SHARE * others;
    const axle = (s[w] - s[w ^ 1]) / m, side = (s[w] - s[w ^ 2]) / m;
    let share = 0;
    if (r.dead[w]) share = (s[w] - others) / others;
    else if (axle * side > 0) share = Math.sign(axle) * Math.min(Math.abs(axle), Math.abs(side));
    r.share[w] = share;
    r.level[w] = r.dead[w] ? 'off' : levelOf(share);
    if (RANK[r.level[w]] > RANK[r.overall]) r.overall = r.level[w];
    if (Math.abs(share) > largest) { largest = Math.abs(share); r.worst = w; }
  }
  if (r.overall === 'ok') r.worst = -1;
  return r;
}

// Drive-log replay: average difference per wheel over moving samples.
export function wheelSession(rows, minMoving) {
  const sum = [0, 0, 0, 0];
  let samples = 0;
  for (const speeds of rows) {
    const r = evaluateWheels(speeds, minMoving);
    if (!r.moving) continue;
    for (let w = 0; w < 4; w++) sum[w] += r.dead[w] ? 0 : r.share[w];
    samples++;
  }
  return {samples, ready: samples >= 20, average: sum.map(x => (samples ? x / samples : 0))};
}
