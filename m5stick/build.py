# builds robo for the m5stack sticks3. needs arduino-cli on PATH (or ARDUINO_CLI=path) with:
#   arduino-cli config add board_manager.additional_urls https://espressif.github.io/arduino-esp32/package_esp32_index.json
#   arduino-cli core update-index && arduino-cli core install esp32:esp32@3.3.13 && arduino-cli lib install M5Unified
# makes robo-<build>.bin (everything, goes at 0x0). commit it: the worker hands it out from github.
# then run build_worker.py, so the worker knows the new build number
import os, shutil, subprocess, sys, time
from pathlib import Path
here = Path(__file__).resolve().parent
out = here / 'build'
build = int(time.time()) // 60
fqbn = 'esp32:esp32:esp32s3:PSRAM=opi,FlashSize=8M,PartitionScheme=default_8MB,CDCOnBoot=cdc,USBMode=hwcdc'
subprocess.run([os.environ.get('ARDUINO_CLI', 'arduino-cli'), 'compile', '--fqbn', fqbn, '--output-dir', str(out), '--build-path', str(out / 'work'),
                '--build-property', f'compiler.cpp.extra_flags=-DROBO_BUILD={build}', *sys.argv[1:], str(here / 'robo')], check=True)
# the pieces, each at its own address. 0x10000 on is the app, which is also what he downloads to update himself
app = (out / 'robo.ino.bin').read_bytes()
core = next(out.glob('**/boot_app0.bin'), None)
full = bytearray(b'\xff' * 0x10000)
for at, piece in ((0, out / 'robo.ino.bootloader.bin'), (0x8000, out / 'robo.ino.partitions.bin'), (0xe000, core)):
    data = piece.read_bytes(); full[at:at + len(data)] = data
for old in here.glob('robo-*.bin'): old.unlink()
(here / f'robo-{build}.bin').write_bytes(bytes(full) + app)
print('build', build, 'app', len(app) // 1024, 'KB')
