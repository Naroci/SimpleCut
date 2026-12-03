#pragma once
#include <QString>

class QWidget;
namespace sc {
QString chooseModelFile(QWidget *parent);
QString chooseExportFolder(QWidget *parent,const QString &initialDirectory);
}
