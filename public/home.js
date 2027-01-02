// The film of the home page: downloaded whole and played from memory, only when it is on the screen.
(() => {
  const calm = matchMedia('(prefers-reduced-motion: reduce)'); if (calm.matches) return;
  const seen = new IntersectionObserver((l) => { for (const e of l) { const v = e.target; if (e.isIntersecting) { if (!v.src && !v.dataset.wait) { v.dataset.wait = 1; fetch(v.dataset.film).then((r) => (r.ok ? r.blob() : Promise.reject())).then((b) => { v.src = URL.createObjectURL(b); v.onplaying = () => v.classList.add('is-on'); return v.play(); }).catch(() => {}); } else if (v.src) v.play().catch(() => {}); } else if (v.src) v.pause(); } }, { rootMargin: '200px' });
  for (const v of document.querySelectorAll('[data-film]')) seen.observe(v);
})();
// The commands of the download page.
for (const b of document.querySelectorAll('[data-copy]')) b.addEventListener('click', () => navigator.clipboard.writeText(b.previousElementSibling.textContent).then(() => { const old = b.innerHTML; b.innerHTML = '<span class="en">Copied</span><span class="it">Copiato</span>'; setTimeout(() => { b.innerHTML = old; }, 1600); }, () => {}));
