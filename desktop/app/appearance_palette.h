#pragma once
#include "appearance/settings.h"
#include <QFrame>

class QPushButton;
namespace sc {
class AppearancePalette : public QFrame {
    Q_OBJECT
public:
    explicit AppearancePalette(QWidget *parent);
    const Appearance &settings() const { return appearance; }
    void restoreSettings(const Appearance &settings);
    void resetBase(bool hasUnassigned);
signals:
    void changed();
private:
    Appearance appearance;
    QPushButton *swatch;
    void updateSwatch();
};
}
