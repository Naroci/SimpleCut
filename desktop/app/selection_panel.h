#pragma once
#include "selection/mesh_selection.h"
#include <QFrame>
class QCheckBox;
class QComboBox;
class QSlider;

namespace sc {
class SelectionPanel final : public QFrame {
    Q_OBJECT
public:
    explicit SelectionPanel(QWidget *parent);
    SelectionOptions options() const;
signals:
    void changed();
private:
    QComboBox *mode;
    QCheckBox *join;
    QSlider *gap,*edges;
};
}
