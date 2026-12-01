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


def write_scene_fixtures(directory):
    points = struct.pack("<9f", 0, 0, 0, 1, 0, 0, 0, 1, 0)
    (directory / "positions.bin").write_bytes(points)
    scene = {
        "asset": {"version": "2.0"}, "scene": 0, "scenes": [{"nodes": [0, 1]}],
        "nodes": [{"name": "Links", "mesh": 0}, {"name": "Rechts", "mesh": 0,
                  "translation": [2, 0, 0], "scale": [-1, 1, 1]}],
        "buffers": [{"uri": "positions.bin", "byteLength": len(points)}],
        "bufferViews": [{"buffer": 0, "byteOffset": 0, "byteLength": len(points)}],
        "accessors": [{"bufferView": 0, "componentType": 5126, "count": 3, "type": "VEC3",
                       "min": [0, 0, 0], "max": [1, 1, 0]}],
        "meshes": [{"primitives": [{"attributes": {"POSITION": 0}, "mode": 4}]}],
    }
    (directory / "Instanzen.gltf").write_text(json.dumps(scene))
    with zipfile.ZipFile(directory / "Modell.3mf") as source, zipfile.ZipFile(directory / "Baugruppe.3mf", "w") as fixture:
        for name in source.namelist():
            if not name.endswith(".model"):
                fixture.writestr(name, source.read(name))
                continue
            fixture.writestr(name, """<model xmlns="http://schemas.microsoft.com/3dmanufacturing/core/2015/02" unit="inch">
              <resources><object id="1" name="Platte" type="model"><mesh><vertices>
              <vertex x="0" y="0" z="0"/><vertex x="1" y="0" z="0"/><vertex x="0" y="1" z="0"/>
              </vertices><triangles><triangle v1="0" v2="1" v3="2"/></triangles></mesh></object>
              <object id="2" type="model"><components><component objectid="1"/>
              <component objectid="1" transform="1 0 0 0 1 0 0 0 1 2 0 0"/></components></object></resources>
              <build><item objectid="2"/></build></model>""")

    # A production package can reuse resource IDs in different model parts.
    core = "http://schemas.microsoft.com/3dmanufacturing/core/2015/02"
    production = "http://schemas.microsoft.com/3dmanufacturing/production/2015/06"
    with zipfile.ZipFile(directory / "Baugruppe.3mf") as source, zipfile.ZipFile(directory / "Production.3mf", "w") as package:
        for name in source.namelist():
            if not name.endswith(".model"):
                package.writestr(name, source.read(name))
                continue
            package.writestr(name, f'''<model xmlns="{core}" xmlns:p="{production}" unit="inch">
              <resources><object id="1"><components><component objectid="1" p:path="/3D/Objects/body.model"
              transform="1 0 0 0 1 0 0 0 1 2 0 0"/></components></object></resources>
              <build><item objectid="1"/><item objectid="1" p:path="/3D/Objects/body.model"/></build></model>''')
            package.writestr("3D/Objects/body.model", f'''<model xmlns="{core}" unit="millimeter"><resources>
              <object id="1" name="Plate"><mesh><vertices><vertex x="0" y="0" z="0"/>
              <vertex x="1" y="0" z="0"/><vertex x="0" y="1" z="0"/></vertices><triangles>
              <triangle v1="0" v2="1" v3="2"/></triangles></mesh></object></resources><build/></model>''')

def write_meshopt_fixture(directory):
    # Encoded with meshoptimizer 1.3. One XY triangle with quantized +Z normals.
    streams = [
        bytes.fromhex("a1fafaea00080700ca0000000800ca0000ca00000000000000000000000000890000008900000089000000"),
        bytes.fromhex("a1aa0000000000000000000000000000000000000000007f0000"),
        bytes.fromhex("e1f0007687566778a9866589689801690000"),
    ]
    payload = bytearray()
    views = []
    for stream, stride, mode, filt in zip(streams, (12, 4, 2), ("ATTRIBUTES", "ATTRIBUTES", "TRIANGLES"),
                                        ("EXPONENTIAL", "NONE", "NONE")):
        payload.extend(bytes(-len(payload) % 4))
        ext = dict(buffer=0, byteOffset=len(payload), byteLength=len(stream), count=3,
                   byteStride=stride, mode=mode, filter=filt)
        view = dict(buffer=1, byteOffset=sum(v["byteLength"] for v in views), byteLength=stride*3,
                    extensions={"EXT_meshopt_compression": ext})
        if mode == "ATTRIBUTES":
            view["byteStride"] = stride
        views.append(view)
        payload.extend(stream)
    doc = dict(asset={"version": "2.0"}, extensionsUsed=["KHR_mesh_quantization", "EXT_meshopt_compression"],
               extensionsRequired=["EXT_meshopt_compression", "KHR_mesh_quantization"],
               buffers=[{"byteLength": len(payload)}, {"byteLength": 54, "extensions": {
                   "EXT_meshopt_compression": {"fallback": True}}}], bufferViews=views,
               accessors=[dict(bufferView=0, componentType=5126, count=3, type="VEC3", min=[0,0,0], max=[1,1,0]),
                          dict(bufferView=1, componentType=5120, count=3, type="VEC3", normalized=True),
                          dict(bufferView=2, componentType=5123, count=3, type="SCALAR")],
               meshes=[{"primitives": [{"attributes": {"POSITION": 0, "NORMAL": 1}, "indices": 2}]}],
               nodes=[{"mesh": 0}], scenes=[{"nodes": [0]}], scene=0)
    header = json.dumps(doc).encode()
    header += b" " * (-len(header) % 4)
    data = payload + bytes(-len(payload) % 4)
    (directory / "Compressed.glb").write_bytes(struct.pack("<4sIIII", b"glTF", 2, 28+len(header)+len(data),
            len(header), 0x4E4F534A) + header + struct.pack("<II", len(data), 0x004E4942) + data)
    doc["buffers"][0]["uri"] = "compressed%20mesh.bin"
    (directory / "compressed mesh.bin").write_bytes(payload)
    (directory / "Compressed.gltf").write_text(json.dumps(doc))
    views[0]["extensions"]["EXT_meshopt_compression"]["byteLength"] = len(payload) + 1
    (directory / "Invalid.gltf").write_text(json.dumps(doc))


if __name__ == "__main__":
    fixture, *blender = sys.argv[1:]
    with tempfile.TemporaryDirectory() as temp:
        directory = Path(temp)
        env = dict(os.environ, SIMPLECUT_BLENDER=blender[0]) if blender else None
        subprocess.run([fixture, temp, "--matrix"] + (["--blend"] if blender else []), env=env, check=True)
        write_scene_fixtures(directory)
        write_meshopt_fixture(directory)
        subprocess.run([fixture, "--scene-fixtures", temp], env=env, check=True)
        check_ply(directory / "Modell.ply")
        check_3mf(directory / "Modell.3mf")
        check_gltf(directory / "Modell.gltf")
        check_gltf(directory / "Modell.glb")
        assert (directory / "Modell.fbx").read_bytes().startswith(b"Kaydara FBX Binary")
        if blender:
            script = Path(__file__).with_name("check_blender_exports.py")
            subprocess.run([*blender, "--background", "--factory-startup", "--disable-autoexec",
                            "--python-exit-code", "1", "--python", str(script), "--", temp], check=True)
