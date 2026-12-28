"""Check on a private X display that a sideways scrolling row stays in its column."""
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
    picture = Path(directory) / 'row.png'
    in_window(Path(sys.argv[1]).resolve(), picture, dict(os.environ, DISPLAY=display),
              'Compose scroll row')
    pixels = Image.open(picture).convert('RGB')
    # Outside the column nothing shows. A chip is one line high and keeps its width.
    chip, column, page = (232, 222, 248), (238, 238, 238), (255, 255, 255)
    for (x, y), color in {(130, 20): page, (190, 20): page, (30, 12): chip,
                          (30, 45): column, (60, 34): chip}.items():
        assert pixels.getpixel((x, y)) == color, ((x, y), pixels.getpixel((x, y)), color)
print('Native scroll row passed')
