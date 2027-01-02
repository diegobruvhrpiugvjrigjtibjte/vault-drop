// The meeting point of Vault Drop. It lets two browsers find each other and exchange the few lines
// needed to open a direct connection. Files, names and messages never come here: the browsers send
// them to one another, already encrypted. Nothing is written to disk and nothing is logged.
import { DurableObject } from 'cloudflare:workers';

const HOST = 'drop.vaultsemplice.com';
const MAX_SOCKETS = 32; // devices in the same room
const MAX_MESSAGE = 24 * 1024;
const SILENT = 150000; // the pages ask for an answer every 15 seconds (once a minute when they are hidden): who is silent for longer has gone
const MAX_RATE = 240; // messages in ten seconds from the same device
export const PAIR = /^pair-[0-9a-f]{32}$/; // the place where two verified devices meet
export const CODE = /^[2-9A-HJ-NP-Z]{6}$/; // without 0, 1, I, O

const hex = (buffer) => Array.from(new Uint8Array(buffer), (x) => x.toString(16).padStart(2, '0')).join('');
const sha256 = async (text) => hex(await crypto.subtle.digest('SHA-256', new TextEncoder().encode(text)));

/** Devices of the same network share the public address (IPv4) or its first half (IPv6). */
export function network(ip) {
  if (!ip) return 'local';
  if (!ip.includes(':')) return ip;
  const mapped = /^::ffff:(\d+\.\d+\.\d+\.\d+)$/i.exec(ip);
  if (mapped) return mapped[1];
  const [head, tail = ''] = ip.toLowerCase().split('::');
  const a = head ? head.split(':') : [], b = tail ? tail.split(':') : [];
  const all = ip.includes('::') ? [...a, ...Array(Math.max(0, 8 - a.length - b.length)).fill('0'), ...b] : a;
  return all.slice(0, 4).map((x) => x.replace(/^0+(?=.)/, '')).join(':');
}

export class Room extends DurableObject {
  constructor(ctx, env) {
    super(ctx, env);
    this.rate = new WeakMap();
    ctx.setWebSocketAutoResponse(new WebSocketRequestResponsePair('ping', 'pong')); // answered without waking up
  }

  async fetch() {
    this.sweep();
    if (this.ctx.getWebSockets().length >= MAX_SOCKETS) return new Response('Full', { status: 503 });
    const [client, server] = Object.values(new WebSocketPair());
    this.ctx.acceptWebSocket(server);
    server.serializeAttachment({ at: Date.now() });
    return new Response(null, { status: 101, webSocket: client });
  }

  /** A phone that goes to sleep or leaves the house does not always say so: its line is closed here. */
  sweep() {
    const now = Date.now();
    for (const s of this.ctx.getWebSockets()) {
      const a = s.deserializeAttachment() || {}, seen = Math.max(a.at || 0, this.ctx.getWebSocketAutoResponseTimestamp(s)?.getTime() || 0);
      if (seen && now - seen > SILENT) { this.gone(s); try { s.close(1001, 'silent'); } catch { /* already closed */ } }
    }
  }

  /** Devices that have introduced themselves, except one. */
  others(ws) {
    const list = [];
    for (const s of this.ctx.getWebSockets()) {
      if (s === ws || s.readyState !== WebSocket.OPEN) continue;
      const id = s.deserializeAttachment()?.id;
      if (id) list.push([id, s]);
    }
    return list;
  }

  tell(s, message) { try { s.send(JSON.stringify(message)); } catch { /* it is closing */ } }

  async webSocketMessage(ws, raw) {
    if (typeof raw !== 'string' || raw.length > MAX_MESSAGE || !this.allowed(ws)) return ws.close(1008, 'limit');
    let m;
    try { m = JSON.parse(raw); } catch { return ws.close(1008, 'format'); }
    const me = ws.deserializeAttachment()?.id;
    if (m?.t === 'join' && !me) {
      // the public number of a device is the hash of a secret: nobody else can come in with the same number
      if (typeof m.key !== 'string' || !/^[0-9a-f]{32}$/.test(m.key)) return ws.close(1008, 'format');
      const id = (await sha256(`vault-drop|${m.key}`)).slice(0, 24);
      this.sweep();
      const others = this.others(ws);
      ws.serializeAttachment({ id, at: Date.now() });
      for (const [other, s] of others) if (other === id) { s.serializeAttachment({}); s.close(4000, 'replaced'); }
      const rest = others.filter(([other]) => other !== id);
      this.tell(ws, { t: 'peers', id, list: rest.map(([other]) => other) });
      for (const [, s] of rest) this.tell(s, { t: 'join', id });
      return;
    }
    if (m?.t === 'sig' && me && typeof m.to === 'string') {
      const target = this.others(ws).find(([id]) => id === m.to);
      if (target) this.tell(target[1], { t: 'sig', from: me, data: m.data });
      return;
    }
    ws.close(1008, 'format');
  }

  allowed(ws) {
    const now = Date.now();
    let r = this.rate.get(ws);
    if (!r || now - r.from > 10000) this.rate.set(ws, (r = { from: now, n: 0 }));
    return ++r.n <= MAX_RATE;
  }

  gone(ws) {
    const id = ws.deserializeAttachment()?.id;
    if (!id) return;
    ws.serializeAttachment({});
    for (const [, s] of this.others(ws)) this.tell(s, { t: 'leave', id });
  }

  async webSocketClose(ws) { this.gone(ws); try { ws.close(); } catch { /* already closed */ } }
  async webSocketError(ws) { this.gone(ws); }
}

export default {
  async fetch(request, env) {
    const url = new URL(request.url);
    if (!url.pathname.startsWith('/ws/')) return env.ASSETS.fetch(request);
    if (request.headers.get('Upgrade') !== 'websocket') return new Response('WebSocket only', { status: 426 });
    const origin = request.headers.get('Origin') || '';
    if (origin !== `https://${HOST}` && !(env.LOCAL && /^http:\/\/(localhost|127\.0\.0\.1)(:\d+)?$/.test(origin))) return new Response('Forbidden', { status: 403 });
    const ip = request.headers.get('CF-Connecting-IP') || '';
    if (env.LIMIT && !(await env.LIMIT.limit({ key: ip })).success) return new Response('Too many requests', { status: 429 });
    const where = url.pathname.slice(4);
    let room;
    if (where === 'near') room = `near|${network(ip)}`;
    else if (CODE.test(where)) room = `code|${where}`;
    else if (PAIR.test(where)) room = where;
    else return new Response('Not found', { status: 404 });
    // the address is used only to choose the room, in a form that cannot be read back
    return env.ROOM.getByName(await sha256(`${env.PEPPER || ''}|${room}`)).fetch(request);
  },
};
