"""Read binary FBX mesh budgets without launching a DCC or modifying source assets."""
import argparse
import hashlib
import json
from pathlib import Path
import struct
import zlib


def inspect(path):
    data = Path(path).read_bytes()
    if not data.startswith(b"Kaydara FBX Binary"):
        raise ValueError("Expected binary FBX")
    version = struct.unpack_from("<I", data, 23)[0]
    header = "<QQQB" if version >= 7500 else "<IIIB"
    header_size = struct.calcsize(header)

    def prop(offset):
        kind = chr(data[offset]); offset += 1
        scalar = {"Y": "h", "C": "?", "I": "i", "F": "f", "D": "d", "L": "q"}
        if kind in scalar:
            fmt = "<" + scalar[kind]
            return struct.unpack_from(fmt, data, offset)[0], offset + struct.calcsize(fmt)
        if kind in "SR":
            size = struct.unpack_from("<I", data, offset)[0]; offset += 4
            value = data[offset:offset + size]
            return (value.decode("utf8", "replace") if kind == "S" else value), offset + size
        if kind in "fdlibc":
            count, encoding, size = struct.unpack_from("<III", data, offset); offset += 12
            value = data[offset:offset + size]
            if encoding:
                value = zlib.decompress(value)
            fmt = {"f": "f", "d": "d", "l": "q", "i": "i", "b": "?", "c": "?"}[kind]
            return struct.unpack("<" + str(count) + fmt, value), offset + size
        raise ValueError("Unknown FBX property " + kind)

    def node(offset):
        end, count, _, size = struct.unpack_from(header, data, offset)
        if not end:
            return None, offset + header_size
        offset += header_size
        name = data[offset:offset + size].decode(); offset += size
        props = []
        for _ in range(count):
            value, offset = prop(offset); props.append(value)
        children = []
        while offset < end - header_size:
            child, offset = node(offset)
            if child:
                children.append(child)
        return (name, props, children), end

    roots = []; offset = 27
    while offset < len(data):
        item, offset = node(offset)
        if item is None:
            break
        roots.append(item)
    geometries = {}; models = {}; connections = []; global_settings = {}

    def visit(item):
        name, props, children = item
        if name == "Geometry" and props[-1] == "Mesh":
            child = {c[0]: c for c in children}
            indices = child["PolygonVertexIndex"][1][0]
            triangles = 0; length = 0
            for index in indices:
                length += 1
                if index < 0:
                    triangles += length - 2; length = 0
            geometries[props[0]] = {
                "geometry_name": props[1].split("\x00")[0],
                "triangles": triangles,
                "vertices": len(child["Vertices"][1][0]) // 3,
                "uv_layers": sum(c[0] == "LayerElementUV" for c in children),
                "color_layers": sum(c[0] == "LayerElementColor" for c in children),
            }
        elif name == "Model" and props[-1] == "Mesh":
            models[props[0]] = props[1].split("\x00")[0]
        elif name == "C" and props[0] == "OO":
            connections.append((props[1], props[2]))
        elif name == "P" and props[0] in ("UnitScaleFactor", "OriginalUnitScaleFactor", "UpAxis", "UpAxisSign", "FrontAxis", "FrontAxisSign", "CoordAxis", "CoordAxisSign"):
            global_settings[props[0]] = props[-1]
        for child in children:
            visit(child)
    for item in roots:
        visit(item)
    for geometry, model in connections:
        if geometry in geometries and model in models:
            geometries[geometry]["name"] = models[model]
    meshes = sorted(geometries.values(), key=lambda item: item.get("name", item["geometry_name"]))
    return {"file": str(Path(path).resolve()), "sha256": hashlib.sha256(data).hexdigest(),
            "fbx_version": version, "global_settings": global_settings, "meshes": meshes}


def validate_folder(folder):
    assets = [inspect(p) for p in sorted(Path(folder).glob("*.fbx"))]
    errors = []
    for asset in assets:
        base = Path(asset["file"]).stem
        names = {m.get("name") for m in asset["meshes"]}
        if names != {base + "_LOD" + str(i) for i in range(3)}:
            errors.append(base + ": expected exactly LOD0, LOD1, LOD2")
        for mesh in asset["meshes"]:
            if mesh["uv_layers"] < 1:
                errors.append(mesh.get("name", base) + ": missing UV")
            if mesh.get("name", "").endswith("_LOD2") and base.startswith(("CRV", "CRL", "ARK")) and mesh["triangles"] > 5000:
                errors.append(mesh["name"] + ": " + str(mesh["triangles"]) + " triangles exceeds 5000")
    return {"schema": 1, "policy": "3LODs; UV0; ships LOD2<=5000", "passed": not errors,
            "errors": errors, "assets": assets}


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("folder")
    parser.add_argument("--output", required=True)
    args = parser.parse_args()
    result = validate_folder(args.folder)
    Path(args.output).parent.mkdir(parents=True, exist_ok=True)
    Path(args.output).write_text(json.dumps(result, indent=2), encoding="utf8")
    print(json.dumps({"passed": result["passed"], "errors": result["errors"], "assets": len(result["assets"])}))
    raise SystemExit(0 if result["passed"] else 1)
