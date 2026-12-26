# puts robo (or the stick pet: flash.py pet) on the stick over usb, and leaves the part of flash with your wifi and settings (or your pet) alone.
# needs esptool: pip install esptool. for a full wipe first: python -m esptool --chip esp32s3 erase_flash
import subprocess, sys, tempfile
from pathlib import Path
here = Path(__file__).resolve().parent
args = sys.argv[1:]
name = args.pop(0) if args[:1] in (['pet'], ['robo']) else 'robo'
newest = max(here.glob(f'{name}-*.bin'), key=lambda f: int(f.stem.split('-')[1]))
data = newest.read_bytes()
print('flashing', newest.name)
with tempfile.TemporaryDirectory() as d:
    parts = []
    for at, end in ((0, 0x9000), (0xe000, len(data))):   # 0x9000 to 0xe000 = saved settings
        f = Path(d, hex(at)); f.write_bytes(data[at:end]); parts += [hex(at), str(f)]
    sys.exit(subprocess.call([sys.executable, '-m', 'esptool', '--chip', 'esp32s3', *args, 'write_flash', *parts]))   # args: like --port COM5
