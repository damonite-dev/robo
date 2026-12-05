# builds robo.apk with the plain android sdk tools (no gradle, no android studio).
# needs: a JDK 17 (JAVA_HOME, default C:/android/jdk) and the sdk (ANDROID_SDK, default C:/android/sdk)
# with platforms;android-35 + build-tools;35.0.0.
# signing key: C:/android/robo-release.jks (+ its password in robo-keystore-pass.txt next to it). made the first time.
# NEVER commit it, and back it up: android only installs updates signed with the same key.
import os, secrets, shutil, subprocess, sys, zipfile
from pathlib import Path

here = Path(__file__).resolve().parent
sdk = Path(os.environ.get('ANDROID_SDK', 'C:/android/sdk'))
jdk = Path(os.environ.get('JAVA_HOME', 'C:/android/jdk'))
keys = Path(os.environ.get('ROBO_ANDROID_KEYS', 'C:/android'))
bt = sdk / 'build-tools' / '35.0.0'
jar = sdk / 'platforms' / 'android-35' / 'android.jar'
exe = '.exe' if os.name == 'nt' else ''
bat = '.bat' if os.name == 'nt' else ''
env = {**os.environ, 'JAVA_HOME': str(jdk), 'PATH': str(jdk / 'bin') + os.pathsep + os.environ['PATH']}
def run(*cmd): subprocess.run([str(c) for c in cmd], check=True, env=env)

out = here / 'build'
shutil.rmtree(out, ignore_errors=True); (out / 'classes').mkdir(parents=True); (out / 'dex').mkdir()

run(bt / f'aapt2{exe}', 'compile', '--dir', here / 'res', '-o', out / 'res.zip')
run(bt / f'aapt2{exe}', 'link', '-o', out / 'base.apk', '-I', jar, '--manifest', here / 'AndroidManifest.xml', '--java', out / 'gen', out / 'res.zip')
srcs = [str(p) for p in (here / 'src').rglob('*.java')] + [str(p) for p in (out / 'gen').rglob('*.java')]
run(jdk / 'bin' / f'javac{exe}', '-encoding', 'UTF-8', '-source', '8', '-target', '8', '-bootclasspath', jar, '-classpath', jar, '-Xlint:-options', '-Xlint:-deprecation', '-d', out / 'classes', *srcs)
with zipfile.ZipFile(out / 'classes.jar', 'w') as z:   # one jar, not a file list: windows chokes on long command lines
    for p in (out / 'classes').rglob('*.class'): z.write(p, p.relative_to(out / 'classes').as_posix())
run(bt / f'd8{bat}', '--release', '--min-api', '24', '--lib', jar, '--output', out / 'dex', out / 'classes.jar')

shutil.copy(out / 'base.apk', out / 'unsigned.apk')
with zipfile.ZipFile(out / 'unsigned.apk', 'a', zipfile.ZIP_DEFLATED) as z: z.write(out / 'dex' / 'classes.dex', 'classes.dex')
run(bt / f'zipalign{exe}', '-p', '-f', '4', out / 'unsigned.apk', out / 'aligned.apk')

ks, pw = keys / 'robo-release.jks', keys / 'robo-keystore-pass.txt'
if not ks.exists():
    keys.mkdir(parents=True, exist_ok=True)
    pw.write_text(secrets.token_urlsafe(24))
    run(jdk / 'bin' / f'keytool{exe}', '-genkeypair', '-keystore', ks, '-storepass:file', pw, '-keypass:file', pw, '-alias', 'robo',
        '-keyalg', 'RSA', '-keysize', '2048', '-validity', '10000', '-dname', 'CN=Robo, O=damonite')
    print('made a new signing key at', ks, '(back it up, never commit it)')
run(bt / f'apksigner{bat}', 'sign', '--ks', ks, '--ks-pass', f'file:{pw}', '--ks-key-alias', 'robo', '--out', here / 'robo.apk', out / 'aligned.apk')
run(bt / f'apksigner{bat}', 'verify', here / 'robo.apk')
print('built', here / 'robo.apk', (here / 'robo.apk').stat().st_size // 1024, 'KB')
