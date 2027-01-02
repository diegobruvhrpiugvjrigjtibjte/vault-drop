// Finding the other devices and keeping a direct connection with each of them.
import { Handshake, Line, proof, hex, random, enc, dec, same } from './secure.js';

const PIECES = { JSON: 0, DATA: 1, MORE: 2 };
const PIECE = 16384 * 4 - 64; // of a long JSON message, and size of the data when the browser does not say its limit
export const HEAD = 5; // kind + number of the transfer

const SOON = 4500; // within this time the server must answer, otherwise the line is taken as dead

/** A line to the meeting point. It comes back by itself when the network drops. A phone that has slept often finds its
 *  line dead without being told: so the line is asked for an answer, and if none comes another one is opened at once. */
class Door {
  constructor(where, key, on, pair = false) { this.where = where; this.key = key; this.on = on; this.pair = pair; this.wait = 300; this.open(); }
  open() {
    if (this.closed) return; clearTimeout(this.timer); this.quit();
    const ws = (this.ws = new WebSocket(`${location.protocol === 'https:' ? 'wss' : 'ws'}://${location.host}/ws/${this.where}`)), mine = () => ws === this.ws && !this.closed;
    this.late = setTimeout(() => { if (mine()) this.fell(); }, SOON * 2);
    ws.onopen = () => { if (!mine()) return; this.since = performance.now(); ws.send(JSON.stringify({ t: 'join', key: this.key })); this.beat = setInterval(() => this.ask(), 15000); };
    ws.onmessage = ({ data }) => { if (!mine()) return; clearTimeout(this.late); this.late = 0; if (data === 'pong') return; let m; try { m = JSON.parse(data); } catch { return; } if (m.t === 'peers') { this.wait = 300; this.ready = true; } this.on(m, this); };
    ws.onclose = (e) => { if (mine()) this.fell(e.code); };
  }
  ask(ms = SOON) { if (this.ws.readyState !== 1 || this.late) return; try { this.ws.send('ping'); } catch { /* seen below */ } this.late = setTimeout(() => { if (!this.closed) this.fell(); }, ms); }
  /** The old line is left to its fate: closing a dead one can take a minute. */
  quit() { clearInterval(this.beat); clearTimeout(this.late); this.late = 0; const ws = this.ws; this.ws = null; this.ready = false; if (ws) { ws.onopen = ws.onmessage = ws.onclose = null; try { ws.close(); } catch { /* already closed */ } } }
  fell(code) { this.quit(); this.on({ t: code === 4000 ? 'replaced' : 'off' }, this); if (code === 4000) { this.closed = true; return; } this.timer = setTimeout(() => this.open(), this.wait * (0.8 + Math.random() * 0.4)); this.wait = Math.min(8000, this.wait * 2); }
  again() { if (this.closed) return; if (this.ws?.readyState === 1) this.ask(1500); else if (!this.ws) { this.wait = 300; this.open(); } }
  send(m) { if (this.ws?.readyState === 1) this.ws.send(JSON.stringify(m)); }
  close() { this.closed = true; clearTimeout(this.timer); this.quit(); }
}

/** Addresses that can be on the same Wi-Fi. The others are ignored: a stranger cannot make this device call a server on the
 *  Internet, and the files cannot take a road outside the house. */
export function nearby(candidate) {
  const a = String(candidate || '').split(' '), h = (a[4] || '').toLowerCase(); if (a[6] !== 'typ' || a[7] !== 'host') return false;
  if (/^[0-9a-f-]{36}\.local$/.test(h)) return true; // the browsers hide the address behind a name that only the local network knows
  const n = /^(\d{1,3})\.(\d{1,3})\.(\d{1,3})\.(\d{1,3})$/.exec(h)?.slice(1).map(Number);
  if (n) return n.every((x) => x < 256) && (n[0] === 10 || (n[0] === 172 && n[1] >= 16 && n[1] < 32) || (n[0] === 192 && n[1] === 168) || (n[0] === 169 && n[1] === 254));
  return /^(f[cd][0-9a-f]{2}|fe[89ab][0-9a-f]):/.test(h);
}
/** The description without the addresses written inside it: they arrive one by one, and are checked. */
export const withoutAddresses = (d) => ({ type: d.type, sdp: String(d.sdp).slice(0, 20000).split(/\r?\n/).filter((x) => !/^a=(candidate|end-of-candidates|remote-candidates)/.test(x)).join('\r\n') });

/** One other device. States: calling, open, lost. */
export class Peer {
  constructor(net, id) { this.net = net; this.id = id; this.state = 'calling'; this.doors = new Set(); this.tries = 0; this.profile = null; this.verified = false; this.queue = Promise.resolve(); this.old = []; this.parts = []; this.partsSize = 0; }

  signal(data) { const d = [...this.doors].find((x) => x.ready); d?.send({ t: 'sig', to: this.id, data }); }
  get calls() { return this.net.id < this.id; } // the device with the smaller number calls, so the two calls never cross

  call() {
    if (!this.calls) { this.signal({ again: 1 }); clearTimeout(this.slow); this.slow = setTimeout(() => this.failed(), this.patience + 1500); return; }
    const pc = this.make(hex(random(6))), dc = pc.createDataChannel('drop', { ordered: true }); this.channel(dc);
    pc.setLocalDescription().then(() => this.signal({ n: this.n, d: pc.localDescription })).catch(() => this.failed());
  }
  /** On a local network the connection takes less than a second: better to start over soon than to wait. */
  get patience() { return [5000, 6000, 8000, 12000][Math.min(3, this.tries)]; }

  make(n) {
    this.shut(); this.began = performance.now(); this.n = n; this.late = []; this.addresses = []; this.set('calling');
    // no outside server: only addresses of the local network are used, so the files cannot take another road
    const pc = (this.pc = new RTCPeerConnection({ iceServers: [] })), mine = () => pc === this.pc;
    pc.onicecandidate = (e) => { if (e.candidate?.candidate && mine()) this.signal({ n, c: e.candidate }); };
    pc.onconnectionstatechange = () => {
      if (!mine()) return; const s = pc.connectionState; if (s === 'failed' || s === 'closed') return this.failed();
      if (s === 'connected' && this.state !== 'open') { clearTimeout(this.slow); this.slow = setTimeout(() => this.failed(), 15000); } // now the keys: a slow phone may need time
      if (s === 'disconnected') { clearTimeout(this.slow); this.slow = setTimeout(() => { if (mine() && pc.connectionState !== 'connected') this.failed(); }, this.doors.size ? 3500 : 1500); }
    };
    pc.ondatachannel = (e) => this.channel(e.channel);
    clearTimeout(this.slow); this.slow = setTimeout(() => this.failed(), this.patience);
    // many Wi-Fi networks lose some of the messages that look up the .local names: they are asked again
    clearInterval(this.look); let k = 0; this.look = setInterval(() => { if (!mine() || ['connected', 'failed', 'closed'].includes(pc.connectionState) || ++k > 8) return clearInterval(this.look); if (this.told === pc) for (const c of this.addresses) pc.addIceCandidate(c).catch(() => {}); }, 900);
    return pc;
  }

  async heard(data) {
    if (data?.again) { // the other device has no line with this one, whatever it looks like from here
      const now = performance.now(); if (!this.calls || now - this.asked < 1500) return; this.asked = now; if (this.pc && now - this.began < 2500) return;
      if (this.state === 'open') this.failed(); else this.shut(); this.tries = 0; clearTimeout(this.retry); this.call(); return;
    }
    if (data?.c && !nearby(data.c.candidate)) return;
    const add = async (pc, c) => { if (this.addresses.length < 40) this.addresses.push(c); await pc.addIceCandidate(c).catch(() => {}); };
    try {
      if (data?.d?.type === 'offer') {
        if (this.calls || !this.allowed()) return; clearTimeout(this.retry); const pc = this.make(String(data.n).slice(0, 24)), late = this.early?.n === data.n ? this.early.list : []; this.early = null;
        await pc.setRemoteDescription(withoutAddresses(data.d)); await pc.setLocalDescription(); if (pc !== this.pc) return; this.signal({ n: this.n, d: pc.localDescription }); this.told = pc; for (const c of [...late, ...this.late.splice(0)]) await add(pc, c);
      } else if (data?.d?.type === 'answer') { const pc = this.pc; if (data.n !== this.n || !pc || pc.signalingState !== 'have-local-offer') return; await pc.setRemoteDescription(withoutAddresses(data.d)); this.told = pc; for (const c of this.late.splice(0)) await add(pc, c); }
      else if (data?.c) { if (data.n !== this.n) { if (this.early?.n !== data.n) this.early = { n: data.n, list: [] }; if (this.early.list.length < 40) this.early.list.push(data.c); } else if (this.told === this.pc) await add(this.pc, data.c); else if (this.late.length < 40) this.late.push(data.c); }
    } catch { this.failed(); }
  }
  /** Nobody can keep this device busy by calling without end. */
  allowed() { const now = performance.now(); this.heardAt = (this.heardAt || []).filter((t) => now - t < 10000); return this.heardAt.push(now) <= 12; }

  /** After a sleep: does the line still answer? */
  check() {
    if (this.state !== 'open') { this.tries = 0; clearTimeout(this.retry); if (!this.pc || performance.now() - this.began > 1500) { this.shut(); this.call(); } return; }
    if (!this.answers || this.asking) return; this.seen = false; this.say({ t: 'ping' }); // during a transfer the answer waits in the queue: anything that arrives is a good answer
    this.asking = setTimeout(() => { this.asking = 0; if (this.state === 'open' && !this.seen) this.failed(); }, 2500);
  }

  channel(dc) {
    this.dc = dc; dc.binaryType = 'arraybuffer'; this.line = null; this.parts = []; this.partsSize = 0;
    const mine = () => this.dc === dc;
    const begin = () => {
      const shake = new Handshake({ me: this.net.id, peer: this.id, send: (m) => { if (mine() && dc.readyState === 'open') dc.send(JSON.stringify(m)); } });
      dc.onmessage = ({ data }) => { if (typeof data !== 'string' || data.length > 30000) { if (this.pending) this.pending.push(data); return; } let m; try { m = JSON.parse(data); } catch { return this.failed(); } shake.receive(m); };
      this.pending = []; // encrypted messages that arrive while the keys are still being finished
      shake.done.then(async (keys) => {
        if (!mine()) return; this.keys = keys; this.net.pairs.set(keys.pair.keyId, keys.pair); this.line = new Line(keys); this.code = keys.code; this.verified = false;
        const waiting = this.pending; this.pending = null; dc.onmessage = ({ data }) => this.take(data); for (const d of waiting) this.take(d);
        const proofs = []; for (const s of this.net.secrets(this)) proofs.push(await proof(s, keys.transcript, keys.first ? 'a' : 'b'));
        this.say({ t: 'hello', ping: 1, profile: this.net.profile(), proofs: proofs.slice(0, 64) });
      }, () => { if (mine()) this.failed('keys'); });
    };
    dc.bufferedAmountLowThreshold = 1 << 20; dc.onbufferedamountlow = () => { const f = this.room; this.room = null; f?.(); };
    dc.onclose = () => { if (mine()) this.failed(); };
    if (dc.readyState === 'open') begin(); else dc.onopen = begin;
  }

  /** Messages are opened in the order of arrival. */
  take(data) {
    this.seen = true;
    if (!(data instanceof ArrayBuffer) || !this.line) return; const line = this.line, plain = line.open(data);
    this.queue = this.queue.then(async () => {
      if (line !== this.line) return; let b; try { b = new Uint8Array(await plain); } catch { this.failed('altered'); return; }
      if (b[0] === PIECES.DATA) { if (this.state === 'open') this.net.on.data(this, new DataView(b.buffer).getUint32(1), b.subarray(HEAD)); return; }
      this.parts.push(b.subarray(1)); this.partsSize += b.length; if (this.partsSize > 24e6) { this.failed('altered'); return; } if (b[0] === PIECES.MORE) return;
      const text = new Uint8Array(this.partsSize); let at = 0; for (const p of this.parts) { text.set(p, at); at += p.length; } this.parts = []; this.partsSize = 0;
      let m; try { m = JSON.parse(dec.decode(text.subarray(0, at))); } catch { this.failed('altered'); return; }
      try { await this.message(m); } catch (e) { console.warn('Vault Drop', e); }
    });
  }

  async message(m) {
    if (m.t === 'hello') {
      const list = this.net.secrets(this); let old = false; // a device already met shows it still has the secret of that time
      for (const s of list) { const p = await proof(s, this.keys.transcript, this.keys.first ? 'b' : 'a'); if ((m.proofs || []).some((x) => typeof x === 'string' && same(x, p))) { this.verified = this.net.trusts(s) || this.verified; if (this.old.includes(s)) old = true; if (s === this.net.room?.secret) this.verified = true; } }
      if (this.old.some((s) => s.verified) && old) this.verified = true;
      this.profile = this.net.clean(m.profile); this.tries = 0; this.answers = m.ping === 1; clearTimeout(this.slow);
      this.keys.remember.verified = this.verified; this.old = [this.keys.remember, ...this.old].slice(0, 3); this.set('open'); this.net.on.open(this, old); return;
    }
    if (this.state !== 'open') return; if (m.t === 'ping') { this.say({ t: 'pong' }); return; } if (m.t === 'pong') { clearTimeout(this.asking); this.asking = 0; return; }
    if (m.t === 'profile') { this.profile = this.net.clean(m.profile); this.net.on.change(this); return; } await this.net.on.message(this, m);
  }

  get piece() { const max = this.pc?.sctp?.maxMessageSize || 65536; return Math.max(8192, Math.min(262144, max) - 16 - HEAD - 64); }
  raw(buffer) { if (this.dc?.readyState !== 'open') throw new Error('offline'); this.dc.send(buffer); }
  /** Messages are sent in the same order in which they are asked for, whatever their length. */
  put(bytes) { const line = this.line; if (!line) return Promise.reject(new Error('offline')); const sealed = line.seal(bytes); this.out = (this.out || Promise.resolve()).catch(() => {}).then(async () => { const b = await sealed; if (line !== this.line) throw new Error('offline'); this.raw(b); }); return this.out; }
  say(m) { const b = enc.encode(JSON.stringify(m)); let last; for (let i = 0; i < b.length || i === 0; i += PIECE) { const part = b.subarray(i, i + PIECE), out = new Uint8Array(part.length + 1); out[0] = i + PIECE < b.length ? PIECES.MORE : PIECES.JSON; out.set(part, 1); last = this.put(out); } last.catch(() => {}); return last; }
  async data(id, bytes) { const out = new Uint8Array(bytes.length + HEAD); out[0] = PIECES.DATA; new DataView(out.buffer).setUint32(1, id); out.set(bytes, HEAD); await this.put(out); if (this.dc.bufferedAmount > 8 << 20) await new Promise((ok) => { this.room = ok; }); if (this.dc?.readyState !== 'open') throw new Error('offline'); }

  set(state) { if (this.state === state) return; this.state = state; this.net.on.change(this); }
  shut() { clearTimeout(this.slow); clearTimeout(this.asking); this.asking = 0; clearInterval(this.look); const { dc, pc } = this; this.line = null; this.dc = this.pc = this.told = null; const f = this.room; this.room = null; f?.(); if (dc) { dc.onclose = dc.onmessage = null; try { dc.close(); } catch { /* already closed */ } } if (pc) { pc.onicecandidate = pc.onconnectionstatechange = pc.ondatachannel = null; pc.close(); } }
  failed(why = '') {
    const was = this.state; this.shut(); this.why = why; if (this.gone) return; if (was === 'open') this.net.on.lost(this);
    if (![...this.doors].some((d) => d.ready)) { if (!this.doors.size) return this.net.drop(this); }
    this.set(this.tries > 2 ? 'lost' : 'calling'); this.tries++; clearTimeout(this.retry);
    // it never gives up while the other device is there, only it asks less often
    this.retry = setTimeout(() => { if (!this.gone && !this.pc) this.call(); }, this.tries < 4 ? 250 : Math.min(20000, 1000 * 1.6 ** (this.tries - 3)));
  }
  close() { this.gone = true; clearTimeout(this.retry); this.shut(); }
}

export class Net {
  /** on: change(peer), open(peer, same), lost(peer), gone(peer), message(peer, m), data(peer, id, bytes), status(text) */
  constructor({ profile, trusted, on }) { this.profile = profile; this.trusted = trusted; this.on = on; this.key = hex(random(16)); this.peers = new Map(); this.doors = {}; this.meetings = new Map(); this.room = null; this.memory = new Map(); this.pairs = new Map(); this.blocked = new Set(); }

  async start(near) {
    this.id = hex(await crypto.subtle.digest('SHA-256', enc.encode(`vault-drop|${this.key}`))).slice(0, 24);
    if (near) this.near(true);
    let last = 0; const wake = () => { if (document.visibilityState === 'hidden' || performance.now() - last < 1000) return; last = performance.now(); this.wake(); };
    for (const e of ['online', 'pageshow', 'focus']) addEventListener(e, wake); document.addEventListener('visibilitychange', wake); document.addEventListener('resume', wake); navigator.connection?.addEventListener?.('change', wake);
  }
  /** Back from sleep or from another network: everything is checked at once, without waiting for the timers. */
  wake() { for (const d of this.lines()) d.again(); for (const p of this.peers.values()) p.check(); }
  lines() { return [...Object.values(this.doors), ...this.meetings.values()].filter(Boolean); }

  /** Verified devices also meet in a place of their own, known only to them: so they find each other even when the public
   *  address is not the same (IPv4 and IPv6, a VPN, iCloud Private Relay). The place changes every day. */
  async meet() {
    const want = new Set(); if (this.doors.near) for (const x of this.trusted().slice(0, 6)) { const day = new Date().toISOString().slice(0, 10), h = await crypto.subtle.sign('HMAC', await crypto.subtle.importKey('raw', x.secret, { name: 'HMAC', hash: 'SHA-256' }, false, ['sign']), enc.encode(`vault-drop meeting ${day}`)); want.add(`pair-${hex(h).slice(0, 32)}`); }
    for (const [w, d] of this.meetings) if (!want.has(w)) { this.meetings.delete(w); d.close(); this.leave(d); }
    for (const w of want) if (!this.meetings.has(w)) this.meetings.set(w, new Door(w, this.key, (m, d) => this.heard(m, d), true));
  }

  door(name, where) { this.doors[name]?.close(); this.doors[name] = where ? new Door(where, this.key, (m, d) => this.heard(m, d)) : null; }
  near(on) { const old = this.doors.near; if (on === !!old) return; this.door('near', on ? 'near' : null); if (old) this.leave(old); this.meet(); }
  /** secret: only in the link and in the QR code, never given to the server */
  join(code, secret) { const old = this.doors.code; this.room = code ? { code, secret } : null; this.door('code', code); if (old) this.leave(old); this.on.status(); }
  leave(door) { for (const p of this.peers.values()) if (p.doors.delete(door) && !p.doors.size && p.state !== 'open') this.drop(p); }
  get online() { return this.lines().some((d) => d.ready); }

  heard(m, door) {
    if (door.closed) return; const meet = (id) => { if (id === this.id || typeof id !== 'string' || this.blocked.has(id) || this.peers.size > 40) return; let p = this.peers.get(id); if (!p) { p = new Peer(this, id); p.old = this.memory.get(id) || []; this.peers.set(id, p); } p.doors.add(door); if (p.state !== 'open' && !p.pc) { p.tries = 0; clearTimeout(p.retry); p.call(); } this.on.change(p); return p; };
    if (m.t === 'peers') { for (const p of this.peers.values()) if (p.doors.has(door) && !m.list.includes(p.id)) { p.doors.delete(door); if (!p.doors.size && p.state !== 'open') this.drop(p); } for (const id of m.list) { const p = this.peers.get(id); if (p?.pc && p.state !== 'open' && p.began < door.since) p.shut(); meet(id); } /* what was said on the dead line has been lost */ this.on.status(); }
    else if (m.t === 'join') { const p = this.peers.get(m.id); if (p) { p.tries = 0; } meet(m.id); }
    else if (m.t === 'leave') { const p = this.peers.get(m.id); if (!p) return; p.doors.delete(door); if (!p.doors.size) { if (p.state !== 'open') this.drop(p); else setTimeout(() => { if (!p.doors.size && p.dc?.readyState !== 'open') this.drop(p); }, 4000); } }
    else if (m.t === 'sig') { const p = this.peers.get(m.from) || meet(m.from); p?.doors.add(door); p?.heard(m.data); }
    else if (m.t === 'off' || m.t === 'replaced') this.on.status(door.pair ? 'off' : m.t);
  }
  block(p) { this.blocked.add(p.id); this.drop(p); }
  drop(p) { if (this.peers.get(p.id) !== p) return; this.peers.delete(p.id); this.memory.set(p.id, p.old); p.close(); this.on.gone(p); }

  secrets(peer) { return [...(this.room?.secret ? [this.room.secret] : []), ...peer.old, ...this.trusted().map((x) => x.secret)]; }
  trusts(secret) { return this.trusted().some((x) => x.secret === secret); }
  clean(p) { return { name: String(p?.name || '?').replace(/[\u0000-\u001f\u007f\u200e\u200f\u202a-\u202e\u2066-\u2069]/g, '').trim().slice(0, 32) || '?', color: Number.isInteger(p?.color) ? Math.abs(p.color) % 8 : 0, kind: ['phone', 'tablet', 'laptop'].includes(p?.kind) ? p.kind : 'laptop', vaultOnly: p?.vaultOnly === true, key: typeof p?.key === 'string' && p.key.length < 6000 ? p.key : '' }; }
  tell() { for (const p of this.peers.values()) if (p.state === 'open') p.say({ t: 'profile', profile: this.profile() }); }
  bye() { for (const p of this.peers.values()) p.close(); for (const d of this.lines()) d.close(); }
}
