// The second layer of encryption of Vault Drop, inside the one WebRTC already has.
// WebRTC trusts whoever introduces the two browsers; here the two devices do not have to trust our server:
//   1. each one makes a temporary key pair (ML-KEM-1024 + X25519) and sends the hash of it (commitment)
//   2. only then the keys are shown, so nobody in the middle can choose a key after having seen the others
//   3. each one sends a secret closed with the key of the other; the two secrets make the AES-256-GCM keys
//   4. six digits come out of the two keys: if they are the same on the two screens, nobody is in the middle
import { generateKeyPair, exportPublicKey, importPublicKey, encryptPostQuantum, decryptPostQuantum, random, b64, unb64, wipe } from '../vendor/vault-engine.js';

const enc = new TextEncoder(), dec = new TextDecoder(), subtle = crypto.subtle;
export const hex = (bytes) => Array.from(new Uint8Array(bytes), (x) => x.toString(16).padStart(2, '0')).join('');
const sha256 = async (bytes) => new Uint8Array(await subtle.digest('SHA-256', bytes));
const join = (...parts) => { const out = new Uint8Array(parts.reduce((n, p) => n + p.length, 0)); let at = 0; for (const p of parts) { out.set(p, at); at += p.length; } return out; };
const same = (a, b) => { if (a.length !== b.length) return false; let d = 0; for (let i = 0; i < a.length; i++) d |= a.charCodeAt(i) ^ b.charCodeAt(i); return d === 0; };

/** A short proof that the other device knows a secret too, without showing the secret. */
export async function proof(secret, transcript, role) {
  const key = await subtle.importKey('raw', secret, { name: 'HMAC', hash: 'SHA-256' }, false, ['sign']);
  return hex(await subtle.sign('HMAC', key, join(enc.encode(`vault-drop proof ${role}|`), transcript))).slice(0, 32);
}

/** The agreement on the keys. `send` takes an object; the answers of the other device go into `receive`. */
export class Handshake {
  constructor({ me, peer, send }) {
    this.first = me < peer; this.names = this.first ? `${me}|${peer}` : `${peer}|${me}`; this.send = send;
    this.done = new Promise((yes, no) => { this.yes = yes; this.no = no; }); this.done.catch(() => {});
    this.chain = this.start();
    this.chain.catch((e) => this.no(e));
  }

  async start() {
    this.pair = await generateKeyPair(); this.mine = exportPublicKey(this.pair); this.nonce = b64(random(32));
    this.send({ h: 1, v: 1, commit: hex(await this.commitment(this.mine, this.nonce)) });
  }

  commitment(key, nonce) { return sha256(enc.encode(`vault-drop commit|${key}|${nonce}`)); }

  receive(m) { this.chain = this.chain.then(() => this.step(m)); this.chain.catch((e) => this.no(e)); }

  async step(m) {
    if (m.h === 1 && !this.commit) {
      if (m.v !== 1 || !/^[0-9a-f]{64}$/.test(m.commit)) throw new Error('version');
      this.commit = m.commit; this.send({ h: 2, key: this.mine, nonce: this.nonce });
    } else if (m.h === 2 && this.commit && !this.theirs) {
      if (typeof m.key !== 'string' || m.key.length > 6000 || typeof m.nonce !== 'string' || m.nonce.length > 64) throw new Error('format');
      if (hex(await this.commitment(m.key, m.nonce)) !== this.commit) throw new Error('commitment');
      this.theirs = await importPublicKey(m.key); this.theirNonce = m.nonce; this.secret = random(32);
      const text = (a, b) => `${a}|${b}`, x = text(this.mine, this.nonce), y = text(m.key, m.nonce);
      this.transcript = await sha256(enc.encode(`vault-drop 1|${this.names}|${this.first ? x : y}|${this.first ? y : x}`));
      this.send({ h: 3, box: b64(await encryptPostQuantum(this.secret, {}, this.theirs)) });
      if (this.box) await this.finish();
    } else if (m.h === 3 && !this.box) {
      if (typeof m.box !== 'string' || m.box.length > 20000) throw new Error('format');
      this.box = unb64(m.box); if (this.transcript) await this.finish();
    } else throw new Error('order');
  }

  async finish() {
    const other = (await decryptPostQuantum(this.box, this.pair)).bytes; if (other.length !== 32) throw new Error('format');
    const ikm = this.first ? join(this.secret, other) : join(other, this.secret), base = await subtle.importKey('raw', ikm, 'HKDF', false, ['deriveBits']);
    const bits = async (info, n = 32) => new Uint8Array(await subtle.deriveBits({ name: 'HKDF', hash: 'SHA-512', salt: this.transcript, info: enc.encode(`vault-drop ${info}`) }, base, n * 8));
    const keys = []; for (const way of ['first to second', 'second to first']) keys.push(await subtle.importKey('raw', await bits(way), 'AES-GCM', false, ['encrypt', 'decrypt']));
    const digits = new DataView((await sha256(join(enc.encode('vault-drop digits'), this.transcript))).buffer).getUint32(0) % 1000000;
    wipe(ikm, other, this.secret);
    this.yes({ out: keys[this.first ? 0 : 1], in: keys[this.first ? 1 : 0], remember: await bits('remember'), transcript: this.transcript, first: this.first, code: String(digits).padStart(6, '0'), pair: this.pair, peerKey: this.theirs });
  }
}

/** Everything that travels: kind (1 byte) + content, encrypted in order. A message lost, repeated or moved stops the connection. */
export class Line {
  constructor(keys) { this.keys = keys; this.sent = 0; this.got = 0; }
  iv(n) { const iv = new Uint8Array(12); const v = new DataView(iv.buffer); v.setUint32(4, Math.floor(n / 4294967296)); v.setUint32(8, n >>> 0); return iv; }
  seal(bytes) { return subtle.encrypt({ name: 'AES-GCM', iv: this.iv(this.sent++) }, this.keys.out, bytes); }
  open(bytes) { return subtle.decrypt({ name: 'AES-GCM', iv: this.iv(this.got++) }, this.keys.in, bytes); }
}
export { enc, dec, same, join, random, b64, unb64 };
