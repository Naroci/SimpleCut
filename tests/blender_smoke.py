"""Run with blender -b --factory-startup --python-exit-code 1 --python tests/blender_smoke.py."""
import math
from pathlib import Path
import sys
import tempfile

import bmesh
import bpy
from mathutils import Matrix, Vector

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import simplecut
from simplecut.geometry import Profile, cut, preview, read_mesh, seam_cut, region_cut, cut_between
from simplecut.selection import SurfaceSelection

I = Matrix.Identity(4)
def profile(points=((-10,0),(10,0))):
    return Profile(Vector(),Vector((1,0,0)),Vector((0,0,1)),points)


def prism(name, path):
    size = len(path)
    verts = [(x,y,z) for z in (-1,1) for x,y in path]
    faces = [tuple(reversed(range(size))), tuple(range(size,2*size))]
    faces += [(i,(i+1)%size,(i+1)%size+size,i+size) for i in range(size)]
    mesh = bpy.data.meshes.new(name)
    mesh.from_pydata(verts,[],faces)
    bm = read_mesh(mesh)
    bmesh.ops.triangulate(bm,faces=[f for f in bm.faces if len(f.verts)>4])
    bm.to_mesh(mesh)
    bm.free()
    return mesh


def validate(parts, original, p=None, x_limit=None):
    def volume(mesh):
        bm = read_mesh(mesh)
        try:
            assert all(e.is_manifold and e.is_contiguous for e in bm.edges), mesh.name
            return bm.calc_volume(signed=True)
        finally:
            bm.free()
    vols = [volume(mesh) for mesh in parts]
    assert min(vols)>0 and math.isclose(sum(vols),volume(original),rel_tol=2e-5), vols
    if p:
        grids = []
        for mesh in parts:
            patch = []
            for f in mesh.polygons:
                vs = [mesh.vertices[i].co for i in f.vertices]
                if all(abs(v.y-p.height(v.x))<1e-5 for v in vs):
                    if x_limit:
                        assert all(v.x < x_limit for v in vs)
                    assert len(vs)==4
                    patch.append(tuple(sorted(tuple(round(n,5) for n in v) for v in vs)))
            assert patch
            grids.append(sorted(patch))
        assert grids[0]==grids[1]


simplecut.register()
u = prism('Arm und Bein',[(-3,-2),(-1,-2),(-1,1),(1,1),(1,-2),(3,-2),(3,3),(-3,3)])
p = profile()
ol = preview(u,I,p)
assert len(ol)==2
left = min(range(len(ol)),key=lambda i:ol[i][1][0].x)
parts = cut(u,I,p,ol,left)
validate(parts,u,p,x_limit=0.001)
def right_faces(mesh):
    faces = [[mesh.vertices[i].co for i in f.vertices] for f in mesh.polygons]
    return sorted(tuple(sorted(tuple(v) for v in vs)) for vs in faces if all(v.x>=1 for v in vs))
assert right_faces(u) == right_faces(parts[0])
print('PASS connected arm / leg: quad caps, volumes, unchanged leg')

obj = bpy.data.objects.new('Figur',u)
bpy.context.collection.objects.link(obj)
simplecut.commit(bpy.context,obj,parts,[])
assert len(bpy.context.selected_objects)==2
with tempfile.TemporaryDirectory() as folder:
    for fmt in ('STL','OBJ'):
        assert bpy.ops.simplecut.export_parts(directory=folder,format=fmt)=={'FINISHED'}
        files = list(Path(folder).glob('*.'+fmt.lower()))
        assert len(files)==2
        before = set(bpy.data.objects)
        for f in files:
            if fmt=='STL':
                bpy.ops.wm.stl_import(filepath=str(f))
            else:
                bpy.ops.wm.obj_import(filepath=str(f))
        imported = [o.data for o in set(bpy.data.objects)-before]
        validate(imported,u)
        for o in set(bpy.data.objects)-before:
            bpy.data.objects.remove(o,do_unlink=True)
        for o in bpy.context.selected_objects:
            o.select_set(False)
        for o in bpy.context.scene.objects:
            if o.data in parts:
                o.select_set(True)
print('PASS separate STL and OBJ round trips')

cube = bpy.data.objects['Cube'].data
p = profile([(-2,-.15),(-.4,.45),(.5,-.3),(2,.2)])
parts = cut(cube,I,p,preview(cube,I,p),0)
validate(parts,cube,p)
print('PASS curved profile')

# A hollow tube with aligned inner and outer rings.
n = 16
verts = [(r*math.cos(2*math.pi*i/n),y,r*math.sin(2*math.pi*i/n))
         for r,y in [(2,-1),(2,1),(1,1),(1,-1)] for i in range(n)]
faces = [(k*n+i,k*n+(i+1)%n,((k+1)%4)*n+(i+1)%n,((k+1)%4)*n+i)
         for k in range(4) for i in range(n)]
tube = bpy.data.meshes.new('Rohr')
tube.from_pydata(verts,[],faces)
bm = read_mesh(tube)
bmesh.ops.recalc_face_normals(bm,faces=list(bm.faces))
bm.to_mesh(tube)
bm.free()
p = profile()
parts = cut(tube,I,p,preview(tube,I,p),0)
validate(parts,tube,p)
for part in parts:
    for f in part.polygons:
        if abs(f.center.y)<1e-5:
            assert math.hypot(f.center.x,f.center.z)>.95
print('PASS tube with open bore')

# A closed seam on existing edges isolates a whole cube face. Use a prism
# with an interior edge loop instead to get two positive-volume pieces.
bm = read_mesh(cube)
bmesh.ops.bisect_plane(bm,geom=list(bm.verts)+list(bm.edges)+list(bm.faces),
                       plane_co=(0,0,0),plane_no=(0,1,0))
mesh = bpy.data.meshes.new('Naht')
bm.to_mesh(mesh)
bm.free()
ids = sorted([v.index for v in mesh.vertices if abs(v.co.y)<1e-6],
             key=lambda i:math.atan2(mesh.vertices[i].co.z,mesh.vertices[i].co.x))
parts = seam_cut(mesh,I,ids)
validate(parts,mesh,p)
print('PASS surface seam')
sel = SurfaceSelection(mesh,I)
seed = next(f.index for f in mesh.polygons if f.center.y>.9)
island = sel.seed(seed,30,200)
assert island.sum()==1
other = next(f.index for f in mesh.polygons if f.center.y<-.9)
sel.mask[other] = True
sel.add_part(seed,30,200)
assert sel.mask.sum()==2 and sel.mask[seed] and sel.mask[other]
sel.mask[:] = False
sel.record()
sel.mask[:] = island
sel.step(True)
assert sel.mask.sum()>1
sel.undo()
assert not sel.mask.any()
sel.mask[:] = [f.center.y>0 for f in mesh.polygons]
parts = region_cut(mesh,set(sel.mask.nonzero()[0].tolist()))
validate(parts,mesh,p)
print('PASS editable body-part selection, grow, undo, matching caps')

def mark(height):
    plane = Profile(Vector((0,height,0)),Vector((1,0,0)),Vector((0,0,1)),[(-2,0),(2,0)])
    return plane,preview(cube,I,plane)[0]
parts = cut_between(cube,I,[mark(-.3),mark(.3)])
validate(parts,cube)
print('PASS bounded part with two cut surfaces')
# Two cubes overlap in projection. Only the selected plug should be removed.
from simplecut.lasso import LassoCut
bm = bmesh.new()
for z in (-2,2):
    bmesh.ops.create_cube(bm,size=2,matrix=Matrix.Translation((0,0,z)))
stack = bpy.data.meshes.new('Überlappende Würfel')
bm.to_mesh(stack)
bm.free()
circle = [(0.55*math.cos(i*math.tau/18),0.55*math.sin(i*math.tau/18)) for i in range(18)]
lasso = LassoCut(bpy.context,stack,I,[(x,y,-4) for x,y in circle],[(x,y,4) for x,y in circle],Vector((0,0,3)))
try:
    assert len(lasso.labels)==2
    parts = lasso.parts(bpy.context)
    validate(parts,stack)
    assert min(v.co.z for v in parts[1].vertices)>.9
    caps = []
    for part in parts:
        flag = part.attributes['simplecut_cap']
        faces = [p for p in part.polygons if flag.data[p.index].value]
        assert faces and all(len(p.vertices)==4 for p in faces)
        caps.append(sorted(tuple(sorted(tuple(part.vertices[v].co) for v in p.vertices)) for p in faces))
    assert caps[0]==caps[1]
finally:
    lasso.close()
print('PASS closed lasso on overlapping solids, matched quad walls, volume')
simplecut.unregister()
