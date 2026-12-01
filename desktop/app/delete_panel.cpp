#include "delete_panel.h"
#include "cut_fill_picker.h"
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

namespace sc {
DeletePanel::DeletePanel(const QIcon &objectIcon,const QIcon &trashIcon,QWidget *parent)
    : PreviewPanel(parent) {
    setObjectName("deletePanel");
    setCursor(Qt::ArrowCursor);
    widget()->setObjectName("deleteBody");
    auto *layout=new QVBoxLayout(widget());
    layout->setContentsMargins(10,9,10,9); layout->setSpacing(8);
    layout->addWidget(new QLabel("Delete"));
    modes=new PreviewChoices("Delete Mode");
    modes->setObjectName("deleteMode");
    auto *faces=modes->add(0,"Selected Faces",optionImage("current-selection"),
                           "Delete the confirmed faces of the selection.",{146,48});
    auto *object=modes->add(1,"Whole Object",objectIcon.pixmap(24,24),
                            "Delete the entire target object, including disconnected pieces.",{146,48});
    faces->useInlineLayout(); object->useInlineLayout(); faces->setChecked(true);
    layout->addWidget(modes);
    auto *line=new QFrame; line->setFrameShape(QFrame::HLine); layout->addWidget(line);
    section=new QLabel("Remaining Surface"); layout->addWidget(section);
    fill=new CutFillPicker(widget(),true); layout->addWidget(fill);
    target=new QPushButton(objectIcon,"Select Object"); target->setObjectName("deleteTarget");
    target->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed); layout->addWidget(target); target->hide();
    execute=new QPushButton(trashIcon,"Delete Selected Faces"); execute->setObjectName("executeDelete");
    layout->addWidget(execute); execute->setEnabled(false);
    connect(modes->group,&QButtonGroup::idClicked,this,[this] {
        bool whole=wholeObject();
        section->setText(whole?"Target":"Remaining Surface");
        fill->setVisible(!whole); target->setVisible(whole);
        execute->setText(whole?"Delete Object":"Delete Selected Faces");
        emit modeChanged(whole);
        fitToViewport();
    });
    connect(target,&QPushButton::clicked,this,&DeletePanel::pickRequested);
    connect(execute,&QPushButton::clicked,this,[this]{emit deleteRequested(wholeObject(),fill->value());});
    hide();
}
bool DeletePanel::wholeObject() const {return modes->group->checkedId()==1;}
void DeletePanel::setTarget(const QString &name,bool hasTarget,bool hasFaces,bool hasObjects,bool picking) {
    target->setText(hasTarget?target->fontMetrics().elidedText(name,Qt::ElideMiddle,250):"Select Object");
    target->setAccessibleName(hasTarget?name:"Select Object");
    target->setToolTip(hasTarget?name+" · Click to pick another object.":"Pick a whole object in the viewport.");
    target->setEnabled(hasObjects);
    execute->setEnabled(wholeObject()?hasTarget && !picking:hasFaces);
}
}
