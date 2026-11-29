#pragma once
#include "core/model.h"
#include <QWidget>
class QLabel;
class QToolButton;

namespace sc {
struct PartMetrics;
class ObjectProperties final : public QWidget {
public:
    explicit ObjectProperties(const QIcon &cube,QWidget *parent=nullptr);
    void setObject(const Part *part,const PartMetrics &metrics,const QString &path);
    void previewTransform(const Part &part,const PartTransform &delta);
    void setOffset(QVector3D delta);
    void setBaseColor(std::optional<QColor> color);
private:
    QWidget *body,*details;
    QLabel *empty,*name,*position,*dimensions,*geometry,*source;
    QVector3D center;
    QString counts;
    std::optional<QColor> material,baseColor;
    bool centimetres=false;
    QString length(float value) const;
    QString unit() const;
    void setMeasurements(QVector3D lo,QVector3D hi,QQuaternion orientation);
    void updateMaterial();
};
}
