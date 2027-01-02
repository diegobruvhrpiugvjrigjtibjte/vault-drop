// The real window of the app (macOS, Linux or Windows), pressed and read by this program, with a second device without a window.
//   APP=<program> PEER=<drop-peer> OUT=<folder for the pictures> BASE=<address of the server> node ui-test.mjs
import { spawn } from 'node:child_process'; import readline from 'node:readline'; import fs from 'node:fs'; import os from 'node:os'; import path from 'node:path'; import crypto from 'node:crypto';
const BASE = process.env.BASE || 'https://drop.vaultsemplice.com', WS = BASE.replace('http', 'ws'), dir = fs.mkdtempSync(path.join(os.tmpdir(), 'drop-ui-')), OUT = process.env.OUT || dir, sleep = (n) => new Promise((r) => setTimeout(r, n));
const sha = (b) => crypto.createHash('sha256').update(b).digest('hex'); let bad = 0; const ok = (n, v, more = '') => { if (!v) bad++; console.log(v ? 'ok ' : 'NO ', n, more); };
fs.mkdirSync(OUT, { recursive: true });
class Device {
  constructor(name, file, args, env, color, more = {}) {
    this.state = {}; this.events = []; this.dir = path.join(dir, name); fs.mkdirSync(path.join(this.dir, 'data'), { recursive: true });
    fs.writeFileSync(path.join(this.dir, 'data/settings.json'), JSON.stringify({ name, color, near: false, sound: false, theme: 'light', ...more }));
    this.p = spawn(file, args(this.dir), { env: { ...process.env, ...env(this.dir) }, stdio: ['pipe', 'pipe', process.env.NOISE ? 'inherit' : 'ignore'] });
    this.p.on('exit', (c, s) => { if ((s || c) && !this.end) ok(`${name} closed by itself`, false, s || c); }); this.p.stdin.on('error', () => {});
    readline.createInterface({ input: this.p.stdout }).on('line', (l) => { let e; try { e = JSON.parse(l); } catch { return; } if (e.ev === 'state') this.state = e; else this.events.push(e); if (e.ev === 'inside') console.log('    a command arrived while the window was being redrawn'); });
  }
  send(m) { this.p.stdin.write(JSON.stringify(m) + '\n'); }
  async until(what, f, ms = 15000) { for (const t = Date.now(); Date.now() - t < ms; await sleep(25)) { const v = f(this.state, this.events); if (v) return v; } throw new Error(`${what}: ${JSON.stringify({ ...this.state, words: 0 }).slice(0, 1200)}`); }
  async say(m, ev) { const n = this.events.length; this.send(m); return this.until(ev + ' ' + JSON.stringify(m), () => this.events.slice(n).find((e) => e.ev === ev)); }
  async press(id) { const r = await this.say({ press: id }, 'pressed'); if (!r.ok) throw new Error(`there is no button ${id} ${r.why || ''}`); await sleep(160); }
  async write(id, value) { const r = await this.say({ write: id, value }, 'written'); if (!r.ok) throw new Error(`there is no field ${id}`); await sleep(120); }
  async shot(name) { await sleep(350); const f = path.join(OUT, name + '.png'); await this.say({ shot: f }, 'shot'); ok(`picture ${name}`, fs.existsSync(f) && fs.statSync(f).size > 5000); }
  sheet(name) { return this.until(`window ${name}`, (s) => s.sheet?.name === name && s.sheet); }
}
const script = (f) => f.endsWith('.mjs'), run = (f) => (script(f) ? process.execPath : f), wide = (d) => [...(script(process.env.PEER) ? [process.env.PEER] : []), d, WS, BASE], A = new Device('Anna', run(process.env.APP), () => (script(process.env.APP) ? [process.env.APP] : ['--drive']), (d) => ({ VAULT_DROP_DIR: d, VAULT_DROP_SERVER: WS, VAULT_DROP_ORIGIN: BASE }), 0, { language: process.env.LANG2 || 'en' });
const B = new Device('Marco', run(process.env.PEER), wide, () => ({}), 2); let C;
const stop = async () => { for (const d of [A, B, C]) if (d) { d.end = true; d.p.stdin.end(); } await sleep(1500); for (const d of [A, B, C]) d?.p.kill(); fs.rmSync(path.join(dir, 'Anna'), { recursive: true, force: true }); console.log(bad ? `${bad} wrong` : 'all right'); process.exit(bad ? 1 : 0); };
setTimeout(() => { ok('in time', false, JSON.stringify(A.state).slice(0, 800)); stop(); }, +(process.env.T || 85) * 1000).unref();
try {
  await A.until('first picture', (s) => s.status, 45000); await A.shot('1-empty');
  await A.press('top.connect'); let s = await A.sheet('connect'); await A.shot('2-connect'); await A.press('sheet.copy'); const link = (await A.until('link', (x, ev) => ev.find((e) => e.ev === 'copy'))).text;
  const t0 = Date.now(); B.send({ do: 'link', link }); await A.until('met', (x) => /^1 /.test(x.status.text)); ok('meet with the link of the QR code', true, `${Date.now() - t0} ms`); await A.until('window closed', (x) => !x.sheet);
  const src = path.join(dir, 'src'); fs.mkdirSync(path.join(src, 'Vacanza/luglio'), { recursive: true }); const big = crypto.randomBytes(12e6); fs.writeFileSync(path.join(src, 'Vacanza/mare.bin'), big); fs.writeFileSync(path.join(src, 'Vacanza/luglio/nota è.txt'), 'ciao');
  A.send({ do: 'add', paths: [path.join(src, 'Vacanza')] }); await A.until('tray', (x) => x.tray); await A.shot('3-tray');
  await A.press('tray.mode.password'); await A.until('password way', (x) => x.tray.password);
  const tap = async () => { // the bubble is where the picture shows it: the app is asked who is under each point
    const r = await A.say({ tap: 'first' }, 'tapped'); if (!r.ok) throw new Error('no bubble'); await sleep(150); };
  await A.write('tray.password', 'corta'); await tap(); await A.until('short password refused', (x) => x.tray?.passwordBad); ok('a short password is refused', true);
  await A.write('tray.password', 'una parola lunga è'); await A.shot('4-password'); await tap(); await B.sheet('offer'); B.send({ do: 'sheet', id: B.state.sheet.id, act: 'yes', values: {} });
  await B.until('arrived', (x) => x.cards[0]?.password); B.send({ do: 'card', id: B.state.cards[0].id, act: 'password', value: 'una parola lunga è' }); await B.until('opened', (x) => !x.cards[0].password); ok('password .vault from the window, opened by the other device', true);
  await A.until('delivered', (x) => x.cards[0]?.icon === 'check');
  A.send({ do: 'add', paths: [path.join(src, 'Vacanza')] }); await A.until('tray', (x) => x.tray); await A.press('tray.mode.pq'); await tap(); await B.sheet('offer'); B.send({ do: 'sheet', id: B.state.sheet.id, act: 'yes', values: {} });
  await B.until('pq arrived', (x) => x.cards[0]?.icon === 'check' && x.cards[0].title === 'Vacanza.zip'); ok('post-quantum .vault from the window', true);
  A.send({ do: 'add', paths: [path.join(src, 'Vacanza')] }); await A.until('tray', (x) => x.tray); await A.press('tray.mode.direct'); await tap(); await B.sheet('offer'); B.send({ do: 'sheet', id: B.state.sheet.id, act: 'yes', values: {} }); await B.until('folder', (x) => x.cards[0]?.title === 'Vacanza' && x.cards[0].icon === 'check');
  const got = path.join(B.dir, 'downloads/Vacanza'); ok('folder from the window, identical', sha(fs.readFileSync(path.join(got, 'mare.bin'))) === sha(big) && fs.readdirSync(path.join(got, 'luglio'))[0].normalize('NFC') === 'nota è.txt');
  const file = path.join(src, 'contratto.pdf'); fs.writeFileSync(file, crypto.randomBytes(40e6)); B.send({ do: 'add', paths: [file] }); await B.until('tray', (x) => x.tray); B.send({ do: 'everyone' });
  await A.sheet('offer'); await A.shot('5-offer'); await A.press('sheet.yes'); await A.until('going', (x) => x.cards[0]?.small.some((y) => y.id === 'hold')); const id = A.state.cards[0].id; await A.press(`card.${id}.hold`); await A.until('paused', (x) => /Paus|pausa/.test(x.cards[0].info)); await A.shot('6-paused'); await A.press(`card.${id}.hold`);
  await A.until('received', (x) => x.cards[0].icon === 'check', 20000); ok('file received, identical', sha(fs.readFileSync(path.join(A.dir, 'downloads/contratto.pdf'))) === sha(fs.readFileSync(file)));
  B.send({ do: 'mode', value: 'password' }); B.send({ do: 'add', paths: [file] }); await B.until('tray', (x) => x.tray); B.send({ do: 'trayPassword', value: 'password di prova' }); B.send({ do: 'everyone' }); await A.sheet('offer'); await A.press('sheet.yes'); await A.until('closed', (x) => x.cards[0].password, 20000);
  const v = A.state.cards[0].id; await A.write(`card.${v}.password`, 'sbagliata del tutto'); await A.press(`card.${v}.unlock`); await A.until('wrong', (x) => x.cards[0].password?.why); await A.shot('7-locked'); await A.write(`card.${v}.password`, 'password di prova'); await A.press(`card.${v}.unlock`); await A.until('opened', (x) => !x.cards[0].password); ok('password .vault opened in the window', true);
  B.send({ do: 'mode', value: 'direct' }); B.send({ do: 'text', text: 'x' }); const q = await B.sheet('text'); B.send({ do: 'sheet', id: q.id, act: 'go', values: { text: 'https://vaultsemplice.com/how', who: '' } }); await A.until('text', (x) => x.cards[0].said); ok('text received', A.state.cards[0].said.endsWith('/how'));
  await A.press('dock.text'); await A.sheet('text'); await A.write('sheet.text', 'Ci vediamo alle 9'); await A.shot('8-text'); await A.press('sheet.go'); await B.until('text', (x) => x.cards[0]?.said === 'Ci vediamo alle 9'); ok('text sent', true);
  await tap(); await A.sheet('person'); await A.shot('9-device'); await A.press('sheet.verify'); s = await A.sheet('verify'); await A.shot('10-digits'); await A.press('sheet.yes'); await A.until('closed', (x) => !x.sheet);
  await A.press('top.settings'); await A.sheet('settings'); await A.write('sheet.name', 'Anna Rossi'); await A.shot('11-settings'); await A.press('sheet.vaultOnly'); await A.press('sheet.vaultOnly'); await A.press('sheet.close');
  C = new Device('Studio', run(process.env.PEER), wide, () => ({}), 4); C.send({ do: 'link', link }); await A.until('two', (x) => /^2 /.test(x.status.text)); A.send({ do: 'sheet', id: 0, act: '' });
  await A.press('top.settings'); s = await A.sheet('settings'); A.send({ do: 'sheet', id: s.id, act: 'theme', value: 'dark' }); await A.until('dark', (x) => x.theme === 'dark'); A.send({ do: 'sheet', id: s.id, act: 'language', value: 'it' }); await A.until('italian', (x) => x.lang === 'it'); await sleep(300); await A.shot('12-dark-settings'); await A.press('sheet.close');
  A.send({ do: 'add', paths: [file, path.join(src, 'Vacanza')] }); await A.until('tray', (x) => x.tray); await sleep(1500); await A.shot('13-dark'); await A.say({ size: [760, 600] }, 'sized'); await A.shot('14-narrow');
} catch (e) { ok(e.message, false); try { await A.shot('wrong'); } catch { /* closed */ } }
await stop();
