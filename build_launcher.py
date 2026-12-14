# makes robo-kaios-launcher.zip: the full kaios robo inside (works on its own), plus a service worker
# that swaps in the newest robo from the cloud each time he opens. kaios won't show websites inside apps,
# but files the app's own service worker hands back count as the app's own, so updates still come from github.
import json, shutil, subprocess, sys, zipfile
from pathlib import Path
CLOUD = 'https://robo.damonite.com'   # was robo.damianthegenius.workers.dev until the robo worker got blocked (dec 14 2026)
VERSION = '3.0.1'
subprocess.run([sys.executable, 'build_kaios.py', CLOUD], check=True, capture_output=True)
out = Path('launcher-build'); shutil.rmtree(out, ignore_errors=True); shutil.copytree('kaios', out)
(out / 'kaiads.v5.min.js').unlink(missing_ok=True)   # this zip ends up inside the worker: no kaiads sdk there (cloudflare blocks it)
page = (out / 'index.html').read_text()
page = page.replace('<script src="kaiads.v5.min.js" defer></script>', '').replace('<script src="app.js" defer></script>', '<script src="app.js" defer></script><script src="boot.js" defer></script>')
(out / 'index.html').write_text(page)
(out / 'boot.js').write_text("""// turn on the updater. the very first open restarts once so it shows the newest robo right away, not the copy inside the app
if ('serviceWorker' in navigator) {
  const first = !navigator.serviceWorker.controller;
  navigator.serviceWorker.register('sw.js').catch(e => console.log('updater off:', e));
  if (first) navigator.serviceWorker.addEventListener('controllerchange', () => {
    let done = false;
    try { done = sessionStorage.getItem('roboRestarted'); sessionStorage.setItem('roboRestarted', '1'); } catch (e) {}
    if (!done) location.reload();   // only ever once
  });
}
""")
(out / 'sw.js').write_text(f"""// robo updater: hands the app the newest index.html and app.js from the cloud (falls back to the last one, then the copy inside the app)
const CLOUD = '{CLOUD}/kai/', BOX = 'robo-live';
const FILES = {{ '/': 'index.html', '/index.html': 'index.html', '/app.js': 'app.js' }};
self.addEventListener('install', e => self.skipWaiting());
self.addEventListener('activate', e => e.waitUntil(self.clients.claim()));
async function fresh(name) {{
  const box = await caches.open(BOX);
  try {{
    const r = await Promise.race([fetch(CLOUD + name, {{ cache: 'no-store' }}), new Promise((_, no) => setTimeout(() => no(new Error('slow')), 5000))]);
    if (!r.ok) throw new Error(r.status);
    let body = await r.text();
    if (name === 'index.html') body = body.replace(/<script src="start\\.js"[^>]*><\\/script>/, '<script src="boot.js" defer></script>').replace(/<link rel="manifest"[^>]*>/, '');
    const type = name.endsWith('.js') ? 'text/javascript; charset=utf-8' : 'text/html; charset=utf-8';
    const res = new Response(body, {{ headers: {{ 'Content-Type': type }} }});
    await box.put('/' + name, res.clone());
    return res;
  }} catch (e) {{
    return (await box.match('/' + name)) || fetch('/' + name);   // offline: last one we got, or the one inside the app
  }}
}}
self.addEventListener('fetch', e => {{
  const u = new URL(e.request.url);
  if (e.request.method === 'GET' && u.origin === location.origin && FILES[u.pathname]) e.respondWith(fresh(FILES[u.pathname]));
}});
""")
man = json.loads((out / 'manifest.webmanifest').read_text())
man['b2g_features']['version'] = VERSION
man['b2g_features'].pop('dependencies', None)
(out / 'manifest.webmanifest').write_text(json.dumps(man, indent=2))
with zipfile.ZipFile('robo-kaios-launcher.zip', 'w', zipfile.ZIP_DEFLATED) as z:
    for f in sorted(out.rglob('*')):
        if f.is_file(): z.write(f, f.relative_to(out))
subprocess.run([sys.executable, 'build_kaios.py'], check=True, capture_output=True)   # put the normal zip back
print('built robo-kaios-launcher.zip', VERSION, sorted(str(f.relative_to(out)) for f in out.rglob('*') if f.is_file()))
