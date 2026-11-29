#pragma once
#include "core/model.h"
#include <QWidget>
class QLabel;
class QToolButton;

namespace sc {
class ObjectProperties final : public QWidget {
public:
    explicit ObjectProperties(const QIcon &cube,QWidget *parent=nullptr);
    void setObject(const Part *part,const QString &path);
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
    void updateMaterial();
};
}
