"""Cut a projected closed stroke; keep only the picked connected piece."""
import bmesh
import bpy
import numpy as np
from mathutils import Vector
from mathutils.geometry import intersect_line_line_2d

from .geometry import CutError, extract_parts, grow, read_mesh
from .selection import SurfaceSelection, values


def prism_mesh(front, back, wall):
    count = len(front)
    faces = [tuple(reversed(range(count))), tuple(range(count, 2*count))]
    for i in range(count):
        j = (i+1) % count
        faces.append((i, j, count+j, count+i))
    mesh = bpy.data.meshes.new("SimpleCut · Schneidkörper")
    mesh.from_pydata(front+back, [], faces)
    bm = read_mesh(mesh)
    try:
        bmesh.ops.recalc_face_normals(bm, faces=list(bm.faces))
        bm.to_mesh(mesh)
    finally:
        bm.free()
    tag = mesh.attributes.new(wall, 'INT', 'FACE')
    tag.data.foreach_set('value', np.ones(len(mesh.polygons), dtype=np.int32))
    return mesh


def closed_stroke(points, tolerance):
    """Snap nearby endpoints without treating a short straight drag as a loop."""
    if len(points) < 4:
        return False
    span = max(max(p[k] for p in points)-min(p[k] for p in points) for k in range(2))
    return span >= 8 and (points[-1]-points[0]).length <= min(tolerance, span*0.3)


def check_loop(points):
    if len(points) < 3:
        raise CutError("Der Kreis ist zu klein. Eine größere Fläche umzeichnen.")
    for i, a in enumerate(points):
        for j in range(i+2, len(points)):
            if i == 0 and j == len(points)-1:
                continue
            if intersect_line_line_2d(a,points[i-1],points[j],points[j-1]) is not None:
                raise CutError("Die Linie kreuzt sich. Den Umriss einmal außen herum zeichnen.")


def boolean_mesh(context, source, cutter, operation):
    subject = bpy.data.objects.new("SimpleCut · Berechnung", source)
    tool = bpy.data.objects.new("SimpleCut · Kontur", cutter)
    try:
        for obj in (subject, tool):
            context.scene.collection.objects.link(obj)
            obj.hide_set(True)
        modifier = subject.modifiers.new("SimpleCut", 'BOOLEAN')
        modifier.object = tool
        modifier.operation = operation
        modifier.solver = 'EXACT'
        depsgraph = context.evaluated_depsgraph_get()
        return bpy.data.meshes.new_from_object(subject.evaluated_get(depsgraph),
                                               preserve_all_data_layers=True, depsgraph=depsgraph)
    finally:
        for obj in (subject, tool):
            bpy.data.objects.remove(obj, do_unlink=True)


def solid_operand(mesh):
    # A few isolated single faces can make the exact boolean omit every cut
    # wall on an otherwise closed scan. Keep open islands in the remainder.
    loops = values(mesh.loops,'edge_index',1,np.int32)
    if np.all(np.bincount(loops,minlength=len(mesh.edges))==2):
        return mesh,None
    bm = read_mesh(mesh)
    try:
        bad = set()
        for edge in bm.edges:
            if not edge.is_manifold and edge.link_faces:
                face = edge.link_faces[0]
                if face not in bad:
                    bad.update(grow(face,set()))
        if len(bad)==len(bm.faces):
            raise CutError("Das Mesh enthält kein geschlossenes Volumen für einen Kreisschnitt.")
        bm.faces.index_update()
        indices = {f.index for f in bad}
        other = bm.copy()
        solid = mesh.copy()
        extra = mesh.copy()
        try:
            bmesh.ops.delete(other, geom=[f for f in other.faces if f.index not in indices], context='FACES')
            other.to_mesh(extra)
            bmesh.ops.delete(bm,geom=list(bad),context='FACES')
            bmesh.ops.recalc_face_normals(bm,faces=list(bm.faces))
            bm.to_mesh(solid)
        except Exception:
            bpy.data.meshes.remove(solid)
            bpy.data.meshes.remove(extra)
            raise
        finally:
            other.free()
        return solid,extra
    finally:
        bm.free()


def conform_rim(bm, target, reference, edges):
    """Blender may split an n-gon rim at an extra diagonal on one side."""
    missing = reference.keys()-target.keys()
    if not missing:
        return
    spans = [(e.verts[0], e.verts[1]) for e in edges]
    if not spans:
        raise CutError("Eine Seite des Schnittrands fehlt.")
    start = np.array([v.co[:] for v,_ in spans])
    direction = np.array([v.co[:] for _,v in spans])-start
    lengths = np.einsum('ij,ij->i',direction,direction)
    tolerance = max(np.max(np.abs(start)),np.max(np.abs(direction)),1e-8)*4e-7
    inserts = {}
    for point in missing:
        t = np.einsum('ij,ij->i',point-start,direction)/np.maximum(lengths,1e-30)
        offset = start+t[:,None]*direction-point
        dist = np.einsum('ij,ij->i',offset,offset)
        dist[(t<=0)|(t>=1)] = np.inf
        best = int(np.argmin(dist))
        if dist[best] > tolerance*tolerance:
            raise CutError("Die Schnittränder passen nicht zusammen. Den Umriss etwas versetzen.")
        inserts.setdefault(best,[]).append((t[best],point))
    for i,points in inserts.items():
        a,b = spans[i]
        prev = 0.
        for t,point in sorted(points):
            _,a = bmesh.utils.edge_split(bm.edges.get((a,b)),a,(t-prev)/(1-prev))
            a.co = point
            target[point] = a
            prev = t


def quad_walls(bm, faces, tag):
    """Build one conforming patch, shared by both output solids."""
    ngons = [f for f in faces if len(f.verts)>4 or
             (len(f.verts)==4 and any(not loop.is_convex for loop in f.loops))]
    if ngons:
        bmesh.ops.triangulate(bm, faces=ngons)
    walls = [f for f in bm.faces if f[tag]==2]
    cells = [([loop.vert for loop in f.loops], [loop.edge for loop in f.loops],
              f.calc_center_median(), f.material_index) for f in walls]
    edges = {e for _, sides, _, _ in cells for e in sides}
    midpoints = {}
    for edge in edges:
        _, middle = bmesh.utils.edge_split(edge, edge.verts[0], 0.5)
        midpoints[edge] = middle
    bmesh.ops.delete(bm, geom=walls, context='FACES_ONLY')
    for vertices, sides, center, material in cells:
        middle = bm.verts.new(center)
        for i, v in enumerate(vertices):
            # Cutter walls originally face outward on the inside piece.
            # extract_parts expects the opposite winding on its common patch.
            f = bm.faces.new((v, midpoints[sides[i-1]], middle, midpoints[sides[i]]))
            f[tag] = 2
            f.material_index = material


class LassoCut:
    def __init__(self, context, source, matrix, front, back, target):
        self.source = source
        self.cutter = self.inside = self.extra = None
        self.operand = source
        self.wall = "SimpleCut lasso wall"
        while self.wall in source.attributes:
            self.wall += "_"
        self.partition = self.wall + " part"
        while self.partition in source.attributes:
            self.partition += "_"
        try:
            self.cutter = prism_mesh(front, back, self.wall)
            self.operand,self.extra = solid_operand(source)
            self.inside = boolean_mesh(context, self.operand, self.cutter, 'INTERSECT')
            if not self.inside.polygons:
                raise CutError("Der Umriss trifft kein Volumen. Eine Fläche des Meshes umzeichnen.")
            self.selection = SurfaceSelection(self.inside, matrix)
            self.selection.seed(0, 0, 0, whole=True)
            self.labels = np.unique(self.selection.island_labels)
            self.pick(target)
        except Exception:
            self.close()
            raise

    def pick(self, target):
        nearest = np.argmin(np.linalg.norm(self.selection.centers - np.asarray(target), axis=1))
        label = self.selection.island_labels[nearest]
        self.choose(int(np.searchsorted(self.labels, label)))

    def choose(self, index):
        self.index = index
        self.selection.mask[:] = self.selection.island_labels == self.labels[index]
        self.selection.batch = None

    def close(self):
        for mesh in (self.inside, self.cutter, self.extra):
            if mesh is not None:
                bpy.data.meshes.remove(mesh)
        if self.operand != self.source:
            bpy.data.meshes.remove(self.operand)
        self.operand = self.source
        self.inside = self.cutter = self.extra = None

    def parts(self, context):
        outside = boolean_mesh(context, self.operand, self.cutter, 'DIFFERENCE')
        bm = bmesh.new()
        try:
            if not outside.polygons and self.selection.mask.all() and self.extra is None:
                raise CutError("Der Umriss umfasst das ganze Modell. Einen kleineren Bereich umzeichnen.")
            for mesh in (outside,self.inside):
                if self.partition not in mesh.attributes:
                    mesh.attributes.new(self.partition, 'INT', 'FACE')
                if self.wall not in mesh.attributes:
                    mesh.attributes.new(self.wall,'INT','FACE')
            # 0 = outside prism, 1 = chosen component inside, 3 = other inside.
            self.inside.attributes[self.partition].data.foreach_set(
                'value', np.where(self.selection.mask, 1, 3).astype(np.int32))
            if outside.polygons:
                bm.from_mesh(outside)
            bm.from_mesh(self.inside)
            tag = bm.faces.layers.int.get(self.partition)
            wall = bm.faces.layers.int.get(self.wall)
            # Exact booleans produce matching boundary coordinates. Stitch only
            # their rims, leaving unrelated coincident surfaces alone.
            rims = [{}, {}]
            rim_edges = [set(), set()]
            remove = []
            for face in bm.faces:
                if not face[wall]:
                    continue
                group = face[tag]
                rim = rims[int(group!=0)]
                for loop in face.loops:
                    if any(not neighbor[wall] for neighbor in loop.edge.link_faces):
                        rim_edges[int(group!=0)].add(loop.edge)
                        for v in loop.edge.verts:
                            key = tuple(v.co)
                            if key in rim and rim[key]!=v:
                                raise CutError("Mehrdeutiger Schnittrand. Den Umriss etwas versetzen.")
                            rim[key] = v
                if group != 1:
                    remove.append(face)
            for side in (0,1):
                conform_rim(bm,rims[side],rims[1-side],rim_edges[side])
            bmesh.ops.delete(bm, geom=remove, context='FACES')
            if rims[0]:
                bmesh.ops.weld_verts(bm, targetmap={v:rims[1][key] for key,v in rims[0].items()})
            for f in bm.faces:
                if f[wall]:
                    f[tag] = 2
                elif f[tag]==3:
                    f[tag] = 0
            bm.faces.layers.int.remove(wall)
            tag = bm.faces.layers.int.get(self.partition)
            walls = [f for f in bm.faces if f[tag]==2]
            if walls:
                quad_walls(bm, walls, tag)
            parts = extract_parts(bm, tag, True) if outside.polygons or not self.selection.mask.all() else None
            if parts is None:
                # Only open surface scraps remain outside the selected solid.
                return [self.extra.copy(), self.operand.copy()]
            if self.extra is not None:
                remainder = read_mesh(parts[0])
                try:
                    remainder.from_mesh(self.extra)
                    remainder.to_mesh(parts[0])
                finally:
                    remainder.free()
            return parts
        finally:
            bm.free()
            bpy.data.meshes.remove(outside)
