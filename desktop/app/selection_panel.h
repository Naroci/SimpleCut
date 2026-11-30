#pragma once
#include "selection/mesh_selection.h"
#include "preview_tile.h"
class QCheckBox;
class QSlider;

namespace sc {
class SelectionPanel final : public QWidget {
    Q_OBJECT
public:
    explicit SelectionPanel(QWidget *parent);
    SelectionOptions options() const;
signals:
    void changed();
private:
    PreviewChoices *mode;
    QCheckBox *join;
    QSlider *gap,*edges;
};
}
