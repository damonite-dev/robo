# makes the kaios 4 app (robo-kaios.zip) from robo-dash.html
import json, shutil, sys, zipfile
from pathlib import Path
out = Path('kaios'); shutil.rmtree(out, ignore_errors=True); (out / 'icons').mkdir(parents=True)
page = Path('robo-dash.html').read_text()
assert page.count('const KAI = false;') == 1
page = page.replace('const KAI = false;', 'const KAI = true;')
if len(sys.argv) > 1:   # python build_kaios.py https://robo.you.workers.dev  -> the app talks to cloud robo out of the box
    cloud = sys.argv[1].rstrip('/'); assert cloud.startswith('https://')
    assert page.count("let aiHost = '192.168.4.20'") == 1
    page = page.replace("let aiHost = '192.168.4.20'", "let aiHost = " + json.dumps(cloud))
    old = "try { aiHost = localStorage.getItem('roboAI2') ?? aiHost; } catch (e) {}"
    assert page.count(old) == 1
    page = page.replace(old, "")   # ignore any old saved address
    page = page.replace('<form id="brain">', '<form id="brain" hidden>')   # no url / robo key boxes
page = '\n'.join(l for l in page.split('\n') if 'rel="manifest"' not in l)
# the website's old-browser watchdog is inline code, which kaios won't run (and kaios 4 is new enough anyway)
a, b = page.index('<!-- watchdog start -->'), page.index('<!-- watchdog end -->') + len('<!-- watchdog end -->')
page = page[:a] + page[b:]
# kaios apps can't run code written inside the page (security rule), so his code goes in its own file
start, end = page.index('<script>'), page.index('</script>')
(out / 'app.js').write_text(page[start + len('<script>'):end])
# kaiads sdk (kaistore needs ads): get KaiAds-SDK-v5.zip from kaiads.com/publishers/sdk.html and put kaiads.v5.min.js in kai-assets/
ads = Path('kai-assets/kaiads.v5.min.js')
sdk = '<script src="kaiads.v5.min.js" defer></script>' if ads.exists() else ''
page = page[:start] + sdk + '<script src="app.js" defer></script>' + page[end + len('</script>'):]
assert '<script>' not in page
(out / 'index.html').write_text(page)
for size in (56, 112):
    shutil.copy(f'kai-assets/icon-{size}.png', out / 'icons' / f'robo_{size}.png')
manifest = {
    'name': 'Robo', 'short_name': 'Robo', 'id': 'robo', 'lang': 'en-US',
    'description': 'Your little robot buddy. Talks, sets timers, plays music, answers questions.',
    'start_url': '/index.html', 'theme_color': '#05090b', 'background_color': '#05090b', 'orientation': 'natural',
    'categories': ['utilities'],
    'icons': [{'src': '/icons/robo_56.png', 'type': 'image/png', 'sizes': '56x56'},
              {'src': '/icons/robo_112.png', 'type': 'image/png', 'sizes': '112x112'}],
    'b2g_features': {
        'version': '1.0.10', 'subtitle': 'Your little robot buddy', 'developer': {'name': 'Robo'},
        'permissions': {'audio-capture': {'description': 'So you can talk to Robo'},
                        'audio-channel-content': {'description': 'So Robo can talk and play sounds'}}}}
if ads.exists():
    shutil.copy(ads, out / 'kaiads.v5.min.js')
    manifest['b2g_features']['dependencies'] = {'ads-sdk': '1.5.8'}   # kaiads docs, kaios 3.0 signed apps
else:
    print('no kai-assets/kaiads.v5.min.js: building without ads')
(out / 'manifest.webmanifest').write_text(json.dumps(manifest, indent=2))
with zipfile.ZipFile('robo-kaios.zip', 'w', zipfile.ZIP_DEFLATED) as z:
    for f in sorted(out.rglob('*')):
        if f.is_file():
            z.write(f, f.relative_to(out))
print('built robo-kaios.zip', [str(f.relative_to(out)) for f in out.rglob('*') if f.is_file()])
