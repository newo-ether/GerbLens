#include "mainwindow.h"

#include <QApplication>
#include <QSurfaceFormat>
#include <QToolTip>

int main(int argc, char *argv[]) {
    QSurfaceFormat format;
    format.setVersion(4, 5);
    format.setProfile(QSurfaceFormat::CoreProfile);
    QSurfaceFormat::setDefaultFormat(format);

    QApplication a(argc, argv);
    QFont font("JetBrains Mono");
    font.setPixelSize(14);
    QApplication::setFont(font);
    QToolTip::setFont(font);
    QApplication::setEffectEnabled(Qt::UI_AnimateMenu, false);
    QApplication::setEffectEnabled(Qt::UI_FadeMenu, false);
    MainWindow w;
    w.show();
    return QApplication::exec();
}
