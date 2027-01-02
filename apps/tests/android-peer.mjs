// A second device without a window that runs inside the emulator too (drop-peer built for Android): PEER of ui-test.mjs.
//   PEER_BIN=<drop-peer for the emulator> PEER=apps/tests/android-peer.mjs
import { execFileSync, spawn } from 'node:child_process'; import fs from 'node:fs'; import path from 'node:path'; import readline from 'node:readline';
const A = process.env.ADB || 'adb', [dir, server, origin] = process.argv.slice(2), T = '/data/local/tmp', D = `${T}/peer-${process.pid}`, adb = (...a) => execFileSync(A, a, { stdio: ['ignore', 'pipe', 'ignore'] });
adb('push', process.env.PEER_BIN, `${T}/drop-peer`); adb('shell', `chmod 755 ${T}/drop-peer; mkdir -p ${D}/src`); adb('push', dir + '/data', D + '/data');
const p = spawn(A, ['shell', '-T', `${T}/drop-peer ${D} ${server.replace('127.0.0.1', '10.0.2.2')} ${origin}`], { stdio: ['pipe', 'pipe', 'ignore'] }), done = new Set(); let n = 0;
readline.createInterface({ input: p.stdout }).on('line', (l) => {
  let e; try { e = JSON.parse(l); } catch { return; }
  if (e.ev === 'state') for (const c of e.cards || []) if (c.icon === 'check' && !done.has(c.id)) { done.add(c.id); fs.mkdirSync(path.join(dir, 'downloads'), { recursive: true }); try { adb('pull', D + '/downloads/.', path.join(dir, 'downloads')); } catch { /* it was sent, not received */ } }
  process.stdout.write(l + '\n');
});
readline.createInterface({ input: process.stdin }).on('line', (l) => { const m = JSON.parse(l); if (m.paths) m.paths = m.paths.map((f) => { const to = `${D}/src/${n++}`; adb('shell', `mkdir -p ${to}`); adb('push', f, to + '/'); return to + '/' + path.basename(f); }); p.stdin.write(JSON.stringify(m) + '\n'); })
  .on('close', () => { p.stdin.end(); setTimeout(() => { try { adb('shell', `rm -rf ${D}`); } catch { /* the emulator is off */ } process.exit(0); }, 700); });
