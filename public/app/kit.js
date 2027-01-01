// Small helpers of the page.
export const $ = (s, el = document) => el.querySelector(s), $$ = (s, el = document) => [...el.querySelectorAll(s)];
export const esc = (s) => String(s).replace(/[&<>"']/g, (c) => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;' })[c]);
export const it = () => document.documentElement.dataset.lang === 'it';
/** Text in both languages: the page shows the right one, also when the language changes later. */
export const B = (en, ita) => `<span class="en">${en}</span><span class="it">${ita}</span>`;
export const ic = (n) => window.Icons.svg(n);
export const num = (n, d = 0) => n.toLocaleString(it() ? 'it-IT' : 'en-GB', { maximumFractionDigits: d });
export const size = (n) => (n < 1000 ? `${n} B` : n < 1e6 ? `${num(n / 1000, n < 1e4 ? 1 : 0)} KB` : n < 1e9 ? `${num(n / 1e6, 1)} MB` : `${num(n / 1e9, 2)} GB`);
export const time = (s) => { s = Math.max(1, Math.round(s)); const h = Math.floor(s / 3600), m = Math.floor(s / 60) % 60; return h ? `${h} h ${m} min` : m ? `${m} min${m < 10 && s % 60 ? ` ${s % 60} s` : ''}` : `${s} s`; };
export const code6 = (c) => `${c.slice(0, 3)} ${c.slice(3)}`;
export const prefs = { all() { try { return JSON.parse(localStorage.getItem('vault-drop') || '{}') || {}; } catch { return {}; } }, get(k, d) { const v = this.all()[k]; return v === undefined ? d : v; }, set(k, v) { try { localStorage.setItem('vault-drop', JSON.stringify({ ...this.all(), [k]: v })); } catch { /* private window */ } } };

/** Keeps the screen on while something is travelling. One request at a time. */
let lock = null, want = false, asking = false;
export async function awake(on) {
  want = on; if (asking) return; asking = true;
  try { while (want !== !!lock) { if (want) { const l = (lock = await navigator.wakeLock.request('screen')); l.onrelease = () => { if (lock === l) lock = null; }; } else { const l = lock; lock = null; await l.release(); } } } catch { /* not available */ }
  asking = false;
}
document.addEventListener('visibilitychange', () => { if (want && document.visibilityState === 'visible') awake(true); });

/** Short sounds made on the spot, no audio files. */
let audio = null;
export function sound(kind) {
  if (!prefs.get('sound', true)) return;
  try {
    audio ||= new AudioContext(); if (audio.state === 'suspended') audio.resume(); const t = audio.currentTime, notes = { in: [[520, 0], [780, .09]], out: [[420, 0]], done: [[660, 0], [880, .08], [1320, .16]], ask: [[587, 0], [880, .12], [587, .3], [880, .42]], bad: [[240, 0]] }[kind];
    for (const [f, at] of notes) { const o = audio.createOscillator(), g = audio.createGain(); o.frequency.setValueAtTime(f * .7, t + at); o.frequency.exponentialRampToValueAtTime(f, t + at + .05); g.gain.setValueAtTime(0, t + at); g.gain.linearRampToValueAtTime(.09, t + at + .012); g.gain.exponentialRampToValueAtTime(.0001, t + at + .28); o.connect(g).connect(audio.destination); o.start(t + at); o.stop(t + at + .3); }
  } catch { /* no sound */ }
}
