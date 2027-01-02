// What travels between two devices: offers, files in order, checks, pauses, and going on after the line has dropped.
import { createSHA256 } from '../vendor/hash.js'; import { uniquePaths, cleanPath, zip, cleanPhoto } from './files.js'; import { random } from './secure.js';
import { exportPublicKey } from '../vendor/vault-engine.js';

export const MAX_VAULT = 400e6; // a .vault is made in memory
const WINDOW = 48e6; // how much can be on its way without an answer
const ENDED = ['done', 'refused', 'stopped', 'failed'];
export const ended = (t) => ENDED.includes(t.state);

let worker = null, asked = 0; const answers = new Map();
/** The worker that makes and opens the .vault files. */
export function vault(job) {
  if (!worker) { worker = new Worker(new URL('./vault-worker.js', import.meta.url), { type: 'module' }); worker.onmessage = ({ data }) => { const a = answers.get(data.n); answers.delete(data.n); data.error ? a?.no(new Error(data.error)) : a?.yes(data.ok); }; worker.onerror = () => { for (const a of answers.values()) a.no(new Error('load')); answers.clear(); worker.terminate(); worker = null; }; }
  return new Promise((yes, no) => { answers.set(++asked, { yes, no }); worker.postMessage({ ...job, n: asked }); });
}

/** Keeps the files in the browser until they are saved. */
class Memory {
  begin() { this.list = []; this.small = []; this.n = 0; }
  write(b) { this.small.push(b); this.n += b.length; if (this.n > 16e6) { this.list.push(new Blob(this.small)); this.small = []; this.n = 0; } }
  async end(item) { const name = item.path.split('/').pop(); item.file = new File([...this.list, ...this.small], name, { type: item.type || 'application/octet-stream' }); this.list = this.small = null; }
  async stop() { this.list = this.small = null; }
}
/** Writes straight into a folder chosen by the person: nothing stays in memory. */
class Folder {
  constructor(root) { this.root = root; this.names = new Map(); this.folder = true; }
  async begin(item) {
    const parts = item.path.split('/'), name = parts.pop(); let dir = this.root;
    const top = parts.length ? parts[0] : name; if (!this.names.has(top)) this.names.set(top, await this.free(top));
    if (parts.length) parts[0] = this.names.get(top); for (const p of parts) dir = await dir.getDirectoryHandle(p, { create: true });
    this.out = await (await dir.getFileHandle(parts.length ? name : this.names.get(top), { create: true })).createWritable();
  }
  async free(name) { for (let k = 1; ; k++) { const n = k === 1 ? name : name.replace(/(\.[^.]*)?$/, (e) => ` (${k})${e}`); let there = false; for (const f of ['getFileHandle', 'getDirectoryHandle']) await this.root[f](n).then(() => { there = true; }, (e) => { if (e.name === 'TypeMismatchError') there = true; else if (e.name !== 'NotFoundError') throw e; }); if (!there) return n; } }
  write(b) { return this.out.write(b); }
  async end(item) { await this.out.close(); this.out = null; item.saved = true; }
  async stop() { await this.out?.abort?.().catch(() => {}); this.out = null; }
}

export class Transfers {
  /** on: change(t), offer(t) */
  constructor(net, on) { this.net = net; this.on = on; this.list = []; }
  find(peer, id, dir) { return this.list.find((t) => t.id === id && t.dir === dir && t.peer === peer.id); }
  make(peer, o) { const t = { got: 0, speed: 0, log: [], state: 'preparing', at: Date.now(), peer: peer.id, who: peer.profile, ...o }; this.list.unshift(t); return t; }
  change(t, state) { if (state) { if (ended(t)) return; t.state = state; if (ended(t)) { t.open?.(); t.speed = 0; } } this.on.change(t); }

  /** Speed of the last three seconds. */
  measure(t) { const now = performance.now(); t.log.push([now, t.got]); while (t.log.length > 2 && now - t.log[0][0] > 3000) t.log.shift(); const [t0, g0] = t.log[0]; if (now - t0 > 400) t.speed = (t.got - g0) / (now - t0) * 1000; this.on.change(t); }

  /* ---------- sending ---------- */
  async send(peer, items, { mode = 'direct', password = '', clean = false, note = '' } = {}) {
    items = uniquePaths(items); const t = this.make(peer, { dir: 'out', id: new DataView(random(4).buffer).getUint32(0), items, mode, note: note.slice(0, 500), total: items.reduce((n, x) => n + x.file.size, 0) });
    this.change(t);
    try {
      if (clean) for (const x of items) { x.file = await cleanPhoto(x.file); if (ended(t)) return t; }
      if (mode !== 'direct') {
        if (items.reduce((n, x) => n + x.file.size, 0) > MAX_VAULT) throw new Error('big'); let { file, path } = items[0]; const top = path.split('/')[0];
        if (items.length > 1 || path.includes('/')) { file = await zip(items, (p) => { t.ready = p / 2; this.change(t); }); path = `${items.every((x) => x.path.startsWith(`${top}/`)) ? top : 'Vault Drop'}.zip`; }
        t.inside = items.length; t.ready = .5; this.change(t); t.own = mode === 'pq' && !!peer.profile.key;
        const session = peer.keys; t.keyId = t.own ? '' : session.peerKey.keyId; const key = mode !== 'pq' ? '' : t.own ? peer.profile.key : exportPublicKey(session.peerKey);
        const { blob } = await vault({ do: 'seal', blob: file, name: path.split('/').pop(), type: file.type, password: mode === 'password' ? password : '', key }); if (ended(t)) return t;
        // the real name is inside the vault; outside there is a name that says nothing
        t.items = [{ path: `${mode === 'password' || t.own ? path.split('/').pop() : 'vault-drop'}.vault`, file: blob }];
      }
      t.total = t.items.reduce((n, x) => n + x.file.size, 0); this.change(t, 'asking'); this.offer(peer, t);
    } catch (e) { t.why = e.message; this.change(t, 'failed'); }
    return t;
  }
  offer(peer, t) { if (peer.state === 'open') peer.say({ t: 'offer', id: t.id, mode: t.mode, own: !!t.own, keyId: t.keyId || '', inside: t.inside || 0, note: t.note, total: t.total, items: t.items.map((x) => [x.path, x.file.size, x.file.type || '']) }); }

  async run(peer, t, from) {
    const turn = (t.turn = {}), live = () => t.turn === turn && !ended(t); t.got = from.sum; t.log = []; this.change(t, t.hold ? 'paused' : 'going'); let sent = from.sum; t.acked = from.sum;
    try {
      for (let i = from.i; i < t.items.length; i++) {
        const f = t.items[i].file, h = await createSHA256(); h.init(); let at = i === from.i ? from.at : 0; if (at > f.size) throw new Error('order');
        for (let p = 0; p < at; p += 1 << 22) h.update(new Uint8Array(await f.slice(p, Math.min(at, p + (1 << 22))).arrayBuffer())); // the part already there, for the final check
        if (!live()) return; peer.say({ t: 'file', id: t.id, i, at });
        while (at < f.size) {
          const b = new Uint8Array(await f.slice(at, at + (1 << 21)).arrayBuffer()); if (!b.length) throw new Error('read'); h.update(b);
          for (let p = 0; p < b.length; p += peer.piece) { while (live() && (t.hold || sent - t.acked > WINDOW)) await new Promise((ok) => { t.open = ok; }); if (!live()) return; const part = b.subarray(p, p + peer.piece); await peer.data(t.id, part); sent += part.length; }
          at += b.length;
        }
        if (!live()) return; await peer.say({ t: 'end', id: t.id, i, sha: h.digest('hex') });
      }
      await peer.say({ t: 'fin', id: t.id });
    } catch (e) { if (!live()) return; if (e.message === 'offline' || peer.state !== 'open') { this.change(t, 'waiting'); return; } t.why = e.name === 'NotReadableError' || e.name === 'NotFoundError' ? 'read' : e.message; peer.say({ t: 'stop', id: t.id, owner: true, why: t.why }); this.change(t, 'failed'); }
  }

  /* ---------- receiving ---------- */
  accept(t, root) { const peer = this.net.peers.get(t.peer); if (t.state !== 'offered' || peer?.state !== 'open') return; t.sink = root ? new Folder(root) : new Memory(); t.i = 0; t.n = 0; t.sum = 0; t.work = Promise.resolve(); this.change(t, 'going'); peer.say({ t: 'yes', id: t.id, i: 0, at: 0, sum: 0 }); }
  refuse(t) { this.net.peers.get(t.peer)?.say({ t: 'no', id: t.id }); this.change(t, 'refused'); }

  offered(peer, m) {
    const known = this.find(peer, m.id, 'in'); if (known) { if (['going', 'waiting', 'paused'].includes(known.state)) this.again(peer, known); return; }
    if (!Number.isInteger(m.id) || !Array.isArray(m.items) || !m.items.length || m.items.length > 20000) return; if (this.list.filter((t) => t.state === 'offered' && t.peer === peer.id).length > 20) return;
    const items = m.items.map(([path, size, type]) => { if (!Number.isSafeInteger(size) || size < 0) throw new Error('format'); return { path: cleanPath(path), size, type: String(type || '').slice(0, 120) }; });
    const t = this.make(peer, { dir: 'in', id: m.id, mode: ['password', 'pq'].includes(m.mode) ? m.mode : 'direct', own: m.own === true, keyId: String(m.keyId || ''), inside: Number(m.inside) || 0, note: String(m.note || '').slice(0, 500), items: uniquePaths(items), total: items.reduce((n, x) => n + x.size, 0), state: 'offered', verified: peer.verified });
    this.on.offer(t);
  }
  /** After the line has come back: I have this much, go on from here. */
  again(peer, t) { t.work = t.work.then(() => { if (!ended(t)) { this.change(t, t.hold ? 'paused' : 'going'); t.log = []; peer.say({ t: 'yes', id: t.id, i: t.i, at: t.n, sum: t.sum }); } else if (t.state === 'done') peer.say({ t: 'all', id: t.id }); }); }

  /** Data and controls of a transfer are worked on one at a time, in the order of arrival. */
  then(t, peer, job) { t.work = t.work.then(async () => { if (!ended(t)) await job(); }).catch((e) => { t.why = e.name === 'QuotaExceededError' ? 'space' : e.message; t.sink?.stop(); peer.say({ t: 'stop', id: t.id, owner: false, why: t.why }); this.change(t, 'failed'); }); }

  data(peer, id, bytes) {
    const t = this.find(peer, id, 'in'); if (!t || !t.work || ended(t)) return; const line = peer.line;
    this.then(t, peer, async () => {
      if (line !== peer.line || !t.hash) return; const item = t.items[t.i]; if (t.n + bytes.length > item.size) throw new Error('altered');
      t.hash.update(bytes); const w = t.sink.write(bytes); if (w) await w; t.n += bytes.length; t.sum += bytes.length; t.got = t.sum;
      const now = performance.now(); if (now - (t.said || 0) > 200 || t.sum === t.total) { t.said = now; peer.say({ t: 'got', id, n: t.sum }); this.measure(t); }
    });
  }

  async message(peer, m) {
    if (m.t === 'offer') return this.offered(peer, m);
    if (m.t === 'yes' || m.t === 'no' || m.t === 'got') {
      const t = this.find(peer, m.id, 'out'); if (!t || ended(t)) return;
      if (m.t === 'no') return this.change(t, 'refused');
      if (m.t === 'got') { if (Number.isSafeInteger(m.n) && m.n >= t.got && m.n <= t.total) { t.got = t.acked = m.n; this.measure(t); if (!t.hold) t.open?.(); } return; }
      if (![m.i, m.at, m.sum].every((x) => Number.isSafeInteger(x) && x >= 0) || m.sum > t.total) return; t.open?.(); this.run(peer, t, m); return;
    }
    if (m.t === 'file' || m.t === 'end' || m.t === 'fin') {
      const t = this.find(peer, m.id, 'in'); if (!t?.work || ended(t)) return; const line = peer.line;
      return this.then(t, peer, async () => {
        if (line !== peer.line) return;
        if (m.t === 'file') { if (m.i !== t.i || m.at !== t.n) throw new Error('order'); if (!t.hash) { t.hash = await createSHA256(); t.hash.init(); await t.sink.begin(t.items[t.i]); } }
        else if (m.t === 'end') { const item = t.items[t.i]; if (!t.hash || m.i !== t.i || t.n !== item.size || (item.sha = t.hash.digest('hex')) !== m.sha) throw new Error('altered'); await t.sink.end(item); t.hash = null; t.i++; t.n = 0; }
        else { if (t.i !== t.items.length) throw new Error('order'); peer.say({ t: 'all', id: t.id }); t.got = t.total; if (t.mode === 'pq' && !t.own) await this.unseal(t); this.change(t, 'done'); }
      });
    }
    if (m.t === 'all') { const t = this.find(peer, m.id, 'out'); if (t && !ended(t)) { t.got = t.total; this.change(t, 'done'); } return; }
    if (m.t === 'stop') { const t = this.find(peer, m.id, m.owner ? 'in' : 'out'); if (t && !ended(t)) { t.sink?.stop(); t.why = String(m.why || '').slice(0, 20); t.byOther = true; this.change(t, t.why ? 'failed' : 'stopped'); } return; }
    if (m.t === 'hold') { const t = this.find(peer, m.id, m.owner ? 'in' : 'out'); if (t && !ended(t)) { t.held = m.on === true; this.pause(t); } else if (Number.isInteger(m.id)) peer.say(t?.state === 'done' && m.owner ? { t: 'all', id: m.id } : { t: 'stop', id: m.id, owner: !m.owner }); /* it ended while the line was down: the other device does not know yet */ }
  }

  /** The vault was closed with the key of this visit: it opens by itself. */
  async unseal(t) { const item = t.items[0], pair = this.net.pairs.get(t.keyId); if (!pair) throw new Error('key'); if (!item.file) return; const r = await vault({ do: 'open', blob: item.file, pair }); t.sealed = item.file; t.items = [{ path: cleanPath(r.name), size: r.blob.size, type: r.type, file: new File([r.blob], cleanPath(r.name), { type: r.type || 'application/octet-stream' }) }]; t.opened = true; }

  hold(t, on) { t.mine = on; this.net.peers.get(t.peer)?.say({ t: 'hold', id: t.id, owner: t.dir === 'out', on }); this.pause(t); }
  pause(t) { t.hold = !!(t.mine || t.held); t.log = []; t.speed = 0; if (['going', 'paused'].includes(t.state)) this.change(t, t.hold ? 'paused' : 'going'); if (!t.hold) t.open?.(); }
  stop(t) { if (ended(t)) return; this.net.peers.get(t.peer)?.say({ t: 'stop', id: t.id, owner: t.dir === 'out' }); t.sink?.stop(); this.change(t, 'stopped'); }

  /* ---------- the line drops and comes back ---------- */
  lost(peer) { for (const t of this.list) if (t.peer === peer.id && ['going', 'paused'].includes(t.state)) { t.turn = null; t.open?.(); this.change(t, 'waiting'); } }
  back(peer) { for (const t of [...this.list].reverse()) if (t.peer === peer.id) { t.who = peer.profile; if (t.state === 'waiting') peer.say({ t: 'hold', id: t.id, owner: t.dir === 'out', on: !!t.mine }); /* a pause pressed while the line was dropping may be lost: say it again */ if (t.dir === 'in' && t.state === 'waiting') this.again(peer, t); else if (t.dir === 'out' && t.state === 'asking') this.offer(peer, t); } }
}
