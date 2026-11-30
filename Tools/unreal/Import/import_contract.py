"""Engine-independent FBX/PNG validation and safe import transaction ordering."""
from pathlib import Path
import hashlib
import struct
import zlib

TEXTURE_NAMES = (
    "T_PaxHull_BaseColor", "T_PaxHull_Normal", "T_PaxHull_ORM",
    "T_PaxPlanet_Rock_BaseColor", "T_PaxPlanet_Rock_ORM",
    "T_PaxPlanet_Ocean_BaseColor", "T_PaxPlanet_Ocean_ORM",
    "T_PaxPlanet_Gas_BaseColor", "T_PaxPlanet_Gas_ORM",
    "T_PaxPlanet_Clouds",
)


class ImportValidationError(RuntimeError):
    pass


def sha256(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()


def inspect_fbx(path, expected_name):
    """Parse actual binary FBX geometry/arrays, not just names or an extension."""
    data = Path(path).read_bytes()
    if not data.startswith(b"Kaydara FBX Binary  \x00\x1a\x00") or len(data) < 40:
        raise ImportValidationError("Invalid binary FBX: {}".format(path))
    wide = struct.unpack_from("<I", data, 23)[0] >= 7500
    header_format, header_size = ("<QQQB", 25) if wide else ("<IIIB", 13)
    geometries, models, connections = {}, {}, []

    def prop(offset):
        tag = chr(data[offset])
        offset += 1
        scalars = {"Y": ("<h", 2), "C": ("<?", 1), "I": ("<i", 4),
                   "F": ("<f", 4), "D": ("<d", 8), "L": ("<q", 8)}
        if tag in scalars:
            fmt, size = scalars[tag]
            return struct.unpack_from(fmt, data, offset)[0], offset + size
        if tag in "SR":
            length = struct.unpack_from("<I", data, offset)[0]
            offset += 4
            value = data[offset:offset + length]
            if len(value) != length:
                raise ImportValidationError("Truncated FBX string")
            return (value.decode("utf8", errors="replace") if tag == "S" else value), offset + length
        if tag in "fdilbc":
            count, encoding, length = struct.unpack_from("<III", data, offset)
            offset += 12
            raw = data[offset:offset + length]
            if len(raw) != length or encoding not in (0, 1):
                raise ImportValidationError("Truncated or unsupported FBX array")
            raw = zlib.decompress(raw) if encoding else raw
            size = {"f": 4, "d": 8, "i": 4, "l": 8, "b": 1, "c": 1}[tag]
            if len(raw) != count * size:
                raise ImportValidationError("Invalid FBX array size")
            return (tag, count, raw), offset + length
        raise ImportValidationError("Unsupported FBX property: " + tag)

    def node(offset, limit):
        if offset + header_size > limit:
            raise ImportValidationError("Truncated FBX node")
        end, count, props_length, name_length = struct.unpack_from(header_format, data, offset)
        if end == 0:
            return None, offset + header_size
        if end > limit or end <= offset or count > 1000000:
            raise ImportValidationError("Invalid FBX node boundary")
        offset += header_size
        name = data[offset:offset + name_length].decode("utf8")
        offset += name_length
        prop_end = offset + props_length
        if prop_end > end:
            raise ImportValidationError("Invalid FBX property boundary")
        props = []
        for _ in range(count):
            value, offset = prop(offset)
            props.append(value)
        if offset != prop_end:
            raise ImportValidationError("Invalid FBX property length")
        children = []
        while offset < end:
            child, offset = node(offset, end)
            if child is None:
                break
            children.append(child)
        result = (name, props, children)
        if name == "Geometry" and len(props) >= 3 and props[2] == "Mesh":
            geometries[props[0]] = result
        if name == "Model" and len(props) >= 3 and props[2] == "Mesh":
            models[props[0]] = props[1].split("\x00")[0].removeprefix("Model::")
        if name == "C" and len(props) >= 3 and props[0] == "OO":
            connections.append((props[1], props[2]))
        return result, end

    try:
        offset = 27
        while offset + header_size <= len(data):
            result, offset = node(offset, len(data))
            if result is None:
                break
        named_geometries = {models[target]: geometries[source] for source, target in connections
                            if source in geometries and target in models}
        lods = []
        for lod in range(3):
            key = "{}_LOD{}".format(expected_name, lod)
            if key not in named_geometries:
                raise ImportValidationError("{} missing {}".format(path, key))
            children = named_geometries[key][2]
            values = {name: props for name, props, _ in children}
            vertices = values["Vertices"][0]
            indices = values["PolygonVertexIndex"][0]
            triangles, polygon_vertices = 0, 0
            for (index,) in struct.iter_unpack("<i", indices[2]):
                polygon_vertices += 1
                if index < 0:
                    triangles += polygon_vertices - 2
                    polygon_vertices = 0
            has_uv = any(name == "LayerElementUV" for name, _, _ in children)
            if vertices[1] < 9 or triangles < 1 or polygon_vertices or not has_uv:
                raise ImportValidationError("Invalid geometry or missing UVs in " + key)
            lods.append(dict(lod=lod, triangles=triangles, vertices=vertices[1] // 3,
                             uv=has_uv, vertex_color=any(n == "LayerElementColor" for n, _, _ in children)))
        return lods
    except (KeyError, IndexError, struct.error, zlib.error, UnicodeDecodeError) as error:
        raise ImportValidationError("Malformed FBX {}: {}".format(path, error)) from error


def inspect_png(path):
    data = Path(path).read_bytes()
    if not data.startswith(b"\x89PNG\r\n\x1a\n"):
        raise ImportValidationError("Invalid PNG: {}".format(path))
    offset, size, ended = 8, None, False
    while offset + 12 <= len(data):
        length = struct.unpack_from(">I", data, offset)[0]
        tag = data[offset + 4:offset + 8]
        payload = data[offset + 8:offset + 8 + length]
        crc_offset = offset + 8 + length
        if crc_offset + 4 > len(data):
            raise ImportValidationError("Truncated PNG: {}".format(path))
        crc = struct.unpack_from(">I", data, crc_offset)[0]
        if zlib.crc32(tag + payload) & 0xffffffff != crc:
            raise ImportValidationError("PNG CRC mismatch: {}".format(path))
        if tag == b"IHDR":
            size = struct.unpack_from(">II", payload)
        if tag == b"IEND":
            ended = True
            break
        offset = crc_offset + 4
    if not ended or size != (2048, 2048):
        raise ImportValidationError("Expected complete 2048x2048 PNG: {}".format(path))
    return size


def preflight_sources(source_root, groups):
    root = Path(source_root)
    records, failures = [], []
    for names, destination, materials, collision in groups:
        for name in names:
            path = root / (name + ".fbx")
            try:
                lods = inspect_fbx(path, name)
                if name.startswith(("CRV_", "CRL_", "ARK_")) and lods[2]["triangles"] > 5000:
                    raise ImportValidationError("{} LOD2 exceeds 5000 triangles".format(name))
                records.append(dict(kind="mesh", name=name, source=str(path),
                                    destination=destination + "/" + name, materials=materials,
                                    collision=collision, lods=lods, sha256=sha256(path)))
            except (OSError, ImportValidationError) as error:
                failures.append(str(error))
    texture_names = list(TEXTURE_NAMES)
    if (root / "Textures/T_PaxPlanet_Normal.png").is_file():
        texture_names.append("T_PaxPlanet_Normal")
    for name in texture_names:
        path = root / "Textures" / (name + ".png")
        try:
            inspect_png(path)
            digest = sha256(path)
            records.append(dict(kind="texture", name=name, source=str(path),
                                destination="/Game/Pax/Textures/{}/{}".format(digest[:16], name), sha256=digest))
        except (OSError, ImportValidationError) as error:
            failures.append(str(error))
    if failures:
        raise ImportValidationError("Source preflight failed before asset writes:\n" + "\n".join(failures))
    return records


def run_transaction(records, backend):
    """Validate every staged asset and snapshot all originals before promotion."""
    staged = [(record, backend.stage(record)) for record in records]
    for record, stage in staged:
        backend.validate(record, stage)
    backups = [(record, stage, backend.snapshot(record)) for record, stage in staged]
    touched = []
    try:
        for record, stage, snapshot in backups:
            touched.append((record, snapshot))  # Include partially failed writes.
            backend.promote(record, stage)
        for record, _, _ in backups:
            backend.validate_canonical(record)
    except Exception as original:
        errors = []
        for record, snapshot in reversed(touched):
            try:
                backend.restore(record, snapshot)
            except Exception as rollback_error:
                errors.append("{}: {}".format(record["name"], rollback_error))
        if errors:
            raise RuntimeError("Promotion failed: {}; rollback needs recovery: {}".format(original, "; ".join(errors))) from original
        raise
    return [record["destination"] for record, _, _ in backups]
