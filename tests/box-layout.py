"""Check native Box paint order and dimensions on a private X display."""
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
    picture = Path(directory) / 'box.png'
    in_window(Path(sys.argv[1]).resolve(), picture, dict(os.environ, DISPLAY=display),
              'Compose Box layout')
    pixels = Image.open(picture).convert('RGB')
    for y in range(120):
        for x in range(200):
            color = (17, 34, 51)
            if 20 <= y < 100:
                color = (255, 0, 0)
            if 60 <= x < 140 and 30 <= y < 90:
                color = (0, 255, 0)
            if 60 <= x < 140 and 58 <= y < 62:
                color = (255, 255, 0)
            if 60 <= x < 80 and 74 <= y < 90:
                color = (0, 0, 255)
            actual = pixels.getpixel((x, y))
            assert actual == color, (x, y, actual, color, pixels.getcolors())
print('Native Box layout passed')
