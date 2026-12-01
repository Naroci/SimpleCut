#pragma once
#include "edit/model_edit.h"
#include <QWidget>

class QButtonGroup;
namespace sc {
class CutFillPicker final : public QWidget {
public:
    explicit CutFillPicker(QWidget *parent=nullptr,bool remainingOnly=false);
    CutFill value() const;
private:
    QButtonGroup *choices;
};
}
