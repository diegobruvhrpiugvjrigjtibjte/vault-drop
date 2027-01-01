// Fast QR encoder for binary packets: byte mode, one fixed mask (the packets are whitened, so they never
// draw regular patterns), tables prepared once per size. Written for Vault AirBridge. ISO/IEC 18004.
const ECC = { L: [0, 7, 10, 15, 20, 26, 18, 20, 24, 30, 18, 20, 24, 26, 30, 22, 24, 28, 30, 28, 28, 28, 28, 30, 30, 26, 28, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30, 30], M: [0, 10, 16, 26, 18, 24, 16, 18, 22, 22, 26, 30, 22, 22, 24, 24, 28, 28, 26, 26, 26, 26, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28] };
const BLOCKS = { L: [0, 1, 1, 1, 1, 1, 2, 2, 2, 2, 4, 4, 4, 4, 4, 6, 6, 6, 6, 7, 8, 8, 9, 9, 10, 12, 12, 12, 13, 14, 15, 16, 17, 18, 19, 19, 20, 21, 22, 24, 25], M: [0, 1, 1, 1, 2, 2, 4, 4, 4, 5, 5, 5, 8, 9, 9, 10, 10, 11, 13, 14, 16, 17, 17, 18, 20, 21, 23, 25, 26, 28, 29, 31, 33, 35, 37, 38, 40, 43, 45, 47, 49] };
const EXP = new Uint8Array(512), LOG = new Uint8Array(256);
for (let i = 0, x = 1; i < 255; i++) { EXP[i] = EXP[i + 255] = x; LOG[x] = i; x = (x << 1) ^ (x & 128 ? 0x11d : 0); }

const rawModules = (v) => { let r = (16 * v + 128) * v + 64; if (v >= 2) { const n = Math.floor(v / 7) + 2; r -= (25 * n - 10) * n - 55; if (v >= 7) r -= 36; } return r; };
export const sizeOf = (v) => 17 + 4 * v;
/** Bytes that fit in one code. */
export const capacity = (v, ecl = 'L') => Math.floor(rawModules(v) / 8) - ECC[ecl][v] * BLOCKS[ecl][v] - (v < 10 ? 2 : 3);

function alignment(v) {
  if (v === 1) return [];
  const n = Math.floor(v / 7) + 2, step = Math.floor((v * 8 + n * 3 + 5) / (n * 4 - 4)) * 2, r = [6];
  for (let p = sizeOf(v) - 7; r.length < n; p -= step) r.splice(1, 0, p);
  return r;
}
const plans = new Map();
function plan(v, ecl) {
  const key = ecl + v; if (plans.has(key)) return plans.get(key);
  const n = sizeOf(v), base = new Uint8Array(n * n), fixed = new Uint8Array(n * n);
  const set = (x, y, on) => { if (x >= 0 && y >= 0 && x < n && y < n) { base[y * n + x] = on ? 1 : 0; fixed[y * n + x] = 1; } };
  for (let i = 0; i < n; i++) { set(6, i, i % 2 === 0); set(i, 6, i % 2 === 0); }
  for (const [cx, cy] of [[3, 3], [n - 4, 3], [3, n - 4]]) for (let dy = -4; dy <= 4; dy++) for (let dx = -4; dx <= 4; dx++) { const d = Math.max(Math.abs(dx), Math.abs(dy)); set(cx + dx, cy + dy, d !== 2 && d !== 4); }
  const al = alignment(v), last = al.length - 1;
  al.forEach((cy, a) => al.forEach((cx, b) => { if ((a === 0 && b === 0) || (a === 0 && b === last) || (a === last && b === 0)) return; for (let dy = -2; dy <= 2; dy++) for (let dx = -2; dx <= 2; dx++) set(cx + dx, cy + dy, Math.max(Math.abs(dx), Math.abs(dy)) !== 1); }));
  // format bits, mask 0
  const fd = (ecl === 'L' ? 1 : 0) << 3; let rem = fd; for (let i = 0; i < 10; i++) rem = (rem << 1) ^ ((rem >>> 9) * 0x537);
  const fb = ((fd << 10) | rem) ^ 0x5412, bit = (i) => (fb >>> i) & 1;
  for (let i = 0; i <= 5; i++) set(8, i, bit(i));
  set(8, 7, bit(6)); set(8, 8, bit(7)); set(7, 8, bit(8));
  for (let i = 9; i < 15; i++) set(14 - i, 8, bit(i));
  for (let i = 0; i < 8; i++) set(n - 1 - i, 8, bit(i));
  for (let i = 8; i < 15; i++) set(8, n - 15 + i, bit(i));
  set(8, n - 8, 1);
  if (v >= 7) { let r = v; for (let i = 0; i < 12; i++) r = (r << 1) ^ ((r >>> 11) * 0x1f25); const b = (v << 12) | r; for (let i = 0; i < 18; i++) { const on = (b >>> i) & 1, a = n - 11 + (i % 3), c = Math.floor(i / 3); set(a, c, on); set(c, a, on); } }
  const total = Math.floor(rawModules(v) / 8), order = new Int32Array(total * 8), flip = new Uint8Array(total * 8); let k = 0;
  for (let right = n - 1; right >= 1; right -= 2) { if (right === 6) right = 5; for (let vert = 0; vert < n; vert++) for (let j = 0; j < 2; j++) { const x = right - j, y = ((right + 1) & 2) === 0 ? n - 1 - vert : vert, p = y * n + x; if (fixed[p]) continue; const m = (x + y) % 2 === 0 ? 1 : 0; if (k < order.length) { order[k] = p; flip[k] = m; k++; } else base[p] = m; } }
  // blocks: where every data byte goes, and the generator polynomial as multiplication tables
  const nb = BLOCKS[ecl][v], ne = ECC[ecl][v], short = Math.floor(total / nb), nShort = nb - (total % nb), dataLen = total - nb * ne;
  let g = new Uint8Array(ne); g[ne - 1] = 1; for (let i = 0, r = 1; i < ne; i++) { for (let j = 0; j < ne; j++) { g[j] = g[j] ? EXP[LOG[g[j]] + LOG[r]] : 0; if (j + 1 < ne) g[j] ^= g[j + 1]; } r = EXP[LOG[r] + 1]; }
  const mul = new Uint8Array(256 * ne); for (let f = 1; f < 256; f++) for (let j = 0; j < ne; j++) mul[f * ne + j] = g[j] ? EXP[LOG[g[j]] + LOG[f]] : 0;
  const p = { v, n, base, order, flip, total, nb, ne, short, nShort, dataLen, mul, words: new Uint8Array(dataLen), out: new Uint8Array(total), ecc: new Uint8Array(ne * 2) };
  plans.set(key, p); return p;
}
/** Draws `bytes` into `dst` (1 = dark), a grid `stride` modules wide, starting at `at`. `bit` is the value OR-ed in for dark modules. */
export function drawQR(bytes, v, ecl, dst, at, stride, bit = 1) {
  const p = plan(v, ecl), { n, words, out, nb, ne, mul } = p, long = v >= 10;
  if (bytes.length > p.dataLen - (long ? 3 : 2)) throw new Error('too long');
  words.fill(0); const len = bytes.length; let o = 0;
  // mode 0100, length (8 or 16 bits), bytes: everything is shifted by half a byte
  if (long) { words[0] = 0x40 | (len >>> 12); words[1] = (len >>> 4) & 255; words[2] = (len & 15) << 4; o = 2; } else { words[0] = 0x40 | (len >>> 4); words[1] = (len & 15) << 4; o = 1; }
  for (let i = 0; i < len; i++) { const b = bytes[i]; words[o] |= b >>> 4; words[++o] = (b & 15) << 4; }
  for (let i = o + 1, pad = 0xec; i < p.dataLen; i++, pad ^= 0xfd) words[i] = pad;
  const sd = p.short - ne; let k = 0;
  for (let b = 0; b < nb; b++) {
    const dl = sd + (b < p.nShort ? 0 : 1), ecc = p.ecc; ecc.fill(0); let h = 0; // ring buffer instead of shifting
    const r = new Uint8Array(ne);
    for (let i = 0; i < dl; i++) { const w = words[k + i], f = (w ^ r[h]) * ne; r[h] = 0; h = h + 1 === ne ? 0 : h + 1; let t = h; for (let j = 0; j < ne; j++) { r[t] ^= mul[f + j]; if (++t === ne) t = 0; } out[i < sd ? i * nb + b : sd * nb + b - p.nShort] = w; }
    for (let j = 0, t = h; j < ne; j++) { out[p.dataLen + j * nb + b] = r[t]; if (++t === ne) t = 0; }
    k += dl;
  }
  const { base, order, flip } = p;
  for (let y = 0; y < n; y++) { const a = y * n, c = at + y * stride; for (let x = 0; x < n; x++) if (base[a + x]) dst[c + x] |= bit; }
  for (let i = 0, q = 0; i < p.total; i++) { const w = out[i]; for (let s = 7; s >= 0; s--, q++) if (((w >>> s) & 1) ^ flip[q]) { const m = order[q], y = (m / n) | 0; dst[at + y * stride + (m - y * n)] |= bit; } }
}
