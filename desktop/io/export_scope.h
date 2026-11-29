#pragma once
#include "core/model.h"
#include <QDir>
#include <span>

namespace sc {
Model selectedGeometry(const Model &source, std::span<const int> faces);
QStringList collectionNames(const Model &source, const QString &sourcePath, const QString &suffix);
void writeCollection(const Model &source, const QString &sourcePath, const QString &suffix,
                     const QDir &destination, std::optional<QColor> baseColor = {});
}
