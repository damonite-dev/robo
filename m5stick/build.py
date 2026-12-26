# builds robo (or the stick pet: build.py pet) for the m5stack sticks3. needs arduino-cli on PATH (or ARDUINO_CLI=path) with:
#   arduino-cli config add board_manager.additional_urls https://espressif.github.io/arduino-esp32/package_esp32_index.json
#   arduino-cli core update-index && arduino-cli core install esp32:esp32@3.3.13 && arduino-cli lib install M5Unified
# makes robo-<build>.bin or pet-<build>.bin (everything, goes at 0x0). commit it: sticks update themselves from the one on github.
# after robo, run build_worker.py too, so the worker knows the new build number. flash.py puts it on a stick over usb
import json, os, shutil, subprocess, sys, time
from pathlib import Path
here = Path(__file__).resolve().parent
args = sys.argv[1:]
name = args.pop(0) if args[:1] in (['pet'], ['robo']) else 'robo'
out = here / 'build' / name
tv = json.loads((here / 'tv.json').read_text(encoding='utf-8'))   # the brands his wifi page lists, and how many remotes each has
(here / 'robo' / 'brands.h').write_text('// made by build.py from tv.json\n#define TV_BRANDS R"JS(' + json.dumps([[b, len(r)] for b, r in tv.items()], separators=(',', ':')) + ')JS"\n', encoding='utf-8')
build = int(time.time()) // 60
fqbn = 'esp32:esp32:esp32s3:PSRAM=opi,FlashSize=8M,PartitionScheme=default_8MB,CDCOnBoot=cdc,USBMode=hwcdc'
subprocess.run([os.environ.get('ARDUINO_CLI', 'arduino-cli'), 'compile', '--fqbn', fqbn, '--output-dir', str(out), '--build-path', str(out / 'work'),
                '--build-property', f'compiler.cpp.extra_flags=-DROBO_BUILD={build}', *args, str(here / name)], check=True)
# the pieces, each at its own address. 0x10000 on is the app, which is also what he downloads to update himself
app = (out / f'{name}.ino.bin').read_bytes()
core = next(out.glob('**/boot_app0.bin'), None)
full = bytearray(b'\xff' * 0x10000)
for at, piece in ((0, out / f'{name}.ino.bootloader.bin'), (0x8000, out / f'{name}.ino.partitions.bin'), (0xe000, core)):
    data = piece.read_bytes(); full[at:at + len(data)] = data
for old in here.glob(f'{name}-*.bin'): old.unlink()
(here / f'{name}-{build}.bin').write_bytes(bytes(full) + app)
print('build', build, 'app', len(app) // 1024, 'KB')
