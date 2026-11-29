# SimpleCut

**SimpleCut Desktop** lets you select faces on a 3D model, separate them along mesh edges, then move or export the resulting objects. It opens and exports **STL, OBJ, PLY, glTF, GLB, 3MF, FBX and BLEND**. The bundled trench soldier, `Grabensoldat.stl`, opens on startup. Choose **Open** or drag a file into the window to load your own model.

[Build and run the desktop app](desktop/README.md#native-builds) · [Cross-compile from Linux](desktop/README.md#cross-compiling-from-linux) · [Blender add-on](#simplecut-for-blender)

## Walkthrough: separate the shoulder plate

### 1. Select the plate

Activate **Select** on the left and hover over the broad front face of the shoulder plate. Yellow shows the proposed selection. Scroll up to grow it or down to shrink it. **Left-click** to confirm. Cyan dashes now move around the boundary. Hidden sections remain visible through the model. Switch to **Quad View** to inspect the same selection from the top, front, right and perspective views.

![The shoulder plate highlighted in yellow with a cyan selection boundary](docs/bilder/auswahl-platte.png)

### 2. Add missing faces and remove part of the cloak

Keep **Select** active and inspect the lower edge of the plate.

| What you see | What to do |
| --- | --- |
| Part of the plate is missing | Hold **Shift** and point at the missing piece. It appears **green with a white outline**. Adjust the region with the scroll wheel, then **Shift + left-click** to add it. |
| The selection includes some of the cloak | Hold **Ctrl + Shift** and point at the unwanted faces. They appear **red with a white outline**. Adjust the region and **Ctrl + Shift + left-click** to remove it. |

![The same area below the plate, showing the green add preview on the left and red remove preview on the right](docs/bilder/auswahl-hinzufuegen-entfernen.png)

The preview shows exactly what the next click will change. Release the keys before clicking to leave the selection as it was. On macOS, use the physical **Control (⌃)** key for selection edits.

### 3. Choose a cap and separate the plate

Choose **Cut**, click a preview tile and press **Separate Selection**. The fill applies to both the detached plate and the opening in the body.

- **Open** leaves both boundaries open.
- **Follow Shape** closes each side along the three-dimensional rim. Use it for an uneven contact surface such as the shoulder joint.
- **Flat Fill** creates a planar cap on each side. Additional faces bridge an uneven rim to the cap plane.

![Cut tool with three clickable cap previews and Follow Shape selected](docs/bilder/schulterpanzer-fuellvorschau.png)

### 4. Move the detached plate

The **Objects** list now contains the body and the shoulder plate. Hover over a row to identify the object by its light blue outline. Click the plate's row, choose **Move**, then drag the **red X arrow** until the plate clears the body. Green and blue move it along the world Y and Z axes. Release to apply the move or press **Esc** during the drag to cancel it.

![The detached shoulder plate moved to the side of the body](docs/bilder/schulterplatte-verschoben.png)

**Ctrl + Z** undoes a step and **Ctrl + Y** redoes it. To refine the original face selection, undo the move and then the cut. History holds up to 4,096 steps per open document, subject to a memory budget for large mesh edits.

## Other desktop tools

- **Navigation and Quad View.** Drag with the middle mouse button to orbit the free camera. Hold **Shift** and middle-drag to pan. The wheel zooms outside part selection. Click **Quad View** or press **Ctrl + Alt + Q** for four views. Object edits appear in every pane. [Navigation bindings and profile](desktop/README.md#controls)
- **Selection Settings.** Click the sliders under **Select**. Start with **Automatic**. Try **Plates and Edges** for armor, **Narrow Connections** for a neck, **Mesh Island** for a disconnected part and **Concave Seams** for inward folds. **Join Islands** and **Island Gap** help when the helmet and head occupy separate mesh islands. On the example helmet shell, one scroll step grows the proposed selection to the neck.
- **Rotate and Scale.** Drag a colored ring to rotate around the object's center. Drag a square handle to scale along one world axis, or the white center handle to scale uniformly. All three transform tools use the same axis colors and work in the orthographic panes. [Move](docs/bilder/bewegen-quad.png) · [Rotate](docs/bilder/drehen-quad.png) · [Scale](docs/bilder/skalieren-quad.png)
- **Objects and Properties.** Scroll the object list with the wheel. Expand **Properties** below the viewport to see the name, position, dimensions, rotation, vertex and triangle counts, material and source file. SimpleCut treats one unit in a unitless STL, OBJ or PLY file as one millimeter. [Example properties](docs/bilder/eigenschaften.png)
- **Shaders, lighting and color.** The sphere button beside **Single** opens the appearance palette. Its previews show six surface shaders, including **Hologram**, and five lighting setups. Each group can be switched off independently. **Wireframe** shows polygon edges. **Base Color** colors faces without a material. [Appearance palette](docs/bilder/palette.png)

## Export the result

| What to save | How |
| --- | --- |
| Body and plate together | Choose **Export → Entire Model**, then set the format, file name and destination folder. |
| Just the plate or selected faces | Click the object or confirm a face selection. Choose **Export → Current Selection**. You can export a face selection before separating it. |
| One file for each object | Click **Export Collection**, choose the format and destination folder, check the file preview and export. The same option is called **Single Collection** in the regular export dialog. |

A collection keeps the objects' edited positions and names each file `SourceName.ObjectName.extension`. For example, exporting the objects `Shield` and `Helmet` from `Model.v2.obj` produces the two STL files shown below.

![Export Collection dialog with the format, destination folder and file preview for Shield and Helmet](docs/bilder/collection-direktexport.png)

STL stores triangle geometry. When exporting OBJ, keep the OBJ and any generated MTL file together. BLEND import and export require a local Blender installation, version 4.2 or later. [Details for all eight formats](desktop/README.md#files-and-appearance)

## SimpleCut for Blender

The Blender add-on separates a selected mesh cross section into two independently selectable objects. Both sides receive matching quad caps. With a face selection, the orange geometry becomes the new object.

### Installation

Build the installable archive using the second command under [Local checks](#local-checks). In Blender 4.2 or later, open **Edit → Preferences → Add-ons**, use the top-right menu to choose **Install from Disk…** and open **simplecut-0.1.3.zip**. Press **N** in the 3D viewport and open the **SimpleCut** tab. The add-on has been tested with Blender 5.0.1.

### Select a body part with the mouse

Start **Select Body Part** and click the model. The orange proposal grows across neighboring faces within the configured edge angle and reach. Click again after changing either setting. For a separate mesh island, hover over it and press **L**.

**Shift + left-click** adds the part under the pointer in any selection mode. It adds an entire unselected island. On a continuous mesh or an already partially selected island, the edge angle and reach determine how far the addition extends. **Shift-drag** paints additional faces.

Use **Click to Add Region** to add other regions of the same object. In this mode **L** adds the entire island under the pointer. **Paint to Add** and **Paint to Remove** act on connected visible faces under the brush. Orbit to paint the back. **Grow Boundary**, **Shrink Boundary** and **Undo Last Step** provide finer control. Choose **Separate Parts** to apply or **Cancel** to discard. To cut across existing triangles, use a drawn cut.

### Detach an arm along a line

1. Import STL or OBJ into Blender or open a BLEND file. Select the mesh in Object Mode.
2. Optionally switch to **Single / Quad View**. Choose **Draw Straight Cut** and drag in the desired pane. The plane extends through the model along the viewing direction. An orthographic view makes that direction easier to judge.
3. Click the contour on the arm. The active contour appears orange. If contours overlap, press **Tab** to cycle or click the contour in another pane.
4. If the arm is attached at both shoulder and wrist, choose **Mark Another Cut** and mark the second boundary. **Separate Parts** or **Enter** separates and caps both pieces. **Esc** cancels the preview. Blender's Undo restores the original mesh.
5. Both resulting objects are selected. **STL per Part** or **OBJ per Part** writes a file for each selected mesh. Existing file names receive a numeric suffix. STL triangulates faces. OBJ and BLEND retain quads. The add-on's OBJ part exporter writes geometry only.

### Freehand profiles and edge seams

Start **Draw Freehand Profile** in Object Mode. To cut a loop, hold the left mouse button, trace a region and release near the start. The preview highlights the hit part in orange. Use **Next Part** for multiple disconnected hits. Choose **Separate Parts** or press **Enter** to apply. The closed outline extends into the scene along the drawing view.

An open freehand line creates a curved cut along the view direction. Draw in one direction from start to finish. The end segments extend past the model. Optional smoothing simplifies the stroke using a pixel tolerance.

Use **Trace Sharp Edges** for a closed seam on the surface. It connects the anchors you click along mesh edges that meet the angle threshold. Click near a visible edge and add anchors at branches. Orbit as needed. **Backspace** removes the last path segment. **Enter** closes the seam along available edges. Press **Enter** again to separate the parts. The mesh must contain a continuous edge path that separates the region.

### Caps and mesh state

Simple cross sections receive a regular quad grid. For tubes, the cap connects the outer and inner boundaries. More complex planar contours can produce irregular quads. The add-on checks the contour before applying the cut. A fused arm needs a seam that fully separates it. Open, self-intersecting or non-manifold meshes may need repair in Blender.

The cut operates on the visible, evaluated mesh. Applying it bakes modifiers and the current shape-key state into the new meshes. Save the BLEND file before cutting if you want to keep editing those parameters. Both parts retain their original placement.

### Local checks

```sh
blender -b --factory-startup --python-exit-code 1 --python tests/blender_smoke.py
blender -b --command extension build --source-dir simplecut --output-dir .
```

### Trench soldier example

The [example folder](Beispiele) contains a Blender file with four separately selectable objects and an STL export for each. The arm has boundaries at the shoulder and wrist. The hand stays with the equipment. The base has boundaries at both soles. The BLEND file shows the original positions and the preview shows the parts spread apart.

New cap faces carry the integer face attribute `simplecut_cap` with value 1. The torso retains 31 open edges from the source mesh. Their positions were checked against the original.
