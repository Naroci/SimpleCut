"""Verify exported files independently of the production writers."""
import base64
import json
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
from xml.etree import ElementTree
import zipfile


def check_3mf(path):
    with zipfile.ZipFile(path) as archive:
        assert archive.testzip() is None
        relations = ElementTree.fromstring(archive.read("_rels/.rels"))
        model = ElementTree.fromstring(archive.read(relations[0].attrib["Target"].lstrip("/")))
        types = ElementTree.fromstring(archive.read("[Content_Types].xml"))
        assert any(entry.get("Extension") == "model" for entry in types)
    assert model.get("unit") == "millimeter"
    objects = model.findall("{*}resources/{*}object")
    assert [part.get("name") for part in objects] == ["Quad", "Tip"]
    assert [item.get("objectid") for item in model.findall("{*}build/{*}item")] == [o.get("id") for o in objects]
    palette = model.find("{*}resources/{*}basematerials")
    for part, count, color in zip(objects, [2, 1], ["#4080C0", "#FF0000"]):
        assert part.get("pid") == palette.get("id")
        assert palette[int(part.attrib["pindex"])].get("displaycolor") == color
        vertices = part.findall("{*}mesh/{*}vertices/{*}vertex")
        triangles = part.findall("{*}mesh/{*}triangles/{*}triangle")
        assert len(vertices) == count + 2 and len(triangles) == count
        used = {int(t.attrib[key]) for t in triangles for key in ("v1", "v2", "v3")}
        assert used == set(range(len(vertices)))


def check_ply(path):
    header, body = path.read_bytes().split(b"end_header\n", 1)
    assert b"element vertex 7\n" in header and b"element face 2\n" in header
    vertex = struct.Struct("<6f3B")
    records = list(vertex.iter_unpack(body[:7 * vertex.size]))
    assert [r[-3:] for r in records] == [(64, 128, 192)] * 4 + [(255, 0, 0)] * 3
    assert records[-1][:3] == (3, 4, 6)
    faces = struct.unpack("<B4IB3I", body[7 * vertex.size:])
    assert faces == (4, 0, 1, 2, 3, 3, 4, 5, 6)


def check_gltf(path):
    if path.suffix == ".glb":
        data = path.read_bytes()
        magic, version, length, chunk_length, chunk_type = struct.unpack_from("<4sIII4s", data)
        assert (magic, version, length, chunk_type) == (b"glTF", 2, len(data), b"JSON")
        scene = json.loads(data[20:20 + chunk_length])
        bin_size, bin_type = struct.unpack_from("<I4s", data, 20 + chunk_length)
        assert bin_type == b"BIN\x00" and bin_size == len(data) - 28 - chunk_length
        geometry = data[28 + chunk_length:]
    else:
        scene = json.loads(path.read_bytes())
        buffer, = scene["buffers"]
        encoding, payload = buffer["uri"].split(",")
        geometry = base64.b64decode(payload, validate=True)
        assert encoding.endswith(";base64") and len(geometry) == buffer["byteLength"]
    for a in scene["accessors"]:
        if a["type"] == "VEC3":
            view = scene["bufferViews"][a["bufferView"]]
            start = view.get("byteOffset", 0) + a.get("byteOffset", 0)
            values = list(struct.iter_unpack("<3f", geometry[start:start + a["count"] * 12]))
            assert a["min"] == list(map(min, zip(*values)))
            assert a["max"] == list(map(max, zip(*values)))
    assert scene["asset"]["version"] == "2.0"
    meshes = scene["meshes"]
    assert len(meshes) == 2
    assert [scene["accessors"][m["primitives"][0]["indices"]]["count"] for m in meshes] == [6, 3]


if __name__ == "__main__":
    fixture, *blender = sys.argv[1:]
    with tempfile.TemporaryDirectory() as temp:
        directory = Path(temp)
        env = dict(os.environ, SIMPLECUT_BLENDER=blender[0]) if blender else None
        subprocess.run([fixture, temp] + (["--blend"] if blender else []), env=env, check=True)
        check_ply(directory / "Modell.ply")
        check_3mf(directory / "Modell.3mf")
        check_gltf(directory / "Modell.gltf")
        check_gltf(directory / "Modell.glb")
        assert (directory / "Modell.fbx").read_bytes().startswith(b"Kaydara FBX Binary")
        if blender:
            script = Path(__file__).with_name("check_blender_exports.py")
            subprocess.run([*blender, "--background", "--factory-startup", "--disable-autoexec",
                            "--python-exit-code", "1", "--python", str(script), "--", temp], check=True)
