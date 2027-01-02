// The native core and the web page send files to each other. Local server first (npm run dev -- --port 8911), then:
//   PEER=<drop-peer> U=<folder with puppeteer-core> node web-test.mjs
import { createRequire } from 'node:module'; import { spawn } from 'node:child_process'; import readline from 'node:readline'; import fs from 'node:fs'; import os from 'node:os'; import path from 'node:path'; import crypto from 'node:crypto';
const P = createRequire(`${process.env.U || process.cwd()}/x.js`)('puppeteer-core'), BASE = process.env.BASE || 'http://127.0.0.1:8911';
const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'drop-native-')), sleep = (n) => new Promise((r) => setTimeout(r, n)), sha = (b) => crypto.createHash('sha256').update(b).digest('hex');
let bad = 0; const ok = (n, v, more = '') => { if (!v) bad++; console.log(v ? 'ok ' : 'NO ', n, more); };

class Native {
  constructor(name) {
    this.state = {}; this.events = []; this.dir = path.join(dir, name); fs.mkdirSync(path.join(this.dir, 'data'), { recursive: true });
    fs.writeFileSync(path.join(this.dir, 'data/settings.json'), JSON.stringify({ name, color: 3, near: false, sound: false }));
    this.p = spawn(process.env.PEER, [this.dir, BASE.replace('http', 'ws'), BASE], { stdio: ['pipe', 'pipe', 'inherit'] });
    this.p.on('exit', (c, s) => { if (s || c) { ok(`${name} closed by itself`, false, s || c); } });
    readline.createInterface({ input: this.p.stdout }).on('line', (l) => { const e = JSON.parse(l); if (e.ev === 'state') this.state = e; else this.events.push(e); });
  }
  send(m) { this.p.stdin.write(JSON.stringify(m) + '\n'); }
  act(act, values) { this.send({ do: 'sheet', id: this.state.sheet.id, act, values }); }
  card(act, k = 0, more = {}) { this.send({ do: 'card', id: this.state.cards[k].id, act, ...more }); }
  async until(what, f, ms = 15000) { for (const t = Date.now(); Date.now() - t < ms; await sleep(30)) { const v = f(this.state); if (v) return v; } throw new Error(`${what}: ${JSON.stringify(this.state).slice(0, 1500)}`); }
  tap(id) { this.send({ do: 'tap', id }); }
}
const b = await P.launch({ executablePath: process.env.CHROME || '/Applications/Google Chrome.app/Contents/MacOS/Google Chrome', headless: 'new' }), N = new Native('Nativo');
const stop = async (code) => { N.p.stdin.end(); await b.close().catch(() => {}); await sleep(300); fs.rmSync(dir, { recursive: true, force: true }); process.exit(code); };
setTimeout(() => { console.log('TIMEOUT', JSON.stringify(N.state).slice(0, 1200)); stop(1); }, +(process.env.T || 80) * 1000).unref();
try {
  N.send({ do: 'connect' }); const s = await N.until('connect', (x) => x.sheet?.name === 'connect' && x.sheet); N.act('copy'); await sleep(200);
  const link = N.events.find((e) => e.ev === 'copy').text; ok('QR code and link', /\/app\/\?room=[2-9A-Z]{6}#k=[\w-]{22}$/.test(link) && s.parts.some((p) => p.k === 'qr' && p.cells.length === p.size ** 2));
  const w = await b.newPage(), errs = []; w.on('pageerror', (e) => errs.push(e.message)); await w.evaluateOnNewDocument(() => { if (!localStorage.getItem('vault-drop')) localStorage.setItem('vault-drop', JSON.stringify({ name: 'Pagina', color: 1, near: false })); });
  const t0 = Date.now(); await w.goto(link); const open = () => w.waitForFunction(() => [...drop.net.peers.values()].some((p) => p.state === 'open'), { timeout: 15000, polling: 50 });
  await open(); await N.until('open', (x) => /^1 /.test(x.status.text)); ok('native and web meet', true, `${Date.now() - t0} ms`);
  ok('QR: verified on both sides, window closed', await w.waitForFunction(() => [...drop.net.peers.values()][0].verified, { timeout: 5000, polling: 50 }).then(() => N.until('window closed', (x) => !x.sheet)).then(() => true, () => false));
  const id = await w.evaluate(() => drop.net.id), got = (k = 0) => w.evaluate(async (k) => Promise.all(drop.transfers.list[k].items.map(async (x) => [x.path, [...new Uint8Array(await crypto.subtle.digest('SHA-256', await x.file.arrayBuffer()))].map((v) => v.toString(16).padStart(2, '0')).join('')])), k);
  const webDone = () => w.waitForFunction(() => drop.transfers.list[0]?.state === 'done', { timeout: 30000 }), yes = () => w.waitForSelector('#o-yes', { visible: true }).then(() => w.$eval('#o-yes', (e) => e.click()));
  const src = path.join(dir, 'Cartella è'); fs.mkdirSync(path.join(src, 'sub'), { recursive: true }); const files = { 'Cartella è/a.bin': crypto.randomBytes(30e6), 'Cartella è/sub/vuoto': Buffer.alloc(0), 'Cartella è/sub/b.txt': Buffer.from('ciao') }; for (const [p, d] of Object.entries(files)) fs.writeFileSync(path.join(dir, p), d);
  const same = (list) => list.length === 3 && list.every(([p, h]) => h === sha(files[p.normalize('NFC')] ?? 'x'));
  // native to web
  let t = Date.now(); N.send({ do: 'add', paths: [src], to: id }); await yes(); await webDone(); ok('folder, native to web', same(await got()), `30 MB in ${Date.now() - t} ms`); await N.until('done', (x) => x.cards[0].info.includes('delivered'));
  N.send({ do: 'mode', value: 'pq' }); N.send({ do: 'add', paths: [src], to: id }); await sleep(200); await yes(); await webDone(); ok('post-quantum .vault, native to web', await w.evaluate(() => drop.transfers.list[0].opened && drop.transfers.list[0].mode === 'pq'));
  N.send({ do: 'mode', value: 'password' }); N.send({ do: 'add', paths: [path.join(src, 'sub/b.txt')] }); await N.until('tray', (x) => x.tray); N.send({ do: 'trayPassword', value: 'corta' }); N.tap(id); await N.until('short password refused', (x) => x.tray?.passwordBad);
  N.send({ do: 'trayPassword', value: 'parola molto lunga è' }); N.tap(id); await yes(); await webDone(); await w.$eval('.card__o input', (e) => { e.value = 'parola molto lunga è'; }); await w.$eval('.card__o .btn--primary', (e) => e.click()); await w.waitForFunction(() => drop.transfers.list[0].opened, { timeout: 15000 }); ok('password .vault, native to web', (await got())[0][1] === sha('ciao')); N.send({ do: 'mode', value: 'direct' });
  // web to native
  const put = (mode, list, pw = '') => w.evaluate((mode, list, pw) => { const items = list.map(([p, n]) => { const u = new Uint8Array(n); for (let i = 0; i < n; i += 65536) crypto.getRandomValues(u.subarray(i, Math.min(n, i + 65536))); const file = new File([u], p.split('/').pop()); return { path: p, file }; }); window.sent = items; document.querySelector('#pw').value = pw; drop.deliver([...drop.net.peers.values()], items, '', mode); }, mode, list, pw);
  const sent = () => w.evaluate(async () => Promise.all(sent.map(async (x) => [x.path, [...new Uint8Array(await crypto.subtle.digest('SHA-256', await x.file.arrayBuffer()))].map((v) => v.toString(16).padStart(2, '0')).join('')])));
  const offer = () => N.until('offer', (x) => x.sheet?.name === 'offer'), dl = path.join(N.dir, 'downloads'), all = (d, p = '') => fs.readdirSync(d, { withFileTypes: true }).flatMap((e) => e.isDirectory() ? all(path.join(d, e.name), `${p}${e.name}/`) : [[p + e.name, sha(fs.readFileSync(path.join(d, e.name)))]]);
  const check = async (n) => { const now = all(dl), want = await sent(); ok(n, want.every(([p, h]) => now.some(([q, k]) => q.normalize('NFC') === p && k === h)) && !now.some(([q]) => q.startsWith('.vault-drop')), now.length + ' files'); };
  t = Date.now(); await put('direct', [['Foto/uno.bin', 40e6], ['Foto/due/vuoto', 0], ['Foto/due/tre.bin', 70000]]); await offer(); N.act('yes'); await N.until('going', (x) => x.cards[0].small.some((y) => y.id === 'hold')); N.card('hold'); await N.until('paused', (x) => x.cards[0].info.includes('Paused')); await w.waitForFunction(() => drop.transfers.list[0].state === 'paused'); N.card('hold');
  await w.evaluate(() => { const p = [...drop.net.peers.values()][0]; p.failed(); }); // the line drops in the middle
  await N.until('received', (x) => x.cards[0].icon === 'check', 30000); await check('folder, web to native, with a pause and a dropped line');
  await put('pq', [['segreto.bin', 3e6]]); await offer(); N.act('yes'); await N.until('pq', (x) => x.cards[0].title === 'segreto.bin' && x.cards[0].icon === 'check'); await check('post-quantum .vault, web to native');
  await put('password', [['conti.bin', 300000]], 'una password lunga'); await offer(); N.act('yes'); await N.until('closed', (x) => x.cards[0].password); N.card('password', 0, { value: 'sbagliata 123' }); await N.until('wrong password', (x) => x.cards[0].password?.why); N.card('password', 0, { value: 'una password lunga' }); await N.until('opened', (x) => !x.cards[0].password); await check('password .vault, web to native');
  await put('direct', [['no.bin', 5000]]); await offer(); N.act('no'); await w.waitForFunction(() => drop.transfers.list[0].state === 'refused'); ok('refused', true);
  // texts
  N.send({ do: 'text', text: 'https://vaultsemplice.com/how' }); await N.until('text', (x) => x.sheet?.name === 'text'); N.act('go', { text: 'https://vaultsemplice.com/how', who: id }); await w.waitForSelector('.card--text'); ok('text', (await w.$eval('.said', (e) => e.textContent)).includes('/how'));
  // the page reloads: same native, new visit
  w.on('dialog', (d) => d.accept()); await w.reload({ waitUntil: 'domcontentloaded' }); t = Date.now(); await open(); await N.until('open again', (x) => /^1 /.test(x.status.text)); ok('found again after the page reloads', true, `${Date.now() - t} ms`);
  await w.close(); await N.until('gone', (x) => !/^1 /.test(x.status.text), 20000); ok('who closes the page disappears', true); ok('no errors in the page', !errs.length, errs.join());
} catch (e) { ok(e.message, false); }
console.log(bad ? `${bad} wrong` : 'all right'); await stop(bad ? 1 : 0);
