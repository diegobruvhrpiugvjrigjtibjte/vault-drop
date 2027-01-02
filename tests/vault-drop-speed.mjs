// How long two devices take to find each other. Two separate browsers, with the local addresses hidden
// behind .local names as on real devices.
//   node vault-drop-speed.mjs [rounds] [part of the names that the Wi-Fi loses, from 0 to 1] [sleep]
// With "sleep" the phone goes to sleep and comes back with its line to the server already dead.
import { createRequire } from 'module';
const P = createRequire(process.env.U ? `${process.env.U}/x.js` : import.meta.url)('puppeteer-core'), BASE = process.env.BASE || 'http://127.0.0.1:8911';
const [rounds = 5, loss = 0, mode = ''] = process.argv.slice(2), sleep = (n) => new Promise((r) => setTimeout(r, n));
const launch = () => P.launch({ executablePath: process.env.CHROME || '/Applications/Google Chrome.app/Contents/MacOS/Google Chrome', headless: 'new', args: (process.env.ARGS || '').split(';').filter(Boolean) });
const two = await Promise.all([launch(), launch()]), stop = async (code) => { await Promise.all(two.map((b) => b.close().catch(() => {}))); process.exit(code); };
setTimeout(async () => { console.log('TIMEOUT', await look(A).catch(String), await look(B).catch(String)); stop(1); }, +(process.env.T || 100) * 1000).unref();
const A32 = '23456789ABCDEFGHJKLMNPQRSTUVWXYZ', room = () => Array.from({ length: 6 }, () => A32[Math.floor(Math.random() * 32)]).join('');
async function device(b, name, room) {
  const p = await (await b.createBrowserContext()).newPage();
  await p.evaluateOnNewDocument((name, loss) => {
    localStorage.setItem('vault-drop', JSON.stringify({ name, color: 1, near: false })); window.hosts = 0;
    const add = RTCPeerConnection.prototype.addIceCandidate; // a name that gets no answer is, for the browser, as if it had never arrived
    RTCPeerConnection.prototype.addIceCandidate = function (c) { const s = c?.candidate || ''; if (s.includes('.local')) { window.hosts++; if (Math.random() < loss) return Promise.resolve(); } return add.call(this, c); };
    const R = RTCPeerConnection; window.pcs = []; window.RTCPeerConnection = class extends R { constructor(...a) { super(...a); pcs.push(this); } }; const W = WebSocket; window.lines = []; window.WebSocket = class extends W { constructor(...a) { super(...a); window.lines.push(this); } send(x) { if (!this.dead) super.send(x); } close() { if (!this.dead) super.close(); } };
  }, name, +loss);
  p.on('pageerror', (e) => console.log(name, e.message)); await p.goto(`${BASE}/app/?room=${room}`); return p;
}
const met = (p) => p.waitForFunction(() => (window.drop ? [...drop.net.peers.values()].some((x) => x.state === 'open') : /^\d/.test(document.querySelector('#status')?.textContent.trim() || '')), { timeout: 95000, polling: 50 });
const look = (p) => p.evaluate(() => JSON.stringify({ doors: drop.net.lines().map((d) => [d.ready, d.ws?.readyState, d.wait]), peers: [...drop.net.peers.values()].map((x) => [x.state, x.calls, x.tries, x.pc?.connectionState, !!x.told]) }));
let A, B; const times = [];
for (let i = 0; i < rounds; i++) {
  const r = room(); A = await device(two[0], 'Anna', r); await sleep(300); let t = Date.now(); B = await device(two[1], 'Marco', r);
  if (mode === 'sleep') {
    await Promise.all([met(A), met(B)]);
    // the operating system has closed everything without telling the page
    await B.evaluate(() => { for (const w of lines) { w.dead = true; w.onmessage = null; } lines.length = 0; if (window.drop) for (const p of drop.net.peers.values()) p.pc?.close(); else for (const p of pcs) p.close(); Object.defineProperty(document, 'visibilityState', { value: 'hidden', configurable: true }); document.dispatchEvent(new Event('visibilitychange')); });
    await sleep(4000); t = Date.now(); await B.evaluate(() => { Object.defineProperty(document, 'visibilityState', { value: 'visible', configurable: true }); document.dispatchEvent(new Event('visibilitychange')); });
  }
  await Promise.all([met(A), met(B)]); times.push(Date.now() - t); process.stdout.write(`${times.at(-1)} ms  `);
  await A.browserContext().close(); await B.browserContext().close(); await sleep(300);
}
console.log(`\nslowest ${Math.max(...times)} ms, names seen .local`); await stop(0);
