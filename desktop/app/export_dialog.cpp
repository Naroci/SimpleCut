#include "export_dialog.h"
#include "io/model_export.h"
#include "io/export_scope.h"
#include "preview_tile.h"
#include <QGroupBox>
#include <QListWidget>
#include <QComboBox>
#include <QDir>
#include "open_model_dialog.h"
#include <QFileInfo>
#include <QFormLayout>
#include <QFrame>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QStandardPaths>

namespace sc {
ExportDialog::ExportDialog(const QString &source,const Model &model,bool hasSelection,const QIcon &folderIcon,QWidget *parent,bool collectionOnly)
    : QDialog(parent,Qt::Dialog|Qt::FramelessWindowHint),source(source),model(model) {
    setObjectName("exportDialog"); setWindowTitle(collectionOnly ? "Export Collection" : "Export Model");
    setAttribute(Qt::WA_StyledBackground);
    auto *body=new QVBoxLayout(this);
    body->setContentsMargins(14,6,14,12); body->setSpacing(10);
    auto *header=new QHBoxLayout;
    auto *title=new QLabel(windowTitle()); title->setObjectName("dialogTitle");
    header->addWidget(title); header->addStretch();
    auto *close=new QPushButton(QString::fromUtf8("×"));
    close->setObjectName("dismiss"); close->setAccessibleName("Close"); close->setFixedSize(28,26); close->setAutoDefault(false);
    header->addWidget(close); connect(close,&QPushButton::clicked,this,&QDialog::reject);
    body->addLayout(header);
    auto divider=[&] {
        auto *line=new QFrame; line->setFixedHeight(1); line->setObjectName("line");
        body->addWidget(line);
    };
    divider();
    auto *scopes=new QGroupBox("Scope");
    auto *scopeLayout=new QVBoxLayout(scopes);
    auto *choices=new PreviewChoices("Scope"); scopeLayout->addWidget(choices);
    auto *entire=choices->add(int(ExportScope::Model),"Entire Model",optionImage("entire-model"),
                              "Write all objects together in one model file.",{121,105});
    auto *selection=choices->add(int(ExportScope::Selection),"Current Selection",optionImage("current-selection"),
                                 hasSelection ? "Write only the confirmed faces or selected object." : "Select an object or confirm a face selection to export it.",{121,105});
    auto *collection=choices->add(int(ExportScope::Collection),"Collection",optionImage("collection"),
                                  "Write a separate model file for each object, named SourceName.ObjectName.extension.",{121,105});
    entire->setChecked(true); selection->setEnabled(hasSelection);
    connect(choices->group,&QButtonGroup::idClicked,this,[this](int id){setScope(ExportScope(id));});
    body->addWidget(scopes); scopes->setVisible(!collectionOnly);
    fields=new QFormLayout; fields->setLabelAlignment(Qt::AlignLeft|Qt::AlignVCenter);
    fields->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    fields->setVerticalSpacing(9); fields->setHorizontalSpacing(16);
    formats=new QComboBox; formats->setObjectName("exportFormat");
    for(const auto &filter:exportFilters()) {
        QString suffix=exportSuffix(filter);
        formats->addItem(suffix=="glb" ? "GLB (*.glb)" : filter,suffix);
    }
    formats->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Fixed);
    formats->setCurrentIndex(formats->findData("glb"));
    name=new QLineEdit(QFileInfo(source).completeBaseName()+".glb"); name->setObjectName("exportName");
    QString initial=source.startsWith(":/") ? QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation)
                                           : QFileInfo(source).absolutePath();
    folder=new QLineEdit(QDir::toNativeSeparators(QDir(initial).exists()?initial:QDir::homePath()));
    folder->setObjectName("exportFolder");
    auto *browse=new QPushButton(folderIcon,QString()); browse->setAccessibleName("Choose Destination Folder");
    browse->setObjectName("browseExportFolder");
    browse->setFixedSize(38,30); browse->setAutoDefault(false);
    connect(browse,&QPushButton::clicked,this,[this]{
        auto dir=chooseExportFolder(this,folder->text());
        if(!dir.isEmpty()) folder->setText(QDir::toNativeSeparators(dir));
    });
    auto *location=new QHBoxLayout; location->addWidget(folder); location->addWidget(browse);
    fields->addRow("Format",formats); fields->addRow("File Name",name); fields->addRow("Destination Folder",location);
    body->addSpacing(3); body->addLayout(fields);
    previewTitle=new QLabel("File Preview");
    preview=new QListWidget;
    preview->setObjectName("exportPreview");
    preview->setSelectionMode(QAbstractItemView::NoSelection);
    preview->setMaximumHeight(75);
    body->addWidget(previewTitle); body->addWidget(preview);
    previewTitle->hide(); preview->hide();
    body->addSpacing(4); divider();
    auto *buttons=new QHBoxLayout; buttons->addStretch();
    auto *cancel=new QPushButton("Cancel"); cancel->setAutoDefault(false);
    auto *save=new QPushButton("Export"); save->setObjectName("confirmExport"); save->setDefault(true);
    buttons->addWidget(cancel); buttons->addWidget(save); body->addLayout(buttons);
    connect(cancel,&QPushButton::clicked,this,&QDialog::reject);
    connect(save,&QPushButton::clicked,this,&ExportDialog::accept);
    auto updateBadges=[this,entire,selection,collection]{
        entire->setFileBadges(1,suffix()); selection->setFileBadges(1,suffix()); collection->setFileBadges(3,suffix());
    };
    updateBadges();
    connect(formats,&QComboBox::currentIndexChanged,this,[this,updateBadges]{applySuffix(); updatePreview(); updateBadges();});
    setStyleSheet(R"(
        QDialog#exportDialog {background:#242528;border:1px solid #707277;border-radius:9px;}
        QLabel,QPushButton,QComboBox,QLineEdit {color:#f4f4f4;font:15px Arial,"Liberation Sans",sans-serif;}
        QGroupBox,QListWidget {color:#f0f1f3;font:15px Arial;}
        QGroupBox {border:1px solid #585a5e;border-radius:4px;margin-top:8px;padding-top:8px;}
        QGroupBox::title {subcontrol-origin:margin;left:8px;}
        QListWidget {background:#262729;border:1px solid #54565a;}
        QLabel#dialogTitle {font-size:18px;font-weight:bold;}
        QFrame#line {background:#545558;}
        QComboBox,QLineEdit,QPushButton {background:#262729;border:1px solid #747578;border-radius:5px;padding:4px 8px;}
        QComboBox QAbstractItemView {background:#28292c;color:white;selection-background-color:#087afa;}
        QPushButton#dismiss {border:0;padding:0;background:transparent;font-size:22px;}
        QPushButton:hover {background:#36383b;}
        QPushButton#confirmExport {background:#087afa;border-color:#3997ff;}
    )");
    setFixedWidth(std::min(475,parent->width()-24));
    if(collectionOnly) setScope(ExportScope::Collection);
    adjustSize();
}
QString ExportDialog::suffix() const { return formats->currentData().toString(); }

void ExportDialog::setScope(ExportScope scope) {
    const auto stem=QFileInfo(source).completeBaseName();
    auto defaultName=[&](ExportScope mode) {
        return stem+(mode==ExportScope::Selection?".Selection.":".")+suffix();
    };
    if(name->text()==defaultName(currentScope)) name->setText(defaultName(scope));
    currentScope=scope;
    bool collection=scope==ExportScope::Collection;
    fields->setRowVisible(name,!collection);
    previewTitle->setVisible(collection); preview->setVisible(collection);
    updatePreview();
    adjustSize();
}

void ExportDialog::updatePreview() {
    if(currentScope!=ExportScope::Collection) return;
    preview->clear();
    preview->addItems(collectionNames(model,source,suffix()));
}

void ExportDialog::applySuffix() {
    QString file=name->text();
    if(file.isEmpty()) return;
    const auto previous=QFileInfo(file).suffix();
    for(int i=0;i<formats->count();++i) {
        if(previous.compare(formats->itemData(i).toString(),Qt::CaseInsensitive)==0) {
            file.chop(previous.size()+1); break;
        }
    }
    name->setText(file+"."+formats->currentData().toString());
}
void ExportDialog::accept() {
    QString file=name->text().trimmed();
    const auto dir=QDir::fromNativeSeparators(folder->text().trimmed());
    if(currentScope==ExportScope::Collection) {
        if(!QDir::isAbsolutePath(dir) || !QFileInfo(dir).isDir()) {
            QMessageBox::warning(this,windowTitle(),"Choose an existing destination folder."); return;
        }
        path=dir; QDialog::accept(); return;
    }
    if(file.isEmpty() || file=="." || file==".." || QFileInfo(file).fileName()!=file ||
       QDir::isAbsolutePath(file) || !QDir::isAbsolutePath(dir) || !QFileInfo(dir).isDir()) {
        QMessageBox::warning(this,windowTitle(),"Enter a file name and choose an existing destination folder.");
        return;
    }
    name->setText(file); applySuffix();
    const auto target=QDir(dir).filePath(name->text());
    if(QFileInfo(target).isDir()) {
        QMessageBox::warning(this,windowTitle(),"The file name refers to a folder."); return;
    }
    if(QFileInfo::exists(target) && QMessageBox::question(this,windowTitle(),
            QString("Replace the existing file “%1”?").arg(name->text()),
            QMessageBox::Yes|QMessageBox::No,QMessageBox::No)!=QMessageBox::Yes) return;
    path=target; QDialog::accept();
}
}
