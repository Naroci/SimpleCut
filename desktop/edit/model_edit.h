#pragma once
#include "core/model.h"
#include <memory>
#include <span>
#include <QMap>

namespace sc {
enum class CutFill { Open, Follow, Flat };
struct CutResult {
    std::shared_ptr<Model> model;
    int detached=-1;
};
CutResult cutSelection(const Model &source,std::span<const int> selected,CutFill fill);
std::shared_ptr<Model> deleteSelection(const Model &source,std::span<const int> selected,CutFill fill);
std::shared_ptr<Model> deleteObject(const Model &source,int object);
std::shared_ptr<Model> transformedModel(const Model &source,const QMap<int,PartTransform> &transforms);
std::shared_ptr<Model> movePart(const Model &source,int part,QVector3D delta);
}
