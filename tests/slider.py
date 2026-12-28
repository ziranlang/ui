"""Check on a private X display where a Compose slider puts its handle, track and dots."""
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
    picture = Path(directory) / 'slider.png'
    in_window(Path(sys.argv[1]).resolve(), picture, dict(os.environ, DISPLAY=display),
              'Compose slider')
    pixels = Image.open(picture).convert('RGB')
    primary, rest, page = (103, 80, 164), (232, 222, 248), (255, 255, 255)
    # Half way: the handle, its gaps, the track on both sides and the dot at the end.
    # At the start: the handle lies at the left edge, with a dot for every other step.
    for (x, y), color in {(100, 4): primary, (94, 24): page, (105, 24): page,
                          (50, 24): primary, (150, 20): rest, (190, 24): primary,
                          (1, 52): primary, (6, 72): page, (30, 72): rest,
                          (55, 72): primary, (100, 72): primary, (145, 72): primary,
                          (190, 72): primary, (120, 72): rest}.items():
        assert pixels.getpixel((x, y)) == color, ((x, y), pixels.getpixel((x, y)), color)
print('Native slider passed')
