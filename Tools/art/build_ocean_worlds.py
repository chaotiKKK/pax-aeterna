"""Bake the original Pax ocean geography into four reusable sphere textures.

The code samples every field in 3D unit-sphere coordinates. The mesh can reuse
UV0, with longitude wrapping at U=0/1 and latitude clamping at V=0/1.
RGB contains unlit base color in sRGB. Alpha is linear material roughness.
"""
import argparse
import hashlib
import json
from pathlib import Path

import numpy as np
from PIL import Image


PROJECT = Path(__file__).resolve().parents[2]
SOURCE = PROJECT / "Assets" / "Planets" / "OceanWorlds"
SCHEMA = "pax-ocean-worlds-v1"
WIDTH = 1024
HEIGHT = 512
# Each continental seed stores longitude, latitude, two tangent widths (degrees),
# tangent-axis rotation, and elevation weight. The noise bends its coastline.
RECIPES = (
    {"name": "Tidenbogen", "seed": 12950, "land": 0.24, "heat": 0.24, "water": (18, 49, 91),
     "seeds": ((-35, 28, 39, 31, -30, 1.10), (-7, -2, 15, 43, 18, .80),
               (89, -31, 40, 23, 24, .95), (120, 15, 19, 14, -28, .53),
               (-100, 57, 10, 15, 0, .62))},
    {"name": "Sturmarchipel", "seed": 31427, "land": 0.19, "heat": 0.10, "water": (19, 45, 71),
     "seeds": ((23, -24, 29, 31, 42, 1.02), (64, 15, 19, 14, -23, .90),
               (110, -8, 24, 16, 36, .84), (161, 34, 27, 18, 38, .81),
               (-128, 8, 16, 20, 24, .88), (-84, -31, 19, 31, -37, .80),
               (-47, 28, 13, 14, 49, .86), (-18, 53, 22, 18, 0, .88))},
    {"name": "Westplateau", "seed": 53003, "land": 0.29, "heat": 0.35, "water": (12, 48, 82),
     "seeds": ((-141, -10, 47, 34, 24, 1.15), (-114, 25, 37, 29, -28, 1.08),
               (-91, 49, 27, 24, -29, .90), (44, 3, 21, 28, 42, .85),
               (82, -25, 21, 17, -22, .64), (145, 55, 18, 28, 21, .60))},
    {"name": "Nordkluft", "seed": 81103, "land": 0.25, "heat": 0.00, "water": (23, 45, 89),
     "seeds": ((-3, -45, 38, 23, 20, 1.06), (52, -29, 27, 18, 18, .87),
               (49, 40, 43, 26, -32, 1.12), (99, 61, 37, 21, -12, 1.02),
               (141, -22, 18, 20, -25, .78), (-124, 24, 23, 16, 32, .71),
               (-62, 8, 14, 16, 36, .81))},
)


def unit_sphere(width, height):
    longitude = (2 * np.pi * ((np.arange(width, dtype=np.float32) + .5) / width - .5))[None, :]
    latitude = (np.pi * (.5 - (np.arange(height, dtype=np.float32) + .5) / height))[:, None]
    cos_lat = np.cos(latitude)
    sin_lat = np.sin(latitude)
    return (cos_lat * np.cos(longitude), cos_lat * np.sin(longitude),
            np.broadcast_to(sin_lat, (height, width))), cos_lat


def smooth(lo, hi, value):
    t = np.clip((value - lo) / (hi - lo), 0, 1)
    return t * t * (3 - 2 * t)


def noise_at(points, frequency, seed):
    """Trilinear value noise with quintic interpolation and no longitude seam."""
    coordinates = [axis * frequency for axis in points]
    lattice = [np.floor(axis).astype(np.int32) for axis in coordinates]
    blend = [axis - whole.astype(np.float32) for axis, whole in zip(coordinates, lattice)]
    blend = [t * t * t * (t * (t * 6 - 15) + 10) for t in blend]
    ix, iy, iz = (axis.astype(np.uint32) for axis in lattice)
    floor = np.zeros_like(coordinates[0], dtype=np.float32)
    for dx in (0, 1):
        for dy in (0, 1):
            for dz in (0, 1):
                hashed = ((ix + dx) * np.uint32(0x8da6b343) ^ (iy + dy) * np.uint32(0xd8163841)
                          ^ (iz + dz) * np.uint32(0xcb1ab31f) ^ np.uint32(seed))
                hashed ^= hashed >> 16
                hashed *= np.uint32(0x7feb352d)
                hashed ^= hashed >> 15
                hashed *= np.uint32(0x846ca68b)
                hashed ^= hashed >> 16
                value = (hashed & np.uint32(65535)).astype(np.float32) / 32767.5 - 1.
                (tx, ty, tz) = (blend[0] if dx else 1 - blend[0], blend[1] if dy else 1 - blend[1],
                                blend[2] if dz else 1 - blend[2])
                floor += tx * ty * tz * value
    return floor


def point_dot(points, vector):
    return sum(axis * amount for axis, amount in zip(points, vector))


def plate(points, lon, lat, wide, tall, angle, weight):
    lon, lat, wide, tall, angle = np.radians([lon, lat, wide, tall, angle]).astype(np.float32)
    # Project into the local tangent plane and suppress the antipodal copy.
    west = point_dot(points, (-np.sin(lon), np.cos(lon), 0))
    north = point_dot(points, (-np.sin(lat) * np.cos(lon), -np.sin(lat) * np.sin(lon), np.cos(lat)))
    facing = point_dot(points, (np.cos(lat) * np.cos(lon), np.cos(lat) * np.sin(lon), np.sin(lat)))
    u = np.cos(angle) * west + np.sin(angle) * north
    v = -np.sin(angle) * west + np.cos(angle) * north
    return weight * np.exp(-((u / np.sin(wide)) ** 2 + (v / np.sin(tall)) ** 2)) * smooth(0, .85, facing)


def sea_level(surface, area_weights, dry_fraction):
    values = surface.ravel()
    order = values.argsort()
    pixel_weights = np.broadcast_to(area_weights, surface.shape).ravel()[order]
    cumulative = np.cumsum(pixel_weights, dtype=np.float64)
    return values[order[np.searchsorted(cumulative, (1 - dry_fraction) * cumulative[-1])]]


def mix(a, b, t):
    a = np.asarray(a, dtype=np.float32)
    b = np.asarray(b, dtype=np.float32)
    return a + (b - a) * t[..., None]


def render_world(index, width=WIDTH, height=HEIGHT):
    if width != 2 * height or height < 16:
        raise ValueError("An equirectangular 2:1 image of at least 32x16 is required")
    recipe = RECIPES[index]
    seed = recipe["seed"]
    points, area_weights = unit_sphere(width, height)
    warp = tuple(axis + .12 * noise_at(points, 3.5, seed + 37 * (i + 1)) for i, axis in enumerate(points))
    length = np.sqrt(sum(axis ** 2 for axis in warp))
    warped = tuple(axis / length for axis in warp)
    masses = np.maximum.reduce([plate(warped, *continental_seed) for continental_seed in recipe["seeds"]])
    regional = noise_at(points, 4.5, seed + 211)
    bays = noise_at(warped, 13., seed + 227)
    details = noise_at(warped, 39., seed + 239)
    texture = noise_at(points, 110., seed + 263)
    terrain = masses + .24 * regional + .13 * bays + .059 * details + .020 * texture
    shore = terrain - sea_level(terrain, area_weights, recipe["land"])

    ocean = mix((7, 21, 46), recipe["water"], smooth(-.65, -.15, shore + .050 * bays))
    ocean = mix(ocean, (31, 117, 138), smooth(-.28, -.025, shore + .035 * regional))
    ocean = mix(ocean, (73, 158, 152), .67 * smooth(-.055, -.004, shore + .018 * details))

    moisture = .12 + .53 * noise_at(warped, 4., seed + 277) + .22 * regional + .11 * details
    cold = smooth(.59, .98, np.abs(points[2]) - recipe["heat"] + .12 * regional)
    highlands = smooth(.07, .42, shore + .10 * regional)
    ridges = (1 - np.abs(bays)) ** 3 * (.65 + .35 * details)
    wet = smooth(-.07, .23, moisture - highlands * .16)
    dry_land = mix((149, 119, 78), (124, 120, 72), smooth(-.28, .16, moisture))
    wet_land = mix((85, 111, 55), (41, 78, 50), smooth(.08, .55, moisture + .055 * texture))
    land = mix(dry_land, wet_land, wet)
    land = mix(land, (112, 115, 109), .84 * highlands * (.38 + .62 * ridges))
    snow = np.maximum(cold * .96, smooth(.63, .95, highlands * (.56 + .44 * ridges) + cold * .6))
    land = mix(land, (211, 224, 225), snow)
    land = mix(land, (170, 155, 113), .58 * (1 - smooth(0, .058, shore)) * (1 - cold))

    coast_mask = smooth(-.012, .012, shore)
    rgb = mix(ocean, land, coast_mask)
    rgb += (3.5 * texture + 2.5 * details)[..., None]
    roughness = ((.30 + .10 * smooth(-.09, .03, shore) + .025 * regional) * (1 - coast_mask)
                 + (.72 + .11 * highlands - .10 * snow) * coast_mask)
    rgba = np.concatenate([rgb, (255. * roughness)[..., None]], axis=-1)
    return np.rint(np.clip(rgba, 0, 255)).astype(np.uint8)


def file_hash(path):
    with path.open("rb") as source:
        return hashlib.file_digest(source, "sha256").hexdigest()


def bake(output):
    output.mkdir(parents=True, exist_ok=True)
    records = []
    for index, recipe in enumerate(RECIPES):
        name = f"T_PaxOceanWorld_{index:02d}"
        file = output / f"{name}.png"
        image = Image.fromarray(render_world(index))
        image.save(file, compress_level=7)
        records.append({"variant": index, "recipe": recipe["name"], "seed": recipe["seed"], "texture": name,
                        "source": file.name, "sha256": file_hash(file), "width": WIDTH, "height": HEIGHT})
    manifest = {"schema": SCHEMA, "provenance": "Original procedural Pax Aeterna artwork, no external images",
                "generator": Path(__file__).name, "generator_sha256": file_hash(Path(__file__)),
                "channels": "sRGB RGB base color, linear alpha roughness", "variants": records}
    (output / "manifest.json").write_text(json.dumps(manifest, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    return manifest


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", type=Path, default=SOURCE)
    arguments = parser.parse_args()
    for entry in bake(arguments.output)["variants"]:
        print(entry["texture"], entry["recipe"], entry["sha256"])
