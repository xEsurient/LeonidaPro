import sys
import unittest
import zlib
from pathlib import Path

TOOLS = Path(__file__).resolve().parents[2] / "tools"
sys.path.insert(0, str(TOOLS))

import embed_images  # noqa: E402

PALETTE = embed_images.PALETTE


def shown(data):
    """The RGB pixels that the menu makes of it."""
    return b"".join(data[number * 3 : number * 3 + 3] for number in data[PALETTE:])


class EmbedImages(unittest.TestCase):
    def test_keeps_a_picture_with_few_colours_as_it_is(self):
        rgb = bytes([255, 0, 0, 0, 255, 0, 0, 0, 255, 10, 20, 30])
        data = embed_images.with_palette(2, 2, rgb)
        self.assertEqual(len(data), PALETTE + 4)
        self.assertEqual(shown(data), rgb)

    def test_keeps_the_colours_of_a_sky(self):
        size = 64
        rgb = bytes(part for y in range(size) for x in range(size) for part in (x * 4, y * 4, 128))
        result = shown(embed_images.with_palette(size, size, rgb))
        for part in range(3):
            before, after = sum(rgb[part::3]), sum(result[part::3])
            self.assertLess(abs(before - after) / (size * size), 1)
        self.assertLess(max(abs(a - b) for a, b in zip(rgb, result)), 32)

    def test_packs_only_the_pixels(self):
        data = bytes(range(256)) * 3 + bytes([7, 7, 7, 8] * 3000)
        packed = embed_images.packed(data)
        self.assertLess(len(packed), PALETTE + 100)
        self.assertEqual(packed[:PALETTE], data[:PALETTE])
        self.assertEqual(zlib.decompress(packed[PALETTE:], -embed_images.WINDOW_BITS), data[PALETTE:])

    def test_stores_pictures_one_after_the_other(self):
        assets = TOOLS.parents[1] / "menu/assets"
        one, other = assets / "map/footer.png", assets / "wetlands/footer.png"
        data, places = embed_images.stored([one, other])
        self.assertEqual(list(places), [one, other])
        self.assertEqual(places[one][0], 0)
        self.assertEqual(places[other][0], places[one][1])
        self.assertEqual(len(data), places[one][1] + places[other][1])
        self.assertEqual(places[one][2:], (806, 76))


if __name__ == "__main__":
    unittest.main()
