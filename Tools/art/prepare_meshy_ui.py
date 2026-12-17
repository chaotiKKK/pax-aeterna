"""Prepare the five original Pax Meshy images for a scalable Slate skin."""

import argparse
import hashlib
import json
from pathlib import Path

from PIL import Image, ImageDraw, ImageFilter, ImageOps


PLATES = {
    'button-face': 'T_MeshyButtonFace',
    'panel-frame': 'T_MeshyPanelFrame',
}
ICON_PAGES = {
    'navigation-icons': ('T_MeshyNavGlyphs', 0.130, 0.128, 0.247, 0.249, 0.107, 0.110, 150),
    'command-icons': ('T_MeshyCommandGlyphs', 0.212, 0.222, 0.183, 0.185, 0.072, 0.073, 91),
}


def sha256(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def plate(source):
    alpha = source.getchannel('A')
    signal = alpha.point(lambda pixel: 255 if pixel > 150 else 0)
    center = (source.width // 2, source.height // 2)
    if signal.getpixel(center) != 255:
        raise ValueError('The main console plate must cover its center.')
    ImageDraw.floodfill(signal, center, 127)
    component = signal.point(lambda pixel: 255 if pixel == 127 else 0)
    bounds = component.getbbox()
    if not bounds or min(bounds[2] - bounds[0], bounds[3] - bounds[1]) < source.width * 0.75:
        raise ValueError('The console plate does not occupy its expected region.')
    source.putalpha(Image.composite(alpha, Image.new('L', source.size), component.filter(ImageFilter.MaxFilter(5))))
    return source.crop(bounds).resize((256, 256), Image.Resampling.LANCZOS)


def glyph_page(source, layout):
    _, first_x, first_y, step_x, step_y, half_x, half_y, threshold = layout
    page = Image.new('RGBA', (512, 512), (255, 255, 255, 0))
    populated = []
    for cell in range(16):
        row, column = divmod(cell, 4)
        x = first_x + column * step_x
        y = first_y + row * step_y
        tile = source.crop((round((x - half_x) * source.width), round((y - half_y) * source.height),
                            round((x + half_x) * source.width), round((y + half_y) * source.height)))
        lightness = ImageOps.grayscale(tile.convert('RGB'))
        # Ignore the grid bezel and retain the precise luminance silhouette.
        mask = lightness.point(lambda pixel: max(0, min(255, round((pixel - threshold) * 255 / (235 - threshold)))))
        mask = Image.composite(mask, Image.new('L', tile.size), tile.getchannel('A'))
        bounds = mask.point(lambda pixel: 255 if pixel > 80 else 0).getbbox()
        if not bounds:
            continue
        clipped = mask.crop(bounds)
        if clipped.width < 18 or clipped.height < 18:
            continue
        scaled = ImageOps.contain(clipped, (94, 94), Image.Resampling.LANCZOS)
        glyph = Image.new('RGBA', scaled.size, (255, 255, 255, 0))
        glyph.putalpha(scaled)
        page.paste(glyph, (column * 128 + (128 - scaled.width) // 2,
                           row * 128 + (128 - scaled.height) // 2))
        populated.append(cell)
    return page, populated


def background(source):
    quiet_area = source.crop((round(source.width * .12), round(source.height * .12),
                              round(source.width * .87), round(source.height * .86)))
    layer = Image.new('RGBA', quiet_area.size, (16, 24, 32, 255))
    layer.alpha_composite(quiet_area)
    return ImageOps.fit(layer, (1024, 512), Image.Resampling.LANCZOS)


def prepare(source_dir, output_dir):
    entries = json.loads((source_dir / 'Downloads.json').read_text(encoding='utf-8'))
    roles = {entry['role']: entry for entry in entries}
    expected = set(PLATES) | set(ICON_PAGES) | {'menu-background'}
    if len(entries) != len(expected) or set(roles) != expected:
        raise ValueError('The input manifest must enumerate the five Meshy originals once each.')
    checked = {}
    for role, entry in roles.items():
        file_name = entry['name']
        if Path(file_name).name != file_name or file_name != role + '.png':
            raise ValueError(f'Unexpected file name for {role}')
        file = source_dir / file_name
        if sha256(file) != entry['sha256']:
            raise ValueError(f'The original {role} image has changed.')
        with Image.open(file) as original:
            checked[role] = original.convert('RGBA')
    output_dir.mkdir(parents=True, exist_ok=False)
    result = []
    for role, source in checked.items():
        populated = []
        if role in PLATES:
            asset = PLATES[role]
            image = plate(source)
        elif role in ICON_PAGES:
            layout = ICON_PAGES[role]
            asset = layout[0]
            image, populated = glyph_page(source, layout)
        else:
            asset = 'T_MeshyMenuBackground'
            image = background(source)
        output = output_dir / (asset + '.png')
        image.save(output)
        result.append({'role': role, 'asset': asset, 'sourceTaskId': roles[role]['id'],
                       'sourceSha256': roles[role]['sha256'], 'file': output.name,
                       'sha256': sha256(output), 'size': list(image.size),
                       'populatedCells': populated})
    receipt = {'schema': 1, 'source': 'Meshy AI / Nano Banana Pro', 'credits': 45, 'textures': result}
    (output_dir / 'ui-source-receipt.json').write_text(json.dumps(receipt, indent=2) + '\n', encoding='utf-8')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--source-dir', type=Path, required=True)
    parser.add_argument('--output-dir', type=Path, required=True)
    args = parser.parse_args()
    prepare(args.source_dir, args.output_dir)
