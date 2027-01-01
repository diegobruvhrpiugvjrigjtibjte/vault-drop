// The sea of bubbles: one for every device. Everything moves by springs, so the bubbles stretch, touch and come back.
export const COLORS = ['#1f5eff', '#0a9c95', '#f0603f', '#e39a0b', '#2c9c4b', '#d9487f', '#5c6c8c', '#1496d4'];
const TAU = Math.PI * 2, rgb = (h) => [1, 3, 5].map((i) => parseInt(h.slice(i, i + 2), 16)), tint = (c, a) => `rgba(${c[0]},${c[1]},${c[2]},${a})`, mix = (c, d, k) => c.map((x, i) => Math.round(x + (d[i] - x) * k)), ease = (a, b, k) => a + (b - a) * k;
const WHITE = [255, 255, 255], INK = [8, 14, 26];

class Bubble {
  constructor(color) { this.color = rgb(COLORS[color] || COLORS[0]); this.x = this.y = this.vx = this.vy = 0; this.r = 0; this.vr = 0; this.size = 0; this.phase = Math.random() * TAU; this.shake = 0; this.pull = 0; this.angle = 0; this.level = 0; this.to = 0; this.fade = 1; this.near = 0; }
  /** Outline at an angle: a circle with slow waves, more when something has touched it. */
  edge(a, t) { const s = this.shake, d = Math.cos(a - this.angle); return this.r * (1 + .012 * Math.sin(2 * a + t * 1.1 + this.phase) + .009 * Math.sin(3 * a - t * .8 + this.phase * 2) + s * .075 * Math.sin(2 * a + t * 13 + this.phase) + s * .045 * Math.sin(3 * a - t * 17) + this.pull * .2 * Math.max(0, d) ** 3 - this.pull * .05 * (1 - Math.abs(d))); }
  path(c, t, grow = 0) { c.beginPath(); for (let i = 0; i <= 56; i++) { const a = i / 56 * TAU, r = this.edge(a, t) + grow, x = this.x + Math.cos(a) * r, y = this.y + Math.sin(a) * r; i ? c.lineTo(x, y) : c.moveTo(x, y); } c.closePath(); }
}

export class Sea {
  /** place(id, x, y, r): the page puts its labels there */
  constructor(canvas, { place, calm }) { this.cv = canvas; this.c = canvas.getContext('2d'); this.place = place; this.calm = calm; this.list = new Map(); this.me = new Bubble(0); this.me.size = 1; this.bits = []; this.rings = []; this.flows = new Map(); this.drop = null; this.t = 0; this.size(); new ResizeObserver(() => this.size()).observe(canvas.parentElement); this.loop = this.loop.bind(this); requestAnimationFrame(this.loop); }

  size() { const b = this.cv.parentElement.getBoundingClientRect(), d = Math.min(2, devicePixelRatio || 1); this.w = b.width; this.h = b.height; this.cv.width = Math.round(b.width * d); this.cv.height = Math.round(b.height * d); this.c.setTransform(d, 0, 0, d, 0, 0); this.small = b.width < 620; if (!this.me.x) { this.me.x = this.w / 2; this.me.y = this.h; } this.slots(); }
  /** Where each bubble would like to stay: on one or two arcs above ours. */
  slots() {
    const n = this.list.size, m = this.me; m.goal = [this.w / 2, this.h - (this.small ? 150 : 118)]; m.size = this.small ? 42 : 56; if (!n) return;
    const per = this.small ? 3 : Math.max(4, Math.min(7, Math.floor(this.w / 190))), rows = Math.ceil(n / per), top = this.small ? 122 : 104, room = m.goal[1] - m.size - top, R = Math.max(30, Math.min(this.small ? 56 : 92, this.w / (Math.min(n, per) * 2.9), room / (rows * 2.5))); let k = 0;
    for (const b of this.list.values()) { const row = Math.floor(k / per), inRow = Math.min(per, n - row * per), i = k % per, u = inRow === 1 ? 0 : i / (inRow - 1) * 2 - 1, spread = Math.min(this.w / 2 - R - 18, R * 1.75 * (inRow - 1)); b.goal = [this.w / 2 + u * spread, top + R * .35 + row * (room / rows) + (rows === 1 ? room * .2 : 0) + u * u * room * (rows === 1 ? .3 : .12)]; b.size = R; k++; }
  }

  add(id, color) { let b = this.list.get(id); if (!b) { b = new Bubble(color); this.list.set(id, b); this.slots(); b.x = this.me.x + (Math.random() - .5) * 20; b.y = this.me.y - this.me.r * .6; b.shake = 1.3; this.me.shake = .9; this.ring(this.me); } b.color = rgb(COLORS[color] || COLORS[0]); return b; }
  remove(id) { const b = this.list.get(id); if (!b) return; this.list.delete(id); this.flows.delete(id); this.burst(b, 26, 1); this.slots(); }
  state(id, { fade, level, flow }) { const b = this.list.get(id); if (!b) return; if (fade !== undefined) b.fade = fade; if (level !== undefined) b.to = level; if (flow) this.flows.set(id, flow); else if (flow === null) this.flows.delete(id); }
  poke(id, k = 1) { const b = id ? this.list.get(id) : this.me; if (b) { b.shake = Math.min(1.4, b.shake + k); this.ring(b); } }
  celebrate(id) { const b = this.list.get(id); if (!b) return; b.shake = 1.2; this.burst(b, 34, 1.3); this.ring(b); this.ring(b, 12); }

  ring(b, wait = 0) { this.rings.push({ b, k: -wait / 60 }); }
  burst(b, n, force) { if (this.calm()) return; for (let i = 0; i < n; i++) { const a = Math.random() * TAU, v = (1.5 + Math.random() * 5) * force; this.bits.push({ x: b.x + Math.cos(a) * b.r, y: b.y + Math.sin(a) * b.r, vx: Math.cos(a) * v, vy: Math.sin(a) * v - 1, r: 1.5 + Math.random() * 5, life: 1, color: b.color }); } }

  /** A file held over the sea: x and y of the pointer, how many files, or null. */
  hold(at) { if (at) { if (!this.drop) this.drop = { x: at.x, y: at.y, r: 0, n: at.n }; this.drop.tx = at.x; this.drop.ty = at.y; this.drop.n = at.n; } else this.drop = null; if (!at) for (const b of this.list.values()) b.near = 0; return this.target(); }
  target() { const d = this.drop; if (!d) return null; let best = null, far = 1e9; for (const [id, b] of this.list) { if (b.fade < 1) continue; const k = Math.hypot(b.x - d.tx, b.y - d.ty) - b.size; if (k < far) { far = k; best = id; } } return far < 46 ? best : null; }
  /** Throws a drop from our bubble (or from the pointer) into another one. */
  throw(id, from) { const b = this.list.get(id); if (!b) return; const s = from || this.me; if (this.calm()) return this.poke(id); this.bits.push({ x: s.x, y: s.y, vx: (b.x - s.x) * .02, vy: (from ? 0 : -7), r: 17, life: 9, color: this.me.color, into: b }); }

  loop() {
    requestAnimationFrame(this.loop); if (document.hidden || !this.w) return; const now = performance.now(), dt = Math.min(2.2, (now - (this.last || now)) / 16.67) || 1; this.last = now; this.t += dt / 60; const t = this.calm() ? 0 : this.t, c = this.c, dark = document.documentElement.dataset.theme === 'dark', all = [this.me, ...this.list.values()];
    for (const b of all) { // springs: towards their place, away from each other, a little towards the file
      if (!b.goal) continue; const sway = this.calm() ? 0 : b === this.me ? 2 : 7, gx = b.goal[0] + Math.sin(t * .55 + b.phase) * sway, gy = b.goal[1] + Math.cos(t * .7 + b.phase * 1.7) * sway; let ax = (gx - b.x) * .016, ay = (gy - b.y) * .016;
      for (const o of all) if (o !== b) { const dx = b.x - o.x, dy = b.y - o.y, d = Math.hypot(dx, dy) || 1, min = b.r + o.r + 14; if (d < min) { const f = (min - d) * .02; ax += dx / d * f; ay += dy / d * f; } }
      let pull = 0; if (this.drop && b !== this.me && b.fade === 1) { const dx = this.drop.x - b.x, dy = this.drop.y - b.y, d = Math.hypot(dx, dy) || 1; b.angle = Math.atan2(dy, dx); pull = Math.max(0, 1 - Math.max(0, d - b.r * .6) / (b.size * 1.7)); ax += dx / d * pull * .5; ay += dy / d * pull * .5; } b.near = pull; b.pull = ease(b.pull, pull, .16 * dt);
      const drag = .86 ** dt; b.vx = (b.vx + ax * dt) * drag; b.vy = (b.vy + ay * dt) * drag; b.x += b.vx * dt; b.y += b.vy * dt;
      const big = b.size * (1 + b.pull * .16); b.vr = (b.vr + (big - b.r) * .05 * dt) * .8 ** dt; b.r = Math.max(0, b.r + b.vr * dt); b.shake *= .955 ** dt; if (this.calm()) { b.shake = 0; b.r = big; b.x = b.goal[0]; b.y = b.goal[1]; } b.level = ease(b.level, b.to, .08 * dt);
    }
    c.clearRect(0, 0, this.w, this.h); this.waves(c, t, dark); this.streams(c, t, dt, dark);
    for (const r of this.rings) { r.k += dt / 50; if (r.k > 0 && r.k < 1) { c.beginPath(); c.arc(r.b.x, r.b.y, r.b.r + 6 + r.k * 46, 0, TAU); c.strokeStyle = tint(r.b.color, (1 - r.k) * .5); c.lineWidth = 2.5 * (1 - r.k); c.stroke(); } } this.rings = this.rings.filter((r) => r.k < 1);
    if (this.drop) { const d = this.drop, k = this.calm() ? 1 : .35 * dt; d.x = ease(d.x, d.tx, Math.min(1, k)); d.y = ease(d.y, d.ty, Math.min(1, k)); d.r = ease(d.r, 27, .18 * dt); for (const b of this.list.values()) if (b.near > .12) this.bridge(c, d, b); }
    for (const b of this.list.values()) this.bubble(c, b, t, dark); this.bubble(c, this.me, t, dark);
    this.drops(c, dt); if (this.drop) this.held(c, this.drop, dark);
    this.place('', this.me.x, this.me.y, this.me.r); for (const [id, b] of this.list) this.place(id, b.x, b.y, b.r);
  }

  /** Circles that spread from our bubble, and small bubbles rising. */
  waves(c, t, dark) {
    const m = this.me, far = Math.hypot(this.w / 2, m.y) + 40, n = 6; c.lineWidth = 1.25;
    for (let i = 0; i < n; i++) { const k = ((t * .045 + i / n) % 1), r = m.r + k * (far - m.r); c.beginPath(); for (let j = 0; j <= 90; j++) { const a = Math.PI + j / 90 * Math.PI, q = r + Math.sin(a * 9 + t * 1.3 + i * 2) * 3 * k; c.lineTo(m.x + Math.cos(a) * q, m.y + Math.sin(a) * q); } c.strokeStyle = tint(dark ? mix(m.color, WHITE, .35) : m.color, Math.sin(k * Math.PI) * (dark ? .2 : .17)); c.stroke(); }
    if (this.calm()) return; this.air ||= Array.from({ length: 26 }, () => ({ x: Math.random(), y: Math.random(), r: 1.5 + Math.random() * 6, v: .02 + Math.random() * .05, p: Math.random() * TAU }));
    for (const a of this.air) { const y = 1 - ((a.y + t * a.v) % 1.1), x = a.x * this.w + Math.sin(t * .8 + a.p) * 14; c.beginPath(); c.arc(x, y * this.h, a.r, 0, TAU); c.strokeStyle = tint(dark ? mix(m.color, WHITE, .5) : m.color, .2 * Math.min(1, y * 3)); c.lineWidth = 1; c.stroke(); }
  }

  /** Drops that run along a curve while a file is travelling: more speed, more drops. */
  streams(c, t, dt, dark) {
    for (const [id, f] of this.flows) { const b = this.list.get(id); if (!b) continue; const m = this.me, [p, q] = f.out ? [m, b] : [b, m], bend = (b.x - m.x) * .25 || 26, cx = (p.x + q.x) / 2 + (b.x < m.x ? -Math.abs(bend) : Math.abs(bend)) * .5, cy = (p.y + q.y) / 2;
      c.beginPath(); c.moveTo(p.x, p.y); c.quadraticCurveTo(cx, cy, q.x, q.y); c.strokeStyle = tint(p.color, dark ? .28 : .2); c.lineWidth = 10; c.lineCap = 'round'; c.stroke();
      if (this.calm()) continue; f.drops ||= []; f.due = (f.due || 0) + dt * (f.paused ? 0 : .05 + Math.min(.3, Math.log10(1 + f.speed / 3e5) * .13)); while (f.due > 1) { f.due--; f.drops.push({ k: 0, r: 3 + Math.random() * 6, v: .008 + Math.random() * .005, s: (Math.random() - .5) * 15 }); }
      for (const d of f.drops) { if (!f.paused) d.k += d.v * dt; const k = d.k, u = 1 - k, s = Math.sin(k * Math.PI) * d.s, x = u * u * p.x + 2 * u * k * cx + k * k * q.x + s, y = u * u * p.y + 2 * u * k * cy + k * k * q.y + s * .4; c.beginPath(); c.arc(x, y, d.r, 0, TAU); c.fillStyle = tint(mix(p.color, WHITE, dark ? .25 : .1), .9); c.fill(); c.beginPath(); c.arc(x - d.r * .3, y - d.r * .35, d.r * .3, 0, TAU); c.fillStyle = 'rgba(255,255,255,.75)'; c.fill(); if (k >= 1) { q.shake = Math.min(.5, q.shake + .1); } } f.drops = f.drops.filter((d) => d.k < 1); }
  }

  bubble(c, b, t, dark) {
    if (b.r < 1) return; const k = b.color, me = b === this.me, a = b.fade; c.save(); c.globalAlpha = a < 1 ? .45 : 1;
    b.path(c, t); let g = c.createRadialGradient(b.x - b.r * .25, b.y - b.r * .35, b.r * .1, b.x, b.y, b.r * 1.15);
    if (me) { g.addColorStop(0, tint(mix(k, WHITE, .28), 1)); g.addColorStop(1, tint(mix(k, INK, .12), 1)); } else { g.addColorStop(0, dark ? tint(mix(k, INK, .55), .75) : tint(mix(k, WHITE, .93), .92)); g.addColorStop(.72, dark ? tint(mix(k, INK, .4), .7) : tint(mix(k, WHITE, .82), .86)); g.addColorStop(1, tint(mix(k, WHITE, dark ? .1 : .3), .85)); } c.fillStyle = g; c.fill();
    if (b.level > .004) { // the liquid rises with the transfer
      c.save(); c.clip(); const y = b.y + b.r * 1.08 - b.level * b.r * 2.16; for (const [o, s, h] of [[.45, 1, 4.5], [.85, -1.4, 3.5]]) { c.beginPath(); c.moveTo(b.x - b.r * 1.3, b.y + b.r * 1.3); for (let i = 0; i <= 24; i++) { const x = b.x - b.r * 1.3 + i / 24 * b.r * 2.6; c.lineTo(x, y + Math.sin(i * .5 + t * 3.1 * s + b.phase) * h * (b.level > .985 ? .2 : 1)); } c.lineTo(b.x + b.r * 1.3, b.y + b.r * 1.3); c.closePath(); c.fillStyle = tint(mix(k, WHITE, me ? .5 : .12), o); c.fill(); } c.restore();
    }
    // the film of soap: a soft light on the lower edge, and a thin band of a near colour that turns slowly
    c.save(); b.path(c, t); c.clip(); g = c.createRadialGradient(b.x - b.r * .18, b.y - b.r * .22, b.r * .72, b.x - b.r * .05, b.y - b.r * .05, b.r * 1.08); g.addColorStop(0, tint(WHITE, 0)); g.addColorStop(.75, tint(WHITE, me ? .1 : dark ? .05 : .3)); g.addColorStop(1, tint(WHITE, me ? .32 : dark ? .16 : .75)); c.fillStyle = g; c.fillRect(b.x - b.r * 1.3, b.y - b.r * 1.3, b.r * 2.6, b.r * 2.6);
    const turn = t * .25 + b.phase, near = [k[2], k[0], k[1]]; c.lineCap = 'round'; for (const [o, w, a] of [[0, .09, .3], [.35, .05, .22], [2.9, .07, .2]]) { c.beginPath(); c.arc(b.x, b.y, b.r * .9, turn + o, turn + o + .8); c.strokeStyle = tint(mix(near, WHITE, .35), a * (me ? .7 : 1)); c.lineWidth = b.r * w; c.stroke(); } c.restore();
    b.path(c, t, -1); c.lineWidth = me ? 0 : 2; if (!me) { c.strokeStyle = tint(dark ? mix(k, WHITE, .3) : k, .8); c.stroke(); }
    c.lineCap = 'round'; c.strokeStyle = `rgba(255,255,255,${me ? .55 : dark ? .4 : .95})`; c.lineWidth = b.r * .075; c.beginPath(); c.arc(b.x, b.y, b.r * .8, Math.PI * 1.1, Math.PI * 1.42); c.stroke(); c.beginPath(); c.arc(b.x, b.y, b.r * .8, Math.PI * 1.5, Math.PI * 1.53); c.stroke();
    c.restore();
  }

  /** The skin that joins the drop and the bubble when they are about to touch. */
  bridge(c, d, b) {
    const dx = b.x - d.x, dy = b.y - d.y, far = Math.hypot(dx, dy); if (far < 2 || far > b.r + d.r + 62) return; const a = Math.atan2(dy, dx), thin = Math.max(.12, 1 - Math.max(0, far - b.r) / (d.r + 62)), s = (p, r, o) => [p.x + Math.cos(a + o) * r, p.y + Math.sin(a + o) * r];
    const [x1, y1] = s(d, d.r * .96, 1.25), [x2, y2] = s(d, d.r * .96, -1.25), w = .25 + .35 * thin, [x3, y3] = s(b, b.r * .985, Math.PI - w), [x4, y4] = s(b, b.r * .985, Math.PI + w), mx = (d.x + b.x - Math.cos(a) * b.r) / 2, my = (d.y + b.y - Math.sin(a) * b.r) / 2, n = d.r * .62 * thin, nx = -Math.sin(a) * n, ny = Math.cos(a) * n;
    c.beginPath(); c.moveTo(x1, y1); c.quadraticCurveTo(mx + nx, my + ny, x3, y3); c.lineTo(x4, y4); c.quadraticCurveTo(mx - nx, my - ny, x2, y2); c.closePath(); c.fillStyle = tint(mix(this.me.color, b.color, .4), .8); c.fill();
  }
  held(c, d) {
    const k = this.me.color, g = c.createRadialGradient(d.x - d.r * .3, d.y - d.r * .4, 2, d.x, d.y, d.r); g.addColorStop(0, tint(mix(k, WHITE, .3), 1)); g.addColorStop(1, tint(k, 1)); c.beginPath(); c.arc(d.x, d.y, d.r, 0, TAU); c.fillStyle = g; c.fill(); if (d.r < 14) return;
    c.fillStyle = '#fff'; c.beginPath(); c.moveTo(d.x - 8, d.y - 11); c.lineTo(d.x + 3, d.y - 11); c.lineTo(d.x + 8, d.y - 6); c.lineTo(d.x + 8, d.y + 11); c.lineTo(d.x - 8, d.y + 11); c.closePath(); c.fill(); c.fillStyle = tint(mix(k, WHITE, .45), 1); c.beginPath(); c.moveTo(d.x + 3, d.y - 11); c.lineTo(d.x + 3, d.y - 6); c.lineTo(d.x + 8, d.y - 6); c.fill();
    if (d.n > 1) { c.beginPath(); c.arc(d.x + d.r * .75, d.y - d.r * .75, 11, 0, TAU); c.fillStyle = '#fff'; c.fill(); c.strokeStyle = tint(k, 1); c.lineWidth = 2; c.stroke(); c.fillStyle = tint(k, 1); c.font = '700 11px system-ui, sans-serif'; c.textAlign = 'center'; c.textBaseline = 'middle'; c.fillText(d.n > 99 ? '99+' : d.n, d.x + d.r * .75, d.y - d.r * .75 + .5); }
  }
  drops(c, dt) {
    for (const p of this.bits) {
      if (p.into) { const b = p.into, dx = b.x - p.x, dy = b.y - p.y, d = Math.hypot(dx, dy); p.vx = (p.vx + dx * .006 * dt) * .96 ** dt; p.vy = (p.vy + dy * .006 * dt) * .96 ** dt; p.life -= .03 * dt; if (d < b.r * .8 || p.life < 6.5) { p.life = 0; b.shake = 1.2; b.vx += p.vx * .25; b.vy += p.vy * .25; this.burst({ x: p.x, y: p.y, r: 6, color: p.color }, 12, .7); this.ring(b); } } else { p.vy += .09 * dt; p.vx *= .985 ** dt; p.life -= .022 * dt; }
      p.x += p.vx * dt; p.y += p.vy * dt; if (p.life <= 0) continue; const v = Math.hypot(p.vx, p.vy), s = Math.min(.5, v * .03); c.save(); c.translate(p.x, p.y); c.rotate(Math.atan2(p.vy, p.vx)); c.beginPath(); c.ellipse(0, 0, p.r * (1 + s), p.r * (1 - s * .6), 0, 0, TAU); c.fillStyle = tint(p.color, Math.min(.85, p.life)); c.fill(); c.restore();
    }
    this.bits = this.bits.filter((p) => p.life > 0);
  }
}
