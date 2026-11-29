#pragma once
#include <QJsonArray>
#include <QJsonObject>
#include <QKeyEvent>

namespace sc {
struct NavigationAction {
    QString op;
    QJsonObject properties;
};
class Navigation {
public:
    Navigation();
    NavigationAction lookup(const QString &event,Qt::KeyboardModifiers mods,
                            const QString &direction={}) const;
    static QString key(const QKeyEvent &event);
    static QString button(Qt::MouseButton button);
    float sensitivity, rotationStep;
    int smoothMs;
    bool invertedDolly,invertedWheel,horizontalDolly,automaticPerspective,locked,sync;
private:
    QJsonArray bindings;
};
}
