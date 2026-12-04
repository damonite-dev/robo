# makes robo-worker.js (robo in the cloud) from worker-src.js + robo-dash.html
import base64, gzip, importlib.util, json, subprocess, sys
from pathlib import Path
spec = importlib.util.spec_from_file_location('robo_server', 'robo-server.py')
srv = importlib.util.module_from_spec(spec); spec.loader.exec_module(srv)
icons = {f'/icon-{n}.png': base64.b64encode(Path(f'robo-icon-{n}.png').read_bytes()).decode() for n in ('192', '512', '512-maskable')}
src = Path('worker-src.js').read_text()
page = Path('robo-dash.html').read_text()
assert page.count('<form id="brain">') == 1
page = page.replace('<form id="brain">', '<form id="brain" hidden>')   # cloud robo: no custom server box
assert page.count('const CLOUD_PAGE = false;') == 1
page = page.replace('const CLOUD_PAGE = false;', 'const CLOUD_PAGE = true;')   # knows it's cloud robo on any address (like robo.damonite.com)
for name, value in {'__PAGE__': page, '__MANIFEST__': srv.MANIFEST.decode(), '__SW__': srv.WORKER.decode()}.items():
    assert src.count(name) == 1; src = src.replace(name, json.dumps(value))
src = src.replace('__ICONS__', json.dumps(icons))

# the kaios app, served from the worker (/kai/), so updating the worker updates the kaios app. no more zip uploads
CLOUD = 'https://robo.damianthegenius.workers.dev'
subprocess.run([sys.executable, 'build_kaios.py', CLOUD], check=True, capture_output=True)
Path('robo-kaios-cloud.zip').write_bytes(Path('robo-kaios.zip').read_bytes())
kai = Path('kaios')
man = json.loads((kai / 'manifest.webmanifest').read_text())
man['start_url'] = '/kai/index.html'; man['scope'] = '/kai/'; man['display'] = 'standalone'
man['id'] = 'robo-cloud'                          # different from the zip app's "robo" so they never clash
man['b2g_features'].pop('permissions', None)      # pwa apps get their permissions without declaring them (mic asks normally)
man['b2g_features']['version'] = '1.1.0'
man['b2g_features']['developer'] = {'name': 'Robo', 'url': CLOUD}
man['developer'] = {'name': 'Robo', 'url': CLOUD}   # the portal's checker looks for it up here too (crashed without it)
man['default_locale'] = 'en-US'
man['b2g_features']['origin'] = CLOUD
man['b2g_features'].setdefault('privacy_policy_url', CLOUD + '/privacy')
for i in man['icons']: i['src'] = '/kai' + i['src']
files = {'/kai/index.html': ('text/html; charset=utf-8', (kai / 'index.html').read_text().replace('<head>', '<head>\n<link rel="manifest" href="/kai/manifest.webmanifest">', 1)),
         '/kai/app.js': ('text/javascript; charset=utf-8', (kai / 'app.js').read_text()),
         '/kai/manifest.webmanifest': ('application/json; charset=utf-8', json.dumps(man, indent=2)),
         # pwa: a service worker that keeps a copy so he opens fast, but always grabs the newest version when online
         '/kai/sw.js': ('text/javascript; charset=utf-8', """const C = 'robo-kai';
self.addEventListener('install', e => { self.skipWaiting(); e.waitUntil(caches.open(C).then(c => c.addAll(['/kai/index.html', '/kai/app.js']))); });
self.addEventListener('activate', e => e.waitUntil(self.clients.claim()));
self.addEventListener('fetch', e => {
  const u = new URL(e.request.url);
  if (e.request.method !== 'GET' || u.origin !== location.origin || !u.pathname.startsWith('/kai/')) return;
  e.respondWith(fetch(e.request).then(r => { if (r.ok) { const copy = r.clone(); caches.open(C).then(c => c.put(e.request, copy)); } return r; })
    .catch(() => caches.match(e.request)));
});
"""),
         '/kai/start.js': ('text/javascript; charset=utf-8', "if ('serviceWorker' in navigator) navigator.serviceWorker.register('/kai/sw.js', { scope: '/kai/' }).catch(() => {});\n")}
files['/kai/index.html'] = (files['/kai/index.html'][0], files['/kai/index.html'][1].replace('<script src="app.js" defer></script>', '<script src="app.js" defer></script><script src="start.js" defer></script>'))
pics = {f'/kai/icons/robo_{n}.png': base64.b64encode((kai / 'icons' / f'robo_{n}.png').read_bytes()).decode() for n in (56, 112)}
for shot in ('kaistore-badge',):   # for the landing page
    pics[f'/pics/{shot}.png'] = base64.b64encode(Path(f'kai-assets/{shot}.png').read_bytes()).decode()
subprocess.run([sys.executable, 'build_kaios.py'], check=True, capture_output=True)   # put the normal (ally) zip back
filed = json.loads(json.dumps(man)); filed['start_url'] = CLOUD + filed['start_url']; filed['scope'] = CLOUD + filed['scope']
for i in filed['icons']: i['src'] = CLOUD + i['src']
Path('pwa').mkdir(exist_ok=True); Path('pwa/manifest.webmanifest').write_text(json.dumps(filed, indent=2))
# the landing page (/about) + the self-updating kaios zip people can sideload
subprocess.run([sys.executable, 'build_launcher.py'], check=True, capture_output=True)
# the 3ds app: whatever `make` in 3ds/ built last, so the 3ds can update itself from here. no build = nothing to update to
ds3 = {'build': 0, 'gz': ''}
if Path('3ds/robo.3dsx').exists() and Path('3ds/robo.build').exists():
    ds3 = {'build': int(Path('3ds/robo.build').read_text().strip()), 'gz': base64.b64encode(gzip.compress(Path('3ds/robo.3dsx').read_bytes(), 9, mtime=0)).decode()}
    print('packed 3ds build', ds3['build'], len(ds3['gz']) // 1024, 'KB')
else: print('no 3ds build found, the 3ds app has nothing to update to')
assert src.count('__DS3__') == 1; src = src.replace('__DS3__', json.dumps(ds3))
for name, value in {'__LANDING__': Path('landing.html').read_text(), '__KAIZIP__': base64.b64encode(Path('robo-kaios-launcher.zip').read_bytes()).decode()}.items():
    assert src.count(name) == 1; src = src.replace(name, json.dumps(value))
assert src.count('__KAI__') == 1 and src.count('__KAIPICS__') == 1
src = src.replace('__KAI__', json.dumps(files)).replace('__KAIPICS__', json.dumps(pics))
Path('robo-worker.js').write_text(src)
print('built robo-worker.js', len(src) // 1024, 'KB')
