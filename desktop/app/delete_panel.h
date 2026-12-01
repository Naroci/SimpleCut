#pragma once
#include "preview_tile.h"
#include "edit/model_edit.h"

class QPushButton;
class QLabel;
namespace sc {
class CutFillPicker;

class DeletePanel final : public PreviewPanel {
    Q_OBJECT
public:
    DeletePanel(const QIcon &objectIcon,const QIcon &trashIcon,QWidget *parent);
    void setTarget(const QString &name,bool hasTarget,bool hasFaces,bool hasObjects,bool picking);
    bool wholeObject() const;
signals:
    void modeChanged(bool whole);
    void pickRequested();
    void deleteRequested(bool whole,CutFill fill);
private:
    PreviewChoices *modes;
    QLabel *section;
    CutFillPicker *fill;
    QPushButton *target,*execute;
};
}
