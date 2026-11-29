#pragma once
#include "core/model.h"
#include <memory>

namespace sc {
std::shared_ptr<Model> readModel(const QString &path);
void writeModel(const Model &model, const QString &path, std::optional<QColor> baseColor = {});
}
