"""Face selection on the evaluated mesh. Arrays keep large scan meshes usable."""
import numpy as np
from math import cos, radians
from mathutils import Vector
from bpy_extras import view3d_utils


def values(collection, name, width, dtype):
    data = np.empty(len(collection)*width, dtype=dtype)
    collection.foreach_get(name,data)
    return data.reshape((-1,width)) if width>1 else data


class SurfaceSelection:
    def __init__(self,mesh,matrix):
        self.mesh = mesh
        self.matrix = matrix
        mesh.calc_loop_triangles()
        self.tris = values(mesh.loop_triangles,'vertices',3,np.int32)
        self.faces = values(mesh.loop_triangles,'polygon_index',1,np.int32)
        xyz = values(mesh.vertices,'co',3,np.float32)
        transform = np.asarray(matrix,dtype=np.float32)
        self.world = xyz @ transform[:3,:3].T + transform[:3,3]
        self.centers = values(mesh.polygons,'center',3,np.float32) @ transform[:3,:3].T + transform[:3,3]
        self.size = max(np.ptp(self.world,axis=0))
        normals = values(mesh.polygons,'normal',3,np.float32) @ np.linalg.inv(transform[:3,:3])
        normals /= np.maximum(1e-20,np.linalg.norm(normals,axis=1,keepdims=True))
        self.offset = np.append(values(mesh.polygons,'loop_start',1,np.int32),len(mesh.loops))
        self.edges = values(mesh.loops,'edge_index',1,np.int32)
        count = len(mesh.polygons)
        ids = np.repeat(np.arange(count,dtype=np.int32), np.diff(self.offset))
        self.first = np.full(len(mesh.edges),count,np.int32)
        self.last = np.full(len(mesh.edges),-1,np.int32)
        np.minimum.at(self.first,self.edges,ids)
        np.maximum.at(self.last,self.edges,ids)
        self.manifold = np.bincount(self.edges,minlength=len(mesh.edges))==2
        self.dot = np.full(len(mesh.edges),-1.,np.float32)
        a,b = self.first[self.manifold], self.last[self.manifold]
        self.dot[self.manifold] = np.einsum('ij,ij->i',normals[a],normals[b])
        self.mask = np.zeros(count,dtype=bool)
        self.island_labels = None
        self.history = []
        self.stroke = None
        self.batch = None

    def seed(self,face,angle,reach,whole=False):
        # Find the connected component among edges allowed by the bounds.
        if whole and self.island_labels is not None:
            return self.island_labels == self.island_labels[face]
        valid = self.manifold.copy()
        if not whole:
            near = np.linalg.norm(self.centers-self.centers[face],axis=1)<=self.size*reach/100
            e = np.flatnonzero(valid & (self.dot>=cos(radians(angle))))
            e = e[near[self.first[e]] & near[self.last[e]]]
        else:
            e = np.flatnonzero(valid)
        a,b = self.first[e],self.last[e]
        labels = np.arange(len(self.mask),dtype=np.int32)
        while len(a):
            lo,hi = np.minimum(a,b),np.maximum(a,b)
            np.minimum.at(labels,hi,lo)
            while True:
                parent = labels[labels]
                if np.array_equal(labels,parent):
                    break
                labels = parent
            a,b = labels[a],labels[b]
            diff = a!=b
            a,b = a[diff],b[diff]
        if whole:
            self.island_labels = labels
        return labels==labels[face]

    def add_part(self, face, angle, reach):
        island = self.seed(face, angle, reach, whole=True)
        if island.all() or self.mask[island].any():
            region = self.seed(face, angle, reach)
        else:
            region = island
        self.mask |= region
        self.batch = None

    def step(self,grow):
        crossing = self.manifold.copy()
        ids = np.flatnonzero(crossing)
        a,b = self.first[ids],self.last[ids]
        interface = self.mask[a]!=self.mask[b]
        self.mask[a[interface]] = grow
        self.mask[b[interface]] = grow
        self.batch = None

    def record(self):
        self.history.append(np.packbits(self.mask))
        self.history = self.history[-12:]

    def undo(self):
        if self.history:
            self.mask[:] = np.unpackbits(self.history.pop(),count=len(self.mask))
            self.batch = None

    def brush(self,view,seed,radius,pick):
        region,rv,pointer = view
        result = {seed}
        done = {seed}
        todo = [seed]
        while todo:
            f = todo.pop()
            for e in self.edges[self.offset[f]:self.offset[f+1]]:
                if not self.manifold[e]:
                    continue
                n = int(self.last[e] if self.first[e]==f else self.first[e])
                if n in done:
                    continue
                done.add(n)
                p = view3d_utils.location_3d_to_region_2d(region,rv,Vector(self.centers[n]))
                if p is None or (p-pointer).length_squared > radius*radius:
                    continue
                if pick((region,rv,p))!=n:
                    continue
                result.add(n)
                todo.append(n)
        return list(result)
