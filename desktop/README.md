# SimpleCut Desktop

SimpleCut is a C++20 desktop model editor built with Qt 6.10.2 Widgets, QRhi and Assimp. Release builds start with an empty viewport. Debug builds open the [trench soldier example](assets/Grabensoldat.stl) when launched without a file. Click **Open**, use the system Open shortcut, drop a file into the window or pass its path as the first command-line argument. Imports lasting longer than 350 ms show the file name and current step over the viewport until the first frame appears.

**Open Model** lists available system folders under **Places** and mounted drives under **Devices**. Click a location to browse it. SimpleCut uses the folders configured by the operating system, including redirected or localized directories.

[Illustrated walkthrough for separating the shoulder plate](../README.md#walkthrough-separate-the-shoulder-plate)

## Controls

| Action | Bundled Blender profile |
| --- | --- |
| Orbit / pan | Middle-drag / Shift + middle-drag |
| Zoom | Scroll or Ctrl + middle-drag vertically |
| Frame model | Home or Numpad Decimal. Hold Ctrl to frame all views. |
| Axis views | Numpad 1, 3, 7. Hold Ctrl for the opposite side. |
| Orbit in steps | Numpad 2, 4, 6, 8 |
| Toggle perspective | Numpad 5 |
| Toggle Quad View | Ctrl + Alt + Q or the view buttons |
| Select part | Activate **Select**, hover, adjust with the wheel and left-click. |
| Add faces | Hold Shift, adjust the green preview with the wheel, then Shift + left-click. |
| Remove faces | Hold Ctrl + Shift, adjust the red preview with the wheel, then Ctrl + Shift + left-click. |
| Delete faces or an object | Choose **Delete → Selected Faces** or **Whole Object**. Click **Target** to pick an object in any viewport, then click the delete button. |
| Undo / redo | Click the arrows after **Export Collection**, or use Ctrl + Z / Ctrl + Y. Ctrl + Shift + Z also redoes. |
| Recent models | Click the clock before **Open** to reopen a recently imported file. |
| Workspace panels | Drag a sidebar divider to resize it. Click the arrow inside **Tools**, **Objects** or **Properties** to collapse or expand that panel. |
| Export | **Export**, Ctrl + S or the platform Save As shortcut. On macOS use ⌘S. |
| Appearance palette | Sphere button beside **Single**. Esc closes the palette. |

**Quad View** places Top at upper left, Front at lower left, Right at lower right and the free camera at upper right. The orthographic views start with the free camera's framing and keep their orientations locked. Pan and zoom use the pane under the pointer. Numpad orbit, projection and axis commands address the free camera even from a locked pane.

The bundled [navigation profile](assets/blender-navigation.json) captures the active user keymap and preferences from Blender 5.0.1, including turntable orbit at 0.4° per pixel, vertical dolly, 15° orbit steps and quad locks. The viewer frames the full model. Mouse and keyboard bindings have been tested. Physical touchpad gestures and 3Dconnexion devices have not been verified. To capture another profile, run Blender with an initialized window keymap from the project root, then rebuild.

```sh
blender --disable-autoexec --python desktop/tools/blender_navigation.py -- desktop/assets/blender-navigation.json
```

### Select and refine a part

**Select** highlights candidate faces in yellow. Aim at the broad front of the example shoulder plate or scroll up one step from the helmet shell to include the head down to the neck. Scroll down to return to the previous size. A solid cyan line marks the visible boundary and dashed segments show the far side through the model. Click to confirm. The dashes then travel around the boundary, and all four views show the same selection. Click the background to clear it.

Hold **Shift** or **Ctrl + Shift** to preview an addition or removal with a white outline. Scroll to adjust its extent, then click with the keys held to apply it. Release the keys before clicking to discard the preview. Separate mesh islands can belong to the same selection. On macOS use the physical Control (⌃) key for these edits.

Choose **Select → Part** and expand **Selection Settings**. **Join Islands** extends growth across nearby components. **Island Gap** sets the tolerated gap relative to the size of the hit part. **Edge Protection** limits growth across sharp folds. Hover over a detection tile or a comparison image to see its tooltip. The **Join Islands** example shows how two disconnected surfaces can belong to one selection. [Selection Settings](../docs/bilder/selection-settings.png)

| Detection Mode | How it finds a boundary |
| --- | --- |
| Automatic | Combines mesh islands, narrow connections and plates. Start here for the helmet and shoulder. |
| Mesh Island | Follows faces connected by shared edges. |
| Plates and Edges | Uses the front, rim and opposing surface of a thin part. |
| Narrow Connections | Searches for a narrow cross section such as a neck or wrist. |
| Concave Seams | Favors inward folds and looks for a low-cost closed boundary around the hit. |

Detection uses 3D triangles and checks depth boundaries in both directions along all three axes. A missed face can be included when all three edge neighbors are selected and the depth checks support it. On a fused mesh, anatomical boundaries are estimates. The concave-edge weighting draws on [Golovinskiy and Funkhouser](https://www.cs.princeton.edu/~funk/sigasia08.pdf).

### Line Half

Under **Select → Selection Method**, choose **Line Half**. Drag a line in any viewport and move the pointer to preview either half. The plane spans the depth of the drawing view. The three world-axis arrows translate its pivot, the white square moves it in the view plane, and the rings rotate it. Use **Angle Snap** for free rotation or 15°, 45° or 90° increments. The tool assigns each triangle of the active object to exactly one side using its center. A click confirms the highlighted faces as a regular selection, and Esc discards the preview. [Illustrated walkthrough](../README.md#select-one-side-of-a-line)

### Cut, transform and inspect

Choose **Cut → Separate Selection** to make the selected faces and the remainder separate objects. The three shoulder-plate tiles apply to both sides. **Open** leaves exposed boundaries. **Follow Shape** caps a spatial rim. **Flat Fill** creates a planar cap and bridges an uneven rim to it. Hover over a tile for details.

Click an **Objects** row to activate it, hover to see its outline in every view, and scroll to reach more objects. **Move** uses world-axis arrows, red for X, green for Y and blue for Z. For an axis facing straight into the view, drag its dot vertically. **Rotate** turns the object around its center using rings. **Scale** uses colored cubes for single axes and a white center grip for uniform scaling. Drag the center toward the upper right to enlarge or lower left to shrink. Release to record the transform, or press Esc during the drag to cancel. All three tools work in each pane.

Expand **Properties** under the viewport for the active object's name, world-space bounding-box center, dimensions, rotation, unique vertex positions, triangle count, material and source. It shows lengths in centimeters when the object's extent reaches 100 mm. Properties update during transforms.

History covers confirmed selections, cuts, deletions, object transforms, shaders, lighting, wireframe and base color. Each open document holds up to 4,096 steps with roughly 512 MiB budgeted for older states. Large mesh edits can evict earlier steps. Editing after Undo starts a new branch of history. Opening a model starts a new history.

## Files and appearance

SimpleCut imports static meshes, evaluates scene instances and their world transforms, and works internally in millimeters. glTF uses meters, FBX uses its scene units and 3MF declares its units. Unitless STL, OBJ and PLY coordinates are interpreted as millimeters. Open numbered Blender backups such as `.blend1` by dropping the file into the viewport or choosing **All Files** in the Open dialog. Keep external BIN buffers with incoming glTF files. The bundled meshoptimizer 1.3 decoder reads glTF and GLB buffer views compressed with `EXT_meshopt_compression`. Multi-part 3MF builds resolve mesh references within the package and retain component placement.

| Format | Export behavior |
| --- | --- |
| STL | Reads ASCII or binary STL and writes binary triangles in model coordinates. |
| OBJ | Preserves polygons and writes normals. Diffuse OBJ/MTL colors are supported. The base color applies to parts without material. Distribute the generated MTL alongside the OBJ. |
| PLY | Writes a binary polygon mesh in model coordinates, combining the parts and storing material or base colors per vertex. |
| glTF 2.0 / GLB | Writes named, triangulated parts with normals and material colors. Both variants embed exported geometry. |
| 3MF | Writes named build objects in millimeters with assigned colors. Open surfaces are preserved. |
| FBX | Writes a binary scene with static meshes, object boundaries and diffuse material colors. |
| BLEND | Reads the active scene and writes editable meshes and materials using Blender 4.2 or later. Set `SIMPLECUT_BLENDER` to override discovery via PATH or the Windows and macOS installation folders. |

Choose **Export** for the entire model, current confirmed selection or **Collection**. **Export Collection** opens the format, destination and file preview directly. Collection files follow `SourceName.ObjectName.extension` and retain each object's edited placement. The format determines the extension, unit conversion and target axes.

The sphere button offers Clay, Plastic, Metal, Porcelain, Rubber and Hologram shaders and five light setups. Either group can be turned **Off**. Preview spheres share the GPU shading function. **Wireframe** shows source polygon edges. The base color resets on opening a model. Existing materials take priority. Viewport lighting, shaders and wireframe affect the preview only.

The source is organized into `core` for the document, `io` for codecs, `selection` for face recognition, `edit` for mesh operations and history, `appearance` for shaders and light, `viewport` for rendering and navigation, and `app` for the window and controls. [Viewport concept](design/viewport-konzept.png) · [Appearance concept](design/darstellung-konzept.png)

## Native builds

From the project root, use CMake 3.24 or later, Ninja, a C++20 compiler and Qt **6.10.2**. Install Widgets, Gui and its private QRhi headers, Concurrent, Qt Test and the `qsb` shader compiler. Set `CMAKE_PREFIX_PATH` for a custom Qt SDK. On Ubuntu with a matching Qt version, packages include `qt6-base-dev`, `qt6-base-private-dev`, `qt6-shader-baker` and `libassimp-dev`.

| Host | Preset | Installed app |
| --- | --- | --- |
| Linux | `linux` | `dist/linux/bin/SimpleCut` |
| Windows (MSVC developer shell) | `windows` | `dist/windows/bin/SimpleCut.exe` with Qt runtime |
| macOS (Xcode Command Line Tools) | `macos` | `dist/macos/SimpleCut.app` with Qt frameworks |

```sh
cmake --preset linux
cmake --build --preset linux
ctest --preset linux
cmake --install build/linux
```

Replace `linux` with the corresponding preset in all four commands on Windows or macOS. Linux uses system Assimp by default. Configure with `-DSIMPLECUT_BUILD_ASSIMP=ON` to build pinned Assimp 6.0.4 with the OBJ, STL, PLY, 3MF, FBX and glTF modules. Windows and macOS use this by default. A separate Assimp installation must include the FBX and glTF 2 exporters. Point to an existing source checkout with `-DFETCHCONTENT_SOURCE_DIR_ASSIMP=/path/to/assimp`. To bundle native Linux Qt libraries, set `-DSIMPLECUT_BUNDLE_LINUX_QT=ON`.

The `export_formats` test converts a two-part sample across all available format pairs and reopens each result. With local Blender it exercises 64 combinations. It also checks a mirrored glTF instance and a 3MF assembly in inches. Set `SIMPLECUT_TEST_LARGE_MODELS` to additional large files for the loading-overlay test. Separate paths with colons on Linux or semicolons on Windows and extend the CTest timeout as needed.

Graphics tests require a display. On Linux, run `xvfb-run -a -s "-screen 0 1600x1100x24" ctest --preset linux` for a virtual display. The [desktop workflow](../.github/workflows/desktop.yml) builds, tests and archives each platform on a native runner.

## Cross-compiling from Linux

Both targets require executable Linux host tools and a target Qt SDK, each at version 6.10.2. Shader packages for GLSL, HLSL and Metal are generated on the host. Set `-DSIMPLECUT_QSB=/path/to/qsb` if the shader compiler is installed separately.

**Windows x86-64** requires MinGW-w64 GCC/G++ with POSIX threads, Windres and the matching Qt MinGW SDK.

```sh
export QT_HOST_PATH=/usr
export QT_TARGET_PATH=/path/to/Qt-6.10.2-MinGW-SDK
cmake --preset linux-windows
cmake --build --preset linux-windows
cmake --install build/linux-windows
```

Distribute the whole `dist/linux-windows/bin` folder. It contains the executable, Qt DLLs, Windows platform plugin and MinGW runtime.

**macOS** requires a configured osxcross toolchain, an Apple SDK and a Qt macOS SDK for the selected architecture.

```sh
export QT_HOST_PATH=/usr
export QT_TARGET_PATH=/path/to/Qt-6.10.2-macOS-SDK
export MACOS_SDK=/path/to/MacOSX.sdk
export MACOS_ARCH=arm64
export OSXCROSS_CC=/path/to/osxcross-clang
export OSXCROSS_CXX=/path/to/osxcross-clang++
cmake --preset linux-macos
cmake --build --preset linux-macos
cmake --install build/linux-macos
```

The cross target creates an app bundle for the selected SDK. Use the native macOS installation step to embed Qt frameworks for distribution. The macOS build and runtime have not been verified on this Linux machine.
