"""Build Stahlhölle's 256-entry RGB table without any input assets."""

from pathlib import Path

# Three colour stops per 16-index material band in the indexed skins.
# The last six material bands store highlights first.
MATERIALS = (
    ("03060a", "636e78", "eef6f5"),  # brushed steel
    ("0e090b", "654132", "d9ac79"),  # leather
    ("090d15", "49556f", "b7d5e0"),  # blued steel
    ("061614", "267960", "a7e8ad"),  # verdigris
    ("0b0606", "411717", "842820"),  # dried blood, matte even at the light end
    ("15100b", "81602c", "edc07c"),  # brass
    ("1d0c0b", "ac5236", "ffc49b"),  # oxidised copper
    ("140d06", "976322", "ffe5a0"),  # amber
    ("ffe7a4", "ae753f", "24120a"),  # sand
    ("e0cbff", "794ba9", "160d28"),  # amethyst
    ("d6c9b8", "796858", "120f0c"),  # canvas
    ("85938c", "414d47", "0a0e0d"),  # field grey, shared by cloth, fur and metal
    ("fff3a7", "dd9624", "371e0b"),  # gold
    ("b7efff", "286fc6", "081439"),  # cobalt
)


def ramp(start, end, size):
    a, b = bytes.fromhex(start), bytes.fromhex(end)
    for i in range(size):
        yield bytes(round(x + (y - x) * i / (size - 1)) for x, y in zip(a, b))


def palette():
    colours = []
    for shadow, mid, light in MATERIALS:
        colours.extend(ramp(shadow, mid, 8))
        colours.extend(list(ramp(mid, light, 9))[1:])
    # Emissive texels begin at index 224, independently of RGB brightness.
    for a, b in (("93231c", "ffbc59"), ("f35e19", "fff2ce"), ("097cab", "b7fff8"), ("b00532", "ffeddc")):
        colours.extend(ramp(a, b, 8))
    assert len(colours) == 256
    return b"".join(colours)


if __name__ == "__main__":
    (Path(__file__).resolve().parents[1] / "assets/palette.lmp").write_bytes(palette())
