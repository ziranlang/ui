"""Check that a scrolling column fills its viewport on a private X display."""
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
    picture = Path(directory) / 'scroll.png'
    in_window(Path(sys.argv[1]).resolve(), picture, dict(os.environ, DISPLAY=display),
              'Compose scroll layout')
    pixels = Image.open(picture).convert('RGB')
    red = [[y for y in range(120) if pixels.getpixel((x, y)) == (255, 0, 0)] for x in (50, 150)]
    assert red == [list(range(50, 70)), list(range(20))], red
print('Native scroll layout passed')
