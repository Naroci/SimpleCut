#pragma once
#include "core/model.h"
#include <memory>
struct aiMesh;

namespace sc {
Part copyPolygons(const aiMesh &mesh,std::optional<QColor> material);
std::shared_ptr<Model> readSceneModel(const QString &path,const QString &format);
std::shared_ptr<Model> readBlend(const QString &path);
}
