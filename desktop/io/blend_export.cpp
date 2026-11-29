#include "model_export.h"
#include "mesh_io.h"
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
    throw std::runtime_error("BLEND-Export benötigt Blender ab 4.2. Blender installieren oder SIMPLECUT_BLENDER auf die Programmdatei setzen.");
}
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
    QProcess process;
    process.setProcessChannelMode(QProcess::MergedChannels);
    process.start(executable, {"--background", "--factory-startup", "--disable-autoexec", "--python-exit-code", "1",
                               "--python-expr", script, "--", obj, blend}, QIODevice::ReadOnly);
    if (!process.waitForStarted()) throw std::runtime_error(("Blender konnte nicht starten: " + process.errorString()).toStdString());
    if (!process.waitForFinished(-1) || process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0)
        throw std::runtime_error(("BLEND-Export fehlgeschlagen. " + QString::fromUtf8(process.readAll().right(2000))).toStdString());
    QFile file(blend);
    if (!file.open(QIODevice::ReadOnly) || file.size() == 0) throw std::runtime_error("Blender hat keine Szene geschrieben.");
    while (!file.atEnd()) {
        auto block = file.read(1024 * 1024);
        if (block.isEmpty() || out.write(block) != block.size()) throw std::runtime_error("BLEND-Datei konnte nicht kopiert werden.");
    }
}
}
