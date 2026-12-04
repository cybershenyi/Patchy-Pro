"""Generate platform icons from the original Patchy Pro PNG (requires Pillow)."""

from base64 import b64encode
from io import BytesIO
from pathlib import Path
import struct

from PIL import Image


ROOT = Path(__file__).resolve().parents[2]
BRANDING = ROOT / "packaging/branding"
WEB = ROOT / "packaging/web/icons"


def png(source, size, inset=False):
    side = round(size * 824 / 1024) if inset else size
    scaled = source.resize((side, side), Image.Resampling.LANCZOS)
    if inset:
        image = Image.new("RGBA", (size, size))
        margin = (size - side) // 2
        image.paste(scaled, (margin, margin))
    else:
        image = scaled
    stream = BytesIO()
    image.save(stream, format="PNG")
    return stream.getvalue()


def write(path, data):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(data)
    print(path.relative_to(ROOT))


def main():
    original = (BRANDING / "patchy-pro.png").read_bytes()
    with Image.open(BytesIO(original)) as image:
        logo = image.convert("RGBA")
    # Linux scalable icons and the web loader both consume an SVG.
    svg = ('<svg xmlns="http://www.w3.org/2000/svg" xmlns:xlink="http://www.w3.org/1999/xlink" '
           'width="512" height="512" viewBox="0 0 512 512"><image width="512" height="512" '
           'xlink:href="data:image/png;base64,' + b64encode(original).decode("ascii") + '"/></svg>\n')
    write(BRANDING / "patchy-pro.svg", svg.encode("ascii"))
    sizes = (16, 24, 32, 48, 64, 128, 256, 512)
    images = {size: original if size == logo.width else png(logo, size) for size in sizes}
    ico_sizes = tuple(size for size in sizes if size <= 256)
    offset = 6 + 16 * len(ico_sizes)
    directory = bytearray(struct.pack("<HHH", 0, 1, len(ico_sizes)))
    for size in ico_sizes:
        data = images[size]
        directory += struct.pack("<BBBBHHII", size % 256, size % 256, 0, 0, 1, 32, len(data), offset)
        offset += len(data)
    write(ROOT / "src/app/patchy.ico", directory + b"".join(images[size] for size in ico_sizes))

    # PNG-backed ICNS entries, including the Retina ones (ic11 to ic14, and ic10). No
    # non-Retina 16 or 32 px entry: macOS 27 drew PNG ones (icp4, icp5) as noise and put
    # ARGB or classic ones on gray. Without them it scales down a larger entry.
    types = {"ic07": 128, "ic08": 256, "ic09": 512, "ic10": 1024,
             "ic11": 32, "ic12": 64, "ic13": 256, "ic14": 512}
    # Keep the PRO corner inside the tile and inset the complete artwork.
    mac = {size: png(logo, size, inset=True) for size in set(types.values())}
    chunks = b"".join(key.encode("ascii") + struct.pack(">I", len(mac[size]) + 8) + mac[size]
                      for key, size in types.items())
    write(ROOT / "packaging/macos/patchy.icns", b"icns" + struct.pack(">I", len(chunks) + 8) + chunks)
    for size in (16, 32, 48, 64, 128, 256, 512):
        write(ROOT / f"packaging/linux/icons/hicolor/{size}x{size}/apps/com.rtsoft.patchy.png", images[size])
    for size in (180, 192, 512):
        name = "apple-touch-icon.png" if size == 180 else f"patchy-{size}.png"
        write(WEB / name, images.get(size) or png(logo, size))


if __name__ == "__main__":
    main()
