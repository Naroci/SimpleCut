#include "open_model_dialog.h"
#include "io/mesh_io.h"
#include <QDir>
#include <QFileDialog>
#include <QDialogButtonBox>
#include <QGridLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPainter>
#include <QToolButton>
#include <QFileSystemModel>
#include <QListWidget>
#include <QPushButton>
#include <QScreen>
#include <QSet>
#include <QSplitter>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QStyle>
#include <QTreeView>
#include <algorithm>

namespace sc {
namespace {
struct Location {
    QString label,path;
    QIcon icon;
};

QIcon lightIcon(const QIcon &source,int size,qreal pixelRatio) {
    auto pixmap=source.pixmap(QSize(size,size),pixelRatio);
    if(pixmap.isNull()) return source;
    QPainter paint(&pixmap);
    paint.setCompositionMode(QPainter::CompositionMode_SourceIn);
    paint.fillRect(pixmap.rect(),QColor("#e6e8ec"));
    paint.end();
    return QIcon(pixmap);
}

QList<Location> devices(QStyle *style) {
    QList<Location> result;
    QSet<QPair<QByteArray,QByteArray>> seen;
    auto volumes=QStorageInfo::mountedVolumes();
    // Prefer the root or shortest mount point when a volume has additional bind mounts.
    std::stable_sort(volumes.begin(),volumes.end(),[](const auto &a,const auto &b) {
        return a.rootPath().size()<b.rootPath().size();
    });
    for(const auto &volume:volumes) {
        if(!volume.isValid() || !volume.isReady()) continue;
        const auto path=volume.rootPath();
#ifdef Q_OS_LINUX
        if(volume.fileSystemType()=="tmpfs" || volume.fileSystemType()=="ramfs" ||
           path=="/boot" || path.startsWith("/boot/") || path.startsWith("/snap/") ||
           path.startsWith("/var/lib/snapd/")) continue;
#elif defined(Q_OS_MACOS)
        if(path.startsWith("/System/Volumes/") || volume.fileSystemType()=="devfs" ||
           volume.fileSystemType()=="autofs") continue;
#endif
        const auto key=qMakePair(volume.device(),volume.subvolume());
        if(!key.first.isEmpty() && seen.contains(key)) continue;
        seen.insert(key);
        QString label=volume.name();
#ifdef Q_OS_WIN
        const auto drive=QDir::toNativeSeparators(path);
        label=label.isEmpty()?drive:QString("%1 (%2)").arg(label,drive);
#else
        if(volume.isRoot()) label="File System";
        else if(label.isEmpty()) label=QFileInfo(path).fileName();
#endif
        if(label.isEmpty()) label=QDir::toNativeSeparators(path);
        result.append({label,path,QIcon::fromTheme("drive-harddisk-symbolic",style->standardIcon(QStyle::SP_DriveHDIcon))});
    }
    std::stable_sort(result.begin(),result.end(),[](const Location &a,const Location &b) {
        if((a.path==QDir::rootPath())!=(b.path==QDir::rootPath())) return a.path==QDir::rootPath();
        return QString::localeAwareCompare(a.label,b.label)<0;
    });
    return result;
}

void addLocations(QFileDialog &dialog) {
    auto *original=dialog.findChild<QListView*>("sidebar");
    auto *splitter=original?qobject_cast<QSplitter*>(original->parentWidget()):nullptr;
    if(!splitter) return;
    auto *list=new QListWidget;
    list->setObjectName("openLocations");
    list->setAccessibleName("Places and devices");
    list->setIconSize({20,20});
    list->setMinimumWidth(140);
    list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    list->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    list->setTextElideMode(Qt::ElideRight);
    auto section=[list](const QString &title) {
        auto *item=new QListWidgetItem(title,list);
        item->setFlags(Qt::NoItemFlags);
        auto font=item->font(); font.setBold(true); item->setFont(font);
        item->setForeground(QColor("#b3b7bd"));
    };
    QSet<QString> seen;
    auto add=[&](const Location &location) {
        QFileInfo info(location.path);
        if(location.path.isEmpty() || !info.isDir()) return;
        auto path=info.canonicalFilePath();
        if(path.isEmpty() || seen.contains(path)) return;
        seen.insert(path);
        auto *item=new QListWidgetItem(lightIcon(location.icon,20,dialog.devicePixelRatioF()),location.label,list);
        item->setData(Qt::UserRole,path);
        item->setToolTip(QDir::toNativeSeparators(location.path));
    };
    section("Places");
    using P=QStandardPaths;
    struct Place { P::StandardLocation type; const char *name,*icon; };
    constexpr Place places[]{
        {P::HomeLocation,"Home","user-home"},{P::DesktopLocation,"Desktop","user-desktop"},
        {P::DocumentsLocation,"Documents","folder-documents"},{P::DownloadLocation,"Downloads","folder-download"},
        {P::PicturesLocation,"Pictures","folder-pictures"},{P::MusicLocation,"Music","folder-music"},
        {P::MoviesLocation,"Videos","folder-videos"},{P::PublicShareLocation,"Public","folder-publicshare"},
        {P::TemplatesLocation,"Templates","folder-templates"}
    };
    for(auto place:places) {
        const auto fallback=place.type==P::HomeLocation?QStyle::SP_DirHomeIcon:QStyle::SP_DirIcon;
        add({place.name,P::writableLocation(place.type),QIcon::fromTheme(QString(place.icon)+"-symbolic",QIcon::fromTheme(place.icon,dialog.style()->standardIcon(fallback)))});
    }
    auto drives=devices(dialog.style());
    // Keep existing local shortcuts; mount points belong under Devices.
    for(const auto &url:dialog.sidebarUrls()) {
        const auto path=url.toLocalFile();
        if(path.isEmpty() || std::ranges::any_of(drives,[&](const auto &d){return d.path==path;})) continue;
        add({QFileInfo(path).fileName(),path,dialog.style()->standardIcon(QStyle::SP_DirIcon)});
    }
    section("Devices");
    for(const auto &drive:drives) add(drive);

    // Keep QFileDialog's internal sidebar alive for its history and state handling.
    splitter->replaceWidget(splitter->indexOf(original),list);
    original->setParent(&dialog);
    original->hide();
    splitter->setSizes({198,610});
    splitter->setStretchFactor(0,0);
    splitter->setStretchFactor(1,1);

    auto sync=[list](const QString &dir) {
        const auto path=QFileInfo(dir).canonicalFilePath();
        for(int i=0;i<list->count();++i)
            if(!path.isEmpty() && list->item(i)->data(Qt::UserRole).toString()==path) {
                list->setCurrentRow(i); return;
            }
        list->setCurrentRow(-1);
    };
    auto navigate=[&dialog](QListWidgetItem *item) {
        auto path=item->data(Qt::UserRole).toString();
        if(!path.isEmpty() && QDir(path).exists()) dialog.setDirectory(path);
    };
    QObject::connect(list,&QListWidget::itemClicked,&dialog,navigate);
    QObject::connect(list,&QListWidget::itemActivated,&dialog,navigate);
    if(auto *fs=dialog.findChild<QFileSystemModel*>())
        QObject::connect(fs,&QFileSystemModel::rootPathChanged,list,sync);
    sync(dialog.directory().absolutePath());
}

// Keep Qt's navigation, filename completion and acceptance logic. Arrange its widgets
// in the compact Open layout without changing file dialogs used by export.
void arrangeBrowser(QFileDialog &dialog) {
    auto *grid=qobject_cast<QGridLayout*>(dialog.layout());
    auto *bar=dialog.findChild<QHBoxLayout*>("hboxLayout");
    auto *back=dialog.findChild<QToolButton*>("backButton");
    auto *up=dialog.findChild<QToolButton*>("toParentButton");
    if(grid && bar && back && up) {
        if(auto *label=dialog.findChild<QLabel*>("lookInLabel")) label->hide();
        grid->removeItem(bar);
        grid->addLayout(bar,0,0,1,grid->columnCount());
        for(auto *button:dialog.findChildren<QToolButton*>(QString(),Qt::FindDirectChildrenOnly)) {
            if(button==back || button==up) {
                button->setIcon(lightIcon(button->icon(),20,dialog.devicePixelRatioF()));
                button->setIconSize({20,20});
            } else button->hide();
        }
        bar->removeWidget(up); bar->insertWidget(0,up);
        bar->removeWidget(back); bar->insertWidget(0,back);
    }
    auto *buttons=dialog.findChild<QDialogButtonBox*>();
    auto *types=dialog.findChild<QWidget*>("fileTypeCombo");
    if(grid && buttons && types && grid->indexOf(types)>=0) {
        int row,col,rows,cols;
        grid->getItemPosition(grid->indexOf(types),&row,&col,&rows,&cols);
        grid->removeWidget(buttons);
        buttons->setOrientation(Qt::Horizontal);
        grid->addWidget(buttons,row,col+cols);
        for(auto *button:buttons->buttons()) button->setIcon(QIcon());
    }
    if(auto *files=dialog.findChild<QTreeView*>("treeView")) {
        files->setColumnHidden(3,true);
        auto *header=files->header(); header->setStretchLastSection(false);
        header->setSectionResizeMode(0,QHeaderView::Stretch);
        header->setSectionResizeMode(1,QHeaderView::ResizeToContents);
        header->setSectionResizeMode(2,QHeaderView::ResizeToContents);
    }
}
}

QString chooseModelFile(QWidget *parent) {
    QFileDialog dialog(parent);
    dialog.setOption(QFileDialog::DontUseNativeDialog);
    dialog.setObjectName("openModelDialog");
    dialog.setWindowTitle("Open Model");
    dialog.setFileMode(QFileDialog::ExistingFile);
    dialog.setNameFilter(modelOpenFilter());
    dialog.setOption(QFileDialog::HideNameFilterDetails);
    dialog.setViewMode(QFileDialog::Detail);
    dialog.setStyleSheet(R"(
        QFileDialog {background:#24262a; color:#e8eaed;}
        QFileDialog QLabel {color:#e8eaed;font:14px Arial;}
        QFileDialog QAbstractItemView {background:#222427;alternate-background-color:#25272a;color:#e8eaed;
            border:1px solid #56595e;selection-background-color:#176cc7;selection-color:white;}
        QListWidget#openLocations::item {height:29px;padding:0 5px;}
        QFileDialog QLineEdit,QFileDialog QComboBox,QFileDialog QToolButton,QFileDialog QPushButton {
            color:#e8eaed;background:#303236;border:1px solid #606368;border-radius:4px;padding:4px;font:14px Arial;}
        QFileDialog QPushButton {min-width:72px;}
        QFileDialog QPushButton:default {background:#087afa;border-color:#3994ff;}
        QFileDialog QPushButton:disabled,QFileDialog QToolButton:disabled {color:#93969b;background:#2a2c30;}
        QFileDialog QHeaderView::section {background:#303237;color:#e8eaed;border:1px solid #484b50;padding:4px;}
    )");
    const auto available=dialog.screen()->availableGeometry().size();
    dialog.resize(QSize(850,565).boundedTo(available));
    addLocations(dialog);
    arrangeBrowser(dialog);
    if(dialog.exec()!=QDialog::Accepted) return {};
    return dialog.selectedFiles().value(0);
}
}
