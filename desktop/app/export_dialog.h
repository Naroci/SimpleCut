#pragma once
#include <QDialog>
#include "core/model.h"

class QComboBox;
class QFormLayout;
class QLabel;
class QLineEdit;
class QListWidget;

namespace sc {
enum class ExportScope { Model, Selection, Collection };

class ExportDialog final : public QDialog {
public:
    ExportDialog(const QString &source,const Model &model,bool hasSelection,const QIcon &folderIcon,QWidget *parent,bool collectionOnly=false);
    QString outputPath() const { return path; }
    QString suffix() const;
    ExportScope scope() const { return currentScope; }
    void accept() override;
private:
    void applySuffix();
    void setScope(ExportScope scope);
    void updatePreview();
    QString source;
    const Model &model;
    ExportScope currentScope=ExportScope::Model;
    QComboBox *formats;
    QLineEdit *name,*folder;
    QFormLayout *fields;
    QListWidget *preview;
    QLabel *previewTitle;
    QString path;
};
}
