#pragma once
#include <QListWidget>

namespace sc {
class ObjectList final : public QListWidget {
    Q_OBJECT
public:
    ObjectList();
    void setHiddenState(int row,bool hidden);
signals:
    void toggleRequested(int row);
protected:
    void mousePressEvent(QMouseEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override;
    void mouseDoubleClickEvent(QMouseEvent *) override;
    void keyPressEvent(QKeyEvent *) override;
    bool viewportEvent(QEvent *) override;
private:
    int eyeAt(QPoint pos) const;
    int pressedEye=-1;
};
}
