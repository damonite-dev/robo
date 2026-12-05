# builds basic/*.gif (robo basic's faces) with the c# compiler that ships with windows
import subprocess, tempfile
from pathlib import Path
here = Path(__file__).resolve().parent
csc = 'C:/Windows/Microsoft.NET/Framework64/v4.0.30319/csc.exe'
exe = Path(tempfile.gettempdir()) / 'robo-faces.exe'
subprocess.run([csc, '/nologo', '/codepage:65001', '/r:System.Drawing.dll', '/out:' + str(exe), str(here / 'faces.cs'), str(here.parent / 'windows' / 'Face.cs')], check=True)
subprocess.run([str(exe), str(here)], check=True)
