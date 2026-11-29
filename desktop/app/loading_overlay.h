#pragma once
#include <QElapsedTimer>
#include <QTimer>
#include <QWidget>

namespace sc {
class LoadingOverlay final : public QWidget {
public:
    explicit LoadingOverlay(QWidget *viewport);
    void begin(const QString &filename);
    void setStage(const QString &text);
    void awaitFrame();
    void frameReady();
    void finish();
protected:
    void paintEvent(QPaintEvent *) override;
private:
    QString file,stage;
    QTimer delay,animation;
    QElapsedTimer elapsed;
    bool waitingForFrame=false;
};
}
