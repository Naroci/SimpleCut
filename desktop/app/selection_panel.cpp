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
    auto *title=new QLabel("Feineinstellungen"); title->setObjectName("selectionHeading"); body->addWidget(title);
    auto row=[&](QWidget *control,const QString &label,const QString &help){
        auto *line=new QHBoxLayout; line->addWidget(control); line->addStretch();
        auto *info=new QPushButton("i"); info->setObjectName("selectionInfo"); info->setFixedSize(17,17);
        info->setAccessibleName("Hilfe zu "+label); info->setToolTip(help);
        connect(info,&QPushButton::clicked,this,[info,help]{
            QToolTip::showText(info->mapToGlobal(QPoint(info->width(),0)),help,info);
        });
        line->addWidget(info); body->addLayout(line);
    };
    SelectionOptions defaults;
    mode=new QComboBox; mode->setObjectName("detectionMode"); mode->setAccessibleName("Erkennungsmodus");
    auto *caption=new QLabel("Erkennungsmodus"); caption->setBuddy(mode);
    row(caption,"Erkennungsmodus","Automatisch nutzt Modellgrenzen, Engstellen und Platten. Mesh-Insel folgt verbundenen Flächen. Platten und Kanten bevorzugt flächige Bauteile. Engstellen sucht schmale Übergänge. Konkave Nähte sucht eine Grenze entlang eingezogener Falten.");
    mode->addItems({"Automatisch","Mesh-Insel","Platten und Kanten","Engstellen","Konkave Nähte"});
    body->addWidget(mode);
    join=new IndicatorCheckBox("Inseln verbinden"); join->setChecked(defaults.joinIslands);
    row(join,join->text(),"Beim Hochscrollen kann die Auswahl auf passende benachbarte Mesh-Inseln übergehen.");
    auto slider=[&](QString label,QString help,int value){
        auto *caption=new QLabel(label);
        auto *s=new QSlider(Qt::Horizontal); s->setAccessibleName(label); s->setRange(0,100); s->setValue(value);
        caption->setBuddy(s); row(caption,label,help);
        body->addWidget(s); connect(s,&QSlider::valueChanged,this,&SelectionPanel::changed); return s;
    };
    gap=slider("Inselabstand","Größere Werte erlauben größere Lücken zwischen Teilen.",defaults.gap);
    edges=slider("Kantenschutz","Höhere Werte begrenzen die Auswahl an Kanten und halten sie näher an der Oberfläche einer Platte.",defaults.edgeProtection);
    auto *reset=new QPushButton("Standardwerte"); reset->setObjectName("selectionReset");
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
