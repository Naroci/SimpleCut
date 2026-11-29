"""Local mesh cutting in Blender. All geometric edits happen on private BMeshes."""
from collections import deque
from math import isfinite
from bisect import bisect_right

import bmesh
import bpy
from mathutils import Vector
from mathutils.geometry import delaunay_2d_cdt, intersect_line_line_2d


class CutError(ValueError):
    pass


def read_mesh(mesh):
    bm = bmesh.new()
    bm.from_mesh(mesh)
    return bm


class Profile:
    """Coordinates in the drawing plane; z points through the model."""
    def __init__(self, origin, along, depth, points):
        self.origin = Vector(origin)
        self.x = along.normalized()
        self.z = depth.normalized()
        self.y = self.z.cross(self.x).normalized()
        self.points = points
        self.stations = [p[0] for p in points]

    def project(self, point):
        v = point - self.origin
        return Vector((v.dot(self.x), v.dot(self.y), v.dot(self.z)))

    def world(self, p):
        return self.origin + p.x*self.x + p.y*self.y + p.z*self.z

    def height(self, x):
        i = min(max(0, bisect_right(self.stations, x)-1), len(self.points)-2)
        a, b = self.points[i:i+2]
        return a[1] + (x-a[0]) * (b[1]-a[1]) / (b[0]-a[0])


def elements(faces):
    edges = {e for f in faces for e in f.edges}
    verts = {v for e in edges for v in e.verts}
    return list(faces) + list(edges) + list(verts)


def slice_edges(bm, layer, profile, matrix, allowed=None):
    # Piecewise planar cutter. Split at each bend before flattening the profile.
    for v in bm.verts:
        v.co = profile.project(matrix @ v.co)
    if not bm.verts:
        raise CutError("Das Mesh ist leer.")
    extent = max(max(v.co[k] for v in bm.verts)-min(v.co[k] for v in bm.verts)
                 for k in range(3))
    eps = max(extent * 1e-7, 1e-9)
    def faces():
        return [f for f in bm.faces if allowed is None or f[layer] in allowed]
    for station in profile.stations[1:-1]:
        crossing = [f for f in faces()
                    if min(v.co.x for v in f.verts) < station-eps
                    and max(v.co.x for v in f.verts) > station+eps]
        if crossing:
            bmesh.ops.bisect_plane(bm, geom=elements(crossing), dist=eps,
                                   plane_co=(station, 0, 0), plane_no=(1, 0, 0))
    for v in bm.verts:
        v.co.y -= profile.height(v.co.x)
    cut = bmesh.ops.bisect_plane(bm, geom=elements(faces()), dist=eps,
                                 plane_co=(0, 0, 0), plane_no=(0, 1, 0))
    edges = []
    for e in cut['geom_cut']:
        if not isinstance(e, bmesh.types.BMEdge) or not e.is_valid:
            continue
        # Tangent contact or a coplanar face is not a transverse cut.
        signs = [v.co.y for f in e.link_faces for v in f.verts]
        if signs and min(signs) < -eps and max(signs) > eps:
            edges.append(e)
    return edges


def chains(edges):
    around = {}
    for e in edges:
        for v in e.verts:
            around.setdefault(v, set()).add(e)
    remaining = set(edges)
    rings = []
    while remaining:
        first = remaining.pop()
        component = {first}
        stack = [first]
        while stack:
            for v in stack.pop().verts:
                for e in around[v] & remaining:
                    remaining.remove(e)
                    component.add(e)
                    stack.append(e)
        if any(len(around[v]) != 2 for e in component for v in e.verts):
            continue
        start, current = first.verts
        ring = [start]
        prev = first
        while current != start:
            ring.append(current)
            prev = next(e for e in around[current] if e != prev)
            current = prev.other_vert(current)
        anchor = min(range(len(ring)),key=lambda i:tuple(ring[i].co))
        ring = ring[anchor:]+ring[:anchor]
        if tuple(ring[1].co)>tuple(ring[-1].co):
            ring = ring[:1]+ring[:0:-1]
        rings.append(ring)
    return rings


def perimeter(bm, ring):
    return [bm.edges.get((v, ring[i-1])) for i, v in enumerate(ring)]


def outline_sources(bm, ring, layer):
    return frozenset(f[layer] for e in perimeter(bm, ring) for f in e.link_faces)


def source_layer(bm):
    layer = bm.faces.layers.int.new("SimpleCut source")
    for i, face in enumerate(bm.faces):
        face[layer] = i
    return layer


def inside(p, loop):
    hit = False
    for i, a in enumerate(loop):
        b = loop[i-1]
        if (a.z > p.z) != (b.z > p.z):
            if p.x < (b.x-a.x)*(p.z-a.z)/(b.z-a.z)+a.x:
                hit = not hit
    return hit


def preview_mesh(mesh, matrix, profile):
    if len(profile.points) != 2 or len(mesh.polygons)<20000:
        bm = read_mesh(mesh)
        return bm, source_layer(bm)
    # A horizontal section of a million-triangle scan generally needs only
    # a few thousand faces. Avoid allocating a full editable mesh for picking.
    import numpy as np
    coords = np.empty(len(mesh.vertices)*3,dtype=np.float32)
    mesh.vertices.foreach_get("co",coords)
    coords = coords.reshape(-1,3)
    normal = matrix.to_3x3().transposed() @ profile.y
    distances = coords @ np.asarray(normal,dtype=np.float32) + (matrix.translation-profile.origin).dot(profile.y)
    loops = np.empty(len(mesh.loops),dtype=np.int32)
    starts = np.empty(len(mesh.polygons),dtype=np.int32)
    mesh.loops.foreach_get("vertex_index",loops)
    mesh.polygons.foreach_get("loop_start",starts)
    d = distances[loops]
    eps = max(float(np.ptp(distances))*1e-6,1.e-8)
    ids = np.flatnonzero((np.minimum.reduceat(d,starts)<=eps) & (np.maximum.reduceat(d,starts)>=-eps))
    bm = bmesh.new()
    layer = bm.faces.layers.int.new("SimpleCut source")
    lookup = {}
    ends = np.append(starts[1:],len(loops))
    for i in ids:
        vertices = []
        for k in loops[starts[i]:ends[i]]:
            if k not in lookup:
                lookup[k] = bm.verts.new(coords[k])
            vertices.append(lookup[k])
        bm.faces.new(vertices)[layer] = int(i)
    return bm,layer


def preview(mesh, matrix, profile):
    bm,layer = preview_mesh(mesh,matrix,profile)
    try:
        rings = chains(slice_edges(bm, layer, profile, matrix))
        outlines = []
        for ring in rings:
            flat = [v.co.copy() for v in ring]
            world = [profile.world(Vector((v.x, profile.height(v.x), v.z))) for v in flat]
            outlines.append((outline_sources(bm, ring, layer), flat, world))
        if not outlines:
            raise CutError("Keine geschlossene Schnittkontur. Linie verschieben oder Mesh prüfen.")
        return outlines
    finally:
        bm.free()


def grow(start, blocked):
    seen = {start}
    todo = deque(seen)
    while todo:
        for e in todo.popleft().edges:
            if e not in blocked:
                for f in e.link_faces:
                    if f not in seen:
                        seen.add(f)
                        todo.append(f)
    return seen


def split_longest(bm, ring):
    i = max(range(len(ring)), key=lambda i: (ring[i].co-ring[i-1].co).length_squared)
    a, b = ring[i-1], ring[i]
    _, v = bmesh.utils.edge_split(bm.edges.get((a, b)), a, 0.5)
    ring.insert(i, v)


def signed_area(ring):
    return sum(v.co.x*ring[i-1].co.z-v.co.z*ring[i-1].co.x for i,v in enumerate(ring))


def disk_grid(bm, ring):
    while len(ring) < 12:
        for i in reversed(range(len(ring))):
            a, b = ring[i-1], ring[i]
            _, v = bmesh.utils.edge_split(bm.edges.get((a,b)), a, 0.5)
            ring.insert(i, v)
    while len(ring) % 2:
        split_longest(bm, ring)
    count = len(ring)
    # Select four balanced arcs. Prefer corners with the strongest turns.
    m = count//4
    n = count//2-m
    turns = []
    for i, v in enumerate(ring):
        a = (v.co-ring[i-1].co).normalized()
        b = (ring[(i+1)%count].co-v.co).normalized()
        turns.append(1-a.dot(b))
    offset = max(range(count), key=lambda i: sum(turns[(i+j)%count] for j in (0,m,m+n,2*m+n)))
    r = ring[offset:]+ring[:offset]
    def at(i):
        return r[i % count]
    rows = []
    for j in range(n+1):
        t = j/n
        left, right = at(-j), at(m+j)
        row = []
        for i in range(m+1):
            s = i/m
            bottom, top = at(i), at(2*m+n-i)
            if j == 0 or j == n:
                v = bottom if j == 0 else top
            elif i == 0 or i == m:
                v = left if i == 0 else right
            else:
                corner = ((1-t)*at(0).co.lerp(at(m).co,s)
                          + t*at(-n).co.lerp(at(m+n).co,s))
                v = bm.verts.new((1-t)*bottom.co + t*top.co +
                                 (1-s)*left.co + s*right.co - corner)
            row.append(v)
        rows.append(row)
    return [(rows[j][i], rows[j][i+1], rows[j+1][i+1], rows[j+1][i])
            for j in range(n) for i in range(m)]


def annular_grid(bm, outer, inner):
    while len(outer) < len(inner):
        split_longest(bm, outer)
    while len(inner) < len(outer):
        split_longest(bm, inner)
    if signed_area(outer)*signed_area(inner) < 0:
        inner.reverse()
    size = len(outer)
    shift = min(range(size), key=lambda i: (outer[0].co-inner[i].co).length_squared)
    inner = inner[shift:]+inner[:shift]
    mid = [bm.verts.new(a.co.lerp(b.co, 0.5)) for a,b in zip(outer, inner)]
    return [(a[i-1], a[i], b[i], b[i-1]) for a,b in ((outer,mid),(mid,inner))
            for i in range(size)]


def grid_is_valid(quads):
    orient = None
    for quad in quads:
        for i, v in enumerate(quad):
            a, b = v.co-quad[i-1].co, quad[(i+1)%4].co-v.co
            turn = a.z*b.x-a.x*b.z
            if not isfinite(turn) or abs(turn) <= 1e-10*a.length*b.length:
                return False
            if orient is None:
                orient = turn
            if orient*turn < 0:
                return False
    return True


def improve_slivers(triangles, span):
    # Near-collinear boundary samples can create an ear narrower than the
    # precision of Blender's mesh coordinates. Flip its interior diagonal
    # before adding quad midpoints; keep every original boundary edge.
    def height(tri):
        a,b,c = [v.co for v in tri]
        area = (b.x-a.x)*(c.z-a.z)-(b.z-a.z)*(c.x-a.x)
        return area/max((b-a).length,(c-b).length,(a-c).length,1e-30)
    threshold = span*2e-6
    skinny = [i for i,t in enumerate(triangles) if abs(height(t))<threshold]
    if not skinny:
        return
    by_edge = {}
    def update(i,t,add):
        for k,v in enumerate(t):
            pair = frozenset((v,t[k-1]))
            if add:
                by_edge.setdefault(pair,set()).add(i)
            else:
                by_edge[pair].discard(i)
    for i,t in enumerate(triangles):
        update(i,t,True)
    for i in skinny:
        tri = triangles[i]
        h = height(tri)
        if abs(h)>=threshold:
            continue
        for k,v in enumerate(tri):
            a,b = tri[(k+1)%3],tri[(k+2)%3]
            neighbors = by_edge[frozenset((a,b))]-{i}
            if len(neighbors)!=1:
                continue
            j = next(iter(neighbors))
            old = triangles[j]
            w = next(u for u in old if u!=a and u!=b)
            replacements = (v,a,w),(v,w,b)
            heights = [height(t) for t in replacements]
            if any(h*t<=0 for t in heights) or min(map(abs,heights))<=abs(h)*1.5:
                continue
            update(i,tri,False)
            update(j,old,False)
            triangles[i],triangles[j] = replacements
            update(i,triangles[i],True)
            update(j,triangles[j],True)
            break


def irregular_grid(bm, rings):
    # Constrain the triangulation to all contours, then divide each triangle
    # into three quads. Share edge midpoints with the surrounding surface.
    verts = [v for ring in rings for v in ring]
    coords = [Vector((v.co.x,v.co.z)) for v in verts]
    edges = []
    start = 0
    for ring in rings:
        edges.extend((start+i,start+(i+1)%len(ring)) for i in range(len(ring)))
        start += len(ring)
    span = max(max(p[k] for p in coords)-min(p[k] for p in coords) for k in (0,1))
    if len(verts)>64 and max(abs(v.co.y) for v in verts)<span*1e-5:
        # Populate broad flat caps with interior points so the grid doesn't
        # consist of long slivers stretching from one rim vertex to another.
        spacing = span/24
        low = [min(p[k] for p in coords) for k in (0,1)]
        high = [max(p[k] for p in coords) for k in (0,1)]
        loops = [[v.co.copy() for v in ring] for ring in rings]
        for j in range(1,int((high[1]-low[1])/spacing)+1):
            for i in range(1,int((high[0]-low[0])/spacing)+1):
                p = Vector((low[0]+i*spacing,0,low[1]+j*spacing))
                if inside(p,loops[0]) and not any(inside(p,r) for r in loops[1:]):
                    if min((p-v.co).length_squared for r in rings for v in r)>spacing**2*.09:
                        verts.append(bm.verts.new(p))
                        coords.append(Vector((p.x,p.z)))
    _, _, tris, originals, _, _ = delaunay_2d_cdt(coords,edges,[],0,span*1e-8)
    if any(len(ids) != 1 for ids in originals):
        raise CutError("Die Konturen berühren oder überkreuzen sich.")
    mids = {}
    bounds = {frozenset((verts[i],verts[j])) for i,j in edges}
    loops = [[v.co.copy() for v in r] for r in rings]
    triangles = []
    for tri in tris:
        vs = [verts[originals[i][0]] for i in tri]
        center = sum((v.co for v in vs),Vector())/3
        if not inside(center,loops[0]) or any(inside(center,r) for r in loops[1:]):
            continue
        triangles.append(vs)
    improve_slivers(triangles,span)
    quads = []
    for vs in triangles:
        c = bm.verts.new(sum((v.co for v in vs),Vector())/3)
        for i,a in enumerate(vs):
            b = vs[i-1]
            pair = frozenset((a,b))
            if pair not in mids:
                if pair in bounds:
                    _, mids[pair] = bmesh.utils.edge_split(bm.edges.get((a,b)),a,0.5)
                else:
                    mids[pair] = bm.verts.new(a.co.lerp(b.co,0.5))
        for i,a in enumerate(vs):
            quads.append((a,mids[frozenset((a,vs[(i+1)%3]))],c,mids[frozenset((a,vs[i-1]))]))
    if not bounds.issubset(mids):
        raise CutError(f"Ein Gitterrand ist unterbrochen ({len(bounds-mids.keys())} fehlende Kanten).")
    if not grid_is_valid(quads):
        raise CutError("Die Kontur lässt sich nicht mit einem gültigen Quad-Gitter schließen.")
    return quads


def checked_grid(bm, rings):
    before = set(bm.verts)
    quads = []
    if len(rings) == 1 and len(rings[0]) <= 256:
        quads = disk_grid(bm, rings[0])
    elif len(rings) == 2 and abs(len(rings[0])-len(rings[1])) <= 256:
        quads = annular_grid(bm, *rings)
    if not quads or not grid_is_valid(quads):
        for v in set(bm.verts)-before:
            if not v.link_edges:
                bm.verts.remove(v)
        quads = irregular_grid(bm,rings)
    return [bm.faces.new(q) for q in quads]


def separate(bm, rings, layer, to_local):
    blocked = {e for r in rings for e in perimeter(bm,r)}
    if any(len(e.link_faces) != 2 for e in blocked):
        raise CutError("Der gewählte Rand ist nicht geschlossen und zweiseitig.")
    edge = next(iter(blocked))
    a, b = edge.link_faces
    region = grow(a, blocked)
    if b in region or any(sum(f in region for f in e.link_faces) != 1 for e in blocked):
        raise CutError("Diese Naht trennt das Modell nicht vollständig.")
    other = grow(b, blocked)
    if len(other) < len(region):
        region = other
    closed = all(e.is_manifold for e in bm.edges)
    bm.faces.index_update()
    part_indices = {f.index for f in region}
    bm.faces.layers.int.remove(layer)
    tag = bm.faces.layers.int.new("SimpleCut region")
    for f in bm.faces:
        f[tag] = int(f.index in part_indices)
    orient_cap(bm, checked_grid(bm, rings), tag)
    for v in bm.verts:
        v.co = to_local(v.co)
    return extract_parts(bm,tag,closed)


def orient_cap(bm, caps, tag):
    for f in caps:
        f[tag] = 2
    # Align cap winding to the retained outer surface; reverse it on the other part.
    boundary_loop = next(l for f in caps for l in f.loops
                         if any(n[tag] == 0 for n in l.edge.link_faces))
    neighbor = next(l for l in boundary_loop.edge.link_loops if l.face[tag] == 0)
    if neighbor.vert == boundary_loop.vert:
        bmesh.ops.reverse_faces(bm, faces=caps)


def extract_parts(bm,tag,closed):
    output = []
    try:
        for part in (0,1):
            sub = bm.copy()
            try:
                key = sub.faces.layers.int.get(tag.name)
                remove = [f for f in sub.faces if f[key] == 1-part]
                bmesh.ops.delete(sub, geom=remove, context='FACES')
                if part:
                    for e in list(sub.edges):
                        if not e.link_faces:
                            sub.edges.remove(e)
                    for v in list(sub.verts):
                        if not v.link_edges:
                            sub.verts.remove(v)
                    bmesh.ops.reverse_faces(sub, faces=[f for f in sub.faces if f[key] == 2])
                cap_flag = sub.faces.layers.int.get("simplecut_cap") or sub.faces.layers.int.new("simplecut_cap")
                for f in sub.faces:
                    if f[key] == 2:
                        f[cap_flag] = 1
                sub.faces.layers.int.remove(key)
                sub.normal_update()
                if closed and any(not e.is_manifold for e in sub.edges):
                    raise CutError("Die Schnittfläche schließt nicht wasserdicht an.")
                if closed and abs(sub.calc_volume(signed=True)) == 0:
                    raise CutError("Die Naht würde einen Teil ohne Volumen erzeugen.")
                mesh = bpy.data.meshes.new("SimpleCut")
                output.append(mesh)
                sub.to_mesh(mesh)
                mesh.update()
            finally:
                sub.free()
        return output
    except Exception:
        for mesh in output:
            bpy.data.meshes.remove(mesh)
        raise


def cut(mesh, matrix, profile, outlines, index):
    # Nest only holes belonging to the chosen planar cross section.
    parents = []
    areas = [abs(sum(p.x*r[i-1].z-p.z*r[i-1].x for i,p in enumerate(r)))
             for _,r,_ in outlines]
    for i, (_, ring, _) in enumerate(outlines):
        larger = [j for j,(_,r,_) in enumerate(outlines)
                  if areas[j]>areas[i] and inside(ring[0],r)]
        parents.append(min(larger,key=areas.__getitem__) if larger else None)
    def depth(i):
        n = 0
        while parents[i] is not None:
            n += 1
            i = parents[i]
        return n
    if depth(index)%2:
        index = parents[index]
    ids = [index]+[i for i,p in enumerate(parents) if p == index]
    if len(profile.points)==2:
        return cut_between(mesh,matrix,[(profile,outlines[i]) for i in ids])
    allowed = set().union(*(outlines[i][0] for i in ids))
    bm = read_mesh(mesh)
    try:
        layer = source_layer(bm)
        rings = chains(slice_edges(bm, layer, profile, matrix, allowed))
        ordered = []
        for i in ids:
            target, coords, _ = outlines[i]
            possible = [r for r in rings if outline_sources(bm,r,layer) == target]
            if not possible:
                raise CutError("Die gewählte Schnittkontur konnte nicht rekonstruiert werden.")
            r = min(possible,key=lambda r:min((v.co-coords[0]).length_squared for v in r))
            ordered.append(r)
            rings.remove(r)
        inv = matrix.inverted()
        def restore(p):
            return inv @ profile.world(Vector((p.x,p.y+profile.height(p.x),p.z)))
        return separate(bm, ordered, layer, restore)
    finally:
        bm.free()


def seam_cut(mesh, matrix, indices):
    bm = read_mesh(mesh)
    try:
        layer = source_layer(bm)
        bm.verts.ensure_lookup_table()
        ring = [bm.verts[i] for i in indices]
        frame = ring_frame([matrix @ v.co for v in ring])
        for v in bm.verts:
            v.co = frame.project(matrix @ v.co)
        check_projection([v.co for v in ring])
        inv = matrix.inverted()
        return separate(bm,[ring],layer,lambda p: inv @ frame.world(p))
    finally:
        bm.free()


def ring_frame(pts):
    origin = Vector([sum(float(p[k]) for p in pts)/len(pts) for k in range(3)])
    normal = sum(((p-origin).cross(pts[i-1]-origin) for i,p in enumerate(pts)),Vector())
    if normal.length_squared < 1e-22:
        raise CutError("Die Naht umschließt keine projizierbare Fläche.")
    normal.normalize()
    axes = (Vector((1,0,0)), Vector((0,1,0)), Vector((0,0,1)))
    x = min(axes,key=lambda axis:abs(axis.dot(normal)))
    x = (x-normal*x.dot(normal)).normalized()
    return Profile(origin,x,normal.cross(x),[(0,0),(1,0)])


def check_projection(coords):
    p2 = [Vector((p.x,p.z)) for p in coords]
    for i, a in enumerate(p2):
        for j in range(i+2,len(p2)):
            if i == 0 and j == len(p2)-1:
                continue
            if intersect_line_line_2d(a,p2[i-1],p2[j],p2[j-1]) is not None:
                raise CutError("Der Rand kreuzt sich in der Füllrichtung. Auswahl verfeinern.")


def region_cut(mesh, selected):
    if not selected or len(selected)==len(mesh.polygons):
        raise CutError("Einen Teil des Modells auswählen. Beide Seiten brauchen Flächen.")
    bm = read_mesh(mesh)
    try:
        tag = bm.faces.layers.int.new("SimpleCut region")
        bm.faces.index_update()
        for f in bm.faces:
            f[tag] = int(f.index in selected)
        boundary = [e for e in bm.edges if {f[tag] for f in e.link_faces} == {0,1}]
        rings = chains(boundary)
        if sum(map(len,rings)) != len(boundary) or any(len(e.link_faces)!=2 for e in boundary):
            raise CutError("Die Auswahl hat einen offenen oder verzweigten Rand. Grenze verfeinern.")
        return finish_region(bm,tag,rings)
    finally:
        bm.free()


def fill_in_frame(bm, rings, frame):
    # Build the patch independently. Numerically delicate caps can be retried
    # in another orientation without changing the source edges.
    patch = bmesh.new()
    try:
        original = {}
        ordered = []
        for ring in rings:
            copy = [patch.verts.new(frame.project(v.co)) for v in ring]
            original.update(zip(copy,ring))
            for i,v in enumerate(copy):
                patch.edges.new((copy[i-1],v))
            check_projection([v.co for v in copy])
            ordered.append(copy)
        caps = checked_grid(patch,[r.copy() for r in ordered])
        border = {}
        for e in patch.edges:
            if len(e.link_faces)==1:
                a,b = e.verts
                border.setdefault(a,[]).append(b)
                border.setdefault(b,[]).append(a)
        if any(len(ns)!=2 for ns in border.values()):
            raise CutError("Der Gitterrand ist verzweigt.")
        # Record the inserted points along each original boundary edge.
        paths = []
        for ring in ordered:
            for i,start in enumerate(ring):
                end = ring[(i+1)%len(ring)]
                for nxt in border[start]:
                    path = []
                    cur,prev = nxt,start
                    while cur not in original:
                        path.append(cur)
                        a,b = border[cur]
                        cur,prev = (b if a==prev else a),cur
                    if cur==end:
                        paths.append((start,end,path))
                        break
                else:
                    raise CutError("Der Gitterrand passt nicht zur ausgewählten Kontur.")
        mapped = original.copy()
        for start,end,path in paths:
            prev,stop = mapped[start],mapped[end]
            last = start
            for point in path:
                t = (point.co-last.co).length/(end.co-last.co).length
                _,prev = bmesh.utils.edge_split(bm.edges.get((prev,stop)),prev,t)
                mapped[point] = prev
                last = point
        for v in patch.verts:
            if v not in mapped:
                mapped[v] = bm.verts.new(frame.world(v.co))
        return [bm.faces.new([mapped[v] for v in f.verts]) for f in caps]
    finally:
        patch.free()


def finish_region(bm,tag,rings):
    closed = all(e.is_manifold for e in bm.edges)
    # Group coplanar nested contours so a bore remains open. Off-plane
    # openings get their own local parameterization and independent grids.
    frames = [ring_frame([v.co for v in r]) for r in rings]
    projections = [[frame.project(v.co) for v in r] for frame,r in zip(frames,rings)]
    areas = [abs(sum(p.x*r[i-1].z-p.z*r[i-1].x for i,p in enumerate(r))) for r in projections]
    parents = []
    for i,r in enumerate(rings):
        owners = []
        for j,frame in enumerate(frames):
            if areas[j]<=areas[i]:
                continue
            eps = max(p.length for p in projections[j])*1e-5
            if max(abs(p.y) for p in projections[j])>eps:
                continue
            pts = [frame.project(v.co) for v in r]
            if max(abs(p.y) for p in pts)<=eps and inside(pts[0],projections[j]):
                owners.append(j)
        parents.append(min(owners,key=areas.__getitem__) if owners else None)
    for i,ring in enumerate(rings):
        depth = 0
        parent = parents[i]
        while parent is not None:
            depth += 1
            parent = parents[parent]
        if depth%2:
            continue
        frame = frames[i]
        group = [ring]+[r for j,r in enumerate(rings) if parents[j]==i]
        direction = max((v.co-frame.origin for v in ring),
                        key=lambda v:v.cross(frame.y).length_squared)
        direction = (direction-frame.y*direction.dot(frame.y)).normalized()
        alternate = Profile(frame.origin,direction,direction.cross(frame.y),[(0,0),(1,0)])
        try:
            caps = fill_in_frame(bm,group,frame)
        except CutError:
            caps = fill_in_frame(bm,group,alternate)
        orient_cap(bm,caps,tag)
    return extract_parts(bm,tag,closed)

def cut_between(mesh,matrix,marks):
    """Detach a region with several attachments using local planar boundaries."""
    bm = read_mesh(mesh)
    try:
        source = source_layer(bm)
        rings = []
        inverse = matrix.inverted()
        for profile,outline in marks:
            ids,_,positions = outline
            point = inverse @ profile.origin
            normal = (matrix.to_3x3().transposed() @ profile.y).normalized()
            faces = [f for f in bm.faces if f[source] in ids]
            geom = elements(faces)
            size = max((v.co-point).length for v in geom if isinstance(v,bmesh.types.BMVert))
            eps = max(size*1e-8,1.e-10)
            op = bmesh.ops.bisect_plane(bm,geom=geom,dist=eps,plane_co=point,plane_no=normal)
            candidates = []
            for e in op['geom_cut']:
                if isinstance(e,bmesh.types.BMEdge) and e.is_valid:
                    d = [(v.co-point).dot(normal) for f in e.link_faces for v in f.verts]
                    if d and min(d)<-eps and max(d)>eps:
                        candidates.append(e)
            loops = chains(candidates)
            if not loops:
                raise CutError("Eine markierte Grenze lässt sich nicht schließen.")
            ref = inverse @ positions[0]
            rings.append(min(loops,key=lambda r:min((v.co-ref).length_squared for v in r)))
        barriers = {e for r in rings for e in perimeter(bm,r)}
        if None in barriers or sum(map(len,rings))!=len(barriers):
            raise CutError("Die markierten Grenzen müssen voneinander getrennt liegen.")
        if any(len(e.link_faces)!=2 for e in barriers):
            raise CutError("Eine der Schnittstellen liegt auf einem offenen Rand.")
        chosen = None
        for start in next(iter(barriers)).link_faces:
            region = grow(start,barriers)
            if all(sum(f in region for f in e.link_faces)==1 for e in barriers):
                if chosen is None or len(region)<len(chosen):
                    chosen = region
        if chosen is None:
            raise CutError("Der Bereich ist noch verbunden. Weitere Anhaftung markieren.")
        for f in bm.faces:
            f[source] = int(f in chosen)
        return finish_region(bm,source,rings)
    finally:
        bm.free()
