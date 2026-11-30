"""Download and statically inventory the explicitly approved NASA title sources.

No engine or Blender process is started. Existing source bytes are never replaced.
"""
from pathlib import Path
import hashlib
import json
import struct
import urllib.request
from PIL import Image

ROOT = Path(__file__).resolve().parents[1] / "Assets/Title/NASA20261125"
SOURCES = [
    {"id": "ISS", "file": "ISS_NASA_VTAD.glb", "url": "https://assets.science.nasa.gov/content/dam/science/psd/solar/2023/09/i/ISS_stationary.glb", "page": "https://science.nasa.gov/resource/international-space-station-3d-model/", "credit": "NASA Visualization Technology Applications and Development (VTAD)"},
    {"id": "Earth", "file": "Earth_BMNG_July2004_5400.jpg", "url": "https://assets.science.nasa.gov/content/dam/science/esd/eo/images/bmng/bmng-topography/july/world.topo.200407.3x5400x2700.jpg", "page": "https://science.nasa.gov/earth/earth-observatory/blue-marble-next-generation/base-topography/", "credit": "NASA Earth Observatory / Blue Marble: Next Generation; MODIS data"},
    {"id": "EarthBathymetry", "file": "Earth_BMNG_Bathymetry_July2004_5400.jpg", "url": "https://assets.science.nasa.gov/content/dam/science/esd/eo/images/bmng/bmng-topography-bathymetry/july/world.topo.bathy.200407.3x5400x2700.jpg", "page": "https://science.nasa.gov/earth/earth-observatory/blue-marble-next-generation/base-topography-bathymetry/", "credit": "NASA Earth Observatory / Reto Stöckli; Blue Marble: Next Generation; MODIS; bathymetry GEBCO / IOC / IHO / BODC, 2003"},
]


def digest(path):
    with Path(path).open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def main():
    ROOT.mkdir(parents=True, exist_ok=True)
    records = []
    for entry in SOURCES:
        path = ROOT / "source" / entry["file"]
        path.parent.mkdir(exist_ok=True)
        if not path.exists():
            request = urllib.request.Request(entry["url"], headers={"User-Agent": "PaxAeterna-NASA-asset-provenance/1.0"})
            with urllib.request.urlopen(request, timeout=120) as response, path.open("xb") as output:
                while block := response.read(1024 * 1024):
                    output.write(block)
        record = dict(entry, path=str(path), size_bytes=path.stat().st_size, sha256=digest(path))
        if path.suffix == ".glb":
            data = path.read_bytes()
            magic, version, length = struct.unpack_from("<4sII", data)
            assert magic == b"glTF" and version == 2 and length == len(data)
            size, kind = struct.unpack_from("<II", data, 12)
            assert kind == 0x4E4F534A
            document = json.loads(data[20:20 + size])
            triangles = sum(document["accessors"][p["indices"]]["count"] // 3 for mesh in document.get("meshes", []) for p in mesh.get("primitives", []) if "indices" in p)
            record["gltf"] = {"asset": document["asset"], "meshes": len(document.get("meshes", [])), "materials": len(document.get("materials", [])), "images": len(document.get("images", [])), "skins": len(document.get("skins", [])), "animations": len(document.get("animations", [])), "unique_mesh_triangles": triangles}
            (ROOT / "source" / "ISS-gltf-metadata.json").write_text(json.dumps(record["gltf"], indent=2) + "\n", encoding="utf-8")
        else:
            with Image.open(path) as image:
                record["dimensions"] = list(image.size)
                assert image.size == (5400, 2700)
        records.append(record)
        print(json.dumps(record), flush=True)
    manifest = {
        "schema": "pax-public-title-nasa-source-v1", "canonical_root": "/Game/Pax/TitleAssets/NASA20261125",
        "public_redistribution_review": "Official NASA-published model credited to NASA VTAD, and NASA Earth Observatory map. No locally restricted UserAssets are inputs.",
        "license": {"label": "NASA media usage guidelines; United States government-produced media", "source": "https://www.nasa.gov/nasa-brand-center/images-and-media/", "short_quote": "NASA content used in a factual manner that does not imply endorsement may be used without needing explicit permission.", "credit_required": True, "conditions": ["Credit NASA and original data producers.", "No NASA endorsement, partnership, or sponsorship is implied.", "NASA identifiers are not used as game branding.", "Check source model texture inventory for separately identified third-party copyright before admission."], "additional_source": "https://raw.githubusercontent.com/nasa/NASA-3D-Resources/master/README.md"},
        "sources": records, "preparation_receipt": "prepared/preparation-receipt.json",
        "runtime_earth_source": "EarthBathymetry",
        "project_owned_dependencies": [{"package": "/Game/Pax/Textures/0fb34c6a35973baa/T_PaxPlanet_Clouds", "use": "Existing procedurally authored cloud opacity mask; unchanged"}],
        "scope": "Downloaded-source integrity and metadata only; not Blender, Unreal import, runtime rendering, or visual acceptance.",
    }
    destination = ROOT / "manifest.json"
    if destination.exists():
        assert json.loads(destination.read_text(encoding="utf-8")) == manifest, "Existing manifest differs; use a new source package version"
    else:
        destination.write_text(json.dumps(manifest, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    source = next(item for item in records if item["id"] == "EarthBathymetry")
    target = ROOT / "prepared/textures/Earth_BMNG_Bathymetry_4096.png"
    target.parent.mkdir(parents=True, exist_ok=True)
    with Image.open(source["path"]) as image:
        converted = image.convert("RGB").resize((4096, 2048), Image.Resampling.LANCZOS)
        if not target.exists():
            converted.save(target)
        else:
            with Image.open(target) as existing:
                assert existing.size == converted.size and existing.tobytes() == converted.tobytes()
    plan = {"file": str(target), "sha256": digest(target), "dimensions": [4096, 2048], "source_sha256": source["sha256"],
            "transformation": "5400x2700 to4096x2048 RGB, Pillow LANCZOS; NASA ocean colors retained without recoloring"}
    (ROOT / "texture-preparation.json").write_text(json.dumps(plan, indent=2) + "\n", encoding="utf-8")


if __name__ == "__main__":
    main()
