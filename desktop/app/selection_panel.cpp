#include "selection_panel.h"
#include "indicator_checkbox.h"
#include <QLabel>
#include <QPushButton>
#include <QSlider>
#include <QToolTip>
#include <QVBoxLayout>

namespace sc {
SelectionPanel::SelectionPanel(QWidget *parent):PreviewPanel(parent) {
    setObjectName("selectionPanel");
    auto *content=widget(); content->setObjectName("settingsBody");
    auto *body=new QVBoxLayout(content);
    body->setContentsMargins(10,8,10,8); body->setSpacing(5);
    auto *header=new QHBoxLayout;
    auto *title=new QLabel("Selection Settings"); title->setObjectName("selectionHeading"); header->addWidget(title);
    header->addStretch();
    auto *close=new QPushButton("×"); close->setFixedSize(22,22); close->setObjectName("closeSettings"); close->setAccessibleName("Close Selection Settings");
    close->setToolTip(close->accessibleName()); header->addWidget(close); body->addLayout(header);
    connect(close,&QPushButton::clicked,this,&SelectionPanel::closeRequested);
    auto row=[&](QWidget *control,const QString &label,const QString &help){
        control->setToolTip(help); control->setAccessibleDescription(help);
        auto *line=new QHBoxLayout; line->addWidget(control);
        auto *info=new QPushButton("i"); info->setObjectName("selectionInfo"); info->setFixedSize(17,17);
        info->setAccessibleName("Help for "+label); info->setToolTip(help);
        connect(info,&QPushButton::clicked,this,[info,help]{
            QToolTip::showText(info->mapToGlobal(QPoint(info->width(),0)),help,info);
        });
        line->addWidget(info); line->addStretch(); body->addLayout(line);
    };
    auto illustration=[](const QString &name,const QSize &size,const QString &description) {
        auto *label=new QLabel;
        label->setAccessibleName(description); label->setToolTip(description);
        label->setPixmap(optionImage(name).scaled(size,Qt::KeepAspectRatio,Qt::SmoothTransformation));
        return label;
    };
    SelectionOptions defaults;
    mode=new PreviewChoices("Detection Mode"); mode->setObjectName("detectionMode");
    row(new QLabel("Detection Mode"),"Detection Mode","Choose how to find a part around the face under the pointer.");
    auto addMode=[&](DetectionMode id,QString label,QString asset,QString help){
        mode->add(int(id),label,optionImage(asset),help,{76,80},33)->setChecked(id==defaults.mode);
    };
    addMode(DetectionMode::Automatic,"Automatic","automatic","Combine mesh islands, narrow connections and plate boundaries.");
    addMode(DetectionMode::Island,"Mesh Island","island","Follow faces connected by shared edges within one mesh island.");
    addMode(DetectionMode::Plates,"Plates and Edges","plate","Find a thin plate using its front, rim and opposing surface.");
    addMode(DetectionMode::Bottlenecks,"Narrow Connections","neck","Look for a narrow cross section, such as a neck or wrist.");
    addMode(DetectionMode::Concavities,"Concave Seams","seam","Trace inward folds to find a boundary around the part.");
    body->addWidget(mode);
    join=new IndicatorCheckBox("Join Islands"); join->setChecked(defaults.joinIslands);
    const QString joinHelp="Scroll up to include nearby matching islands in the selection. Their geometry stays separate.";
    row(join,join->text(),joinHelp);
    auto *islands=illustration("join-islands",{300,52},joinHelp); body->addWidget(islands,0,Qt::AlignHCenter);
    auto slider=[&](QString label,QString help,QString asset,int value){
        auto *line=new QHBoxLayout;
        auto *picture=illustration(asset,{85,47},help); line->addWidget(picture);
        auto *s=new QSlider(Qt::Horizontal); s->setAccessibleName(label); s->setToolTip(help); s->setRange(0,100); s->setValue(value);
        auto *caption=new QLabel(label); caption->setBuddy(s); row(caption,label,help);
        line->addWidget(s,1); body->addLayout(line);
        connect(s,&QSlider::valueChanged,this,&SelectionPanel::changed); return s;
    };
    gap=slider("Island Gap","Higher values allow wider gaps relative to the size of the part.","island-gap",defaults.gap);
    edges=slider("Edge Protection","Higher values stop selection growth at sharp edges and keep it closer to a plate's surface.","edge-protection",defaults.edgeProtection);
    auto *reset=new QPushButton("Restore Defaults"); reset->setObjectName("selectionReset");
    body->addWidget(reset,0,Qt::AlignLeft);
    auto sync=[this]{
        join->setEnabled(mode->group->checkedId()!=int(DetectionMode::Island));
        gap->setEnabled(join->isEnabled() && join->isChecked());
    };
    connect(mode->group,&QButtonGroup::idClicked,this,[this,sync]{sync(); emit changed();});
    connect(join,&QCheckBox::toggled,this,sync);
    connect(join,&QCheckBox::toggled,this,&SelectionPanel::changed);
    connect(reset,&QPushButton::clicked,this,[this,defaults,sync]{
        mode->group->button(int(defaults.mode))->setChecked(true);
        join->setChecked(defaults.joinIslands); gap->setValue(defaults.gap); edges->setValue(defaults.edgeProtection);
        sync(); emit changed();
    });
    setStyleSheet(R"(
        QFrame#selectionPanel {background:#2b2c2f;border:1px solid #75777a;border-radius:6px;}
        QLabel,QPushButton,QCheckBox {color:#f6f6f6;font:14px Arial,"Liberation Sans",sans-serif;}
        QLabel#selectionHeading {font-weight:bold;}
        QPushButton {border:1px solid #808184;border-radius:4px;padding:4px 9px;background:#292a2d;}
        QPushButton#closeSettings {padding:0;}
        QPushButton#selectionInfo {border:1px solid #ddd;border-radius:8px;padding:0;font:bold 12px serif;}
        QWidget#settingsBody,QScrollArea {background:#2b2c2f;}
        QCheckBox,QSlider {background:transparent;}
        QCheckBox::indicator:checked {background:#087afa;border:1px solid #499bff;border-radius:2px;}
        QCheckBox::indicator:unchecked {background:#28292c;border:1px solid #999;border-radius:2px;}
        QCheckBox::indicator {width:15px;height:15px;}
        QSlider::groove:horizontal {height:5px;background:#57595e;border-radius:2px;}
        QSlider::sub-page:horizontal {background:#087afa;border-radius:2px;}
        QSlider::handle:horizontal {background:#eee;width:12px;margin:-4px 0;border-radius:6px;}
        QSlider:disabled::sub-page:horizontal {background:#777;}
    )");
    hide();
}
SelectionOptions SelectionPanel::options() const { return {join->isChecked(),gap->value(),edges->value(),DetectionMode(mode->group->checkedId())}; }
}
