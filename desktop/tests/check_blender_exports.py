"""Run inside Blender to check coordinate systems, scale, geometry and materials."""
from pathlib import Path
import sys
import bpy

directory = Path(sys.argv[-1])
positions = {
    "Quad": {(2, 3, 4), (4, 3, 4), (4, 5, 4), (2, 5, 4)},
    "Tip": {(2, 3, 4), (4, 3, 4), (3, 4, 6)},
}
for suffix in ("fbx", "gltf", "glb", "blend"):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    path = str(directory / f"Modell.{suffix}")
    if suffix == "blend":
        bpy.ops.wm.open_mainfile(filepath=path)
    elif suffix == "fbx":
        if "fbx_import" in dir(bpy.ops.wm):
            bpy.ops.wm.fbx_import(filepath=path)
        else:
            bpy.ops.import_scene.fbx(filepath=path)
    else:
        bpy.ops.import_scene.gltf(filepath=path)
    meshes = {o.name: o for o in bpy.context.scene.objects if o.type == "MESH"}
    assert meshes.keys() == positions.keys(), (suffix, meshes.keys())
    for name, obj in meshes.items():
        points = {tuple(round(c * 1000, 4) for c in obj.matrix_world @ v.co) for v in obj.data.vertices}
        assert points == positions[name], (suffix, name, points)
        obj.data.calc_loop_triangles()
        assert len(obj.data.loop_triangles) == (2 if name == "Quad" else 1)
        mat = obj.data.materials[0]
        shader = next(n for n in mat.node_tree.nodes if n.type == "BSDF_PRINCIPLED")
        color = shader.inputs["Base Color"].default_value[:3]
        expected = (0.05127, 0.21586, 0.52712) if name == "Quad" else (1, 0, 0)
        assert max(abs(a-b) for a, b in zip(color, expected)) < 0.001, (suffix, name, color)
