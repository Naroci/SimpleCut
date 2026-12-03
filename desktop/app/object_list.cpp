#include "object_list.h"
#include <QHelpEvent>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QStyledItemDelegate>
#include <QToolTip>
#include <algorithm>
#include <utility>

namespace sc {
namespace {
constexpr int HiddenRole=Qt::UserRole+1;
QRect eyeRect(QRect row) {
    return QRect(row.right()-25,row.top(),26,row.height());
}

class ObjectDelegate final : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    void paint(QPainter *p,const QStyleOptionViewItem &option,const QModelIndex &index) const override {
        QStyleOptionViewItem opt(option);
        initStyleOption(&opt,index);
        const auto eye=eyeRect(opt.rect);
        const bool hidden=index.data(HiddenRole).toBool();
        auto *style=opt.widget->style();
        const auto textBox=style->subElementRect(QStyle::SE_ItemViewItemText,&opt,opt.widget);
        opt.text=opt.fontMetrics.elidedText(opt.text,Qt::ElideRight,std::max(0,eye.left()-textBox.left()-4));
        style->drawControl(QStyle::CE_ItemViewItem,&opt,p,opt.widget);
        p->save();
        p->setRenderHint(QPainter::Antialiasing);
        p->translate(eye.center());
        p->setPen(QPen(hidden?QColor("#929599"):QColor("#e4e8eb"),1.5,Qt::SolidLine,Qt::RoundCap));
        p->setBrush(Qt::NoBrush);
        QPainterPath shape;
        shape.moveTo(-8,0); shape.cubicTo(-4,-6,4,-6,8,0);
        shape.cubicTo(4,6,-4,6,-8,0);
        p->drawPath(shape); p->drawEllipse(QPointF(0,0),2.2,2.2);
        if(hidden) p->drawLine(QPointF(-7,7),QPointF(7,-7));
        p->restore();
    }
};
}

ObjectList::ObjectList() {
    setItemDelegate(new ObjectDelegate(this));
}
void ObjectList::setHiddenState(int row,bool hidden) {
    auto *entry=item(row);
    if(entry->data(HiddenRole).toBool()==hidden) return;
    entry->setData(HiddenRole,hidden);
    entry->setForeground(hidden?QBrush(QColor("#96999d")):QBrush());
    entry->setData(Qt::AccessibleDescriptionRole,hidden?"Hidden":"Visible");
    entry->setFlags(entry->flags().setFlag(Qt::ItemIsSelectable,!hidden));
}
int ObjectList::eyeAt(QPoint pos) const {
    auto *entry=itemAt(pos);
    return entry && eyeRect(visualItemRect(entry)).contains(pos)?row(entry):-1;
}
void ObjectList::mousePressEvent(QMouseEvent *event) {
    if(event->button()==Qt::LeftButton && (pressedEye=eyeAt(event->position().toPoint()))>=0) {
        event->accept(); return;
    }
    QListWidget::mousePressEvent(event);
}
void ObjectList::mouseReleaseEvent(QMouseEvent *event) {
    if(event->button()==Qt::LeftButton && pressedEye>=0) {
        const int row=std::exchange(pressedEye,-1);
        if(row==eyeAt(event->position().toPoint())) emit toggleRequested(row);
        event->accept(); return;
    }
    QListWidget::mouseReleaseEvent(event);
}
void ObjectList::mouseDoubleClickEvent(QMouseEvent *event) {
    if(event->button()==Qt::LeftButton && eyeAt(event->position().toPoint())>=0) mousePressEvent(event);
    else QListWidget::mouseDoubleClickEvent(event);
}
void ObjectList::keyPressEvent(QKeyEvent *event) {
    if(event->key()==Qt::Key_Space && currentRow()>=0) {
        if(!event->isAutoRepeat()) emit toggleRequested(currentRow());
        event->accept(); return;
    }
    QListWidget::keyPressEvent(event);
}
bool ObjectList::viewportEvent(QEvent *event) {
    if(event->type()==QEvent::ToolTip) {
        auto *help=static_cast<QHelpEvent*>(event);
        int row=eyeAt(help->pos());
        if(row>=0) {
            auto *entry=item(row);
            QToolTip::showText(help->globalPos(),entry->data(HiddenRole).toBool()?"Show object":"Hide object",
                               viewport(),eyeRect(visualItemRect(entry)));
            return true;
        }
    }
    return QListWidget::viewportEvent(event);
}
}
