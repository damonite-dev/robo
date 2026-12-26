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
# robo basic's faces (made by basic/faces.py, small enough to keep in git)
basicpics = {f.stem: base64.b64encode(f.read_bytes()).decode() for f in sorted(Path('basic').glob('*.gif'))}
assert src.count('__BASICPICS__') == 1; src = src.replace('__BASICPICS__', json.dumps(basicpics))

# the kaios app, served from the worker (/kai/), so updating the worker updates the kaios app. no more zip uploads
CLOUD = 'https://robo.damonite.com'   # was a workers.dev address until the robo worker got blocked (dec 14 2026)
subprocess.run([sys.executable, 'build_kaios.py', CLOUD], check=True, capture_output=True)
Path('robo-kaios-cloud.zip').write_bytes(Path('robo-kaios.zip').read_bytes())
kai = Path('kaios')
man = json.loads((kai / 'manifest.webmanifest').read_text())
man['start_url'] = '/kai/index.html'; man['scope'] = '/kai/'; man['display'] = 'standalone'
man['id'] = 'robo-cloud'                          # different from the zip app's "robo" so they never clash
man['b2g_features'].pop('permissions', None)      # pwa apps get their permissions without declaring them (mic asks normally)
man['b2g_features']['version'] = '1.1.0'
man['b2g_features'].pop('dependencies', None)   # no ads in the cloud app (see below)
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
# never put the kaiads sdk in the worker: it's obfuscated js and cloudflare blocked the whole robo worker for it (dec 14 2026).
# only the store zip (robo-kaios-cloud.zip) carries it, so the cloud /kai/ app runs without ads
files['/kai/index.html'] = (files['/kai/index.html'][0], files['/kai/index.html'][1].replace('<script src="kaiads.v5.min.js" defer></script>', ''))
files['/kai/index.html'] = (files['/kai/index.html'][0], files['/kai/index.html'][1].replace('<script src="app.js" defer></script>', '<script src="app.js" defer></script><script src="start.js" defer></script>'))
pics = {f'/kai/icons/robo_{n}.png': base64.b64encode((kai / 'icons' / f'robo_{n}.png').read_bytes()).decode() for n in (56, 112)}
for shot in ('kaistore-badge', 'playdate-badge'):   # for the landing page
    pics[f'/pics/{shot}.png'] = base64.b64encode(Path(f'kai-assets/{shot}.png').read_bytes()).decode()
subprocess.run([sys.executable, 'build_kaios.py'], check=True, capture_output=True)   # put the normal (ally) zip back
filed = json.loads(json.dumps(man)); filed['start_url'] = CLOUD + filed['start_url']; filed['scope'] = CLOUD + filed['scope']
for i in filed['icons']: i['src'] = CLOUD + i['src']
filed['b2g_features'].pop('dependencies', None)   # no ads in the cloud app
Path('pwa').mkdir(exist_ok=True); Path('pwa/manifest.webmanifest').write_text(json.dumps(filed, indent=2))
# the landing page (/about) + the self-updating kaios zip people can sideload
subprocess.run([sys.executable, 'build_launcher.py'], check=True, capture_output=True)
# homebrew apps: whatever `make` built last in each folder, so each device can update itself from /<device>/version + /<device>/<file>
# no local build (they're gitignored): keep the one already packed in robo-worker.js, so building on another pc doesn't drop it
import re
oldsrc = Path('robo-worker.js').read_text() if Path('robo-worker.js').exists() else ''
oldm = re.search(r'^const APPS = (\{.*?\});', oldsrc, re.M)
oldapps = json.loads(oldm.group(1)) if oldm else {}
if not oldm:   # older worker builds packed just the 3ds as DS3
    d = re.search(r'^const DS3 = (\{.*?\});', oldsrc, re.M)
    if d and json.loads(d.group(1)).get('build'): oldapps['3ds'] = {'file': 'robo.3dsx', **json.loads(d.group(1))}
apps = {}
for device, folder, file in (('3ds', '3ds', 'robo.3dsx'), ('switch', 'switch', 'robo.nro'), ('windows', 'windows', 'robo.exe')):
    if Path(folder, file).exists() and Path(folder, 'robo.build').exists():
        apps[device] = {'file': file, 'build': int(Path(folder, 'robo.build').read_text().strip()),
                        'gz': base64.b64encode(gzip.compress(Path(folder, file).read_bytes(), 9, mtime=0)).decode()}
        print('packed', device, 'build', apps[device]['build'], len(apps[device]['gz']) // 1024, 'KB')
    elif device in oldapps:
        apps[device] = oldapps[device]; print('no local', device, 'build, kept packed build', apps[device]['build'])
    else: print('no', device, 'build found, that app has nothing to update to')
assert src.count('__APPS__') == 1; src = src.replace('__APPS__', json.dumps(apps))
# the playdate app, zipped for sideloading (play.date/account/sideload). builds Robo.pdx with pdc if the sdk
# is where it lives on the ally, otherwise uses whatever Robo.pdx is here. no build = no download
import io, os, zipfile
sdk = Path(os.environ.get('PLAYDATE_SDK_PATH', Path.home() / 'OneDrive' / 'Documents' / 'PlaydateSDK'))
pdc = sdk / 'bin' / ('pdc.exe' if os.name == 'nt' else 'pdc')
if pdc.exists():
    subprocess.run([str(pdc), 'playdate/source', 'Robo.pdx'], check=True, env={**os.environ, 'PLAYDATE_SDK_PATH': str(sdk)})
pdzip = ''
if Path('Robo.pdx').is_dir():
    buf = io.BytesIO()
    with zipfile.ZipFile(buf, 'w', zipfile.ZIP_DEFLATED) as z:
        for f in sorted(Path('Robo.pdx').rglob('*')):
            if f.is_file():
                info = zipfile.ZipInfo(f.as_posix(), (2026, 1, 1, 0, 0, 0)); info.compress_type = zipfile.ZIP_DEFLATED
                z.writestr(info, f.read_bytes())
    pdzip = base64.b64encode(buf.getvalue()).decode()
    print('packed playdate zip', len(buf.getvalue()) // 1024, 'KB')
else:   # no local build: keep the one already packed, same as the android app below
    m = re.search(r'^const PDZIP = (".*?");', oldsrc, re.M)
    pdzip = json.loads(m.group(1)) if m else ''
    print('no Robo.pdx found, kept the packed one' if pdzip else 'no Robo.pdx found, /pd/robo-playdate.zip will 404')
# the android app (android/build.py makes it). it's gitignored, so with no local build keep the one already packed
apk = ''
if Path('android/robo.apk').exists():
    apk = base64.b64encode(Path('android/robo.apk').read_bytes()).decode(); print('packed android apk', len(apk) * 3 // 4 // 1024, 'KB')
else:
    m = re.search(r'^const APK = (".*?");', oldsrc, re.M)
    apk = json.loads(m.group(1)) if m else ''
    print('no local apk, kept the packed one' if apk else 'no android apk, /android/robo.apk will 404')
# robo for the m5stack sticks3 and the stick pet (m5stick/build.py makes the .bins, they're committed): only the build numbers and install page go in here
m5, pet = (max((int(f.stem.split('-')[1]) for f in Path('m5stick').glob(n + '-*.bin')), default=0) for n in ('robo', 'pet'))
assert src.count('__M5__') == 1; src = src.replace('__M5__', json.dumps({'build': m5, 'pet': pet, 'page': Path('m5stick/install.html').read_text(encoding='utf-8')}))
assert src.count('__TV__') == 1; src = src.replace('__TV__', json.dumps(json.loads(Path('m5stick/tv.json').read_text(encoding='utf-8')), separators=(',', ':')))
assert src.count('__APK__') == 1; src = src.replace('__APK__', json.dumps(apk))
assert src.count('__PDZIP__') == 1; src = src.replace('__PDZIP__', json.dumps(pdzip))
for name, value in {'__LANDING__': Path('landing.html').read_text(), '__FACES__': Path('faces.html').read_text(), '__NOTFOUND__': Path('404.html').read_text(), '__EMBED__': Path('embed.js').read_text(), '__KAOBANNER__': Path('kao-banner.js').read_text(), '__TERMS__': Path('terms.html').read_text(), '__KAIZIP__': base64.b64encode(Path('robo-kaios-launcher.zip').read_bytes()).decode()}.items():
    assert src.count(name) == 1; src = src.replace(name, json.dumps(value))
assert src.count('__KAI__') == 1 and src.count('__KAIPICS__') == 1
src = src.replace('__KAI__', json.dumps(files)).replace('__KAIPICS__', json.dumps(pics))
Path('robo-worker.js').write_text(src)
print('built robo-worker.js', len(src) // 1024, 'KB')
