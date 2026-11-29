#include "navigation.h"
#include <QFile>
#include <QJsonDocument>
#include <QtMath>

namespace sc {
Navigation::Navigation() {
    QFile f(":/navigation/blender-navigation.json");
    if (!f.open(QIODevice::ReadOnly)) qFatal("Missing Blender navigation profile");
    auto profile=QJsonDocument::fromJson(f.readAll()).object();
    bindings=profile["bindings"].toArray();
    auto in=profile["inputs"].toObject();
    sensitivity=qRadiansToDegrees(in["view_rotate_sensitivity_turntable"].toDouble());
    rotationStep=profile["rotation_step"].toDouble();
    smoothMs=profile["smooth_ms"].toInt();
    invertedDolly=in["invert_mouse_zoom"].toBool();
    invertedWheel=in["invert_zoom_wheel"].toBool();
    horizontalDolly=in["view_zoom_axis"].toString()=="HORIZONTAL";
    automaticPerspective=in["use_auto_perspective"].toBool();
    locked=profile["lock_quad"].toBool();
    sync=profile["sync_quad"].toBool();
}
NavigationAction Navigation::lookup(const QString &event,Qt::KeyboardModifiers modifiers,const QString &direction) const {
    modifiers.setFlag(Qt::KeypadModifier,false);
    for (auto entry : bindings) {
        auto b=entry.toObject();
        if(b["event"].toString()!=event) continue;
        if(direction.isEmpty() ? b["value"]=="CLICK_DRAG" : b["direction"].toString()!=direction) continue;
        Qt::KeyboardModifiers wanted;
        for(auto mod:b["modifiers"].toArray()) {
            if(mod=="shift") wanted|=Qt::ShiftModifier;
            if(mod=="alt") wanted|=Qt::AltModifier;
#ifdef Q_OS_MACOS
            if(mod=="ctrl") wanted|=Qt::MetaModifier;
            if(mod=="oskey") wanted|=Qt::ControlModifier;
#else
            if(mod=="ctrl") wanted|=Qt::ControlModifier;
            if(mod=="oskey") wanted|=Qt::MetaModifier;
#endif
        }
        if(wanted==modifiers) return {b["operator"].toString(),b["properties"].toObject()};
    }
    return {};
}
QString Navigation::button(Qt::MouseButton b) {
    if(b==Qt::MiddleButton) return "MIDDLEMOUSE";
    if(b==Qt::LeftButton) return "LEFTMOUSE";
    if(b==Qt::RightButton) return "RIGHTMOUSE";
    return {};
}
QString Navigation::key(const QKeyEvent &e) {
    const int k=e.key();
    if(e.modifiers().testFlag(Qt::KeypadModifier)) {
        if (k>=Qt::Key_0 && k<=Qt::Key_9) return "NUMPAD_"+QString::number(k-Qt::Key_0);
        if(k==Qt::Key_Period || k==Qt::Key_Comma) return "NUMPAD_PERIOD";
        if(k==Qt::Key_Plus) return "NUMPAD_PLUS";
        if(k==Qt::Key_Minus) return "NUMPAD_MINUS";
    }
    if(k==Qt::Key_Home) return "HOME";
    if(k==Qt::Key_Equal) return "EQUAL";
    if(k==Qt::Key_Minus) return "MINUS";
    if(k>=Qt::Key_A && k<=Qt::Key_Z) return QString(QChar(k));
    return {};
}
}
