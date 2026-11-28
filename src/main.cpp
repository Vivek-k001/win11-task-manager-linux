#include "main_window.h"
#include <QApplication>
#include <QIcon>

int main(int argc, char *argv[]) {
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    QApplication::setAttribute(Qt::AA_EnableHighDpiScaling);
    QApplication::setAttribute(Qt::AA_UseHighDpiPixmaps);
#endif
    QApplication app(argc, argv);
    app.setApplicationName("win11-task-manager");
    app.setApplicationDisplayName("Task Manager");

    QIcon fallbackIcon;
    for (const int sz : {16, 32, 48, 64, 128, 256}) {
        fallbackIcon.addFile(QString(":/assets/icons/hicolor/%1x%1/apps/win11-task-manager.png").arg(sz));
    }
    app.setWindowIcon(QIcon::fromTheme("win11-task-manager", fallbackIcon));

    MainWindow w;
    w.show();
    return app.exec();
}
