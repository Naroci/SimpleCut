"""Export the effective viewport keymap. Run in a separate windowed Blender process."""
import json
import sys
from pathlib import Path

import bpy

OPERATORS = {
    "view3d.rotate", "view3d.move", "view3d.zoom", "view3d.view_selected",
    "view3d.view_all", "view3d.view_axis", "view3d.view_persportho",
    "view3d.view_orbit", "view3d.view_pan", "screen.region_quadview",
    "view3d.view_roll",
}


def export():
    wm = bpy.context.window_manager
    prefs = bpy.context.preferences
    bindings = []
    for keymap in wm.keyconfigs.user.keymaps:
        if keymap.name not in {"3D View", "Screen", "Screen Editing"}:
            continue
        for item in keymap.keymap_items:
            if not item.active or item.idname not in OPERATORS:
                continue
            modifiers = [name for name in ("shift", "ctrl", "alt", "oskey")
                         if getattr(item, name) == 1]
            bindings.append(dict(operator=item.idname, event=item.type, value=item.value,
                                 modifiers=modifiers, direction=item.direction,
                                 properties={k: getattr(item.properties, k) for k in item.properties.keys()}))
    if not bindings:
        raise RuntimeError("Blender must initialize the UI keymap before export")
    area = next(a for a in bpy.context.screen.areas if a.type == "VIEW_3D")
    space = area.spaces.active
    with bpy.context.temp_override(area=area, region=next(r for r in area.regions if r.type == "WINDOW")):
        if not space.region_quadviews:
            bpy.ops.screen.region_quadview()
        region = space.region_quadviews[2]
        sync, lock = region.show_sync_view, region.lock_rotation
    profile = dict(blender=bpy.app.version_string, preset=wm.keyconfigs.active.name,
                   inputs={k: getattr(prefs.inputs, k) for k in (
                       "view_rotate_method", "view_rotate_sensitivity_turntable", "view_zoom_method",
                       "view_zoom_axis", "invert_mouse_zoom", "invert_zoom_wheel",
                       "use_zoom_to_mouse", "use_mouse_depth_navigate", "use_rotate_around_active",
                       "use_auto_perspective", "use_mouse_emulate_3_button", "use_emulate_numpad")},
                   rotation_step=prefs.view.rotation_angle, smooth_ms=prefs.view.smooth_view,
                   sync_quad=sync, lock_quad=lock, bindings=bindings)
    target = Path(sys.argv[sys.argv.index("--") + 1])
    target.write_text(json.dumps(profile, indent=2) + "\n", encoding="utf-8")
    bpy.ops.wm.quit_blender()


bpy.app.timers.register(export, first_interval=0.5)
