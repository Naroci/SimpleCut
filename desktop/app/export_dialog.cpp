#include "export_dialog.h"
#include "io/model_export.h"
#include "io/export_scope.h"
#include <QRadioButton>
#include <QGroupBox>
#include <QListWidget>
#include <QComboBox>
#include <QDir>
#include <QFileDialog>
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
    setObjectName("exportDialog"); setWindowTitle(collectionOnly ? "Collection exportieren" : "Modell exportieren");
    setAttribute(Qt::WA_StyledBackground);
    auto *body=new QVBoxLayout(this);
    body->setContentsMargins(14,6,14,12); body->setSpacing(10);
    auto *header=new QHBoxLayout;
    auto *title=new QLabel(windowTitle()); title->setObjectName("dialogTitle");
    header->addWidget(title); header->addStretch();
    auto *close=new QPushButton(QString::fromUtf8("×"));
    close->setObjectName("dismiss"); close->setAccessibleName("Schließen"); close->setFixedSize(28,26); close->setAutoDefault(false);
    header->addWidget(close); connect(close,&QPushButton::clicked,this,&QDialog::reject);
    body->addLayout(header);
    auto divider=[&] {
        auto *line=new QFrame; line->setFixedHeight(1); line->setObjectName("line");
        body->addWidget(line);
    };
    divider();
    auto *scopes=new QGroupBox("Umfang");
    auto *choices=new QVBoxLayout(scopes);
    for(auto [scope,label]:{std::pair{ExportScope::Model,"Gesamtes Modell"},
                            std::pair{ExportScope::Selection,"Aktuelle Auswahl"},
                            std::pair{ExportScope::Collection,"Single Collection"}}) {
        auto *option=new QRadioButton(label);
        option->setChecked(scope==ExportScope::Model);
        option->setEnabled(scope!=ExportScope::Selection || hasSelection);
        choices->addWidget(option);
        connect(option,&QRadioButton::toggled,this,[this,scope](bool on){if(on) setScope(scope);});
    }
    auto *hint=new QLabel("Eine Datei pro Objekt");
    hint->setObjectName("collectionHint");
    choices->addWidget(hint);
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
    auto *browse=new QPushButton(folderIcon,QString()); browse->setAccessibleName("Zielordner wählen");
    browse->setFixedSize(38,30); browse->setAutoDefault(false);
    connect(browse,&QPushButton::clicked,this,[this]{
        auto dir=QFileDialog::getExistingDirectory(this,"Zielordner wählen",folder->text());
        if(!dir.isEmpty()) folder->setText(QDir::toNativeSeparators(dir));
    });
    auto *location=new QHBoxLayout; location->addWidget(folder); location->addWidget(browse);
    fields->addRow("Format",formats); fields->addRow("Dateiname",name); fields->addRow("Zielordner",location);
    body->addSpacing(3); body->addLayout(fields);
    previewTitle=new QLabel("Dateivorschau");
    preview=new QListWidget;
    preview->setObjectName("exportPreview");
    preview->setSelectionMode(QAbstractItemView::NoSelection);
    preview->setMaximumHeight(75);
    body->addWidget(previewTitle); body->addWidget(preview);
    previewTitle->hide(); preview->hide();
    body->addSpacing(4); divider();
    auto *buttons=new QHBoxLayout; buttons->addStretch();
    auto *cancel=new QPushButton("Abbrechen"); cancel->setAutoDefault(false);
    auto *save=new QPushButton("Exportieren"); save->setObjectName("confirmExport"); save->setDefault(true);
    buttons->addWidget(cancel); buttons->addWidget(save); body->addLayout(buttons);
    connect(cancel,&QPushButton::clicked,this,&QDialog::reject);
    connect(save,&QPushButton::clicked,this,&ExportDialog::accept);
    connect(formats,&QComboBox::currentIndexChanged,this,[this]{applySuffix(); updatePreview();});
    setStyleSheet(R"(
        QDialog#exportDialog {background:#242528;border:1px solid #707277;border-radius:9px;}
        QLabel,QPushButton,QComboBox,QLineEdit {color:#f4f4f4;font:15px Arial,"Liberation Sans",sans-serif;}
        QRadioButton,QGroupBox,QListWidget {color:#f0f1f3;font:15px Arial;}
        QGroupBox {border:1px solid #585a5e;border-radius:4px;margin-top:8px;padding-top:8px;}
        QGroupBox::title {subcontrol-origin:margin;left:8px;}
        QRadioButton::indicator {width:15px;height:15px;border:1px solid #a8abb0;border-radius:8px;background:#28292c;}
        QRadioButton::indicator:checked {background:qradialgradient(cx:.5,cy:.5,radius:.5,fx:.5,fy:.5,stop:0 white,stop:.34 white,stop:.38 #168aff,stop:1 #168aff);}
        QRadioButton:disabled {color:#85878a;}
        QListWidget {background:#262729;border:1px solid #54565a;}
        QLabel#collectionHint {color:#b7b9bd;font-size:12px;padding-left:22px;}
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
        return stem+(mode==ExportScope::Selection?".Auswahl.":".")+suffix();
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
            QMessageBox::warning(this,windowTitle(),"Bitte einen vorhandenen Zielordner angeben."); return;
        }
        path=dir; QDialog::accept(); return;
    }
    if(file.isEmpty() || file=="." || file==".." || QFileInfo(file).fileName()!=file ||
       QDir::isAbsolutePath(file) || !QDir::isAbsolutePath(dir) || !QFileInfo(dir).isDir()) {
        QMessageBox::warning(this,windowTitle(),"Bitte einen Dateinamen und einen vorhandenen Zielordner angeben.");
        return;
    }
    name->setText(file); applySuffix();
    const auto target=QDir(dir).filePath(name->text());
    if(QFileInfo(target).isDir()) {
        QMessageBox::warning(this,windowTitle(),"Der Dateiname bezeichnet einen Ordner."); return;
    }
    if(QFileInfo::exists(target) && QMessageBox::question(this,windowTitle(),
            QString("Vorhandene Datei „%1“ ersetzen?").arg(name->text()),
            QMessageBox::Yes|QMessageBox::No,QMessageBox::No)!=QMessageBox::Yes) return;
    path=target; QDialog::accept();
}
}
