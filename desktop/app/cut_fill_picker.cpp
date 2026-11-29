#include "cut_fill_picker.h"
#include "preview_tile.h"
#include <QButtonGroup>
#include <QHBoxLayout>
#include <QPainter>
#include <QRadioButton>
#include <array>

namespace sc {
namespace {
struct Example { CutFill mode; const char *title; const char *help; };
constexpr std::array examples{
    Example{CutFill::Open,"Open","Leave both cut boundaries open."},
    Example{CutFill::Follow,"Follow Shape","Cap both sides along the 3D cut boundary. The cap follows the shape of an uneven rim."},
    Example{CutFill::Flat,"Flat Fill","Create a flat cap on each side. New faces connect an uneven rim to the cap plane."}
};
}
CutFillPicker::CutFillPicker(QWidget *parent):QWidget(parent),choices(new QButtonGroup(this)) {
    auto *row=new QHBoxLayout(this);
    row->setContentsMargins(0,0,0,0); row->setSpacing(5);
    const QPixmap source(":/cut/schulterpanzer-fuelloptionen.png");
    for(size_t i=0;i<examples.size();++i) {
        const auto &ex=examples[i];
        auto *tile=new PreviewTile(ex.title,source.copy(int(i)*512+2,53,504,335),ex.help,{120,98},20,this);
        tile->useCutLayout();
        tile->setObjectName(QString("cutPreview%1").arg(i));
        choices->addButton(tile,int(ex.mode));
        tile->setChecked(ex.mode==CutFill::Follow);
        row->addWidget(tile);
    }
}
CutFill CutFillPicker::value() const {return CutFill(choices->checkedId());}
}
