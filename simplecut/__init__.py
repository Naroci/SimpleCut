"""SimpleCut Blender extension."""
import heapq
import os
from math import cos, radians

import bpy
import gpu
from bpy.props import BoolProperty, EnumProperty, FloatProperty, StringProperty
from bpy_extras import view3d_utils
from gpu_extras.batch import batch_for_shader
from mathutils import Vector

from .geometry import CutError, Profile, cut, preview, seam_cut, region_cut, cut_between
from .selection import SurfaceSelection, values
from .lasso import LassoCut, check_loop, closed_stroke
import numpy as np


sessions = {}


class SIMPLECUT_OT_action(bpy.types.Operator):
    bl_idname = 'simplecut.action'
    bl_label = 'SimpleCut-Auswahl bearbeiten'
    action: StringProperty()

    def execute(self,context):
        tool = sessions.get(context.window.as_pointer())
        if tool is None:
            return {'CANCELLED'}
        tool.request = self.action
        return {'FINISHED'}


def simplify(points, tolerance):
    keep = {0,len(points)-1}
    stack = [(0,len(points)-1)]
    while stack:
        start,end = stack.pop()
        a,b = points[start],points[end]
        if end <= start+1:
            continue
        delta = b-a
        def distance(i):
            t = (points[i]-a).dot(delta)/max(delta.length_squared,1e-15)
            return (points[i]-a-min(1,max(0,t))*delta).length
        i = max(range(start+1,end),key=distance)
        if distance(i)>tolerance:
            keep.add(i)
            stack.extend(((start,i),(i,end)))
    return [points[i] for i in sorted(keep)]


def view_at(context, area, event):
    for region in area.regions:
        if (region.type in {'UI','TOOLS','HEADER','TOOL_HEADER'} and region.width>1 and region.height>1
                and region.x <= event.mouse_x < region.x+region.width
                and region.y <= event.mouse_y < region.y+region.height):
            return None
    for region in area.regions:
        pos = Vector((event.mouse_x-region.x,event.mouse_y-region.y))
        if region.type == 'WINDOW' and 0 <= pos.x < region.width and 0 <= pos.y < region.height:
            with context.temp_override(area=area,region=region):
                return region, context.region_data, pos
    return None


def make_profile(region, rv, points, center):
    at = lambda p: view3d_utils.region_2d_to_location_3d(region,rv,p,center)
    pts = [at(p) for p in points]
    depth = rv.view_rotation @ Vector((0,0,-1))
    along = (pts[-1]-pts[0]).normalized()
    frame = Profile(pts[0],along,depth,[(0,0),(1,0)])
    coords = [frame.project(p) for p in pts]
    if any(b.x<=a.x for a,b in zip(coords,coords[1:])):
        raise CutError("Profil läuft zurück. Eine offene Linie in einer Richtung zeichnen.")
    return Profile(pts[0],along,depth,[(p.x,p.y) for p in coords])


def commit(context, obj, results, materials):
    first, second = results
    for mesh in results:
        for mat in materials:
            mesh.materials.append(mat)
    first.name, second.name = obj.name+' · Rest', obj.name+' · Teil'
    new = obj.copy()
    new.data = second
    new.modifiers.clear()
    new.name = obj.name+' · Schnittteil'
    for collection in obj.users_collection:
        collection.objects.link(new)
    obj.data = first
    obj.modifiers.clear()
    for selected in list(context.selected_objects):
        selected.select_set(False)
    obj.select_set(True)
    new.select_set(True)
    context.view_layer.objects.active = new


class SIMPLECUT_OT_cut(bpy.types.Operator):
    bl_idname = 'simplecut.cut'
    bl_label = 'Schnitt zeichnen'
    bl_options = {'REGISTER','UNDO','BLOCKING'}

    mode: EnumProperty(items=[('LINE','Gerade',''),('PROFILE','Freihandprofil',''),
                              ('SEAM','Kantennaht',''),('REGION','Körperteil','')], default='LINE')

    @classmethod
    def poll(cls,context):
        obj = context.active_object
        return (context.window.as_pointer() not in sessions and context.area and context.area.type == 'VIEW_3D' and context.mode=='OBJECT'
                and obj and obj.type=='MESH' and obj.is_editable)

    def invoke(self,context,event):
        self.area = context.area
        self.obj = context.active_object
        self.matrix = self.obj.matrix_world.copy()
        if abs(self.matrix.determinant()) < 1e-15:
            self.report({'ERROR'},"Objektskalierung ist singulär.")
            return {'CANCELLED'}
        depsgraph = context.evaluated_depsgraph_get()
        self.mesh = bpy.data.meshes.new_from_object(self.obj.evaluated_get(depsgraph),
                                                    preserve_all_data_layers=True, depsgraph=depsgraph)
        self.materials = list(self.mesh.materials)
        self.points, self.lines, self.path = [], [], []
        self.lasso = None
        self.last_error = ""
        self.marks = []
        self.chosen = 0
        self.stage = 'START'
        self.region = None
        self.brush_mode = 'SEED'
        self.shift_press = None
        self.pointer = None
        self.request = None
        if self.mode=='REGION':
            self.selection = SurfaceSelection(self.mesh,self.matrix)
        if self.mode == 'SEAM':
            self.build_features(context.scene.simplecut_angle)
        self.finished = False
        self.h2 = bpy.types.SpaceView3D.draw_handler_add(self.draw_stroke,(),'WINDOW','POST_PIXEL')
        self.h3 = bpy.types.SpaceView3D.draw_handler_add(self.draw_lines,(),'WINDOW','POST_VIEW')
        self.hint("Kante anklicken · weitere Anker setzen · Enter schließt die Naht" if self.mode=='SEAM'
                  else "Im gewünschten Ansichtsfenster eine Linie ziehen · Esc beendet")
        if self.mode=='REGION':
            self.region_hint()
        self.area.spaces.active.show_region_ui = True
        self.window_key = context.window.as_pointer()
        self.manager = context.window_manager
        self.timer = self.manager.event_timer_add(0.15,window=context.window)
        sessions[self.window_key] = self
        context.window_manager.modal_handler_add(self)
        return {'RUNNING_MODAL'}

    def hint(self,text):
        self.area.header_text_set('SimpleCut   |   '+text)
        self.area.tag_redraw()

    def finish(self):
        if self.finished:
            return
        self.finished = True
        sessions.pop(self.window_key,None)
        self.manager.event_timer_remove(self.timer)
        bpy.types.SpaceView3D.draw_handler_remove(self.h2,'WINDOW')
        bpy.types.SpaceView3D.draw_handler_remove(self.h3,'WINDOW')
        if self.lasso is not None:
            self.lasso.close()
        bpy.data.meshes.remove(self.mesh)
        self.area.header_text_set(None)
        self.area.tag_redraw()

    def cancel(self,context):
        self.finish()

    def draw_stroke(self):
        if self.mode=='REGION' and self.pointer and self.brush_mode in {'ADD','REMOVE'}:
            from math import sin, cos, tau
            region,p = self.pointer
            if bpy.context.region==region:
                r = bpy.context.scene.simplecut_brush
                self.paint([(p.x+r*cos(tau*i/48),p.y+r*sin(tau*i/48),0) for i in range(49)],
                           (1,0.75,0.2,1))
        if self.stage != 'DRAW' or bpy.context.region != self.region or len(self.points)<2:
            return
        self.paint([(p.x,p.y,0) for p in self.points],(1,0.67,0.12,1))

    def draw_lines(self):
        if bpy.context.area != self.area:
            return
        if self.mode=='REGION':
            self.draw_selection(self.selection)
        elif self.lasso is not None:
            self.draw_selection(self.lasso.selection)
        for _,outline in self.marks:
            self.paint(outline[2]+[outline[2][0]],(0.3,0.95,0.72,1))
        for i,line in enumerate(self.lines):
            if len(line)>1:
                self.paint(line+[line[0]], (1,0.67,0.12,1) if i==self.chosen else (0.40,0.65,0.79,0.65))
        if self.mode=='SEAM' and self.path:
            pts = [self.world[i] for i in self.path]
            if self.stage=='PREVIEW':
                pts.append(pts[0])
            self.paint(pts,(1,0.67,0.12,1))

    @staticmethod
    def paint(pts,color):
        shader = gpu.shader.from_builtin('UNIFORM_COLOR')
        batch = batch_for_shader(shader,'LINE_STRIP',{'pos':pts})
        gpu.state.blend_set('ALPHA')
        try:
            shader.bind()
            shader.uniform_float('color',color)
            batch.draw(shader)
        finally:
            gpu.state.blend_set('NONE')

    def draw_selection(self, sel):
        if sel.batch is None:
            triangles = sel.tris[sel.mask[sel.faces]]
            if not len(triangles):
                return
            shader = gpu.shader.from_builtin('UNIFORM_COLOR')
            sel.batch = shader,batch_for_shader(shader,'TRIS',{'pos':sel.world},indices=triangles)
        shader,batch = sel.batch
        old_depth = gpu.state.depth_test_get()
        old_blend = gpu.state.blend_get()
        try:
            gpu.state.depth_test_set('LESS_EQUAL')
            gpu.state.blend_set('ALPHA')
            shader.bind()
            shader.uniform_float('color',(1.0,0.4,0.03,0.75))
            with gpu.matrix.push_pop():
                offset = bpy.context.region_data.view_rotation @ Vector((0,0,sel.size*1e-5))
                gpu.matrix.translate(offset)
                batch.draw(shader)
        finally:
            gpu.state.depth_test_set(old_depth)
            gpu.state.blend_set(old_blend)

    def region_hint(self):
        self.hint("Umschalt-Klick ergänzt ein Teil · Umschalt/Strg ziehen: +/− · L: ganze Insel · +/−: Rand · Rücktaste: zurück · Enter: trennen")

    def face_at(self,context,view):
        region,rv,pos = view
        origin = view3d_utils.region_2d_to_origin_3d(region,rv,pos,clamp=self.selection.size*4) if not rv.is_perspective else view3d_utils.region_2d_to_origin_3d(region,rv,pos)
        direction = view3d_utils.region_2d_to_vector_3d(region,rv,pos)
        hit,_,_,index,obj,_ = context.scene.ray_cast(context.evaluated_depsgraph_get(),origin,direction)
        if hit and obj.original==self.obj and 0<=index<len(self.selection.mask):
            return index
        return None

    def paint_faces(self, context, view, face):
        sel = self.selection
        ids = sel.brush(view, face, context.scene.simplecut_brush,
                        lambda v: self.face_at(context,v))
        sel.mask[ids] = sel.stroke
        sel.batch = None
        self.area.tag_redraw()

    def shift_gesture(self, context, event, view):
        start, face, threshold = self.shift_press
        sel = self.selection
        released = event.type == 'LEFTMOUSE'
        if view is None or view[0] != start[0]:
            self.shift_press = None
            return
        if (view[2] - start[2]).length <= threshold:
            if released:
                sel.record()
                sel.add_part(face, context.scene.simplecut_angle, context.scene.simplecut_reach)
                self.shift_press = None
                self.area.tag_redraw()
            return
        self.shift_press = None
        sel.record()
        sel.stroke = True
        self.paint_faces(context, start, face)
        face = self.face_at(context, view)
        if face is not None:
            self.paint_faces(context, view, face)
        if released:
            sel.stroke = None

    def region_event(self,context,event,view):
        sel = self.selection
        if event.type=='MOUSEMOVE':
            self.pointer = (view[0],view[2]) if view else None
            if self.brush_mode in {'ADD','REMOVE'}:
                self.area.tag_redraw()
        if self.shift_press is not None and (event.type=='MOUSEMOVE' or
                                             (event.type=='LEFTMOUSE' and event.value=='RELEASE')):
            self.shift_gesture(context, event, view)
            return {'RUNNING_MODAL'}
        if event.type=='LEFTMOUSE' and event.value=='RELEASE' and sel.stroke is not None:
            sel.stroke = None
            return {'RUNNING_MODAL'}
        if event.value=='PRESS' and event.type in {'RET','NUMPAD_ENTER'}:
            selected = set(sel.mask.nonzero()[0].tolist())
            self.apply_results(context,region_cut(self.mesh,selected))
            return {'FINISHED'}
        if event.value=='PRESS' and event.type in {'BACK_SPACE','NUMPAD_PLUS','NUMPAD_MINUS','EQUAL','MINUS'}:
            if event.type=='BACK_SPACE':
                sel.undo()
            else:
                sel.record()
                sel.step(event.type in {'NUMPAD_PLUS','EQUAL'})
            self.area.tag_redraw()
            return {'RUNNING_MODAL'}
        click = event.value=='PRESS' and event.type in {'LEFTMOUSE','L'}
        if not view or not (click or (sel.stroke is not None and event.type=='MOUSEMOVE')):
            return {'PASS_THROUGH'}
        face = self.face_at(context,view)
        if face is None:
            return {'RUNNING_MODAL'}
        if click:
            if event.type=='LEFTMOUSE' and event.shift:
                inputs = context.preferences.inputs
                threshold = inputs.drag_threshold_tablet if event.is_tablet else inputs.drag_threshold_mouse
                self.shift_press = (view, face, threshold)
                return {'RUNNING_MODAL'}
            sel.record()
            if event.type=='L' or (self.brush_mode in {'SEED','SEED_ADD'} and not (event.shift or event.ctrl)):
                region = sel.seed(face,context.scene.simplecut_angle,
                                  context.scene.simplecut_reach,event.type=='L')
                if self.brush_mode=='SEED_ADD':
                    sel.mask |= region
                else:
                    sel.mask[:] = region
                sel.batch = None
                self.area.tag_redraw()
                return {'RUNNING_MODAL'}
            sel.stroke = event.shift or (not event.ctrl and self.brush_mode!='REMOVE')
        self.paint_faces(context, view, face)
        return {'RUNNING_MODAL'}

    def cut_result(self,context):
        if self.lasso is not None:
            return self.lasso.parts(context)
        if self.marks:
            return cut_between(self.mesh,self.matrix,self.marks+[(self.profile,self.outlines[self.chosen])])
        return cut(self.mesh,self.matrix,self.profile,self.outlines,self.chosen)

    def add_mark(self):
        self.marks.append((self.profile,self.outlines[self.chosen]))
        self.lines = []
        self.stage = 'START'
        self.hint("Schnittstelle gemerkt · nächste Linie ziehen und deren Kontur wählen")

    def apply_results(self,context,results):
        self.finish()
        commit(context,self.obj,results,self.materials)
        self.report({'INFO'},"Zwei getrennte Mesh-Objekte erstellt.")

    def build_features(self,angle):
        surface = SurfaceSelection(self.mesh,self.matrix)
        endpoints = values(self.mesh.edges,'vertices',2,np.int32)
        sharp = endpoints[surface.manifold & (surface.dot <= cos(radians(angle)))]
        self.world = {int(i):Vector(surface.world[i]) for i in np.unique(sharp)}
        self.graph = {}
        for a,b in sharp.tolist():
            self.graph.setdefault(a,[]).append(b)
            self.graph.setdefault(b,[]).append(a)

    def anchor(self,context,view):
        region,rv,pos = view
        origin = view3d_utils.region_2d_to_origin_3d(region,rv,pos)
        direction = view3d_utils.region_2d_to_vector_3d(region,rv,pos)
        hit,_,_,face,obj,_ = context.scene.ray_cast(context.evaluated_depsgraph_get(),origin,direction)
        if not hit or obj.original!=self.obj:
            face = None
        if face is None:
            raise CutError("Auf eine sichtbare Modellkante klicken.")
        choices = []
        for a,b in self.mesh.polygons[face].edge_keys:
            if b not in self.graph.get(a,()):
                continue
            ends = [view3d_utils.location_3d_to_region_2d(region,rv,self.world[i]) for i in (a,b)]
            if None in ends:
                continue
            u,v = ends
            d = v-u
            t = min(1,max(0,(pos-u).dot(d)/max(d.length_squared,1e-12)))
            dist = (pos-u-t*d).length
            if dist<=18:
                choices.append((dist, a if t<0.5 else b))
        if not choices:
            raise CutError("Keine scharfe Kante unter dem Zeiger. Näher an die Kante klicken.")
        target = min(choices)[1]
        if self.path and target == self.path[0] and len(self.path)>=3:
            self.close_path()
        elif self.path:
            self.path.extend(self.route(target))
        else:
            self.path = [target]

    def route(self,target):
        start = self.path[-1]
        used = set(self.path)-{start,target}
        if target in self.path[1:-1]:
            raise CutError("Die Naht darf sich nicht selbst berühren.")
        todo = [(0,start)]
        prev,cost = {start:None},{start:0}
        while todo:
            d,v = heapq.heappop(todo)
            if v==target:
                path = []
                while v!=start:
                    path.append(v)
                    v = prev[v]
                return path[::-1]
            if d!=cost[v]:
                continue
            for n in self.graph.get(v,()):
                nd = d+(self.world[n]-self.world[v]).length
                if n not in used and nd<cost.get(n,float('inf')):
                    cost[n],prev[n] = nd,v
                    heapq.heappush(todo,(nd,n))
        raise CutError("Kein durchgehender scharfer Kantenpfad zum Anker.")

    def close_path(self):
        if len(self.path)<3:
            raise CutError("Mindestens drei Kantenpunkte für die Naht wählen.")
        self.path.extend(self.route(self.path[0])[:-1])
        self.stage = 'PREVIEW'
        self.hint("Geschlossene Naht prüfen · Enter schneidet · Esc verwirft")

    def nearest_contour(self,context,pointer):
        region,rv = self.region,self.rv
        origin = view3d_utils.region_2d_to_origin_3d(region,rv,pointer)
        direction = view3d_utils.region_2d_to_vector_3d(region,rv,pointer)
        hit,point,_,_,obj,_ = context.scene.ray_cast(context.evaluated_depsgraph_get(),origin,direction)
        if hit and obj.original==self.obj:
            return min(range(len(self.lines)),
                       key=lambda i:min((p-point).length_squared for p in self.lines[i]))
        def distance(line):
            points = [view3d_utils.location_3d_to_region_2d(region,rv,p) for p in line]
            return min(((p-pointer).length_squared for p in points if p is not None),default=float('inf'))
        return min(range(len(self.lines)),key=lambda i:distance(self.lines[i]))

    def choose(self,view):
        region,rv,p = view
        candidates = []
        for i,line in enumerate(self.lines):
            pts = [view3d_utils.location_3d_to_region_2d(region,rv,v) for v in line]
            for a,b in zip(pts,pts[1:]+pts[:1]):
                if a is None or b is None:
                    continue
                ab = b-a
                t = min(1,max(0,(p-a).dot(ab)/max(ab.length_squared,1e-12)))
                candidates.append(((p-a-t*ab).length,i))
        if candidates and min(candidates)[0] <= 30:
            self.chosen = min(candidates)[1]
        else:
            raise CutError("Zum Auswählen auf eine Konturlinie klicken.")
        self.preview_hint()

    def start_lasso(self, context, points, center):
        check_loop(points)
        depth = self.rv.view_rotation @ Vector((0,0,-1))
        bounds = [self.matrix @ Vector(corner) for corner in self.obj.bound_box]
        extent = max((p-center).length for p in bounds)*1.05
        near = center-depth*extent
        if self.rv.is_perspective:
            eye = self.rv.view_matrix.inverted().translation
            if (near-eye).dot(depth)<context.space_data.clip_start:
                near = eye+depth*context.space_data.clip_start
        inverse = self.matrix.inverted()
        def section(location):
            return [inverse @ view3d_utils.region_2d_to_location_3d(self.region,self.rv,p,location)
                    for p in points]
        pointer = sum(points,Vector((0,0)))/len(points)
        target = self.hit_point(context,(self.region,self.rv,pointer))
        if target is None:
            target = view3d_utils.region_2d_to_location_3d(self.region,self.rv,pointer,near)
        self.lasso = LassoCut(context,self.mesh,self.matrix,section(near),section(center+depth*extent),target)
        self.stage = 'PREVIEW'
        self.preview_hint()

    def hit_point(self, context, view):
        region,rv,p = view
        ray = view3d_utils.region_2d_to_vector_3d(region,rv,p)
        origin = view3d_utils.region_2d_to_origin_3d(region,rv,p)
        hit,point,_,_,obj,_ = context.scene.ray_cast(context.evaluated_depsgraph_get(), origin, ray)
        return point if hit and obj.original==self.obj else None

    def next_contour(self):
        if self.lasso is not None:
            self.lasso.choose((self.lasso.index+1)%len(self.lasso.labels))
        else:
            self.chosen = (self.chosen+1)%len(self.lines)
        self.preview_hint()

    def preview_hint(self):
        if self.lasso is not None:
            self.hint(f"Teil {self.lasso.index+1}/{len(self.lasso.labels)} in Orange · Tab wechselt · Enter trennt · Esc verwirft")
            return
        self.hint(f"Kontur {self.chosen+1}/{len(self.lines)} · Klick wählt · Tab wechselt · Enter schneidet · Esc verwirft")

    def modal(self,context,event):
        try:
            return self.handle(context,event)
        except CutError as exc:
            self.last_error = str(exc)
            self.report({'WARNING'},str(exc))
            self.hint(str(exc)+' · Esc verwirft')
            return {'RUNNING_MODAL'}
        except Exception as exc:
            self.finish()
            self.report({'ERROR'},str(exc))
            import traceback
            traceback.print_exc()
            return {'CANCELLED'}

    def handle(self,context,event):
        if self.request:
            action,self.request = self.request,None
            if action=='CANCEL':
                self.finish()
                return {'CANCELLED'}
            if action in {'ADD','REMOVE','SEED','SEED_ADD'}:
                self.brush_mode = action
                self.area.tag_redraw()
            elif action=='BACK':
                self.selection.undo()
                self.area.tag_redraw()
            elif action in {'GROW','SHRINK'}:
                self.selection.record()
                self.selection.step(action=='GROW')
                self.area.tag_redraw()
            elif action=='MARK':
                self.add_mark()
            elif action=='NEXT':
                self.next_contour()
            elif action=='APPLY':
                if self.mode=='REGION':
                    result = region_cut(self.mesh,set(self.selection.mask.nonzero()[0].tolist()))
                elif self.mode=='SEAM':
                    if self.stage!='PREVIEW':
                        self.close_path()
                        return {'RUNNING_MODAL'}
                    result = seam_cut(self.mesh,self.matrix,self.path)
                else:
                    result = self.cut_result(context)
                self.apply_results(context,result)
                return {'FINISHED'}
            return {'RUNNING_MODAL'}
        if event.type=='TIMER':
            return {'PASS_THROUGH'}
        if event.type in {'ESC','RIGHTMOUSE'} and event.value=='PRESS':
            self.finish()
            return {'CANCELLED'}
        view = view_at(context,self.area,event)
        if self.mode=='REGION':
            return self.region_event(context,event,view)
        if self.stage=='PREVIEW':
            if event.type in {'RET','NUMPAD_ENTER'} and event.value=='PRESS':
                if self.mode=='SEAM':
                    results = seam_cut(self.mesh,self.matrix,self.path)
                else:
                    results = self.cut_result(context)
                self.apply_results(context,results)
                return {'FINISHED'}
            if self.mode!='SEAM' and event.value=='PRESS':
                if event.type=='TAB':
                    self.next_contour()
                    return {'RUNNING_MODAL'}
                if event.type=='LEFTMOUSE' and view:
                    if self.lasso is None:
                        self.choose(view)
                    else:
                        point = self.hit_point(context,view)
                        if point is not None:
                            self.lasso.pick(point)
                            self.preview_hint()
                    return {'RUNNING_MODAL'}
            return {'PASS_THROUGH'}
        if self.mode=='SEAM':
            if event.value=='PRESS':
                if event.type=='LEFTMOUSE' and view:
                    self.anchor(context,view)
                    self.area.tag_redraw()
                    return {'RUNNING_MODAL'}
                if event.type in {'RET','NUMPAD_ENTER'}:
                    self.close_path()
                    return {'RUNNING_MODAL'}
                if event.type=='BACK_SPACE' and self.path:
                    self.path.pop()
                    self.area.tag_redraw()
                    return {'RUNNING_MODAL'}
            return {'PASS_THROUGH'}
        if not view and self.stage!='DRAW':
            return {'PASS_THROUGH'}
        if event.type=='LEFTMOUSE' and event.value=='PRESS' and self.stage=='START':
            self.last_error = ""
            self.region,self.rv,pos = view
            self.points = [pos,pos.copy()]
            self.stage = 'DRAW'
            return {'RUNNING_MODAL'}
        if self.stage!='DRAW':
            return {'PASS_THROUGH'}
        pos = Vector((event.mouse_x-self.region.x,event.mouse_y-self.region.y))
        if event.type=='MOUSEMOVE':
            if self.mode=='LINE':
                self.points[-1] = pos
            elif (pos-self.points[-1]).length>=2:
                self.points.append(pos)
            self.area.tag_redraw()
        if event.type=='LEFTMOUSE' and event.value=='RELEASE':
            self.stage = 'START'
            center = self.matrix @ (sum((Vector(c) for c in self.obj.bound_box), Vector())/8)
            pts = [self.points[0],pos]
            if self.mode=='PROFILE':
                stroke = self.points[1:]+[pos]
                tol = context.scene.simplecut_smoothing if context.scene.simplecut_smooth else 0
                stroke = [p for i,p in enumerate(stroke) if i==0 or (p-stroke[i-1]).length>0.01]
                if closed_stroke(stroke,16*context.preferences.system.ui_scale):
                    # Simplify cyclically and discard the duplicated closing point.
                    loop = simplify(stroke[:-1]+[stroke[0]],tol)[:-1]
                    self.start_lasso(context,loop,center)
                    return {'RUNNING_MODAL'}
                pts = simplify(stroke,tol)
            if (pos-self.points[0]).length<5:
                raise CutError("Eine längere Linie ziehen oder einen Bereich umkreisen.")
            self.profile = make_profile(self.region,self.rv,pts,center)
            self.outlines = preview(self.mesh,self.matrix,self.profile)
            self.lines = [o[2] for o in self.outlines]
            self.chosen = self.nearest_contour(context,pts[0].lerp(pts[-1],0.5))
            self.stage = 'PREVIEW'
            self.preview_hint()
        return {'RUNNING_MODAL'}


class SIMPLECUT_OT_export(bpy.types.Operator):
    bl_idname = 'simplecut.export_parts'
    bl_label = 'Teile einzeln exportieren'
    directory: StringProperty(subtype='DIR_PATH')
    format: EnumProperty(items=[('STL','STL',''),('OBJ','OBJ','')],default='STL')

    @classmethod
    def poll(cls,context):
        return context.mode=='OBJECT' and any(o.type=='MESH' for o in context.selected_objects)

    def invoke(self,context,event):
        context.window_manager.fileselect_add(self)
        return {'RUNNING_MODAL'}

    def execute(self,context):
        folder = bpy.path.abspath(self.directory)
        if not os.path.isdir(folder):
            self.report({'ERROR'},"Bitte einen vorhandenen Zielordner wählen.")
            return {'CANCELLED'}
        original = list(context.selected_objects)
        active = context.view_layer.objects.active
        count = 0
        try:
            for obj in original:
                obj.select_set(False)
            for obj in original:
                if obj.type!='MESH':
                    continue
                name = bpy.path.clean_name(obj.name) or 'Teil'
                suffix = '.'+self.format.lower()
                path = os.path.join(folder,name+suffix)
                n = 1
                while os.path.exists(path):
                    path = os.path.join(folder,f'{name}_{n:02d}'+suffix)
                    n += 1
                obj.select_set(True)
                context.view_layer.objects.active = obj
                if self.format=='STL':
                    status = bpy.ops.wm.stl_export(filepath=path,export_selected_objects=True)
                else:
                    status = bpy.ops.wm.obj_export(filepath=path,export_selected_objects=True,
                                                   export_triangulated_mesh=False,export_materials=False)
                if 'FINISHED' not in status:
                    raise RuntimeError('Export abgebrochen: '+obj.name)
                obj.select_set(False)
                count += 1
        except (RuntimeError,OSError) as exc:
            self.report({'ERROR'},f'{count} Dateien exportiert. {exc}')
            return {'CANCELLED'}
        finally:
            for obj in original:
                obj.select_set(True)
            context.view_layer.objects.active = active
        self.report({'INFO'},f'{count} Teile als {self.format} exportiert.')
        return {'FINISHED'}


class SIMPLECUT_PT_panel(bpy.types.Panel):
    bl_label = 'SimpleCut'
    bl_idname = 'SIMPLECUT_PT_panel'
    bl_space_type = 'VIEW_3D'
    bl_region_type = 'UI'
    bl_category = 'SimpleCut'

    def draw(self,context):
        ui = self.layout
        tool = sessions.get(context.window.as_pointer())
        if tool:
            def button(layout,action,text,icon='NONE'):
                layout.operator('simplecut.action',text=text,icon=icon,
                                depress=action==tool.brush_mode).action=action
            if tool.mode=='REGION':
                ui.label(text='1. Körperteil anklicken')
                button(ui,'SEED','Neu auswählen','RESTRICT_SELECT_OFF')
                button(ui,'SEED_ADD','Bereich dazu anklicken','ADD')
                ui.label(text='Umschalt-Klick ergänzt ein Teil')
                ui.prop(context.scene,'simplecut_reach')
                ui.prop(context.scene,'simplecut_angle')
                ui.label(text='2. Grenze mit dem Pinsel korrigieren')
                row = ui.row(align=True)
                button(row,'ADD','Dazumalen','ADD')
                button(row,'REMOVE','Abziehen','REMOVE')
                ui.prop(context.scene,'simplecut_brush')
                row = ui.row(align=True)
                button(row,'GROW','Rand erweitern')
                button(row,'SHRINK','Verkleinern')
                button(ui,'BACK','Letzten Schritt zurück','LOOP_BACK')
            elif tool.lasso is not None:
                ui.label(text=f'Ausgewähltes Teil {tool.lasso.index+1} von {len(tool.lasso.labels)}')
                if len(tool.lasso.labels)>1:
                    button(ui,'NEXT','Nächstes Teil')
            elif tool.lines:
                ui.label(text=f'Kontur {tool.chosen+1} von {len(tool.lines)}')
                if tool.mode=='LINE':
                    button(ui,'MARK','Weitere Schnittstelle setzen','ADD')
                if len(tool.lines)>1:
                    button(ui,'NEXT','Nächste Kontur')
            else:
                ui.label(text='Linie ziehen oder Bereich umkreisen' if tool.mode=='PROFILE' else 'Im Modell zeichnen oder Anker setzen')
            if tool.last_error:
                ui.label(text=tool.last_error, icon='ERROR')
            row = ui.row()
            row.enabled = tool.mode in {'REGION','SEAM'} or tool.stage=='PREVIEW'
            button(row,'APPLY','Teile trennen','CHECKMARK')
            button(ui,'CANCEL','Abbrechen','X')
            return
        row = ui.row(align=True)
        row.operator('wm.stl_import',text='STL öffnen')
        row.operator('wm.obj_import',text='OBJ öffnen')
        ui.operator('screen.region_quadview',text='Einzelansicht / Quad View')
        ui.separator()
        ui.operator('simplecut.cut',text='Körperteil auswählen',icon='RESTRICT_SELECT_OFF').mode='REGION'
        ui.operator('simplecut.cut',text='Geraden Schnitt zeichnen').mode='LINE'
        ui.operator('simplecut.cut',text='Freihandprofil zeichnen').mode='PROFILE'
        ui.prop(context.scene,'simplecut_smooth')
        if context.scene.simplecut_smooth:
            ui.prop(context.scene,'simplecut_smoothing')
        ui.separator()
        ui.operator('simplecut.cut',text='Naht auf scharfen Kanten').mode='SEAM'
        ui.prop(context.scene,'simplecut_angle')
        ui.separator()
        row = ui.row(align=True)
        for fmt in ('STL','OBJ'):
            row.operator('simplecut.export_parts',text=fmt+' je Teil').format=fmt


classes = (SIMPLECUT_OT_action,SIMPLECUT_OT_cut,SIMPLECUT_OT_export,SIMPLECUT_PT_panel)


def register():
    for cls in classes:
        bpy.utils.register_class(cls)
    bpy.types.Scene.simplecut_smooth = BoolProperty(name='Strich glätten',default=True)
    bpy.types.Scene.simplecut_smoothing = FloatProperty(name='Glättung (Pixel)',default=4,min=0.1,max=25)
    bpy.types.Scene.simplecut_reach = FloatProperty(name='Reichweite (% Modellgröße)',default=20,min=1,max=200)
    bpy.types.Scene.simplecut_brush = FloatProperty(name='Pinselradius (Pixel)',default=18,min=1,max=150)
    bpy.types.Scene.simplecut_angle = FloatProperty(name='Kantenwinkel (Grad)',default=35,min=1,max=175)


def unregister():
    for key in ('simplecut_smooth','simplecut_smoothing','simplecut_angle','simplecut_reach','simplecut_brush'):
        delattr(bpy.types.Scene,key)
    for cls in reversed(classes):
        bpy.utils.unregister_class(cls)
