#include "object_properties.h"
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QLocale>
#include <QToolButton>
#include <QVBoxLayout>
#include <algorithm>
#include <array>

namespace sc {
namespace {
const QLocale english(QLocale::English,QLocale::UnitedStates);
QString axis(const char *letter,const char *color,const QString &value) {
    return QString("<span style='color:%1'>%2</span>&nbsp;%3").arg(color,letter,value);
}
QString vectorText(const QString &x,const QString &y,const QString &z) {
    return axis("X","#de8c89",x)+"&emsp;"+axis("Y","#9ac394",y)+"&emsp;"+axis("Z","#78aff0",z);
}
QString caption(const QString &text) {
    return "<span style='color:#afb3ba'>"+text+"</span>&emsp;";
}
}

ObjectProperties::ObjectProperties(const QIcon &cube,QWidget *parent):QWidget(parent) {
    setObjectName("objectProperties"); setAttribute(Qt::WA_StyledBackground);
    auto *column=new QVBoxLayout(this);
    column->setContentsMargins(0,1,0,0); column->setSpacing(0);
    auto *toggle=new QToolButton;
    toggle->setObjectName("propertiesToggle"); toggle->setText("Properties");
    toggle->setAccessibleName("Show or hide properties");
    toggle->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    toggle->setCheckable(true); toggle->setChecked(true); toggle->setArrowType(Qt::DownArrow);
    toggle->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Fixed); toggle->setFixedHeight(29);
    column->addWidget(toggle);
    body=new QWidget; body->setMinimumHeight(138); column->addWidget(body);
    auto *content=new QVBoxLayout(body);
    content->setAlignment(Qt::AlignTop);
    content->setContentsMargins(19,2,14,12); content->setSpacing(0);
    empty=new QLabel("No object selected"); empty->setObjectName("propertiesEmpty");
    content->addWidget(empty);
    details=new QWidget; content->addWidget(details);
    auto *lines=new QVBoxLayout(details); lines->setContentsMargins(0,0,0,0); lines->setSpacing(4);
    auto *header=new QHBoxLayout; header->setSpacing(7);
    auto *icon=new QLabel; icon->setPixmap(cube.pixmap(22,22)); header->addWidget(icon);
    name=new QLabel; name->setObjectName("propertyName"); name->setTextFormat(Qt::PlainText);
    name->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
    header->addWidget(name,1); lines->addLayout(header);
    auto line=[&](const char *id) {
        auto *label=new QLabel; label->setObjectName(id);
        label->setTextFormat(Qt::RichText); label->setWordWrap(true);
        lines->addWidget(label); return label;
    };
    position=line("propertyPosition"); dimensions=line("propertyDimensions");
    geometry=line("propertyGeometry"); geometry->setTextFormat(Qt::PlainText);
    source=line("propertySource"); source->setTextFormat(Qt::PlainText);
    setStyleSheet(R"(
        QWidget#objectProperties {background:#252629;border-top:1px solid #55585d;}
        QToolButton#propertiesToggle {background:transparent;color:#e6e8ea;border:0;text-align:left;padding-left:13px;font:14px Arial;}
        QToolButton#propertiesToggle:hover {background:#2c2e32;}
        QLabel {color:#e6e8eb;font:14px Arial;}
        QLabel#propertyName {font:bold 18px Arial;padding:2px 0 3px;}
        QLabel#propertiesEmpty,QLabel#propertySource {color:#aeb1b8;font:12px Arial;}
    )");
    connect(toggle,&QToolButton::toggled,this,[this,toggle](bool on){
        toggle->setArrowType(on?Qt::DownArrow:Qt::RightArrow); body->setVisible(on);
    });
    setObject(nullptr,{});
}

QString ObjectProperties::unit() const { return centimetres ? "cm" : "mm"; }
QString ObjectProperties::length(float value) const {
    const double n=centimetres ? double(value)/10. : value;
    if(n!=0 && std::abs(n)<.001) return english.toString(n,'g',3);
    auto text=english.toString(n,'f',3);
    while(text.endsWith('0')) text.chop(1);
    if(text.endsWith(english.decimalPoint())) text.chop(1);
    return text;
}
void ObjectProperties::setObject(const Part *part,const QString &path) {
    const bool valid=part && !part->positions.empty();
    details->setVisible(valid); empty->setVisible(!valid);
    if(!valid) return;
    auto lo=part->positions.front(),hi=lo;
    std::vector<std::array<float,3>> points;
    points.reserve(part->positions.size());
    for(auto p:part->positions) {
        points.push_back({p.x(),p.y(),p.z()});
        for(int a=0;a<3;++a) {lo[a]=std::min(lo[a],p[a]);hi[a]=std::max(hi[a],p[a]);}
    }
    std::sort(points.begin(),points.end());
    const auto pointCount=std::unique(points.begin(),points.end())-points.begin();
    name->setText(part->name); name->setToolTip(part->name);
    setMeasurements(lo,hi,part->orientation);
    dimensions->setToolTip("Dimensions along the world axes. Rotation is relative to the imported orientation.");
    position->setToolTip("Center of the object's bounding box in world coordinates");
    counts=english.toString(qlonglong(pointCount))+" vertices   ·   "+english.toString(qulonglong(part->triangleIndexCount/3))+" triangles";
    material=part->materialColor;
    updateMaterial();
    source->setText(QFileInfo(path).fileName()+"   ·   1 model unit = 1 mm");
    source->setToolTip(path);
}
void ObjectProperties::previewTransform(const Part &part,const PartTransform &delta) {
    if(part.positions.empty()) return;
    auto lo=delta.matrix.map(part.positions.front()),hi=lo;
    for(const auto &point:part.positions) {
        const auto p=delta.matrix.map(point);
        for(int a=0;a<3;++a) {lo[a]=std::min(lo[a],p[a]); hi[a]=std::max(hi[a],p[a]);}
    }
    setMeasurements(lo,hi,(delta.rotation*part.orientation).normalized());
}
void ObjectProperties::setMeasurements(QVector3D lo,QVector3D hi,QQuaternion orientation) {
    center=lo*.5f+hi*.5f;
    const auto size=hi-lo;
    centimetres=std::max({size.x(),size.y(),size.z()})>=100.f;
    setOffset({});
    auto degrees=[](float value) {
        if(std::abs(value)<.05f) return QString("0°");
        return english.toString(double(value),'f',1)+QStringLiteral("°");
    };
    const auto angles=orientation.toEulerAngles();
    dimensions->setText(caption("Dimensions")+length(size.x())+" × "+length(size.y())+" × "+length(size.z())
        +" "+unit()+"&emsp;&emsp;"+caption("Rotation")+vectorText(degrees(angles.x()),degrees(angles.y()),degrees(angles.z())));
}
void ObjectProperties::setOffset(QVector3D delta) {
    auto p=center+delta;
    position->setText(caption("Position")+vectorText(length(p.x()),length(p.y()),length(p.z()))+" "+unit());
}
void ObjectProperties::setBaseColor(std::optional<QColor> color) {
    if(color==baseColor) return;
    baseColor=color;
    updateMaterial();
}
void ObjectProperties::updateMaterial() {
    const QString info=material ? "Material "+material->name() : baseColor ? "Base color "+baseColor->name() : "No material";
    geometry->setText(counts+"   ·   "+info);
}
}
