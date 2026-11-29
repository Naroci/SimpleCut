#include "model_export.h"
#include "mesh_io.h"
#include "scene_import.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <stdexcept>

namespace sc {
namespace {
QString blenderExecutable() {
    const QString configured = qEnvironmentVariable("SIMPLECUT_BLENDER");
    if (!configured.isEmpty()) return configured;
    auto exe = QStandardPaths::findExecutable("blender");
    if (!exe.isEmpty()) return exe;
#if defined(Q_OS_MACOS)
    exe = "/Applications/Blender.app/Contents/MacOS/Blender";
    if (QFileInfo(exe).isExecutable()) return exe;
#elif defined(Q_OS_WIN)
    QDir installations(qEnvironmentVariable("ProgramFiles") + "/Blender Foundation");
    for (const auto &dir : installations.entryList({"Blender *"}, QDir::Dirs, QDir::Name | QDir::Reversed)) {
        exe = installations.filePath(dir + "/blender.exe");
        if (QFileInfo(exe).isExecutable()) return exe;
    }
#endif
    throw std::runtime_error("BLEND-Dateien benötigen Blender ab 4.2. Blender installieren oder SIMPLECUT_BLENDER auf die Programmdatei setzen.");
}
void runBlender(const QString &executable,const QStringList &args) {
    QProcess process;
    process.setProcessChannelMode(QProcess::MergedChannels);
    process.start(executable,args,QIODevice::ReadOnly);
    if (!process.waitForStarted()) throw std::runtime_error(("Blender konnte nicht starten: " + process.errorString()).toStdString());
    if (!process.waitForFinished(-1) || process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0)
        throw std::runtime_error(("Blender-Konvertierung fehlgeschlagen. " + QString::fromUtf8(process.readAll().right(2000))).toStdString());
}
}

std::shared_ptr<Model> readBlend(const QString &path) {
    QTemporaryDir temp;
    if(!temp.isValid()) throw std::runtime_error(temp.errorString().toStdString());
    const auto glb=temp.filePath("scene.glb");
    static const QString script=QStringLiteral(R"PY(
import bpy, sys
from mathutils import Matrix
src, dst = sys.argv[sys.argv.index('--') + 1:]
bpy.ops.wm.open_mainfile(filepath=src, load_ui=False, use_scripts=False)
scene = bpy.context.scene
# glTF uses metres. Convert the scene's length unit once at each root.
scale = scene.unit_settings.scale_length if scene.unit_settings.system != 'NONE' else 1.0
if scale != 1.0:
    for obj in scene.objects:
        if obj.parent is None:
            obj.matrix_world = Matrix.Scale(scale, 4) @ obj.matrix_world
bpy.context.view_layer.update()
status = bpy.ops.export_scene.gltf(filepath=dst, export_format='GLB', use_active_scene=True,
    export_animations=False, export_apply=True, export_skins=False, export_cameras=False, export_lights=False)
if 'FINISHED' not in status:
    raise RuntimeError('Die Blender-Szene konnte nicht gelesen werden.')
)PY");
    runBlender(blenderExecutable(),{"--background","--factory-startup","--disable-autoexec","--python-exit-code","1",
                                   "--python-expr",script,"--",QFileInfo(path).absoluteFilePath(),glb});
    return readSceneModel(glb,"glb");
}

void writeBlend(const Model &model, QIODevice &out, std::optional<QColor> base) {
    const auto executable = blenderExecutable();
    QTemporaryDir temporary;
    if (!temporary.isValid()) throw std::runtime_error(temporary.errorString().toStdString());
    const auto obj = temporary.filePath("scene.obj");
    const auto blend = temporary.filePath("scene.blend");
    writeModel(model, obj, base);
    static const QString script = QStringLiteral(R"PY(
import bpy, sys
src, dst = sys.argv[sys.argv.index('--') + 1:]
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.wm.obj_import(filepath=src, forward_axis='Y', up_axis='Z', global_scale=0.001)
if not any(o.type == 'MESH' for o in bpy.context.scene.objects):
    raise RuntimeError('OBJ import produced no meshes')
# The OBJ adapter records the selected display RGB values. Blender materials use linear RGB.
def linear(s):
    return s/12.92 if s <= 0.04045 else ((s+0.055)/1.055)**2.4
for mat in bpy.data.materials:
    if mat.node_tree:
        for node in mat.node_tree.nodes:
            if node.type == 'BSDF_PRINCIPLED':
                socket = node.inputs['Base Color']
                rgba = tuple(linear(c) for c in socket.default_value[:3]) + (1.0,)
                socket.default_value = rgba
                mat.diffuse_color = rgba
bpy.context.scene.unit_settings.system = 'METRIC'
bpy.context.scene.unit_settings.length_unit = 'MILLIMETERS'
if 'FINISHED' not in bpy.ops.wm.save_as_mainfile(filepath=dst, compress=True):
    raise RuntimeError('Saving the Blender scene failed')
)PY");
    runBlender(executable,{"--background","--factory-startup","--disable-autoexec","--python-exit-code","1",
                           "--python-expr",script,"--",obj,blend});
    QFile file(blend);
    if (!file.open(QIODevice::ReadOnly) || file.size() == 0) throw std::runtime_error("Blender hat keine Szene geschrieben.");
    while (!file.atEnd()) {
        auto block = file.read(1024 * 1024);
        if (block.isEmpty() || out.write(block) != block.size()) throw std::runtime_error("BLEND-Datei konnte nicht kopiert werden.");
    }
}
}
