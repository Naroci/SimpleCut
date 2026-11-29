#include "cut_fill_picker.h"
#include <QButtonGroup>
#include <QHBoxLayout>
#include <QPainter>
#include <QRadioButton>
#include <array>

namespace sc {
namespace {
class PreviewTile final : public QRadioButton {
public:
    PreviewTile(const QString &title,QPixmap preview,QWidget *parent)
        : QRadioButton(title,parent),image(std::move(preview)) {
        setFixedSize(120,98);
        setCursor(Qt::PointingHandCursor);
    }
protected:
    bool hitButton(const QPoint &p) const override { return rect().contains(p); }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        const auto active=isChecked();
        const auto border=active ? QColor("#339bff") : (hasFocus() || underMouse() ? QColor("#97a8bb") : QColor("#53565b"));
        p.setPen(QPen(border,active ? 2 : 1));
        p.setBrush(active ? QColor("#203548") : QColor("#292b2e"));
        p.drawRoundedRect(QRectF(rect()).adjusted(1,1,-1,-1),4,4);
        p.drawPixmap(QRect(4,4,width()-8,74),image);
        auto font=p.font(); font.setPixelSize(12); p.setFont(font);
        p.setPen(Qt::white);
        p.drawText(QRect(7,78,width()-14,19),Qt::AlignLeft|Qt::AlignVCenter,text());
        if(active) {
            QPointF badge(width()-14,14);
            p.setPen(Qt::NoPen); p.setBrush(QColor("#167cf4")); p.drawEllipse(badge,8,8);
            p.translate(badge);
            p.setPen(QPen(Qt::white,1.6,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
            p.drawPolyline(QPolygonF{{-4,0},{-1,3},{4,-3}});
        }
    }
private:
    QPixmap image;
};
struct Example { CutFill mode; const char *title; const char *help; };
constexpr std::array examples{
    Example{CutFill::Open,"Offen","Beide Schnittseiten bleiben offen. Es entstehen keine neuen Abschlussflächen."},
    Example{CutFill::Follow,"Form folgen","Beide Schnittseiten werden entlang des räumlichen Schnittrands geschlossen. Ein unebener Rand ergibt einen entsprechend geformten Abschluss."},
    Example{CutFill::Flat,"Flach füllen","Beide Schnittseiten erhalten einen ebenen Abschluss. Bei unebenem Schnittrand verbinden neue Flächen den Rand mit der Ebene."}
};
}
CutFillPicker::CutFillPicker(QWidget *parent):QWidget(parent),choices(new QButtonGroup(this)) {
    auto *row=new QHBoxLayout(this);
    row->setContentsMargins(0,0,0,0); row->setSpacing(5);
    const QPixmap source(":/cut/schulterpanzer-fuelloptionen.png");
    for(size_t i=0;i<examples.size();++i) {
        const auto &ex=examples[i];
        auto *tile=new PreviewTile(ex.title,source.copy(int(i)*512+2,53,504,335),this);
        tile->setToolTip(ex.help); tile->setAccessibleDescription(ex.help);
        tile->setObjectName(QString("cutPreview%1").arg(i));
        choices->addButton(tile,int(ex.mode));
        tile->setChecked(ex.mode==CutFill::Follow);
        row->addWidget(tile);
    }
}
CutFill CutFillPicker::value() const {return CutFill(choices->checkedId());}
}
