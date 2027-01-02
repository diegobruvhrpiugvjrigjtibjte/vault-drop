// Lets ui-test.mjs drive the test package on an emulator or a phone: it stands in for the program with a window.
//   APP="apps/tests/android.mjs" HOST=10.0.2.2 ... node apps/tests/ui-test.mjs      (adb in the PATH, test package installed)
import { execFileSync, spawnSync } from 'node:child_process'; import net from 'node:net'; import fs from 'node:fs'; import path from 'node:path'; import readline from 'node:readline';
const P = 'com.vaultsemplice.drop.test', A = process.env.ADB || 'adb', adb = (...a) => execFileSync(A, a, { maxBuffer: 1e9, stdio: ['ignore', 'pipe', 'ignore'] }), q = (s) => `'${s.replaceAll("'", "'\\''")}'`, sleep = (n) => new Promise((r) => setTimeout(r, n));
const dir = process.env.VAULT_DROP_DIR, host = (u) => u.replace('127.0.0.1', process.env.HOST || '10.0.2.2'), DOWN = '/sdcard/Download/Vault Drop', say = (o) => process.stdout.write((typeof o === 'string' ? o : JSON.stringify(o)) + '\n');
adb('shell', `am force-stop ${P}; rm -rf ${q(DOWN)}; true`); adb('shell', `run-as ${P} rm -rf files cache shared_prefs; pm grant ${P} android.permission.POST_NOTIFICATIONS; true`);
adb('push', path.join(dir, 'data/settings.json'), '/data/local/tmp/drop-settings.json'); adb('shell', `run-as ${P} mkdir -p files/data && run-as ${P} sh -c 'cat > files/data/settings.json' < /data/local/tmp/drop-settings.json`);
adb('logcat', '-c'); adb('shell', `am start -W -n ${P}/com.vaultsemplice.drop.MainActivity --es server ${host(process.env.VAULT_DROP_SERVER)} --es origin ${process.env.VAULT_DROP_ORIGIN}`);
const port = +adb('forward', 'tcp:0', 'localabstract:vault-drop-test').toString().trim(); let s;
for (let i = 0; i < 40 && !s; i++) { await sleep(250); s = await new Promise((r) => { const c = net.connect(port, '127.0.0.1'); c.once('error', () => r(null)); c.once('connect', () => { c.write('{"do":"resend"}\n'); const t = setTimeout(() => { c.destroy(); r(null); }, 1200); c.once('data', (d) => { clearTimeout(t); c.pause(); c.unshift(d); r(c); }); }); }); }
if (!s) { process.stderr.write(adb('logcat', '-d', '-b', 'crash').toString().slice(-3000)); process.exit(3); }
const done = new Set(); let order = Promise.resolve();
readline.createInterface({ input: s }).on('line', (l) => {
  let e; try { e = JSON.parse(l); } catch { return; }
  // what has arrived is brought next to the files of the other device, where the test looks for it
  if (e.ev === 'state') for (const c of e.cards || []) if (c.icon === 'check' && !done.has(c.id)) { done.add(c.id); fs.mkdirSync(path.join(dir, 'downloads'), { recursive: true }); spawnSync(A, ['pull', DOWN + '/.', path.join(dir, 'downloads')], { stdio: 'ignore' }); }
  say(l);
});
s.on('close', () => { const c = adb('logcat', '-d', '-b', 'crash').toString(); if (!ending) { process.stderr.write(c.slice(-4000)); process.exit(4); } });
let ending = false;
/** The files of the computer are copied inside the app: on a phone they would come from the file picker. */
function bring(paths) {
  const items = [];
  const walk = (f, name) => { const st = fs.statSync(f); if (st.isDirectory()) return fs.readdirSync(f).forEach((x) => walk(path.join(f, x), name + '/' + x)); const to = 'files/test-' + items.length + '-' + st.size; adb('push', f, '/data/local/tmp/one'); adb('shell', `run-as ${P} sh -c 'cat > ${to}' < /data/local/tmp/one`); items.push({ path: name.normalize('NFC'), from: `/data/data/${P}/${to}`, size: st.size, time: Math.round(st.mtimeMs) }); };
  for (const p of paths) walk(p, path.basename(p)); return items;
}
readline.createInterface({ input: process.stdin }).on('line', (l) => { order = order.then(() => {
  const m = JSON.parse(l);
  if (m.shot) { fs.writeFileSync(m.shot, adb('exec-out', 'screencap', '-p')); return say({ ev: 'shot', path: m.shot }); }
  if (m.size) return say({ ev: 'sized' });
  if (m.do === 'add' && m.paths) { m.items = bring(m.paths); delete m.paths; }
  s.write(JSON.stringify(m) + '\n');
}).catch((e) => process.stderr.write(String(e.stack))); }).on('close', () => { ending = true; adb('shell', `am force-stop ${P}`); process.exit(0); });
