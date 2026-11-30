from importlib.util import module_from_spec, spec_from_file_location
import json
from pathlib import Path
import unittest

import numpy as np
from PIL import Image

SCRIPT = Path(__file__).resolve().parents[1] / "art" / "build_ocean_worlds.py"
SPEC = spec_from_file_location("build_ocean_worlds", SCRIPT)
worlds = module_from_spec(SPEC)
SPEC.loader.exec_module(worlds)


class TestOceanWorlds(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.images = [worlds.render_world(index, 256, 128) for index in range(len(worlds.RECIPES))]

    def test_reproducible_rgba_sphere_maps(self):
        for index, pixels in enumerate(self.images):
            self.assertEqual(pixels.dtype, np.dtype("uint8"))
            self.assertEqual(pixels.shape, (128, 256, 4))
            np.testing.assert_array_equal(pixels, worlds.render_world(index, 256, 128))

    def test_baked_sources_match_the_import_manifest(self):
        receipt = json.loads((worlds.SOURCE / "manifest.json").read_text(encoding="utf-8"))
        self.assertEqual(receipt["generator_sha256"], worlds.file_hash(SCRIPT))
        self.assertEqual([variant["variant"] for variant in receipt["variants"]], list(range(len(worlds.RECIPES))))
        for variant in receipt["variants"]:
            path = worlds.SOURCE / variant["source"]
            self.assertEqual(worlds.file_hash(path), variant["sha256"])
            with Image.open(path) as source:
                self.assertEqual((source.size, source.mode), ((worlds.WIDTH, worlds.HEIGHT), "RGBA"))
                source.verify()

    def test_most_of_each_globe_is_ocean_and_coastlines_are_distinct(self):
        lat = np.pi * (0.5 - (np.arange(128) + 0.5) / 128)
        weights = np.cos(lat)[:, None]
        masks = [pixels[..., 3] >= 141 for pixels in self.images]
        for index, land in enumerate(masks):
            coverage = (land * weights).sum() / (256 * weights.sum())
            self.assertGreater(coverage, 0.15)
            self.assertLess(coverage, 0.36)
            for other in masks[index + 1:]:
                overlap = ((land & other) * weights).sum() / ((land | other) * weights).sum()
                self.assertLess(overlap, 0.45)

    def test_longitude_seam_is_continuous(self):
        for pixels in self.images:
            rgb = pixels[..., :3].astype("int16")
            seam = np.abs(rgb[:, 0] - rgb[:, -1]).mean()
            neighboring = np.abs(rgb[:, 1:] - rgb[:, :-1]).mean()
            self.assertLess(seam, neighboring * 3.0 + 1.0)


if __name__ == "__main__":
    unittest.main()
