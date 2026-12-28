"""Check on a private X display that a Compose dialog dims the window behind it."""
import os
from pathlib import Path
import sys
import tempfile

from PIL import Image

root = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(root / 'tests/ui'))
from box_shadows import in_window, private_display

for key in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS'):
    os.environ.pop(key, None)
os.environ['HARMONY_DESKTOP_RECOVERY'] = '0'

with tempfile.TemporaryDirectory() as directory, private_display() as display:
    picture = Path(directory) / 'dialog.png'
    in_window(Path(sys.argv[1]).resolve(), picture, dict(os.environ, DISPLAY=display),
              'Compose dialog dim')
    pixels = Image.open(picture).convert('RGB')
    corner, middle = pixels.getpixel((3, 3)), pixels.getpixel((100, 100))
    assert corner == (102, 102, 102) and middle != corner, (corner, middle)
print('Native dialog dimming passed')
