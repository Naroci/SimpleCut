#pragma once
#include "selection/mesh_selection.h"
#include "preview_tile.h"
class QCheckBox;
class QSlider;

namespace sc {
class SelectionPanel final : public PreviewPanel {
    Q_OBJECT
public:
    explicit SelectionPanel(QWidget *parent);
    SelectionOptions options() const;
signals:
    void changed();
    void closeRequested();
private:
    PreviewChoices *mode;
    QCheckBox *join;
    QSlider *gap,*edges;
};
}
