"""Check wrapped lines and item alignment on a private native display."""
import os
from pathlib import Path
import sys
import tempfile

from PIL import Image, ImageDraw

root = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(root / 'tests/ui'))
from box_shadows import in_window, private_display

for key in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS'):
    os.environ.pop(key, None)
os.environ['HARMONY_DESKTOP_RECOVERY'] = '0'

# First pair exactly fills 120 pixels. The tallest item changes on line two.
expected = Image.new('RGB', (120, 141), '#112233')
draw = ImageDraw.Draw(expected)
draw.rectangle((0, 8, 49, 21), 'red')
draw.rectangle((56, 0, 119, 29), 'lime')
draw.rectangle((0, 39, 69, 60), 'blue')
draw.rectangle((76, 45, 117, 54), 'yellow')
# The next flow starts at 30 + 9 + 22. SpaceBetween leaves a lone item at start.
draw.rectangle((0, 71, 39, 88), 'red')
draw.rectangle((66, 61, 119, 88), 'lime')
draw.rectangle((0, 117, 79, 140), 'blue')

with tempfile.TemporaryDirectory() as directory, private_display() as display:
    picture = Path(directory) / 'flow.png'
    in_window(Path(sys.argv[1]).resolve(), picture, dict(os.environ, DISPLAY=display),
              'Compose FlowRow layout')
    actual = Image.open(picture).convert('RGB')
    for y in range(expected.height):
        for x in range(expected.width):
            want = expected.getpixel((x, y))
            got = actual.getpixel((x, y))
            assert got == want, (x, y, got, want)
print('Native FlowRow layout passed')
