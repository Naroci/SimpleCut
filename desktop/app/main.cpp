#include "window.h"
#include <QApplication>
#include <QTimer>
int main(int argc,char **argv) {
    QApplication app(argc,argv);
    app.setApplicationName("SimpleCut");
    sc::Window window;
    window.show();
    const auto args=app.arguments();
    const auto path=args.size()>1 ? args[1] : QStringLiteral(":/models/Grabensoldat.stl");
    QTimer::singleShot(0,&window,[&window,path]{window.openPath(path);});
    return app.exec();
}
