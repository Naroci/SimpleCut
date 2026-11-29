#include "window.h"
#include <QApplication>
#include <QTimer>
#include <QLocale>
int main(int argc,char **argv) {
    QLocale::setDefault(QLocale(QLocale::English,QLocale::UnitedStates));
    QApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
    QApplication app(argc,argv);
    app.setApplicationName("SimpleCut");
    sc::Window window;
    window.show();
    const auto args=app.arguments();
    const auto path=args.size()>1 ? args[1] : QStringLiteral(":/models/Grabensoldat.stl");
    QTimer::singleShot(0,&window,[&window,path]{window.openPath(path);});
    return app.exec();
}
