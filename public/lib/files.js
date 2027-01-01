// Reading what the person chose: folders, names, ZIP of several files, hidden data of photos.
const enc = new TextEncoder();

/** A path that is safe to write on the other device. */
export function cleanPath(path) {
  const parts = String(path || '').replaceAll('\\', '/').split('/').map((s) => s.replace(/[<>:"|?*\u0000-\u001f\u007f\u200e\u200f\u202a-\u202e\u2066-\u2069]/g, '_').replace(/[. ]+$/, '').trim()).filter((s) => s && s !== '.' && s !== '..');
  return parts.slice(-24).map((s) => (s.length > 180 ? s.slice(0, 120) + s.slice(-60) : s)).map((s) => (/^(con|prn|aux|nul|com\d|lpt\d)(\.|$)/i.test(s) ? `_${s}` : s)).join('/') || 'file';
}

/** Two files cannot have the same path. */
export function uniquePaths(items) {
  const used = new Set();
  return items.map((x) => { let p = cleanPath(x.path), k = 2; while (used.has(p.toLowerCase())) p = p.replace(/( \(\d+\))?(\.[^./]*)?$/, (_m, _a, ext) => ` (${k++})${ext || ''}`); used.add(p.toLowerCase()); return { ...x, path: p }; });
}

export const fromList = (list) => [...list].map((file) => ({ file, path: file.webkitRelativePath || file.name }));

/** Files and whole folders dropped on the page. */
export async function fromDrop(data) {
  const roots = [...(data.items || [])].filter((i) => i.kind === 'file').map((i) => i.webkitGetAsEntry?.() || i.getAsFile()).filter(Boolean), out = [];
  if (!roots.length) return fromList(data.files || []);
  const walk = async (e, base) => {
    if (e instanceof File) { out.push({ file: e, path: e.name }); return; } if (out.length > 20000) return;
    if (e.isFile) { const file = await new Promise((yes, no) => e.file(yes, no)).catch(() => null); if (file) out.push({ file, path: base + e.name }); return; }
    const reader = e.createReader(); for (;;) { const list = await new Promise((yes, no) => reader.readEntries(yes, no)).catch(() => []); if (!list.length) break; for (const x of list) await walk(x, `${base}${e.name}/`); }
  };
  for (const e of roots) await walk(e, ''); return out.filter((x) => !/(^|\/)(\.DS_Store|Thumbs\.db|desktop\.ini)$/i.test(x.path));
}

const TABLE = Uint32Array.from({ length: 256 }, (_x, i) => { let c = i; for (let k = 0; k < 8; k++) c = c & 1 ? (c >>> 1) ^ 0xedb88320 : c >>> 1; return c >>> 0; });
function crc32(b, c = 0) { c = ~c; for (let i = 0; i < b.length; i++) c = TABLE[(c ^ b[i]) & 255] ^ (c >>> 8); return ~c >>> 0; }

/** One ZIP with several files, without compression. */
export async function zip(items, tell) {
  if (items.length > 65000 || items.reduce((n, x) => n + x.file.size, 0) > 4e9) throw new Error('zip');
  const parts = [], index = [], total = items.reduce((n, x) => n + x.file.size, 0) || 1; let at = 0, read = 0;
  for (const { file, path } of uniquePaths(items)) {
    let crc = 0; for (let p = 0; p < file.size; p += 1 << 22) { const b = new Uint8Array(await file.slice(p, p + (1 << 22)).arrayBuffer()); crc = crc32(b, crc); read += b.length; tell?.(read / total); }
    const n = enc.encode(path), d = new Date(file.lastModified || Date.now()), time = (d.getHours() << 11) | (d.getMinutes() << 5) | (d.getSeconds() >> 1), day = ((Math.max(1980, d.getFullYear()) - 1980) << 9) | ((d.getMonth() + 1) << 5) | d.getDate();
    const head = (central) => { const b = new Uint8Array((central ? 46 : 30) + n.length), v = new DataView(b.buffer), o = central ? 6 : 4; v.setUint32(0, central ? 0x02014b50 : 0x04034b50, true); if (central) v.setUint16(4, 20, true); v.setUint16(o, 20, true); v.setUint16(o + 2, 0x800, true); v.setUint16(o + 6, time, true); v.setUint16(o + 8, day, true); v.setUint32(o + 10, crc, true); v.setUint32(o + 14, file.size, true); v.setUint32(o + 18, file.size, true); v.setUint16(o + 22, n.length, true); if (central) v.setUint32(42, at, true); b.set(n, central ? 46 : 30); return b; };
    index.push(head(true)); const local = head(false); parts.push(local, file); at += local.length + file.size;
  }
  const length = index.reduce((a, b) => a + b.length, 0), end = new DataView(new ArrayBuffer(22)); end.setUint32(0, 0x06054b50, true); end.setUint16(8, items.length, true); end.setUint16(10, items.length, true); end.setUint32(12, length, true); end.setUint32(16, at, true);
  return new Blob([...parts, ...index, end.buffer], { type: 'application/zip' });
}

/** A photo without place, date, camera and comments. The picture itself is not touched. Other files come back as they are. */
export async function cleanPhoto(file) {
  if (!/^image\/(jpeg|png|webp)$/.test(file.type) || file.size > 200e6) return file;
  const u = new Uint8Array(await file.arrayBuffer()), v = new DataView(u.buffer), keep = [];
  try {
    if (u[0] === 0xff && u[1] === 0xd8) {
      let p = 2, turn = 1; keep.push(u.subarray(0, 2));
      for (;;) {
        if (u[p] !== 0xff) return file; const m = u[p + 1]; if (m === 0xff) { p++; continue; } const len = v.getUint16(p + 2); if (len < 2 || p + 2 + len > u.length) return file;
        if (m === 0xe1) turn = orientation(u.subarray(p + 4, p + 2 + len)) || turn; else if (!(m === 0xfe || m === 0xed || (m >= 0xe3 && m <= 0xef && m !== 0xee) || (m === 0xe2 && new TextDecoder('latin1').decode(u.subarray(p + 4, p + 15)) !== 'ICC_PROFILE'))) keep.push(u.subarray(p, p + 2 + len));
        p += 2 + len; if (m === 0xda) { let e = -1; for (let i = p; (i = u.indexOf(0xff, i)) >= 0; i++) if (u[i + 1] === 0xd9) { e = i + 2; break; } keep.push(u.subarray(p, e < 0 ? u.length : e)); break; }
      }
      if (turn > 1 && turn < 9) keep.splice(1, 0, Uint8Array.of(0xff, 0xe1, 0, 34, 69, 120, 105, 102, 0, 0, 77, 77, 0, 42, 0, 0, 0, 8, 0, 1, 1, 18, 0, 3, 0, 0, 0, 1, 0, turn, 0, 0, 0, 0, 0, 0)); // only which side is up
    } else if (v.getUint32(0) === 0x89504e47) {
      keep.push(u.subarray(0, 8)); for (let p = 8; p + 12 <= u.length;) { const len = v.getUint32(p), name = String.fromCharCode(...u.subarray(p + 4, p + 8)), end = p + 12 + len; if (end > u.length) return file; if (!['tEXt', 'zTXt', 'iTXt', 'eXIf', 'tIME'].includes(name)) keep.push(u.subarray(p, end)); p = end; if (name === 'IEND') break; }
    } else if (v.getUint32(0) === 0x52494646 && v.getUint32(8) === 0x57454250) {
      let size = 4; for (let p = 12; p + 8 <= u.length;) { const len = v.getUint32(p + 4, true), name = String.fromCharCode(...u.subarray(p, p + 4)), end = p + 8 + len + (len & 1); if (p + 8 + len > u.length) return file; if (name !== 'EXIF' && name !== 'XMP ') { const c = u.slice(p, end); if (name === 'VP8X') c[8] &= ~0x0c; keep.push(c); size += c.length; } p = end; }
      const head = new Uint8Array(12); head.set(u.subarray(0, 12)); new DataView(head.buffer).setUint32(4, size, true); keep.unshift(head);
    } else return file;
  } catch { return file; }
  const out = new File(keep, file.name, { type: file.type, lastModified: Date.now() }); return out.size < file.size ? out : file;
}
function orientation(b) {
  if (String.fromCharCode(...b.subarray(0, 4)) !== 'Exif') return 0; const v = new DataView(b.buffer, b.byteOffset + 6, b.length - 6), le = v.getUint16(0) === 0x4949, at = v.getUint32(4, le), n = v.getUint16(at, le);
  for (let i = 0; i < n; i++) { const o = at + 2 + i * 12; if (v.getUint16(o, le) === 0x112) return v.getUint16(o + 8, le); } return 0;
}
