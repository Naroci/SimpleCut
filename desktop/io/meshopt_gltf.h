#pragma once
#include <QByteArray>
#include <QString>
namespace sc {
// Returns a self-contained GLB for meshopt-compressed geometry, or empty for ordinary glTF.
QByteArray unpackMeshoptGltf(const QString &path,bool binary);
}
