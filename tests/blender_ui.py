import sys, traceback, os
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
import bpy
from bpy_extras.view3d_utils import location_3d_to_region_2d
from mathutils import Vector
import simplecut

def steps():
    simplecut.register()
    ctx=bpy.context
    win=ctx.window_manager.windows[0]
    area=next(a for a in win.screen.areas if a.type=='VIEW_3D')
    def regions():return [r for r in area.regions if r.type=='WINDOW']
    def dispatch(t,v,xy,**modifiers):
        win.event_simulate(type=t,value=v,x=int(xy[0]),y=int(xy[1]),**modifiers)
    def op(name,fn):
        with ctx.temp_override(window=win,area=area,region=regions()[-1]):
            print(name,fn(),flush=True)
    op('QUAD',bpy.ops.screen.region_quadview)
    yield 0.8
    assert len(regions())==4
    reg=regions()[0]
    with ctx.temp_override(window=win,area=area,region=reg):
        center=location_3d_to_region_2d(reg,ctx.region_data,Vector())
        assert center is not None
        x,y=int(reg.x+center.x),int(reg.y+center.y)
        assert bpy.ops.simplecut.cut('INVOKE_DEFAULT',mode='LINE')=={'RUNNING_MODAL'}
    for t,v,p in [('MOUSEMOVE','NOTHING',(x-80,y)),('LEFTMOUSE','PRESS',(x-80,y)),('MOUSEMOVE','NOTHING',(x+80,y)),('LEFTMOUSE','RELEASE',(x+80,y)),('RET','PRESS',(x+80,y))]:
        dispatch(t,v,p)
        yield .3
    assert len([o for o in ctx.scene.objects if o.type=='MESH'])==2, [o.name for o in ctx.scene.objects]
    assert len(ctx.selected_objects)==2
    print('PASS actual Quad View drag / Enter / two selected objects',flush=True)
    op('UNDO',bpy.ops.ed.undo)
    yield .4
    assert len([o for o in ctx.scene.objects if o.type=='MESH'])==1
    print('PASS UI undo',flush=True)
    import bmesh
    from mathutils import Matrix, Quaternion
    box=bpy.context.active_object
    bm=bmesh.new()
    for height in (1.6,-1.6):
        bmesh.ops.create_cube(bm,size=1.25,matrix=Matrix.Translation((0,0,height)))
    bmesh.ops.create_cube(bm,size=.65,matrix=Matrix.Translation((-1.2,0,1.6)))
    bm.to_mesh(box.data)
    bm.free()
    area=next(a for a in win.screen.areas if a.type=='VIEW_3D')
    reg=regions()[-1]
    with ctx.temp_override(window=win,area=area,region=reg):
        rv=ctx.region_data
        rv.view_rotation=Quaternion((1,0,0,0))
        rv.view_perspective='ORTHO'
        rv.view_location=(0,0,0)
        rv.view_distance=5
    yield .5
    with ctx.temp_override(window=win,area=area,region=reg):
        c=location_3d_to_region_2d(reg,ctx.region_data,Vector((0,0,2.225)))
        xy=(reg.x+c.x,reg.y+c.y)
        assert bpy.ops.simplecut.cut('INVOKE_DEFAULT',mode='REGION')=={'RUNNING_MODAL'}
    yield .3
    dispatch('L','PRESS',xy)
    yield .4
    tool=simplecut.sessions[win.as_pointer()]
    assert tool.selection.mask.sum()==6,tool.selection.mask
    assert (tool.selection.centers[tool.selection.mask,2]>0).all()
    op('SUBTRACT',lambda:bpy.ops.simplecut.action(action='REMOVE'))
    yield .3
    dispatch('LEFTMOUSE','PRESS',xy)
    yield .2
    dispatch('LEFTMOUSE','RELEASE',xy)
    yield .2
    assert tool.selection.mask.sum()==5
    op('RESTORE',lambda:bpy.ops.simplecut.action(action='BACK'))
    yield .3
    assert tool.selection.mask.sum()==6
    op('ADD AREA',lambda:bpy.ops.simplecut.action(action='SEED_ADD'))
    yield .3
    ctx.scene.simplecut_angle=120
    ctx.scene.simplecut_reach=200
    with ctx.temp_override(window=win,area=area,region=reg):
        p=location_3d_to_region_2d(reg,ctx.region_data,Vector((-1.2,0,1.925)))
    side=(reg.x+p.x,reg.y+p.y)
    op('PAINT MODE',lambda:bpy.ops.simplecut.action(action='ADD'))
    yield .3
    ctx.scene.simplecut_angle=1
    ctx.scene.simplecut_reach=1
    dispatch('LEFTMOUSE','PRESS',side,shift=True)
    yield .2
    dispatch('MOUSEMOVE','NOTHING',(side[0]+10,side[1]),shift=True)
    yield .2
    dispatch('LEFTMOUSE','RELEASE',(side[0]+10,side[1]),shift=True)
    yield .2
    assert tool.selection.mask.sum()==7, 'Dragging must paint only the visible face'
    op('UNDO STROKE',lambda:bpy.ops.simplecut.action(action='BACK'))
    yield .3
    assert tool.selection.mask.sum()==6
    dispatch('LEFTMOUSE','PRESS',side,shift=True)
    yield .2
    dispatch('LEFTMOUSE','RELEASE',side,shift=True)
    yield .2
    assert tool.selection.mask.sum()==12, 'A click must add the separate island'
    op('UNDO CLICK',lambda:bpy.ops.simplecut.action(action='BACK'))
    yield .3
    assert tool.selection.mask.sum()==6
    print('PASS Shift-click adds a whole island, Shift-drag paints, each undoes once',flush=True)
    op('ADD AREA',lambda:bpy.ops.simplecut.action(action='SEED_ADD'))
    yield .3
    ctx.scene.simplecut_angle=120
    ctx.scene.simplecut_reach=200
    dispatch('LEFTMOUSE','PRESS',side)
    yield .2
    dispatch('LEFTMOUSE','RELEASE',side)
    yield .2
    assert tool.selection.mask.sum()==12,tool.selection.mask
    assert (tool.selection.centers[tool.selection.mask,2]>0).all()
    op('APPLY',lambda:bpy.ops.simplecut.action(action='APPLY'))
    yield .6
    assert len(ctx.selected_objects)==2 and sorted(len(o.data.polygons) for o in ctx.selected_objects)==[6,12]
    print('PASS visible foreground isolation, brush, correction and panel apply',flush=True)
    bpy.ops.wm.quit_blender()
    return
st=steps()
def tick():
    try:return next(st)
    except StopIteration:return None
    except BaseException:
        traceback.print_exc()
        sys.stderr.flush()
        os._exit(1)
bpy.app.timers.register(tick,first_interval=1.6)
