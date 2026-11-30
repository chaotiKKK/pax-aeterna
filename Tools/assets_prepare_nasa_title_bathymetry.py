"""Prepare the coordinator-approved NASA bathymetry title correction; no engine."""
from pathlib import Path
import hashlib
import json
import urllib.request
from PIL import Image

PROJECT = Path(__file__).resolve().parents[1]
ROOT = PROJECT / "Assets/Title/NASA20261125"
URL = "https://assets.science.nasa.gov/content/dam/science/esd/eo/images/bmng/bmng-topography-bathymetry/july/world.topo.bathy.200407.3x5400x2700.jpg"
PAGE = "https://science.nasa.gov/earth/earth-observatory/blue-marble-next-generation/base-topography-bathymetry/"
EXPECTED_RECEIPT = "dc05862c2e3cf9c5a962d293e9f4b3a2f28e1629a04126374dfad9eef4a1fe69"


def sha(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()


def write(path, data):
    path.write_text(json.dumps(data, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")


def main():
    plan_file = ROOT / "surface-patch-plan.json"
    if plan_file.exists():
        plan = json.loads(plan_file.read_text(encoding="utf-8"))
        assert sha(ROOT / "manifest.json") == plan["source_manifest_sha256"]
        assert sha(plan["texture"]["file"]) == plan["texture"]["sha256"]
        print("PAX_NASA_SURFACE_INPUTS_ALREADY_PREPARED")
        return
    receipt = ROOT / "import-receipt.json"
    assert sha(receipt) == EXPECTED_RECEIPT, "Review changed runtime receipt before preparing correction"
    data = json.loads(receipt.read_text(encoding="utf-8"))
    for item in data["runtime_packages"]:
        assert sha(item["file"]) == item["sha256"], "Existing title package changed: " + item["package"]
    source = ROOT / "source/Earth_BMNG_Bathymetry_July2004_5400.jpg"
    if not source.exists():
        request = urllib.request.Request(URL, headers={"User-Agent": "PaxAeterna-NASA-asset-provenance/1.0"})
        with urllib.request.urlopen(request, timeout=60) as response, source.open("xb") as output:
            assert response.status == 200 and response.headers.get_content_type() == "image/jpeg"
            output.write(response.read())
    with Image.open(source) as image:
        assert image.size == (5400, 2700)
        target = ROOT / "prepared/textures/Earth_BMNG_Bathymetry_4096.png"
        converted = image.convert("RGB").resize((4096, 2048), Image.Resampling.LANCZOS)
        if not target.exists():
            converted.save(target)
        else:
            with Image.open(target) as existing:
                assert existing.size == converted.size and existing.tobytes() == converted.tobytes()
        # Record the actual public inputs; no painted or inferred ocean mask.
        samples = {"IndianOcean_60E_20S": image.getpixel((3600, 1650)), "Pacific_150W_20S": image.getpixel((450, 1650))}
    manifest_file = ROOT / "manifest.json"
    manifest = json.loads(manifest_file.read_text(encoding="utf-8"))
    old_manifest_sha = sha(manifest_file)
    assert not any(item["id"] == "EarthBathymetry" for item in manifest["sources"])
    manifest["sources"].append({"id": "EarthBathymetry", "file": source.name, "url": URL, "page": PAGE,
        "credit": "NASA Earth Observatory / Reto Stöckli; Blue Marble: Next Generation; MODIS; bathymetry GEBCO / IOC / IHO / BODC, 2003",
        "path": str(source), "size_bytes": source.stat().st_size, "sha256": sha(source), "dimensions": [5400, 2700]})
    manifest["runtime_earth_source"] = "EarthBathymetry"
    manifest["project_owned_dependencies"] = [{"package": "/Game/Pax/Textures/0fb34c6a35973baa/T_PaxPlanet_Clouds", "use": "Existing procedurally authored cloud opacity mask; unchanged"}]
    write(manifest_file, manifest)
    prepared_file = ROOT / "prepared/preparation-receipt.json"
    prepared = json.loads(prepared_file.read_text(encoding="utf-8"))
    assert prepared["source_manifest_sha256"] == old_manifest_sha
    for item in prepared["station"]["lods"] + [prepared["earth"]] + prepared["images"]:
        assert sha(item["file"]) == item["sha256"]
    prepared["source_manifest_sha256"] = sha(manifest_file)
    prepared["manifest_extension"] = {"previous_sha256": old_manifest_sha, "reason": "Additional official Earth color source; all prepared geometry and ISS texture bytes unchanged"}
    write(prepared_file, prepared)
    texture = {"file": str(target), "sha256": sha(target), "dimensions": [4096, 2048], "source_sha256": sha(source),
        "transformation": "5400x2700 to4096x2048 RGB, Pillow LANCZOS; NASA ocean colors retained without recoloring"}
    write(ROOT / "texture-preparation.json", texture)
    mask = PROJECT / "Content/Pax/Textures/0fb34c6a35973baa/T_PaxPlanet_Clouds.uasset"
    plan = {"schema": "pax-title-surface-patch-v1", "input_receipt_sha256": EXPECTED_RECEIPT,
        "source_manifest_sha256": sha(manifest_file), "preparation_receipt_sha256": sha(prepared_file),
        "texture": texture, "cloud_mask_package": manifest["project_owned_dependencies"][0]["package"],
        "cloud_mask_file": str(mask), "cloud_mask_sha256": sha(mask),
        "new_cloud_material": "/Game/Pax/TitleAssets/NASA20261125/Materials/M_Title_Clouds", "source_ocean_rgb_samples": samples}
    write(plan_file, plan)
    print(json.dumps({"prepared": True, "source_sha256": sha(source), "texture_sha256": sha(target), "samples": samples}))


if __name__ == "__main__":
    main()
