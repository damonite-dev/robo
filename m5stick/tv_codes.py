# makes tv.json: tv remote codes by brand, from the free (cc0) flipper-irdb. only needed to refresh them:
#   get https://github.com/Lucaslhm/Flipper-IRDB, then: python m5stick/tv_codes.py path/to/Flipper-IRDB
# a brand has a few "remotes", the most common first. each is { key: "PROTOCOL address command" } (hex)
import json, re, sys
from collections import Counter, defaultdict
from pathlib import Path

KEYS = {
    'power': 'power on_off power_toggle on/off', 'mute': 'mute', 'volup': 'vol_up vol+ volume_up volup', 'voldown': 'vol_dn vol_down vol- volume_down voldown',
    'chup': 'ch_next ch_up ch+ channel_up', 'chdown': 'ch_prev ch_down ch- channel_down', 'input': 'source input sources inputs input_source tv/av',
    'up': 'up up_arrow', 'down': 'down dwn down_arrow', 'left': 'left left_arrow', 'right': 'right right_arrow', 'ok': 'ok enter select', 'back': 'back return exit',
    'home': 'home smart_hub', 'menu': 'menu', 'play': 'play play_pause play/pause', 'pause': 'pause play_pause play/pause', 'netflix': 'netflix', 'youtube': 'youtube',
    **{str(i): str(i) for i in range(10)},
}
ALIASES = {name: (key, rank) for key, names in KEYS.items() for rank, name in enumerate(names.split())}
ALIASES['play_pause'] = ALIASES['play/pause'] = ('play', 9)
KNOWN = {'NEC', 'NECext', 'Samsung32', 'RC5', 'RC5X', 'RC6', 'SIRC', 'SIRC15', 'SIRC20', 'Kaseikyo', 'RCA', 'Pioneer'}   # what ir.h can send
number = lambda s: int.from_bytes(bytes.fromhex(s.replace(' ', '')), 'little')

def remote(path):
    out = {}
    for part in re.split(r'^(?=name:)', path.read_text(encoding='utf-8', errors='ignore'), flags=re.M):
        f = dict(re.findall(r'^(\w+): *(.+?)\s*$', part, re.M))
        name = f.get('name', '').lower().replace(' ', '_')
        if f.get('type') != 'parsed' or f.get('protocol') not in KNOWN or name not in ALIASES: continue
        code = f"{f['protocol']} {number(f['address']):X} {number(f['command']):X}"
        key, rank = ALIASES[name]
        for k, r in ((key, rank), ('pause', 9)) if name in ('play_pause', 'play/pause') else ((key, rank),):
            if k not in out or r < out[k][0]: out[k] = (r, code)
    return {k: c for k, (r, c) in out.items()}

brands = {}
for folder in sorted(p for p in (Path(sys.argv[1]) / 'TVs').iterdir() if p.is_dir() and p.name != 'Hotels'):
    same = defaultdict(list)   # files with the same power button are the same remote
    for f in sorted(folder.rglob('*.ir')):
        r = remote(f)
        if 'power' in r and len(r) >= 3: same[r['power']].append(r)
    remotes = []
    for files in sorted(same.values(), key=len, reverse=True)[:8]:
        remotes.append({k: Counter(r[k] for r in files if k in r).most_common(1)[0][0] for k in KEYS if any(k in r for r in files)})
    if remotes: brands[folder.name.replace('_', ' ')] = remotes
# Roku "TVs" are made by several brands; offer their code sets as one Roku remote, most common first.
# Roku-brand TVs / Roku players use NECext address 0x586 (from Flipper-IRDB Streaming_Devices/Roku).
roku586 = {'power': 'NECext 586 F00F', 'ok': 'NECext 586 E718', 'up': 'NECext 586 BD42', 'down': 'NECext 586 BC43', 'left': 'NECext 586 E916', 'right': 'NECext 586 EA15', 'volup': 'NECext 586 F30C', 'voldown': 'NECext 586 F20D', 'back': 'NECext 586 E41B', 'home': 'NECext 586 EB14'}
roku, seen = [], set()
for src in ([brands['TCL'][0]] if 'TCL' in brands else []) + [roku586] + [brands[b][0] for b in ('Hisense', 'Element') if b in brands]:
    if src['power'] not in seen: roku.append(src); seen.add(src['power'])
if roku: brands['Roku'] = roku

out = Path(__file__).resolve().parent / 'tv.json'
out.write_text('{\n' + ',\n'.join(f'{json.dumps(b)}: {json.dumps(r, separators=(",", ":"))}' for b, r in brands.items()) + '\n}\n', encoding='utf-8')
print(len(brands), 'brands,', sum(map(len, brands.values())), 'remotes,', out.stat().st_size // 1024, 'KB')
