// Only for "Share > Vault Drop" of the phone: the shared files are put aside for the page, which takes them and deletes them.
self.addEventListener('install', () => self.skipWaiting()); self.addEventListener('activate', (e) => e.waitUntil(self.clients.claim()));
self.addEventListener('fetch', (e) => {
  if (e.request.method !== 'POST' || new URL(e.request.url).pathname !== '/app/share') return;
  e.respondWith((async () => {
    const f = await e.request.formData(), c = await caches.open('vault-drop-shared'); for (const r of await c.keys()) await c.delete(r); let n = 0;
    for (const x of f.getAll('files')) if (x instanceof File) await c.put(`/app/share/${n++}`, new Response(x, { headers: { 'content-type': x.type || 'application/octet-stream', 'x-name': encodeURIComponent(x.name) } }));
    const text = [f.get('title'), f.get('text'), f.get('url')].filter((x) => typeof x === 'string' && x).join('\n'); if (text && !n) await c.put('/app/share/text', new Response(text, { headers: { 'x-name': '.text' } }));
    return Response.redirect('/app/?shared=1', 303);
  })());
});
