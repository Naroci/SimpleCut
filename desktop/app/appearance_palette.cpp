#include "appearance_palette.h"
#include <QButtonGroup>
#include <QColorDialog>
#include <QGridLayout>
#include <QLabel>
#include <QPainter>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QVBoxLayout>

namespace sc {
namespace {
class Choice : public QPushButton {
public:
    Choice(QString text,QImage image,bool toggle=false)
        : QPushButton(text), image(std::move(image)), toggle(toggle) {
        setCheckable(true); setMinimumHeight(54); setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Expanding);
        setAccessibleName(text);
    }
protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this); p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
        if (underMouse() || hasFocus()) p.fillRect(rect(),QColor("#34363a"));
        int d=std::min(height()-6,48);
        p.drawImage(QRect(2,(height()-d)/2,d,d),image);
        int mid=height()/2;
        p.setPen(QColor("#f3f3f3"));
        if (toggle) {
            QRectF track(width()-52,mid-12,49,24);
            p.setBrush(isChecked()?QColor("#087afa"):QColor("#424447"));
            p.drawRoundedRect(track,12,12); p.setBrush(Qt::white);
            p.drawEllipse(QPointF(isChecked()?track.right()-12:track.left()+12,mid),9,9);
        } else {
            p.setBrush(isChecked()?QColor("#087afa"):Qt::transparent);
            p.drawRoundedRect(QRectF(58,mid-8,16,16),2,2);
            if (isChecked()) {
                p.setPen(QPen(Qt::white,2));
                p.drawLine(QPoint(61,mid),QPoint(65,mid+4)); p.drawLine(QPoint(65,mid+4),QPoint(72,mid-5));
            }
        }
        auto f=font(); f.setPixelSize(16); p.setFont(f);
        p.drawText(rect().adjusted(toggle?62:84,0,0,0),Qt::AlignLeft|Qt::AlignVCenter,text());
    }
private:
    QImage image;
    bool toggle;
};
QFrame *rule(QFrame::Shape shape) {
    auto *r=new QFrame; r->setFrameShape(shape);
    r->setStyleSheet("background:#696a6b;");
    if(shape==QFrame::VLine) r->setFixedWidth(1); else r->setFixedHeight(1);
    return r;
}
}
AppearancePalette::AppearancePalette(QWidget *parent) : QFrame(parent) {
    setObjectName("appearancePalette");
    setStyleSheet("QFrame#appearancePalette {background:#242527;border:1px solid #868789;border-radius:6px;}"
                  "QScrollArea,QWidget#choices {background:#242527;border:0;}"
                  "QLabel {color:#eee;font-size:16px;} QLabel[heading=true] {font-weight:bold;font-size:19px;}");
    auto *outer=new QVBoxLayout(this);
    outer->setContentsMargins(5,5,5,5);
    auto *scroll=new QScrollArea; scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    outer->addWidget(scroll);
    auto *contents=new QWidget; contents->setObjectName("choices"); scroll->setWidget(contents);
    auto *grid=new QGridLayout(contents); grid->setContentsMargins(12,9,12,10); grid->setHorizontalSpacing(12); grid->setVerticalSpacing(2);
    grid->setColumnStretch(0,1); grid->setColumnStretch(2,1);
    for (int column : {0,2}) {
        auto *title=new QLabel(column==0?"Basisshader":"Basisbeleuchtung");
        title->setProperty("heading",true); grid->addWidget(title,0,column);
    }
    grid->addWidget(rule(QFrame::VLine),0,1,8,1);
    auto *finishes=new QButtonGroup(this);
    for(int i=0;i<int(Finish::Count);++i) {
        auto value=Finish(i);
        auto *choice=new Choice(label(value),preview(value,Light::Studio));
        choice->setObjectName("finish"+QString::number(i)); finishes->addButton(choice);
        choice->setChecked(value==appearance.finish); grid->addWidget(choice,i+1,0);
        connect(choice,&QPushButton::clicked,this,[this,value]{appearance.finish=value; emit changed();});
    }
    auto *lights=new QButtonGroup(this);
    for(int i=0;i<int(Light::Count);++i) {
        auto value=Light(i);
        auto *choice=new Choice(label(value),preview(Finish::Clay,value));
        choice->setObjectName("light"+QString::number(i)); lights->addButton(choice);
        choice->setChecked(value==appearance.light); grid->addWidget(choice,i+1,2);
        connect(choice,&QPushButton::clicked,this,[this,value]{appearance.light=value; emit changed();});
    }
    grid->addWidget(rule(QFrame::HLine),8,0,1,3);
    auto *wire=new Choice("Wireframe",preview(Finish::Off,Light::Off,true),true);
    wire->setObjectName("wireframe"); grid->addWidget(wire,9,0,1,3);
    connect(wire,&QPushButton::toggled,this,[this](bool on){appearance.wireframe=on; emit changed();});
    grid->addWidget(rule(QFrame::HLine),10,0,1,3);
    auto *footer=new QHBoxLayout;
    auto *labels=new QVBoxLayout;
    labels->addWidget(new QLabel("Grundfarbe"));
    auto *hint=new QLabel("Für Flächen ohne Material"); hint->setStyleSheet("font-size:14px;");
    labels->addWidget(hint); footer->addLayout(labels); footer->addStretch();
    swatch=new QPushButton; swatch->setObjectName("baseColor");
    swatch->setAccessibleName("Grundfarbe wählen"); swatch->setFixedSize(74,34);
    footer->addWidget(swatch); grid->addLayout(footer,11,0,1,3);
    updateSwatch();
    connect(swatch,&QPushButton::clicked,this,[this]{
        auto chosen=QColorDialog::getColor(appearance.baseColor.value_or(QColor("#bab8b3")),window(),"Grundfarbe");
        if(chosen.isValid()) { appearance.baseColor=chosen; updateSwatch(); emit changed(); }
    });
    hide();
}
void AppearancePalette::updateSwatch() {
    auto color=appearance.baseColor.value_or(QColor("#bab8b3"));
    swatch->setStyleSheet("background:"+color.name()+";border:1px solid #dedede;border-radius:4px;");
}
void AppearancePalette::restoreSettings(const Appearance &settings) {
    appearance=settings;
    findChild<QPushButton*>("finish"+QString::number(int(settings.finish)))->setChecked(true);
    findChild<QPushButton*>("light"+QString::number(int(settings.light)))->setChecked(true);
    auto *wire=findChild<QPushButton*>("wireframe");
    QSignalBlocker guard(wire);
    wire->setChecked(settings.wireframe);
    updateSwatch();
}
void AppearancePalette::resetBase(bool hasUnassigned) {
    appearance.baseColor.reset(); swatch->setEnabled(hasUnassigned);
    updateSwatch(); emit changed();
}
}
