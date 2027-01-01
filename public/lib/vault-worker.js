// Makes and opens .vault files away from the page, so the animations never stop. The engine is the one of Simple Vault.
import { encryptPasswordVault, encryptPostQuantum, decryptPostQuantum, importPublicKey, openAny, detect } from '../vendor/vault-engine.js';
const DO = {
  async seal({ blob, name, type, password, key }) {
    const bytes = new Uint8Array(await blob.arrayBuffer());
    const vault = password ? await encryptPasswordVault(bytes, { name, type }, password) : await encryptPostQuantum(bytes, { fileName: name, mimeType: type }, await importPublicKey(key));
    return { blob: new Blob([vault], { type: 'application/octet-stream' }) };
  },
  async open({ blob, password, pair, privateKeyText }) {
    const bytes = new Uint8Array(await blob.arrayBuffer()), r = pair ? await decryptPostQuantum(bytes, pair) : await openAny(bytes, { password, privateKeyText, keyPassword: password });
    return { blob: new Blob([r.bytes]), name: r.fileName || r.meta?.fileName || 'file', type: r.mimeType || r.meta?.mimeType || '' };
  },
  async kind({ blob }) { return { kind: detect(new Uint8Array(await blob.slice(0, 65536).arrayBuffer())).kind }; },
};
onmessage = async ({ data }) => { try { postMessage({ n: data.n, ok: await DO[data.do](data) }); } catch (e) { postMessage({ n: data.n, error: e.code || e.message }); } };
