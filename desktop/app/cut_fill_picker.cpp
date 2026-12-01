#include "cut_fill_picker.h"
#include "preview_tile.h"
#include <QButtonGroup>
#include <QHBoxLayout>
#include <QPainter>
#include <QRadioButton>
#include <array>

namespace sc {
namespace {
struct Example { CutFill mode; const char *title; const char *help; const char *remainingHelp; };
constexpr std::array examples{
    Example{CutFill::Open,"Open","Leave both cut boundaries open.","Leave the remaining cut boundary open."},
    Example{CutFill::Follow,"Follow Shape","Cap both sides along the 3D cut boundary. The cap follows the shape of an uneven rim.","Close the remaining surface along its 3D boundary."},
    Example{CutFill::Flat,"Flat Fill","Create a flat cap on each side. New faces connect an uneven rim to the cap plane.","Close the remaining surface with a flat cap."}
};
}
CutFillPicker::CutFillPicker(QWidget *parent,bool remainingOnly):QWidget(parent),choices(new QButtonGroup(this)) {
    auto *row=new QHBoxLayout(this);
    row->setContentsMargins(0,0,0,0); row->setSpacing(5);
    const QPixmap source(":/cut/schulterpanzer-fuelloptionen.png");
    for(size_t i=0;i<examples.size();++i) {
        const auto &ex=examples[i];
        const int left=int(i)*512;
        const auto image=remainingOnly ? source.copy(left+258,53,248,335) : source.copy(left+2,53,504,335);
        auto *tile=new PreviewTile(ex.title,image,remainingOnly?ex.remainingHelp:ex.help,
                                   remainingOnly?QSize(98,98):QSize(120,98),20,this);
        if(!remainingOnly) tile->useCutLayout();
        tile->setObjectName(QString(remainingOnly?"deletePreview%1":"cutPreview%1").arg(i));
        choices->addButton(tile,int(ex.mode));
        tile->setChecked(ex.mode==(remainingOnly?CutFill::Open:CutFill::Follow));
        row->addWidget(tile);
    }
}
CutFill CutFillPicker::value() const {return CutFill(choices->checkedId());}
}
