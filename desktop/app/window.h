#pragma once
#include "edit/model_edit.h"
#include "edit/document_history.h"
#include <functional>
#include <QWidget>
#include <memory>
class QLabel;
class QPushButton;
namespace sc {
class Viewport;
class ObjectList;
class DeletePanel;
class ObjectProperties;
class LoadingOverlay;
class AppearancePalette;
class Window : public QWidget {
    Q_OBJECT
public:
    Window();
    void openPath(const QString &path);
protected:
    bool eventFilter(QObject *, QEvent *) override;
    void dragEnterEvent(QDragEnterEvent *) override;
    void dropEvent(QDropEvent *) override;
    void resizeEvent(QResizeEvent *) override;
private:
    Viewport *viewport;
    ObjectProperties *properties;
    LoadingOverlay *loading=nullptr;
    AppearancePalette *palette=nullptr;
    QPushButton *collectionButton=nullptr;
    QPushButton *appearanceButton=nullptr;
    QPushButton *undoButton=nullptr,*redoButton=nullptr;
    void updateHistoryButtons();
    void placePalette();
    void placeCutPanel();
    QWidget *titleBar;
    QLabel *filename;
    QPushButton *single=nullptr, *quad=nullptr;
    std::shared_ptr<const Model> model;
    QString currentPath;
    bool busy = false;
    ObjectList *objects=nullptr;
    QPushButton *executeCut;
    DeletePanel *deletePanel=nullptr;
    void updateDeletePanel();
    void refreshObjects();
    void restoreVisibility(const QSet<QUuid> &hidden);
    struct GeometryEdit {
        GeometryPose pose;
        std::shared_ptr<const Model> model;
        int activeObject;
    };
    DocumentHistory history;
    std::vector<int> pendingHistory;
    bool changingGeometry=false,applyingHistory=false;
    void editModel(std::function<GeometryEdit()> operation,int historyIndex=-1);
    void stepHistory(int direction);
    void processHistory();
    void restoreState(int index);
    void chooseFile();
    void exportFile(bool collectionOnly=false);
    void toggleMaximized();
    void setBusy(bool value);
};
}
