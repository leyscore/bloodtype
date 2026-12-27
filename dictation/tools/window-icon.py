"""Writes reach/icon_x11.h, the icon that Linux shows for the window, from the sizes drawn in logo/bloodtype.ico. Needs Pillow."""
import io, pathlib, struct
from PIL import Image

here = pathlib.Path(__file__).parent.parent
ico = (here / "logo/bloodtype.ico").read_bytes()
words = []
for i in range(struct.unpack("<H", ico[4:6])[0]):
    size, at = struct.unpack("<II", ico[6 + 16 * i + 8 : 6 + 16 * i + 16])
    if ico[6 + 16 * i] not in (32, 64): continue
    p = Image.open(io.BytesIO(ico[at : at + size])).convert("RGBA")
    words += [p.width, p.height] + [a << 24 | r << 16 | g << 8 | b for r, g, b, a in struct.iter_unpack("4B", p.tobytes())]
lines = [", ".join(f"0x{w:x}" for w in words[i : i + 16]) for i in range(0, len(words), 16)]
(here / "reach/icon_x11.h").write_text(
    "// The icon of the window, by tools/window-icon.py: width, height, then each pixel as ARGB, for each size.\n"
    "static const uint32_t window_icon[] = {\n" + ",\n".join(lines) + "\n};\n")
