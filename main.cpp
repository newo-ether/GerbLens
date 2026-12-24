#include "mainwindow.h"

#include <QApplication>
#include <QIcon>
#include <QSurfaceFormat>
#include <QToolTip>

int main(int argc, char *argv[]) {
#ifdef Q_OS_WIN
    if (!qEnvironmentVariableIsSet("QT_QPA_PLATFORM")) {
        qputenv("QT_QPA_PLATFORM", "windows:fontengine=freetype");
    }
#endif
    QCoreApplication::setAttribute(Qt::AA_DontCreateNativeWidgetSiblings);

    QSurfaceFormat format;
    format.setVersion(4, 5);
    format.setProfile(QSurfaceFormat::CoreProfile);
    QSurfaceFormat::setDefaultFormat(format);

    QApplication a(argc, argv);
    QApplication::setWindowIcon(QIcon(QStringLiteral(":/icons/gerblens.ico")));
    QFont font("JetBrains Mono");
    font.setPixelSize(14);
    font.setStyleStrategy(QFont::StyleStrategy(QFont::PreferAntialias | QFont::NoSubpixelAntialias));
    font.setHintingPreference(QFont::PreferVerticalHinting);
    QApplication::setFont(font);
    QToolTip::setFont(font);
    QApplication::setEffectEnabled(Qt::UI_AnimateMenu, false);
    QApplication::setEffectEnabled(Qt::UI_FadeMenu, false);
    MainWindow w;
    w.show();
    return QApplication::exec();
}
