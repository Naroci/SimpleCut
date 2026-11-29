#include "selection_panel.h"
#include "indicator_checkbox.h"
#include <QComboBox>
#include <QLabel>
#include <QPushButton>
#include <QSlider>
#include <QToolTip>
#include <QVBoxLayout>

namespace sc {
SelectionPanel::SelectionPanel(QWidget *parent):QFrame(parent) {
    setObjectName("selectionPanel");
    auto *body=new QVBoxLayout(this);
    body->setContentsMargins(12,10,12,12); body->setSpacing(7);
    auto *title=new QLabel("Selection Settings"); title->setObjectName("selectionHeading"); body->addWidget(title);
    auto row=[&](QWidget *control,const QString &label,const QString &help){
        auto *line=new QHBoxLayout; line->addWidget(control); line->addStretch();
        auto *info=new QPushButton("i"); info->setObjectName("selectionInfo"); info->setFixedSize(17,17);
        info->setAccessibleName("Help for "+label); info->setToolTip(help);
        connect(info,&QPushButton::clicked,this,[info,help]{
            QToolTip::showText(info->mapToGlobal(QPoint(info->width(),0)),help,info);
        });
        line->addWidget(info); body->addLayout(line);
    };
    SelectionOptions defaults;
    mode=new QComboBox; mode->setObjectName("detectionMode"); mode->setAccessibleName("Detection Mode");
    auto *caption=new QLabel("Detection Mode"); caption->setBuddy(mode);
    row(caption,"Detection Mode","Automatic uses object boundaries, narrow connections and plates. Mesh Island follows connected faces. Plates and Edges favors flat parts. Narrow Connections looks for constrictions. Concave Seams follows inward folds.");
    mode->addItems({"Automatic","Mesh Island","Plates and Edges","Narrow Connections","Concave Seams"});
    body->addWidget(mode);
    join=new IndicatorCheckBox("Join Islands"); join->setChecked(defaults.joinIslands);
    row(join,join->text(),"Scroll up to extend the selection to nearby matching mesh islands.");
    auto slider=[&](QString label,QString help,int value){
        auto *caption=new QLabel(label);
        auto *s=new QSlider(Qt::Horizontal); s->setAccessibleName(label); s->setRange(0,100); s->setValue(value);
        caption->setBuddy(s); row(caption,label,help);
        body->addWidget(s); connect(s,&QSlider::valueChanged,this,&SelectionPanel::changed); return s;
    };
    gap=slider("Island Gap","Higher values allow wider gaps between parts.",defaults.gap);
    edges=slider("Edge Protection","Higher values stop selection growth at sharp edges and keep it closer to a plate's surface.",defaults.edgeProtection);
    auto *reset=new QPushButton("Restore Defaults"); reset->setObjectName("selectionReset");
    body->addSpacing(3); body->addWidget(reset,0,Qt::AlignLeft);
    auto sync=[this]{
        join->setEnabled(mode->currentIndex()!=int(DetectionMode::Island));
        gap->setEnabled(join->isEnabled() && join->isChecked());
    };
    connect(mode,&QComboBox::currentIndexChanged,this,[this,sync]{sync(); emit changed();});
    connect(join,&QCheckBox::toggled,this,sync);
    connect(join,&QCheckBox::toggled,this,&SelectionPanel::changed);
    connect(reset,&QPushButton::clicked,this,[this,defaults]{
        mode->setCurrentIndex(0); join->setChecked(defaults.joinIslands); gap->setValue(defaults.gap); edges->setValue(defaults.edgeProtection);
    });
    setStyleSheet(R"(
        QFrame#selectionPanel {background:#2b2c2f;border:1px solid #75777a;border-radius:6px;}
        QLabel,QPushButton,QCheckBox {color:#f6f6f6;font:14px Arial,"Liberation Sans",sans-serif;}
        QLabel#selectionHeading {font-weight:bold;}
        QPushButton {border:1px solid #808184;border-radius:4px;padding:4px 9px;background:#292a2d;}
        QPushButton#selectionInfo {border:1px solid #ddd;border-radius:8px;padding:0;font:bold 12px serif;}
        QComboBox,QComboBox QAbstractItemView {color:white;background:#28292c;selection-background-color:#087afa;}
        QComboBox {border:1px solid #73757a;border-radius:4px;padding:4px;}
        QCheckBox,QSlider {background:transparent;}
        QCheckBox::indicator:checked {background:#087afa;border:1px solid #499bff;border-radius:2px;}
        QCheckBox::indicator:unchecked {background:#28292c;border:1px solid #999;border-radius:2px;}
        QCheckBox::indicator {width:15px;height:15px;}
        QSlider::groove:horizontal {height:5px;background:#57595e;border-radius:2px;}
        QSlider::sub-page:horizontal {background:#087afa;border-radius:2px;}
        QSlider::handle:horizontal {background:#eee;width:12px;margin:-4px 0;border-radius:6px;}
        QSlider:disabled::sub-page:horizontal {background:#777;}
    )");
    setFixedWidth(212); adjustSize(); hide();
}
SelectionOptions SelectionPanel::options() const { return {join->isChecked(),gap->value(),edges->value(),DetectionMode(mode->currentIndex())}; }
}
