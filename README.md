# SimpleCut

**SimpleCut Desktop** lets you select faces on a 3D model, separate them along mesh edges, then move or export the resulting objects. It opens and exports **STL, OBJ, PLY, glTF, GLB, 3MF, FBX and BLEND**. Release builds start with an empty viewport. Choose **Open**, drop a model into the window or pass its path on the command line.

[Build and run the desktop app](desktop/README.md#native-builds) · [Cross-compile from Linux](desktop/README.md#cross-compiling-from-linux)

## Walkthrough: separate the shoulder plate

Open the [trench soldier example](desktop/assets/Grabensoldat.stl) to follow this walkthrough.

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

Click the eye at the right of an **Objects** row to hide that object in Single and Quad View. Click the crossed-out eye to show it again. Hidden objects stay in the document and are included in **Entire Model** and **Collection** exports.

![The detached shoulder plate is hidden in all four views. Its row in Objects shows a crossed-out eye.](docs/bilder/object-visibility.png)

Use the **Undo** and **Redo** arrows after **Export Collection**, or press **Ctrl + Z** and **Ctrl + Y**. To refine the original face selection, undo the move and then the cut. History holds up to 4,096 steps per open document, subject to a memory budget for large mesh edits.

## Delete faces or a whole object

**Selected Faces** uses the selection you confirmed with **Select**. Choose **Delete**, pick **Open**, **Follow Shape** or **Flat Fill** for the remaining surface, then click **Delete Selected Faces**.

![Delete options for the selected shoulder faces and the remaining surface](docs/bilder/delete-faces.png)

**Whole Object** removes one complete object, including disconnected pieces. To delete the separated shoulder plate, choose **Whole Object**, click the **Target** field (it reads **Select Object** when empty), then hover over the plate in any viewport. Its light blue outline identifies the target. Click the plate to select it, check its name, then click **Delete Object**. Press **Esc** to cancel picking.

![Picking the detached shoulder plate with the cube cursor and light blue hover outline](docs/bilder/delete-pick.png)

**Ctrl + Z** restores the geometry and selection. **Ctrl + Y** repeats the deletion.

## Select one side of a line

Choose the target in **Objects**, activate **Select**, and set **Selection Method** to **Line Half**. Drag a line across the model in any pane. It defines a plane through the depth of that view. Move the pointer to either side to preview its faces in yellow.

![A line drawn across the trench soldier with the upper half highlighted](docs/bilder/line-half.png)

- Drag a **red X**, **green Y** or **blue Z** arrow in either direction to move the plane and its pivot along a world axis. Drag the white square to move in the plane of the current view. When an axis points straight into the view, drag its offset handle vertically.
- Drag a colored ring to rotate the plane around its pivot. **Angle Snap** offers **Free**, **15°**, **45°** and **90°** steps measured from the start of that drag.
- Click the desired side away from the handles to confirm. **Esc** discards the plane and restores the previous selection. In Quad View every pane edits the same plane. [Quad View example](docs/bilder/line-half-quad.png)

The plane classifies whole triangles by their centers, including hidden faces and disconnected islands of the active object. On a coarse mesh, the boundary follows existing triangle edges. You can refine the result with **Shift** or **Ctrl + Shift**, export it with **Current Selection**, or open **Cut** to separate it.

## Other desktop tools

- **Navigation and Quad View.** Drag with the middle mouse button to orbit the free camera. Hold **Shift** and middle-drag to pan. The wheel zooms outside part selection. Click **Quad View** or press **Ctrl + Alt + Q** for four views. Object edits appear in every pane. [Navigation bindings and profile](desktop/README.md#controls)
- Drag the inner edge of either sidebar to resize it in Single or Quad View. The arrows in **Tools** and **Objects** collapse the sidebars and restore their widths. Click **Properties** to collapse or expand the bottom panel.
- The clock before **Open** lists the last 12 successfully opened models, most recent first. Choose a filename to reopen it.
- **Selection Settings.** Choose **Select → Part** and expand **Selection Settings**. Start with **Automatic**. Try **Plates and Edges** for armor, **Narrow Connections** for a neck, **Mesh Island** for a disconnected part and **Concave Seams** for inward folds. **Join Islands** and **Island Gap** help when the helmet and head occupy separate mesh islands. On the example helmet shell, one scroll step grows the proposed selection to the neck. Hover over a tile or comparison image for its explanation. [Illustrated selection settings](docs/bilder/selection-settings.png)
- **Rotate and Scale.** Drag a colored ring to rotate around the object's center. Drag a square handle to scale along one world axis, or the white center handle to scale uniformly. All three transform tools use the same axis colors and work in the orthographic panes. [Move](docs/bilder/bewegen-quad.png) · [Rotate](docs/bilder/drehen-quad.png) · [Scale](docs/bilder/skalieren-quad.png)
- **Objects and Properties.** Scroll the object list with the wheel. Expand **Properties** below the viewport to see the name, position, dimensions, rotation, vertex and triangle counts, material and source file. SimpleCut treats one unit in a unitless STL, OBJ or PLY file as one millimeter. [Example properties](docs/bilder/eigenschaften.png)
- **Shaders, lighting and color.** The sphere button beside **Single** opens the appearance palette. Its previews show six surface shaders, including **Hologram**, and five lighting setups. Each group can be switched off independently. **Wireframe** shows polygon edges. **Base Color** colors faces without a material. [Appearance palette](docs/bilder/palette.png)

## Export the result

| What to save | How |
| --- | --- |
| Body and plate together | Choose **Export → Entire Model**, then set the format, file name and destination folder. |
| Just the plate or selected faces | Click the object or confirm a face selection. Choose **Export → Current Selection**. You can export a face selection before separating it. |
| One file for each object | Click **Export Collection**, choose the format and destination folder, check the file preview and export. In the regular export dialog, choose the **Collection** tile. |

In both export dialogs, click the folder button beside **Destination Folder**. Choose a standard folder under **Places** or a mounted drive under **Devices**, browse to your destination and click **Select Folder**. You can also create a folder from the picker.

![Export scope tiles for Entire Model, Current Selection and Collection](docs/bilder/export-scope.png)

A collection keeps the objects' edited positions and names each file `SourceName.ObjectName.extension`. For example, exporting the objects `Shield` and `Helmet` from `Model.v2.obj` produces the two STL files shown below.

![Export Collection dialog with the format, destination folder and file preview for Shield and Helmet](docs/bilder/collection-direktexport.png)

STL stores triangle geometry. When exporting OBJ, keep the OBJ and any generated MTL file together. BLEND import and export require a local Blender installation, version 4.2 or later. [Details for all eight formats](desktop/README.md#files-and-appearance)

## Trench soldier example

The [example folder](Beispiele) contains a Blender file with four separately selectable objects and an STL export for each. The arm has boundaries at the shoulder and wrist. The hand stays with the equipment. The base has boundaries at both soles. The BLEND file shows the original positions and the preview shows the parts spread apart.

New cap faces carry the integer face attribute `simplecut_cap` with value 1. The torso retains 31 open edges from the source mesh. Their positions were checked against the original.
