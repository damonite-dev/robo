# builds robo.exe with the c# compiler that comes with windows (.net framework 4.8). nothing to install.
# stamps the build (robo.build + Build.cs) so the app can update itself from /windows/version, like the 3ds/switch.
import struct, subprocess, time
from pathlib import Path

here = Path(__file__).resolve().parent
csc = Path('C:/Windows/Microsoft.NET/Framework64/v4.0.30319/csc.exe')
speech = next(Path('C:/Windows/Microsoft.NET/assembly/GAC_MSIL/System.Speech').rglob('System.Speech.dll'))

build = int(time.time())
(here / 'robo.build').write_text(str(build))
(here / 'Build.cs').write_text('// made by build.py\nstatic class Build { public const int N = %d; }\n' % build)

# the icon: the android app's pngs, packed into an .ico (ico files can hold pngs as-is)
pngs = [(here.parent / 'android' / 'res' / f'mipmap-{d}' / 'ic_launcher.png').read_bytes() for d in ('mdpi', 'xhdpi', 'xxxhdpi')]
head = struct.pack('<HHH', 0, 1, len(pngs)); at = 6 + 16 * len(pngs); dirs = b''
for p in pngs:
    w, h = struct.unpack('>II', p[16:24])
    dirs += struct.pack('<BBBBHHII', w % 256, h % 256, 0, 0, 1, 32, len(p), at); at += len(p)
(here / 'robo.ico').write_bytes(head + dirs + b''.join(pngs))

subprocess.run([str(csc), '/nologo', '/target:winexe', '/optimize+', '/codepage:65001', '/win32icon:' + str(here / 'robo.ico'),
                '/r:System.Windows.Forms.dll', '/r:System.Drawing.dll', '/r:System.Web.Extensions.dll', '/r:' + str(speech),
                '/out:' + str(here / 'robo.exe'), *[str(p) for p in sorted(here.glob('*.cs'))]], check=True)
print('built robo.exe', (here / 'robo.exe').stat().st_size // 1024, 'KB, build', build)
