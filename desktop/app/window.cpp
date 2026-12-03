#include "window.h"
#include "object_properties.h"
#include "object_list.h"
#include "appearance_palette.h"
#include "loading_overlay.h"
#include <QPromise>
#include "selection_panel.h"
#include "export_dialog.h"
#include <QToolButton>
#include "preview_tile.h"
#include <QListWidget>
#include "cut_fill_picker.h"
#include "delete_panel.h"
#include <QSignalBlocker>
#include <QKeyEvent>
#include <algorithm>
#include "io/mesh_io.h"
#include "io/export_scope.h"
#include "io/model_export.h"
#include "viewport/viewport.h"
#include <QApplication>
#include <QDir>
#include <QDragEnterEvent>
#include "open_model_dialog.h"
#include <QFileInfo>
#include <QFutureWatcher>
#include <QHBoxLayout>
#include <QIconEngine>
#include <QLabel>
#include <QMessageBox>
#include <QMenu>
#include <QSettings>
#include <QDir>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QShortcut>
#include <QSplitter>
#include <QWindow>
#include <QtConcurrentRun>

namespace sc {
namespace {
enum class Glyph { Cube, Folder, Minus, Max, Close, Sphere, Export, Collection, Clock, Undo, Redo, Pointer, Scissors, Trash, Move, Rotate, Scale, Object };
class Icon final : public QIconEngine {
public:
    explicit Icon(Glyph glyph) : glyph(glyph) {}
    QIconEngine *clone() const override { return new Icon(glyph); }
    void paint(QPainter *p,const QRect &r,QIcon::Mode mode,QIcon::State) override {
        p->save(); p->setRenderHint(QPainter::Antialiasing);
        if(mode==QIcon::Disabled) p->setOpacity(.35);
        p->translate(r.topLeft()); p->scale(r.width()/32.,r.height()/32.);
        p->setPen(QPen(glyph==Glyph::Cube ? QColor("#198dff") : QColor("#f4f4f4"),2,
                       Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
        auto line=[&](std::initializer_list<QPointF> points) {
            p->drawPolyline(points.begin(),int(points.size()));
        };
        switch (glyph) {
        case Glyph::Cube:
            line({{16,2},{28,8},{28,23},{16,30},{4,23},{4,8},{16,2}});
            line({{4,8},{16,15},{28,8}}); line({{16,15},{16,30}}); break;
        case Glyph::Folder:
            line({{2,25},{2,7},{11,7},{14,10},{25,10},{25,14}});
            line({{2,25},{7,14},{30,14},{25,26},{2,26}}); break;
        case Glyph::Sphere: {
            QLinearGradient gradient(2,2,28,30);
            gradient.setColorAt(0,QColor("#ffffff")); gradient.setColorAt(.5,QColor("#bfc4ca"));
            p->setPen(Qt::NoPen); p->setBrush(gradient); p->drawEllipse(QRectF(2,2,28,28));
            p->setBrush(QColor("#4a5865")); p->drawPie(QRectF(2,2,28,28),-90*16,180*16);
            break;
        }
        case Glyph::Export:
            line({{3,18},{3,27},{29,27},{29,18}}); line({{16,20},{16,4}});
            line({{10,11},{16,4},{22,11}}); break;
        case Glyph::Collection:
            line({{2,12},{12,7},{22,12},{12,17},{2,12}});
            line({{2,17},{12,22},{21,17}}); line({{2,22},{12,27},{20,23}});
            line({{27,22},{27,6}}); line({{23,10},{27,6},{31,10}}); break;
        case Glyph::Clock:
            p->drawEllipse(QRectF(3,3,26,26)); line({{16,7},{16,16},{22,20}}); break;
        case Glyph::Redo:
        case Glyph::Undo: {
            if(glyph==Glyph::Redo) {p->translate(32,0); p->scale(-1,1);}
            QPainterPath arc; arc.moveTo(27,25); arc.cubicTo(27,16,23,13,16,13); arc.lineTo(5,13);
            p->drawPath(arc); line({{12,6},{5,13},{12,20}}); break;
        }
        case Glyph::Object:
            line({{16,3},{28,9},{28,23},{16,29},{4,23},{4,9},{16,3}});
            line({{4,9},{16,15},{28,9}}); line({{16,15},{16,29}}); break;
        case Glyph::Trash:
            line({{5,8},{27,8}}); line({{12,8},{12,5},{20,5},{20,8}});
            line({{8,9},{9,27},{23,27},{24,9}}); line({{13,12},{13,23}}); line({{19,12},{19,23}}); break;
        case Glyph::Scissors:
            p->drawEllipse(QRectF(3,5,8,8)); p->drawEllipse(QRectF(3,19,8,8));
            line({{10,11},{27,24}}); line({{10,21},{27,7}}); break;
        case Glyph::Move:
            line({{16,3},{16,29}}); line({{3,16},{29,16}});
            line({{12,7},{16,3},{20,7}}); line({{12,25},{16,29},{20,25}});
            line({{7,12},{3,16},{7,20}}); line({{25,12},{29,16},{25,20}}); break;
        case Glyph::Rotate:
            p->drawArc(QRectF(5,5,22,22),45*16,285*16);
            line({{18,4},{24,6},{22,12}}); break;
        case Glyph::Scale:
            line({{7,25},{25,7}}); p->drawRect(QRectF(3,21,8,8)); p->drawRect(QRectF(21,3,8,8)); break;
        case Glyph::Pointer:
            p->setBrush(Qt::white); p->setPen(Qt::NoPen);
            p->drawPolygon(QPolygonF{{6,2},{27,20},{18,20},{22,28},{17,30},{13,21},{6,27}});
            break;
        case Glyph::Minus: line({{7,17},{25,17}}); break;
        case Glyph::Max: p->drawRect(QRectF(7,7,18,18)); break;
        case Glyph::Close: line({{7,7},{25,25}}); line({{25,7},{7,25}}); break;
        }
        p->restore();
    }
    QPixmap pixmap(const QSize &s,QIcon::Mode mode,QIcon::State state) override {
        QPixmap result(s); result.fill(Qt::transparent); QPainter p(&result);
        paint(&p,QRect(QPoint(),s),mode,state); return result;
    }
private:
    Glyph glyph;
};
QIcon icon(Glyph glyph) { return QIcon(new Icon(glyph)); }
class PanelDivider final : public QSplitterHandle {
public:
    using QSplitterHandle::QSplitterHandle;
protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.fillRect(rect(),QColor("#333538"));
        p.setPen(QColor("#94989d"));
        for(int dy:{-6,0,6}) p.drawPoint(rect().center()+QPoint(0,dy));
    }
};
class PanelSplitter final : public QSplitter {
public:
    using QSplitter::QSplitter;
protected:
    QSplitterHandle *createHandle() override { return new PanelDivider(orientation(),this); }
};
QSettings modelSettings() {
    return QSettings(QSettings::IniFormat,QSettings::UserScope,"SimpleCut","SimpleCut");
}
void rememberModel(const QString &path) {
    if(path.startsWith(":/")) return;
    auto settings=modelSettings();
    auto paths=settings.value("files/recent").toStringList();
    const auto file=QFileInfo(path).absoluteFilePath();
    paths.removeAll(file); paths.prepend(file);
    while(paths.size()>12) paths.removeLast();
    settings.setValue("files/recent",paths);
}
struct LoadResult { std::shared_ptr<Model> model; std::shared_ptr<MeshSelection> topology; QString error; };
}
Window::Window() {
    setWindowFlags(Qt::Window | Qt::FramelessWindowHint);
    setWindowTitle("SimpleCut"); setWindowIcon(icon(Glyph::Cube));
    setAcceptDrops(true); setMinimumSize(660,370); resize(1054,896);
    setObjectName("shell");
    auto *body=new QVBoxLayout(this);
    body->setContentsMargins(1,1,1,1); body->setSpacing(0);
    titleBar=new QWidget; titleBar->setObjectName("title"); titleBar->setFixedHeight(42);
    auto *title=new QHBoxLayout(titleBar); title->setContentsMargins(19,0,3,0); title->setSpacing(7);
    auto *logo=new QLabel; logo->setPixmap(icon(Glyph::Cube).pixmap(29,29));
    title->addWidget(logo); auto *name=new QLabel("SimpleCut"); name->setObjectName("name");
    title->addWidget(name); title->addStretch();
    auto systemButton=[&](Glyph glyph,const QString &label,auto handler) {
        auto *button=new QPushButton(icon(glyph),QString()); button->setAccessibleName(label);
        button->setFixedSize(46,40); button->setIconSize({22,22}); button->setFocusPolicy(Qt::NoFocus);
        title->addWidget(button); connect(button,&QPushButton::clicked,this,handler);
        return button;
    };
    systemButton(Glyph::Minus,"Minimize",&Window::showMinimized);
    systemButton(Glyph::Max,"Maximize or restore",&Window::toggleMaximized);
    systemButton(Glyph::Close,"Close",&Window::close)->setObjectName("close");
    body->addWidget(titleBar);

    auto *bar=new QWidget; bar->setObjectName("bar"); bar->setFixedHeight(63);
    auto *row=new QHBoxLayout(bar); row->setContentsMargins(21,0,19,0); row->setSpacing(6);
    auto *recent=new QToolButton; recent->setObjectName("recentModels"); recent->setIcon(icon(Glyph::Clock));
    recent->setIconSize({22,22}); recent->setFixedWidth(43); recent->setToolTip("Recent Models");
    recent->setAccessibleName("Recent Models"); recent->setPopupMode(QToolButton::InstantPopup);
    auto *menu=new QMenu(recent); menu->setObjectName("recentMenu"); menu->setToolTipsVisible(true);
    recent->setMenu(menu); row->addWidget(recent);
    connect(menu,&QMenu::aboutToShow,this,[this,menu]{
        menu->clear(); menu->addSection("Recent Models");
        const auto paths=modelSettings().value("files/recent").toStringList();
        if(paths.isEmpty()) menu->addAction("No recent models")->setEnabled(false);
        QHash<QString,int> names;
        for(const auto &path:paths) ++names[QFileInfo(path).fileName()];
        for(const auto &path:paths) {
            const QFileInfo file(path);
            QString text=names.value(file.fileName())>1 ? QDir::toNativeSeparators(path) : file.fileName();
            auto *entry=menu->addAction(text.replace("&","&&"));
            entry->setData(path); entry->setToolTip(QDir::toNativeSeparators(path));
            entry->setEnabled(!busy && file.isFile());
        }
    });
    connect(menu,&QMenu::triggered,this,[this](QAction *entry){
        if(entry->data().isValid()) openPath(entry->data().toString());
    });
    auto *open=new QPushButton(icon(Glyph::Folder)," Open"); open->setObjectName("open");
    open->setIconSize({32,32}); row->addWidget(open);
    connect(open,&QPushButton::clicked,this,&Window::chooseFile);
    auto *exportButton=new QPushButton(icon(Glyph::Export)," Export");
    exportButton->setObjectName("exportButton"); exportButton->setIconSize({27,27});
    row->addWidget(exportButton); connect(exportButton,&QPushButton::clicked,this,[this]{exportFile();});
    collectionButton=new QPushButton(icon(Glyph::Collection)," Export Collection");
    collectionButton->setObjectName("collectionExport");
    collectionButton->setAccessibleName("Export Collection");
    collectionButton->setToolTip("Export Collection – one file per object");
    collectionButton->setIconSize({24,24});
    row->addWidget(collectionButton);
    connect(collectionButton,&QPushButton::clicked,this,[this]{exportFile(true);});
    auto historyButton=[&](Glyph glyph,const QString &name,int direction,const QString &shortcut) {
        auto *button=new QPushButton(icon(glyph),{});
        button->setObjectName(name.toLower()+"Button"); button->setAccessibleName(name);
        button->setToolTip(name+" ("+shortcut+")"); button->setIconSize({20,20});
        button->setFixedWidth(32); row->addWidget(button);
        connect(button,&QPushButton::clicked,this,[this,direction]{stepHistory(direction);});
        return button;
    };
    undoButton=historyButton(Glyph::Undo,"Undo",-1,"Ctrl+Z");
    redoButton=historyButton(Glyph::Redo,"Redo",1,"Ctrl+Y");
    updateHistoryButtons();
    auto *divider=new QWidget; divider->setFixedSize(1,26); divider->setObjectName("separator");
    row->addWidget(divider);
    filename=new QLabel; filename->setMinimumWidth(0); filename->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
    filename->setTextFormat(Qt::PlainText); row->addWidget(filename,1);
    appearanceButton=new QPushButton(icon(Glyph::Sphere),QString());
    appearanceButton->setObjectName("appearanceButton"); appearanceButton->setFixedWidth(40);
    appearanceButton->setIconSize({26,26}); appearanceButton->setCheckable(true);
    appearanceButton->setToolTip("Shaders and lighting"); appearanceButton->setAccessibleName(appearanceButton->toolTip());
    row->addWidget(appearanceButton);
    auto modeButton=[&](const QString &text,const QString &id) {
        auto *b=new QPushButton(text); b->setObjectName(id); b->setCheckable(true); b->setFixedWidth(116);
        row->addWidget(b); return b;
    };
    single=modeButton("Single","single"); quad=modeButton("Quad View","quad");
    single->setChecked(true);
    body->addWidget(bar);
    auto *work=new PanelSplitter(Qt::Horizontal); work->setObjectName("workspaceSplitter");
    work->setChildrenCollapsible(false); work->setHandleWidth(5); body->addWidget(work,1);
    auto *rail=new QWidget; rail->setObjectName("toolRail"); rail->setMinimumWidth(59);
    auto *tools=new QVBoxLayout(rail); tools->setContentsMargins(3,9,3,0);
    auto *select=new QToolButton; select->setObjectName("selectionTool");
    select->setText("Select"); select->setIcon(icon(Glyph::Pointer)); select->setIconSize({24,24});
    select->setToolButtonStyle(Qt::ToolButtonTextUnderIcon); select->setFixedHeight(54); select->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Fixed);
    select->setCheckable(true); select->setAccessibleName("Select");
    select->setToolTip("Part selection · scroll to adjust the region");
    tools->addWidget(select);
    auto toolButton=[&](QString id,QString name,Glyph glyph) {
        auto *b=new QToolButton; b->setObjectName(id); b->setText(name); b->setIcon(icon(glyph));
        b->setIconSize({24,24}); b->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
        b->setFixedHeight(54); b->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Fixed); b->setCheckable(true); tools->addWidget(b); return b;
    };
    auto *cut=toolButton("cutTool","Cut",Glyph::Scissors);
    auto *remove=toolButton("deleteTool","Delete",Glyph::Trash);
    auto *move=toolButton("moveTool","Move",Glyph::Move);
    auto *rotate=toolButton("rotateTool","Rotate",Glyph::Rotate);
    auto *scaleTool=toolButton("scaleTool","Scale",Glyph::Scale);
    rotate->setToolTip("Drag an axis ring to rotate around the object's center");
    scaleTool->setToolTip("Drag an axis handle to scale · drag the center to scale uniformly");
    tools->addStretch(); work->addWidget(rail);
    auto *centerPanel=new QWidget; auto *middle=new QVBoxLayout(centerPanel);
    middle->setContentsMargins(0,0,0,0); middle->setSpacing(0); work->addWidget(centerPanel);
    centerPanel->setMinimumWidth(180);
    viewport=new Viewport; middle->addWidget(viewport,1);
    loading=new LoadingOverlay(viewport);
    connect(viewport,&QRhiWidget::frameSubmitted,loading,&LoadingOverlay::frameReady);
    connect(viewport,&QRhiWidget::renderFailed,loading,&LoadingOverlay::frameReady);
    properties=new ObjectProperties(icon(Glyph::Cube)); middle->addWidget(properties);
    connect(viewport,&Viewport::translationPreview,properties,&ObjectProperties::setOffset);
    connect(viewport,&Viewport::transformPreview,this,[this](int id,PartTransform change){
        if(model && id>=0) properties->previewTransform(model->parts.at(id),change);
    });
    auto *browser=new QWidget; browser->setObjectName("objectBrowser"); browser->setMinimumWidth(85);
    auto *listLayout=new QVBoxLayout(browser); listLayout->setSpacing(2); listLayout->setContentsMargins(5,5,4,5);

    objects=new ObjectList; objects->setObjectName("objects"); objects->setMouseTracking(true);
    objects->setIconSize({16,16}); objects->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    objects->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    listLayout->addWidget(objects); work->addWidget(browser);
    work->setStretchFactor(1,1); work->setSizes({59,802,181});
    auto panelHeader=[this,work](int index,QVBoxLayout *layout,const QString &name,QList<QWidget*> contents) {
        QWidget *panel=work->widget(index);
        auto *header=new QHBoxLayout; header->setContentsMargins(0,0,0,0); header->setSpacing(3);
        auto *label=new QLabel(name); label->setObjectName("panelHeading");
        label->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
        auto *toggle=new QToolButton; toggle->setObjectName(name.toLower()+"PanelToggle");
        toggle->setCheckable(true); toggle->setChecked(true); toggle->setFixedSize(20,24);
        const bool left=index==0;
        toggle->setArrowType(left?Qt::LeftArrow:Qt::RightArrow);
        toggle->setToolTip("Collapse "+name); toggle->setAccessibleName(toggle->toolTip());
        if(left) header->addWidget(toggle);
        header->addWidget(label,1); if(!left) header->addWidget(toggle);
        layout->insertLayout(0,header);
        connect(toggle,&QToolButton::toggled,this,
            [=,this,savedWidth=panel->minimumWidth(),minimum=panel->minimumWidth()](bool expanded) mutable {
                auto sizes=work->sizes();
                if(!expanded) savedWidth=sizes[index];
                label->setVisible(expanded);
                for(auto *child:contents) child->setVisible(expanded);
                panel->setMaximumWidth(expanded?QWIDGETSIZE_MAX:30);
                panel->setMinimumWidth(expanded?minimum:30);
                int newWidth=expanded ? savedWidth : 30;
                sizes[1]+=sizes[index]-newWidth; sizes[index]=newWidth;
                work->setSizes(sizes); work->handle(left?1:2)->setEnabled(expanded);
                toggle->setArrowType(expanded==left?Qt::LeftArrow:Qt::RightArrow);
                toggle->setToolTip((expanded?"Collapse ":"Expand ")+name); toggle->setAccessibleName(toggle->toolTip());
                if(!left && !expanded) viewport->hoverObject(-1);
            });
        return toggle;
    };
    auto *toolsToggle=panelHeader(0,tools,"Tools",{select,cut,remove,move,rotate,scaleTool});
    panelHeader(2,listLayout,"Objects",{objects});
    listLayout->setStretch(1,1);
    listLayout->addStretch(0);
    connect(objects,&ObjectList::toggleRequested,this,[this](int row) {
        if(busy || history.empty()) return;
        auto state=history.current();
        const auto id=model->parts.at(row).objectId;
        const bool hide=!state.hiddenObjects.contains(id);
        if(hide) state.hiddenObjects.insert(id);
        else state.hiddenObjects.remove(id);
        viewport->setHiddenObjects(state.hiddenObjects);
        objects->setHiddenState(row,hide);
        state.selection=viewport->selectionBookmark();
        history.push(std::move(state));
        executeCut->setEnabled(viewport->canCut());
        updateDeletePanel(); updateHistoryButtons();
    });
    objects->viewport()->installEventFilter(this);
    connect(objects,&QListWidget::itemClicked,this,[this](QListWidgetItem *item){viewport->selectObject(objects->row(item)); executeCut->setEnabled(viewport->canCut());});
    connect(objects,&QListWidget::itemActivated,this,[this](QListWidgetItem *item){viewport->selectObject(objects->row(item)); executeCut->setEnabled(viewport->canCut());});
    connect(viewport,&Viewport::activeObjectChanged,this,[this](int id){QSignalBlocker guard(objects); objects->setCurrentRow(id);
        properties->setObject(model && id>=0 ? &model->parts.at(id) : nullptr,viewport->activeMetrics(),currentPath);});
    connect(viewport,&Viewport::selectionCommitted,this,[this]{
        updateDeletePanel();
        if(busy || applyingHistory || history.empty()) return;
        auto state=history.current();
        state.selection=viewport->selectionBookmark();
        history.push(std::move(state)); updateHistoryButtons();
        executeCut->setEnabled(viewport->canCut());
    });
    auto *cutPanel=new QFrame(viewport); cutPanel->setObjectName("cutPanel"); cutPanel->hide();
    auto *cutLayout=new QVBoxLayout(cutPanel); cutLayout->setContentsMargins(10,9,10,9);
    cutLayout->addWidget(new QLabel("Cut Surfaces"));
    auto *fill=new CutFillPicker;
    cutLayout->addWidget(fill);
    executeCut=new QPushButton("Separate Selection"); executeCut->setObjectName("executeCut");
    cutLayout->addWidget(executeCut);
    connect(executeCut,&QPushButton::clicked,this,[this,fill] {
        if(!viewport->canCut()) return;
        const auto mode=fill->value();
        editModel([source=model,faces=viewport->confirmedFaces(),mode]{
            auto result=cutSelection(*source,faces,mode);
            return GeometryEdit{GeometryPose(result.model),result.model,result.detached};
        });
    });
    deletePanel=new DeletePanel(icon(Glyph::Object),icon(Glyph::Trash),viewport);
    deletePanel->move(5,6);
    connect(deletePanel,&DeletePanel::modeChanged,this,[this](bool whole) {
        viewport->setWholeDeleteMode(whole);
        updateDeletePanel();
    });
    connect(deletePanel,&DeletePanel::pickRequested,this,[this] {
        viewport->setObjectPicking(!viewport->isPickingObject());
    });
    connect(viewport,&Viewport::objectPickingChanged,this,&Window::updateDeletePanel);
    connect(viewport,&Viewport::quadChanged,this,[this](bool quad) {
        deletePanel->move(5,quad?35:6);
        if(deletePanel->isVisible()) deletePanel->fitToViewport();
    });
    connect(deletePanel,&DeletePanel::deleteRequested,this,[this](bool whole,CutFill fill) {
        if(busy || !model || viewport->isPickingObject()) return;
        int target=viewport->deleteTarget();
        if(whole && target<0) return;
        if(!whole && viewport->confirmedFaces().empty()) return;
        std::vector<int> faces;
        if(!whole) faces=viewport->confirmedFaces();
        editModel([source=model,whole,target,faces=std::move(faces),fill] {
            auto rest=whole?deleteObject(*source,target):deleteSelection(*source,faces,fill);
            return GeometryEdit{GeometryPose(rest),rest,-1};
        });
    });
    connect(viewport,&Viewport::transformObject,this,[this](int id,PartTransform delta){
        if(busy || history.empty()) return;
        auto pose=history.current().geometry;
        auto &transform=pose.transforms[id];
        transform.matrix=delta.matrix*transform.matrix;
        transform.rotation=(delta.rotation*transform.rotation).normalized();
        if(transform.matrix.isIdentity() && transform.rotation.isIdentity()) pose.transforms.remove(id);
        editModel([pose,id]{return GeometryEdit{pose,pose.materialize(),id};});
    });
    auto toggleTool=[=,this](QToolButton *button,EditTool type,bool on) {
        if(on) for(auto *other:{select,cut,remove,move,rotate,scaleTool}) if(other!=button) other->setChecked(false);
        viewport->setTool(on?type:EditTool::None);
        deletePanel->setVisible(remove->isChecked());
        if(remove->isChecked()) {
            updateDeletePanel(); deletePanel->fitToViewport(); deletePanel->raise();
        }
        bool cutting=cut->isChecked(); cutPanel->setVisible(cutting);
        if(cutting) {
            tools->activate();
            cutPanel->adjustSize(); placeCutPanel();
            cutPanel->raise(); executeCut->setEnabled(viewport->canCut());
        }
    };
    connect(select,&QToolButton::toggled,this,[=](bool on){toggleTool(select,EditTool::Select,on);});
    connect(cut,&QToolButton::toggled,this,[=](bool on){toggleTool(cut,EditTool::Cut,on);});
    connect(remove,&QToolButton::toggled,this,[=](bool on){toggleTool(remove,EditTool::Delete,on);});
    connect(move,&QToolButton::toggled,this,[=](bool on){toggleTool(move,EditTool::Move,on);});
    connect(rotate,&QToolButton::toggled,this,[=](bool on){toggleTool(rotate,EditTool::Rotate,on);});
    connect(scaleTool,&QToolButton::toggled,this,[=](bool on){toggleTool(scaleTool,EditTool::Scale,on);});
    auto *methodPanel=new PreviewPanel(viewport);
    methodPanel->widget()->setObjectName("methodBody");
    methodPanel->setObjectName("methodPanel");
    auto *methodLayout=new QVBoxLayout(methodPanel->widget());
    methodLayout->setContentsMargins(10,8,10,9); methodLayout->setSpacing(4);
    methodLayout->addWidget(new QLabel("Selection Method"));
    auto *method=new PreviewChoices("Selection Method");
    method->setObjectName("selectionMethod");
    method->add(0,"Part",optionImage("part"),"Hover over a part, scroll to grow or shrink the region, then click to select it.",{102,88})->setChecked(true);
    method->add(1,"Line Half",optionImage("line-half"),"Drag a line to place the selection plane. Move or rotate it, then click a side to select its faces.",{102,88});
    methodLayout->addWidget(method);
    auto *snapLabel=new QLabel("Angle Snap");
    auto *snap=new PreviewChoices("Angle Snap"); snap->setObjectName("angleSnap");
    for(int degrees:{0,15,45,90}) {
        QString label=degrees ? QString::number(degrees)+QChar(0xb0) : "Free";
        QString help=degrees ? QString("Rotate the selection plane in %1 steps from the start of the drag.").arg(label)
                             : QString("Rotate the selection plane freely.");
        snap->add(degrees,label,angleImage(degrees),help,{49,55})->setChecked(degrees==15);
    }
    methodLayout->addWidget(snapLabel); methodLayout->addWidget(snap);
    snap->hide(); snapLabel->hide(); methodPanel->hide();
    connect(snap->group,&QButtonGroup::idClicked,this,[this](int degrees){viewport->setAngleSnap(degrees); viewport->setFocus();});
    auto *adjust=new QToolButton; adjust->setObjectName("selectionSettings");
    adjust->setText("Selection Settings"); adjust->setCheckable(true);
    adjust->setArrowType(Qt::RightArrow); adjust->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    adjust->setToolTip("Show or hide part detection settings"); methodLayout->addWidget(adjust);
    auto *fine=new SelectionPanel(methodPanel->widget()); methodLayout->addWidget(fine);
    auto syncMethod=[=]{
        const bool on=select->isChecked() && toolsToggle->isChecked(),line=method->group->checkedId()==1;
        adjust->setVisible(!line);
        adjust->setArrowType(adjust->isChecked()?Qt::DownArrow:Qt::RightArrow);
        fine->setVisible(!line && adjust->isChecked());
        snapLabel->setVisible(line); snap->setVisible(line);
        methodPanel->setVisible(on);
        if(on) {methodPanel->fitToViewport(); methodPanel->raise();}
    };
    connect(viewport,&Viewport::quadChanged,this,[methodPanel](bool quad){methodPanel->move(5,quad ? 35 : 6); methodPanel->fitToViewport();});
    methodPanel->move(5,6);
    connect(select,&QToolButton::toggled,this,syncMethod);
    connect(method->group,&QButtonGroup::idClicked,this,[=,this](int id){
        viewport->setLineSelection(id==1); syncMethod(); viewport->setFocus();
    });
    connect(adjust,&QToolButton::toggled,this,syncMethod);
    connect(toolsToggle,&QToolButton::toggled,this,[=,this](bool expanded){
        if(!expanded) viewport->setObjectPicking(false);
        deletePanel->setVisible(expanded && remove->isChecked());
        if(deletePanel->isVisible()) deletePanel->fitToViewport();
        syncMethod(); cutPanel->setVisible(expanded && cut->isChecked());
        if(cutPanel->isVisible()) placeCutPanel();
    });
    connect(fine,&SelectionPanel::changed,this,[this,fine]{viewport->setSelectionOptions(fine->options());});
    palette=new AppearancePalette(viewport);
    connect(palette,&AppearancePalette::changed,this,[this]{
        viewport->setAppearance(palette->settings());
        properties->setBaseColor(palette->settings().baseColor);
        if(!busy && !applyingHistory && !history.empty()) {
            auto state=history.current();
            state.appearance=palette->settings();
            history.push(std::move(state)); updateHistoryButtons();
        }
    });
    connect(appearanceButton,&QPushButton::toggled,this,[this](bool open){
        placePalette(); palette->setVisible(open);
        if (open) palette->raise(); else viewport->setFocus();
    });
    auto setMode=[this](bool enabled) {
        viewport->setQuad(enabled); single->setChecked(!enabled); quad->setChecked(enabled);
        viewport->setFocus();
    };
    connect(single,&QPushButton::clicked,this,[setMode]{setMode(false);});
    connect(quad,&QPushButton::clicked,this,[setMode]{setMode(true);});
    connect(viewport,&Viewport::quadChanged,this,[this](bool on){single->setChecked(!on);quad->setChecked(on);});
    auto historyShortcut=[this](QKeySequence key,int direction) {
        new QShortcut(key,this,[this,direction]{stepHistory(direction);});
    };
    historyShortcut(Qt::CTRL|Qt::Key_Z,-1);
    historyShortcut(Qt::CTRL|Qt::Key_Y,1);
    historyShortcut(Qt::CTRL|Qt::SHIFT|Qt::Key_Z,1);
#ifdef Q_OS_MACOS
    // Qt maps CTRL to Command on macOS. Also accept the physical Control key.
    historyShortcut(Qt::META|Qt::Key_Z,-1);
    historyShortcut(Qt::META|Qt::Key_Y,1);
#endif
    new QShortcut(QKeySequence::Open,this,[this]{chooseFile();});
    new QShortcut(QKeySequence::SaveAs,this,[this]{exportFile();});
    new QShortcut(QKeySequence::Save,this,[this]{exportFile();});
    connect(viewport,&Viewport::graphicsError,this,[this](const QString &error){
        QMessageBox::warning(this,"3D View",error);
    },Qt::QueuedConnection);
    setStyleSheet(R"(
        QWidget#shell {background:#69696b;}
        QWidget#title {background:#202124;}
        QWidget#toolRail {background:#242528; border-right:1px solid #64656a;}
        QToolButton#selectionTool,QToolButton#cutTool,QToolButton#deleteTool,QToolButton#moveTool,QToolButton#rotateTool,QToolButton#scaleTool {background:transparent; color:white; border:1px solid transparent; border-radius:5px; font:12px Arial;}
        QToolButton#selectionSettings {color:#e6e8ec; background:transparent;border:0;text-align:left;font:bold 14px Arial;padding:6px 0 2px;}
        QToolButton#selectionTool:hover,QToolButton#cutTool:hover,QToolButton#deleteTool:hover,QToolButton#moveTool:hover,QToolButton#rotateTool:hover,QToolButton#scaleTool:hover {background:#35383b;}
        QToolButton#selectionTool:checked,QToolButton#cutTool:checked,QToolButton#deleteTool:checked,QToolButton#moveTool:checked,QToolButton#rotateTool:checked,QToolButton#scaleTool:checked {background:#087afa; border-color:#3895ff;}
        QWidget#objectBrowser {background:#242528;border-left:1px solid #505357;}
        QLabel#panelHeading {font:13px Arial;color:#d9dcdf;}
        QToolButton#toolsPanelToggle,QToolButton#objectsPanelToggle {color:#ededee;background:#292a2d;border:1px solid #53565a;border-radius:4px;}
        QMenu#recentMenu {background:#27282b;color:#eeeeef;border:1px solid #62656a;}
        QMenu#recentMenu::item:selected {background:#344e67;}
        QMenu#recentMenu::item:disabled {color:#898b90;}
        QListWidget#objects {background:transparent;border:0;color:#d8dade;font:12px Arial;outline:0;}
        QListWidget#objects::item {height:27px;padding-left:4px;}
        QListWidget#objects::item:hover {background:#393c40;}
        QListWidget#objects::item:selected {background:#344e67;color:white;}
        QFrame#methodPanel,QFrame#deletePanel {background:#25272a;border:1px solid #666a70;border-radius:5px;}
        QWidget#methodBody,QWidget#deleteBody {background:#25272a;}
        QFrame#methodPanel QLabel,QFrame#deletePanel QLabel {color:#e5e7ec;font:13px Arial;}
        QFrame#cutPanel {background:#25272a;border:1px solid #595c61;border-radius:4px;}
        QFrame#cutPanel QLabel {color:#e0e1e3;font:14px Arial;}
        QFrame#cutPanel QPushButton {font:13px Arial;background:#303236;border:1px solid #62656a;border-radius:3px;padding:5px;}
        QFrame#cutPanel QPushButton:disabled {color:#888;}
        QFrame#deletePanel QPushButton {font:13px Arial;background:#292b2f;border:1px solid #62656a;border-radius:4px;padding:6px;}
        QFrame#deletePanel QPushButton:hover:enabled {background:#393c40;}
        QFrame#deletePanel QPushButton#executeDelete:enabled {border-color:#be5254;}
        QFrame#deletePanel QPushButton:disabled {color:#85888e;}
        QFrame#deletePanel QPushButton#deleteTarget {text-align:left;}
        QWidget#bar {background:#2a2b2d; border-bottom:1px solid #707075;}
        QLabel,QPushButton {color:#f5f5f5; font-family:Arial,"Liberation Sans",sans-serif; font-size:18px;}
        QLabel#name {font-size:20px;}
        QPushButton {background:transparent; border:0; padding:0;}
        QPushButton:hover {background:#38393c;}
        QWidget#bar > QAbstractButton {background:#292a2d; color:#f5f5f5; border:1px solid #64666a; border-radius:5px; min-height:36px; max-height:36px; padding:0;}
        QWidget#bar > QAbstractButton:hover:enabled:!checked {background:#38393c;}
        QWidget#bar > QPushButton#open,QWidget#bar > QPushButton#exportButton,QWidget#bar > QPushButton#collectionExport {padding:0 6px;}
        QWidget#bar > QPushButton:checked {background:#087afa; border-color:#3895ff;}
        QWidget#bar > QPushButton#appearanceButton:checked {background:#14324b; border-color:#168cff;}
        QPushButton#close:hover {background:#b43737;}
        QWidget#separator {background:#828284;}
    )");
    qApp->installEventFilter(this);
    viewport->setFocus();
}
void Window::toggleMaximized() { if (isMaximized()) showNormal(); else showMaximized(); }
void Window::placePalette() {
    if (!palette) return;
    const int w=std::min(475,viewport->width()-20);
    const int h=std::min(612,viewport->height()-20);
    palette->setGeometry(viewport->width()-w-12,12,w,h);
}
void Window::resizeEvent(QResizeEvent *e) {
    QWidget::resizeEvent(e);
    if(collectionButton) collectionButton->setText(width()<990 ? QString() : QStringLiteral(" Export Collection"));
    if(single && quad) {single->setFixedWidth(width()<850?62:100); quad->setFixedWidth(width()<850?92:108);}
    placePalette();
    if (isMaximized()) { clearMask(); return; }
    QPainterPath shape; shape.addRoundedRect(QRectF(rect()),9,9);
    setMask(QRegion(shape.toFillPolygon().toPolygon()));
}
void Window::placeCutPanel() {
    auto *panel=viewport->findChild<QFrame*>("cutPanel");
    if(!panel || !panel->isVisible()) return;
    auto *tool=findChild<QToolButton*>("cutTool");
    int y=viewport->mapFromGlobal(tool->mapToGlobal(QPoint())).y();
    panel->move(4,std::clamp(y,0,std::max(0,viewport->height()-panel->height())));
}
bool Window::eventFilter(QObject *obj,QEvent *event) {
    if(obj==viewport && event->type()==QEvent::Resize) {
        for(auto *panel:viewport->findChildren<PreviewPanel*>(Qt::FindDirectChildrenOnly))
            if(panel->isVisible()) panel->fitToViewport();
        placePalette(); placeCutPanel(); if(loading) loading->setGeometry(viewport->rect());
    }
    if(objects && obj==objects->viewport()) {
        if(event->type()==QEvent::Leave) viewport->hoverObject(-1);
        if(event->type()==QEvent::MouseMove) {
            auto *item=objects->itemAt(static_cast<QMouseEvent*>(event)->position().toPoint());
            viewport->hoverObject(item?objects->row(item):-1);
        }
    }
    auto *w=qobject_cast<QWidget*>(obj);
    if (!w || w->window()!=this) return false;
    if(viewport->isPickingObject()) {
        if(event->type()==QEvent::KeyPress && static_cast<QKeyEvent*>(event)->key()==Qt::Key_Escape) {
            viewport->setObjectPicking(false); return true;
        }
        if(event->type()==QEvent::Enter && w!=viewport && !w->testAttribute(Qt::WA_TransparentForMouseEvents))
            viewport->hoverObject(-1);
    }
    if (palette && palette->isVisible()) {
        if (event->type()==QEvent::KeyPress && static_cast<QKeyEvent*>(event)->key()==Qt::Key_Escape) {
            appearanceButton->setChecked(false); return true;
        }
        if (event->type()==QEvent::MouseButtonPress && w!=appearanceButton && w!=palette && !palette->isAncestorOf(w))
            appearanceButton->setChecked(false);
    }
    if (event->type()!=QEvent::MouseButtonPress && event->type()!=QEvent::MouseButtonDblClick) return false;
    auto *e=static_cast<QMouseEvent*>(event);
    if (e->button()!=Qt::LeftButton || !windowHandle()) return false;
    auto pt=mapFromGlobal(e->globalPosition().toPoint());
    Qt::Edges edges;
    if (pt.x()<5) edges|=Qt::LeftEdge;
    if (pt.x()>=width()-5) edges|=Qt::RightEdge;
    if (pt.y()<5) edges|=Qt::TopEdge;
    if (pt.y()>=height()-5) edges|=Qt::BottomEdge;
    if (!isMaximized() && edges && windowHandle()->startSystemResize(edges)) return true;
    if ((w==titleBar || titleBar->isAncestorOf(w)) && !qobject_cast<QPushButton*>(w)) {
        if (event->type()==QEvent::MouseButtonDblClick) toggleMaximized();
        else windowHandle()->startSystemMove();
        return true;
    }
    return false;
}
void Window::refreshObjects() {
    QSignalBlocker guard(objects); objects->clear();
    for(auto &part:model->parts) {
        auto *item=new QListWidgetItem(icon(Glyph::Object),part.name,objects);
        item->setToolTip(part.name);
    }
}
void Window::restoreVisibility(const QSet<QUuid> &hidden) {
    viewport->setHiddenObjects(hidden);
    for(int i=0;i<objects->count();++i) objects->setHiddenState(i,viewport->isObjectHidden(i));
}
void Window::updateDeletePanel() {
    const int id=viewport->deleteTarget();
    const bool valid=model && id>=0 && size_t(id)<model->parts.size();
    deletePanel->setTarget(valid?model->parts[id].name:QString(),valid,!viewport->confirmedFaces().empty(),
                           model && !model->parts.empty(),viewport->isPickingObject());
}
void Window::restoreState(int index) {
    const auto &target=history.at(index);
    applyingHistory=true;
    restoreVisibility(target.hiddenObjects);
    viewport->restoreSelection(target.selection);
    palette->restoreSettings(target.appearance);
    viewport->setAppearance(target.appearance);
    properties->setBaseColor(target.appearance.baseColor);
    executeCut->setEnabled(viewport->canCut());
    updateDeletePanel();
    history.seek(index); updateHistoryButtons();
    applyingHistory=false;
}

void Window::stepHistory(int direction) {
    if(history.empty() || (busy && !changingGeometry)) return;
    pendingHistory.push_back(direction);
    if(!busy) processHistory();
}

void Window::processHistory() {
    if(busy || pendingHistory.empty()) return;
    int target=history.index();
    for(int direction:pendingHistory)
        target=std::clamp(target+direction,0,history.last());
    pendingHistory.clear();
    viewport->cancelTransform();
    if(target==history.index()) return;
    const auto &pose=history.at(target).geometry;
    if(pose==history.current().geometry) {
        restoreState(target);
        return;
    }
    editModel([pose]{return GeometryEdit{pose,pose.materialize(),-1};},target);
}

void Window::editModel(std::function<GeometryEdit()> operation,int historyIndex) {
    if(busy || !model) return;
    changingGeometry=true;
    setBusy(true);
    struct Edited { GeometryEdit result; std::shared_ptr<MeshSelection> topology; QString error; };
    auto *job=new QFutureWatcher<Edited>(this);
    connect(job,&QFutureWatcher<Edited>::finished,this,[this,job,historyIndex] {
        auto edited=job->result(); job->deleteLater();
        if(!edited.error.isEmpty()) {
            pendingHistory.clear(); changingGeometry=false; setBusy(false);
            viewport->cancelTransform(); QMessageBox::warning(this,"Edit Model",edited.error); return;
        }
        model=edited.result.model;
        viewport->setModel(model,edited.topology,true);
        refreshObjects();
        if(historyIndex>=0) {
            restoreState(historyIndex);
        } else {
            auto hidden=history.current().hiddenObjects;
            restoreVisibility(hidden);
            viewport->selectObject(edited.result.activeObject);
            history.push({std::move(edited.result.pose),viewport->selectionBookmark(),palette->settings(),std::move(hidden)});
        }
        executeCut->setEnabled(viewport->canCut());
        changingGeometry=false; setBusy(false); viewport->setFocus();
        processHistory();
    });
    job->setFuture(QtConcurrent::run([operation=std::move(operation)] {
        try { auto r=operation(); return Edited{r,std::make_shared<MeshSelection>(*r.model),{}}; }
        catch(const std::exception &e) {return Edited{{GeometryPose{},nullptr,-1},{},QString::fromUtf8(e.what())};}
    }));
}
void Window::updateHistoryButtons() {
    undoButton->setEnabled(!busy && !history.empty() && history.index()>0);
    redoButton->setEnabled(!busy && !history.empty() && history.index()<history.last());
}
void Window::setBusy(bool value) {
    if(value) viewport->setObjectPicking(false);
    updateDeletePanel();
    busy=value; viewport->setEnabled(!value); objects->setEnabled(!value);
    setCursor(value?Qt::WaitCursor:Qt::ArrowCursor); updateHistoryButtons();
}
void Window::chooseFile() {
    if (busy) return;
    auto path=chooseModelFile(this);
    if (!path.isEmpty()) openPath(path);
}
void Window::openPath(const QString &path) {
    if (busy) return;
    setBusy(true);
    loading->begin(QFileInfo(path).fileName());
    auto *job=new QFutureWatcher<LoadResult>(this);
    connect(job,&QFutureWatcher<LoadResult>::progressTextChanged,loading,&LoadingOverlay::setStage);
    connect(job,&QFutureWatcher<LoadResult>::finished,this,[this,job,path]{
        auto result=job->result(); job->deleteLater();
        if (!result.model) { loading->finish(); setBusy(false); QMessageBox::warning(this,"Open",result.error); return; }
        model=std::move(result.model); currentPath=path; rememberModel(path);
        filename->setText(QFileInfo(path).fileName()); filename->setToolTip(filename->text());
        palette->resetBase(std::ranges::any_of(model->parts,[](const Part &p){return !p.materialColor;}));
        loading->awaitFrame();
        viewport->setModel(model,result.topology); refreshObjects(); executeCut->setEnabled(false);
        pendingHistory.clear();
        history.reset({GeometryPose(model),viewport->selectionBookmark(),palette->settings()});
        setBusy(false); viewport->setFocus();
    });
    job->setFuture(QtConcurrent::run([path](QPromise<LoadResult> &progress){
        progress.setProgressRange(0,2);
        try {
            auto loaded=readModel(path);
            for(size_t i=0;i<loaded->parts.size();++i) {
                loaded->parts[i].objectId=QUuid::createUuid();
                auto &name=loaded->parts[i].name;
                if(name.isEmpty() || (loaded->parts.size()==1 && QFileInfo(path).suffix().compare("stl",Qt::CaseInsensitive)==0))
                    name=QFileInfo(path).completeBaseName()+(i?QString("_%1").arg(i+1):QString());
            }
            progress.setProgressValueAndText(1,"Preparing part selection…");
            progress.addResult(LoadResult{loaded,std::make_shared<MeshSelection>(*loaded),{}});
        }
        catch (const std::exception &e) { progress.addResult(LoadResult{{},{},QString::fromUtf8(e.what())}); }
    }));
}
void Window::exportFile(bool collectionOnly) {
    if (busy || !model || model->parts.empty()) return;
    QWidget shade(this);
    shade.setAttribute(Qt::WA_StyledBackground);
    shade.setStyleSheet("background:rgba(0,0,0,72);");
    shade.setGeometry(rect()); shade.show(); shade.raise();
    ExportDialog dialog(currentPath,*model,!viewport->confirmedFaces().empty(),icon(Glyph::Folder),this,collectionOnly);
    if(dialog.exec()!=QDialog::Accepted) return;
    const auto path=dialog.outputPath();
    setBusy(true);
    auto *job=new QFutureWatcher<QString>(this);
    connect(job,&QFutureWatcher<QString>::finished,this,[this,job]{
        const auto error=job->result(); job->deleteLater(); setBusy(false);
        if (!error.isEmpty()) QMessageBox::warning(this,"Export",error);
    });
    const auto scope=dialog.scope();
    auto faces=scope==ExportScope::Selection ? viewport->confirmedFaces() : std::vector<int>{};
    job->setFuture(QtConcurrent::run([document=model,path,base=palette->settings().baseColor,
                                     scope,faces=std::move(faces),source=currentPath,suffix=dialog.suffix()]{
        try {
            if(scope==ExportScope::Collection) writeCollection(*document,source,suffix,QDir(path),base);
            else if(scope==ExportScope::Selection) writeModel(selectedGeometry(*document,faces),path,base);
            else writeModel(*document,path,base);
            return QString{};
        }
        catch (const std::exception &e) { return QString::fromUtf8(e.what()); }
    }));
}
void Window::dragEnterEvent(QDragEnterEvent *e) {
    if (!busy && e->mimeData()->hasUrls() && e->mimeData()->urls().first().isLocalFile()) e->acceptProposedAction();
}
void Window::dropEvent(QDropEvent *e) {
    if (!e->mimeData()->urls().isEmpty()) openPath(e->mimeData()->urls().first().toLocalFile());
}
}
