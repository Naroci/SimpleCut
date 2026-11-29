#pragma once
#include "core/model.h"
#include <QIODevice>
#include <QStringList>

namespace sc {
QStringList exportFilters();
QString exportSuffix(const QString &filter);
void writeScene(const Model &model, QIODevice &out, const QString &format, std::optional<QColor> base);
void writePly(const Model &model, QIODevice &out, std::optional<QColor> base);
void write3mf(const Model &model, QIODevice &out, std::optional<QColor> base);
void writeBlend(const Model &model, QIODevice &out, std::optional<QColor> base);
}
