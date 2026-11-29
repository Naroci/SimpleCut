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
    QString path=args.value(1);
#ifdef SIMPLECUT_START_WITH_EXAMPLE
    if(args.size()==1) path=QStringLiteral(":/models/Grabensoldat.stl");
#endif
    if(!path.isEmpty())
        QTimer::singleShot(0,&window,[&window,path]{window.openPath(path);});
    return app.exec();
}
